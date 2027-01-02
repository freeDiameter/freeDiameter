import hashlib
import ipaddress
import os
import socket
import struct
import sys
import tempfile
from pathlib import Path

from multi_peer_harness import Peers, quote


daemon, radgw, auth_plugin, acct_plugin, nasreq, eap, test_server = sys.argv[1:8]
secret = b"radgw-test-secret"


def udp_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def local_ipv4():
    for result in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET,
                                     socket.SOCK_DGRAM):
        address = result[4][0]
        if not ipaddress.ip_address(address).is_loopback:
            return address
    raise AssertionError("test requires a non-loopback local IPv4 address")


def radius_attribute(kind, value):
    return bytes((kind, len(value) + 2)) + value


def access_request(identifier):
    authenticator = os.urandom(16)
    password = b"radgw-integration-password"
    padded_length = max(16, ((len(password) + 15) // 16) * 16)
    padded_password = password.ljust(padded_length, b"\0")
    encrypted_password = bytearray()
    previous = authenticator
    for offset in range(0, padded_length, 16):
        block = padded_password[offset:offset + 16]
        digest = hashlib.md5(secret + previous).digest()
        encrypted_block = bytes(left ^ right for left, right in zip(block, digest))
        encrypted_password.extend(encrypted_block)
        previous = encrypted_block
    attributes = (
        radius_attribute(1, b"alice@localdomain")
        + radius_attribute(4, socket.inet_aton("127.0.0.1"))
        + radius_attribute(2, encrypted_password)
    )
    packet = struct.pack("!BBH", 1, identifier, 20 + len(attributes))
    return packet + authenticator + attributes


def accounting_request(identifier, session_class):
    attributes = (
        radius_attribute(1, b"alice@localdomain")
        + radius_attribute(4, socket.inet_aton("127.0.0.1"))
        + radius_attribute(40, struct.pack("!I", 1))
        + radius_attribute(25, session_class)
    )
    header = struct.pack("!BBH", 4, identifier, 20 + len(attributes))
    authenticator = hashlib.md5(header + bytes(16) + attributes + secret).digest()
    return header + authenticator + attributes


def parse_response(packet):
    if len(packet) < 20:
        raise AssertionError("short RADIUS response")
    code, identifier, length = struct.unpack("!BBH", packet[:4])
    if length != len(packet):
        raise AssertionError("RADIUS response length does not match datagram")
    attributes = {}
    offset = 20
    while offset < length:
        if offset + 2 > length:
            raise AssertionError("truncated RADIUS attribute header")
        kind, attr_length = packet[offset:offset + 2]
        if attr_length < 2 or offset + attr_length > length:
            raise AssertionError("invalid RADIUS attribute length")
        attributes.setdefault(kind, []).append(packet[offset + 2:offset + attr_length])
        offset += attr_length
    return code, identifier, attributes


def send_and_expect_drop(sock, packet, endpoint, case):
    sock.settimeout(0.5)
    sock.sendto(packet, endpoint)
    try:
        response, _ = sock.recvfrom(4096)
    except socket.timeout:
        return
    raise AssertionError("%s unexpectedly received a RADIUS response: %r" %
                         (case, response))


def scenario():
    radius_port = udp_port()
    accounting_port = udp_port()
    while accounting_port == radius_port:
        accounting_port = udp_port()
    client_ip = local_ipv4()
    with tempfile.TemporaryDirectory(prefix="fd-radgw-") as temporary:
        directory = Path(temporary)
        gateway_config = directory / "radgw.conf"
        gateway_config.write_text(
            "RGWX = %s : auth;\n"
            "RGWX = %s : acct;\n"
            "nas = 127.0.0.1 / %s;\n"
            "auth_server_enable = 1;\n"
            "auth_server_port = %d;\n"
            "auth_server_ip4 = 0.0.0.0;\n"
            "acct_server_enable = 1;\n"
            "acct_server_port = %d;\n"
            "acct_server_ip4 = 0.0.0.0;\n"
            % (quote(auth_plugin), quote(acct_plugin), quote(secret.decode()),
               radius_port, accounting_port)
        )

        with Peers(daemon, directory, 2, [(0, 1)]) as peers:
            peers.start(1, [(nasreq, None), (test_server, None)],
                        extra_config="NoRelay;")
            peers.start(0, [(nasreq, None), (eap, None), (radgw, gateway_config)],
                        extra_config="NoRelay;")
            peers.wait_all_open()

            auth_endpoint = ("127.0.0.1", radius_port)
            acct_endpoint = ("127.0.0.1", accounting_port)
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as unknown_peer:
                unknown_peer.bind((client_ip, 0))
                packet = access_request(1)
                send_and_expect_drop(unknown_peer, packet, auth_endpoint, "unknown peer")

            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
                client.bind(("127.0.0.1", 0))
                packet = access_request(3)
                client.settimeout(5)
                client.sendto(packet, auth_endpoint)
                response, _ = client.recvfrom(4096)

            code, identifier, attributes = parse_response(response)
            if code != 2 or identifier != 3:
                raise AssertionError("expected Access-Accept for the valid client")
            if attributes.get(27) != [struct.pack("!I", 120)]:
                raise AssertionError("Diameter Session-Timeout was not translated")
            classes = [value for value in attributes.get(25, [])
                       if value.startswith(b"Diameter/")]
            if len(classes) != 1:
                raise AssertionError("Diameter Session-Id was not returned in Class")
            session_class = classes[0]

            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as unknown_peer:
                unknown_peer.bind((client_ip, 0))
                packet = accounting_request(4, session_class)
                send_and_expect_drop(unknown_peer, packet, acct_endpoint,
                                     "unknown accounting peer")

            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
                client.bind(("127.0.0.1", 0))
                packet = accounting_request(5, session_class)
                client.settimeout(5)
                client.sendto(packet, acct_endpoint)
                response, _ = client.recvfrom(4096)

            code, identifier, attributes = parse_response(response)
            if code != 5 or identifier != 5:
                raise AssertionError("expected Accounting-Response for the valid client")
            if attributes:
                raise AssertionError("unexpected RADIUS attributes in Accounting-Response")
            peers.wait(
                lambda: "RADGW_TEST_AA_REQUEST_OK" in peers.text(1),
                "translated AA-Request with expected RADIUS AVPs",
            )
            accounting_marker = "RADGW_TEST_ACR_REQUEST_OK:" + \
                session_class[len(b"Diameter/"):].decode("ascii")
            peers.wait(
                lambda: accounting_marker in peers.text(1),
                "translated Accounting-Request with expected RADIUS AVPs",
            )


if __name__ == "__main__":
    scenario()
