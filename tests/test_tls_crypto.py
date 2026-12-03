"""Disposable classical and PQC peer/EAP-TLS testbeds. Unsupported PQC is a failure."""

import argparse
import os
import subprocess
import tempfile
from pathlib import Path

from multi_peer_harness import Peers, create_tls_credentials, create_tls_crl, quote
from multi_peer_test_app import configure, exchange


def run_eap(args, directory, ca, credentials, priority, version):
    client_priority = priority or ("NORMAL:-VERS-ALL:+VERS-TLS1.2"
                                   if version == "TLS1.2" else "NORMAL")
    priority_config = "TLS_Prio = %s;\n" % quote(priority) if priority else ""
    crl = create_tls_crl(directory, args.openssl, [credentials[2][0]])
    cases = [(1, "success", crl), (2, "failure", crl), (3, "failure", crl)]
    if version == "TLS1.3":
        expired = directory / "expired.crl"
        subprocess.run(
            [args.openssl, "ca", "-gencrl", "-config", str(directory / "crl.cnf"),
             "-crl_lastupdate", "20000101000000Z", "-crl_nextupdate", "20010101000000Z",
             "-out", str(expired)], check=True,
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=20,
        )
        wrong_issuer = directory / "wrong-issuer"
        wrong_issuer.mkdir()
        create_tls_credentials(wrong_issuer, args.openssl, ())
        wrong_crl = create_tls_crl(wrong_issuer, args.openssl)
        cases += [(1, "failure", None), (1, "failure", expired), (1, "failure", wrong_crl)]
    config = directory / "eap.conf"
    environment = os.environ.copy()
    if version == "TLS1.1":
        environment["GNUTLS_SYSTEM_PRIORITY_FILE"] = os.devnull
    for index, outcome, revocations in cases:
        config.write_text(
            "Cred = %s : %s;\nCA = %s;\n%s%s"
            "check_cert_cn_username = 1;\n"
            % (quote(credentials[0][0]), quote(credentials[0][1]), quote(ca),
               "CRL = %s;\n" % quote(revocations) if revocations else "", priority_config)
        )
        try:
            result = subprocess.run(
                [args.eap, args.plugin, str(config), str(ca),
                 str(credentials[index][0]), str(credentials[index][1]),
                 client_priority, version, outcome],
                check=True, timeout=20, stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT, universal_newlines=True, env=environment,
            )
        except subprocess.CalledProcessError as error:
            print(error.stdout)
            raise
        print(result.stdout)
        if version == "TLS1.1" and "WARNING: TLS_Prio enables deprecated TLS1.1" not in result.stdout:
            raise AssertionError("missing legacy EAP-TLS configuration warning")
        if outcome == "success":
            expected = [version]
            if args.profile != "classical":
                expected += ["ML-DSA-87"]
            if args.profile == "hybrid":
                expected += ["X25519-MLKEM768"]
            if not any(all(item in line for item in expected)
                       for line in result.stdout.splitlines() if "EAP_TLS_PASS" in line):
                raise AssertionError("incorrect EAP-TLS negotiation")
    config.write_text(
        "Cred = %s : %s;\nCA = %s;\nCRL = %s;\n%s"
        "check_cert_cn_username = 1;\n"
        % (quote(credentials[0][0]), quote(credentials[0][1]), quote(ca),
           quote(crl), priority_config)
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profile", choices=("classical", "mldsa87", "hybrid"),
                        default="classical")
    parser.add_argument("--daemon")
    parser.add_argument("--test-app")
    parser.add_argument("--eap", required=True)
    parser.add_argument("--plugin", required=True)
    parser.add_argument("--openssl", default="openssl")
    parser.add_argument("--directory", type=Path,
                        help="keep generated test-only keys/configs in a new private directory")
    args = parser.parse_args()
    if args.directory:
        args.directory.mkdir(mode=0o700, parents=True, exist_ok=False)
        exercise(args, args.directory.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix="fd-crypto-") as directory:
            exercise(args, Path(directory))


def exercise(args, directory):
    pqc = args.profile != "classical"
    key_type = "ML-DSA-87" if pqc else "rsa:2048"
    group = "GROUP-X25519-MLKEM768" if args.profile == "hybrid" else "GROUP-X25519"
    priority = "NORMAL:-VERS-ALL:+VERS-TLS1.3:-GROUP-ALL:+" + group
    if pqc:
        priority += ":+SIGN-ML-DSA-87"
        with Peers(args.daemon, directory, 2, [(0, 1)], tls=True,
                   openssl=args.openssl, key_type=key_type) as peers:
            for index in (0, 1):
                peers.start(index, [(args.test_app, configure(peers, index, 1 - index))],
                            extra_config="TLS_Prio = %s;\n" % quote(priority))
                if index == 0:
                    peers.wait(lambda: "Local server address(es)" in peers.text(0),
                               "first PQC daemon startup")
            peers.wait_all_open()
            peers.wait_transport()
            for index in (0, 1):
                log = peers.text(index)
                expected_group = ("X25519-MLKEM768" if args.profile == "hybrid"
                                  else "X25519")
                negotiated = [line for line in log.splitlines() if "TLS negotiated" in line]
                if not any(all(item in line for item in
                               ("TLS1.3", "ML-DSA-87", expected_group))
                           for line in negotiated):
                    raise AssertionError("incorrect PQC negotiation: " + "\n".join(negotiated))
            exchange(peers, 0, 1, True)
            exchange(peers, 1, 0, True)
    eap_directory = directory / "eap"
    eap_directory.mkdir(mode=0o700)
    # Revocation must reject an otherwise authorized CN, not fail account lookup.
    ca, credentials = create_tls_credentials(
        eap_directory, args.openssl,
        ("server.localdomain", "client.localdomain", "client.localdomain",
         "client.localdomain.evil"), key_type,
    )
    if not pqc:
        run_eap(args, eap_directory, ca, credentials,
                "NORMAL:-VERS-ALL:+VERS-TLS1.1", "TLS1.1")
    run_eap(args, eap_directory, ca, credentials, priority if pqc else None, "TLS1.3")
    if not pqc:
        run_eap(args, eap_directory, ca, credentials, None, "TLS1.2")


if __name__ == "__main__":
    main()
