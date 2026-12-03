# TLS policy and post-quantum testbed

These are disposable interoperability examples, not production PKI or a
claim of complete RFC 9190 or post-quantum certification.

## Transport policy

freeDiameter requires GnuTLS >= 3.6.5. Peer TLS defaults to TLS 1.3, with
TLS 1.2 available for interoperability. Older versions are disabled by
default. Explicit global, per-peer and discovered-peer `TLS_Prio` settings
may enable legacy versions supported by GnuTLS. Each enabled legacy version
produces a `WARNING` at notice level when its priorities are initialized,
whether or not that version is ultimately negotiated. Invalid or unsupported
priorities still fail rather than falling back to cleartext.

For exceptional TLS 1.1 interoperability, for example:

```text
TLS_Prio = "NORMAL:-VERS-ALL:+VERS-TLS1.3:+VERS-TLS1.2:+VERS-TLS1.1";
```

Legacy TLS is deprecated and insecure; prefer a per-peer exception over
weakening all connections. This does not bypass distribution crypto policy
or restore algorithms removed from GnuTLS.

The default priority is:

```text
NORMAL:-VERS-ALL:+VERS-TLS1.3:+VERS-TLS1.2:+VERS-DTLS1.2
```

DTLS/SCTP remains experimental and opt-in. The implemented GnuTLS path uses
**DTLS 1.2**, not DTLS 1.3: this is not a claim
that DTLS 1.2 provides TLS 1.3's cryptographic or privacy properties.
The DTLS/SCTP implementation still requires DTLS 1.2, even with an override.
PQC examples below use TLS 1.3 over TCP; they do not establish PQC support
for DTLS/SCTP or the legacy RFC 3436 multi-stream TLS/SCTP path.
`No_TLS` and the test-only cleartext fixtures are unchanged; `No_TLS`
requires independently managed transport protection.

## Algorithms and prerequisites

- **ML-DSA-87** authenticates certificates and TLS handshake signatures.
  The test CA and both endpoints use ML-DSA-87, not merely an RSA CA signing
  certificates with a PQC-looking name.
- **X25519 + ML-KEM-768** supplies hybrid key establishment in the `hybrid`
  profile. It protects confidentiality if either constituent remains secure.
  ML-DSA certificates alone do **not** make a classical key exchange
  post-quantum secure.
- This is **hybrid key exchange**, not composite ECC+ML-DSA certificate
  signatures. Composite/hybrid signature certificates are not implemented or
  tested by this project. Separate classical and ML-DSA certificates would
  not constitute a composite signature. See the dependency status below.

GnuTLS 3.8.10 introduced ML-DSA TLS signatures; version alone does not ensure
the distribution enabled the required algorithms. The CI image uses Fedora
44's GnuTLS and OpenSSL packages (locally verified with GnuTLS 3.8.13 and
OpenSSL 3.5.9). OpenSSL >= 3.5 generates the ML-DSA keys, certificates and CRLs.
Unsupported algorithms are hard failures in the opt-in PQC tests, not skips.
The normal build still works with older, non-PQC GnuTLS installations.
Use maintained, security-patched packages; the minimum versions are not
security-update recommendations.

For Debian/Ubuntu package builds, the baseline GnuTLS dependency remains
3.6.5; it does not imply PQC capability. See the
[packaging requirements](../INSTALL.Ubuntu) for distribution versions and
the distinction between normal TLS packages and PQC-validated deployments.

The profiles use these GnuTLS priorities:

```text
# mldsa87: PQC authentication, CLASSICAL key exchange
NORMAL:-VERS-ALL:+VERS-TLS1.3:-GROUP-ALL:+GROUP-X25519:+SIGN-ML-DSA-87

# hybrid: PQC authentication AND ECC + ML-KEM key exchange
NORMAL:-VERS-ALL:+VERS-TLS1.3:-GROUP-ALL:+GROUP-X25519-MLKEM768:+SIGN-ML-DSA-87
```

These are strict TLS 1.3 test profiles: they deliberately do not allow TLS 1.2
or classical key-exchange fallback in the hybrid case. ML-DSA-87 does not
imply that every negotiated algorithm has security category 5.
General deployments can retain the default TLS 1.2 fallback with classical
credentials; that fallback cannot be assumed to provide PQC protection.

## Composite signatures: dependency blocker

[RFC 10073](https://www.rfc-editor.org/rfc/rfc10073.html), published in
November 2026, specifies composite ML-DSA signatures and their X.509
encodings. TLS handshake negotiation is a separate requirement, currently
specified by
[draft-ietf-tls-composite-mldsa-00](https://datatracker.ietf.org/doc/html/draft-ietf-tls-composite-mldsa-00),
not a published RFC. Certificate-format support alone does not establish
composite TLS authentication.

As checked on 2026-12-03, the testbed's GnuTLS 3.8.13 and the current upstream
GnuTLS signature table have standalone ML-DSA entries, but no composite
signature algorithms. The testbed's OpenSSL 3.5.9 default provider also
lacks composite signatures. Consequently, there is no runnable composite
profile or composite CI test in this tree. Changing `TLS_Prio`, loading two
independent certificates, or generating a composite certificate with another
toolkit cannot supply the missing GnuTLS support.

Composite support should remain opt-in and experimental until a compatible
native GnuTLS implementation and certificate-generation toolkit are available.
freeDiameter must not implement its own signature combiner or silently
substitute standalone ML-DSA or classical authentication. The same dependency
applies to peer TLS and the independent EAP-TLS session.

Before enabling a composite profile:

- Pin the supported RFC 10073 algorithm, certificate/key encodings and TLS
  binding revision; do not guess GnuTLS priority names or TLS code points.
- Verify native composite key/certificate import, certificate-chain and CRL
  verification, and the negotiated TLS 1.3 `CertificateVerify` signature.
  A successful certificate import is not sufficient.
- Require both component signatures. Reject invalid or missing components
  and attempts to negotiate standalone authentication when composite
  authentication is required.
- Exercise mutual peer authentication and bidirectional Diameter traffic,
  plus EAP-TLS protected success, exporters and fragmented flights with
  composite credentials. Check the existing 64 KiB flight bound against the
  actual certificate chains.
- Fail the explicitly enabled tests when dependencies are unsupported;
  neither skip them nor fall back to another profile. Keep the existing
  ML-DSA/ML-KEM CI tests until a working replacement has been verified.

## Run the regression testbed

From the repository root, with Docker (or replace `docker` with `podman`):

```sh
docker build -t fd-pqc -f contrib/containers/Containerfile.pqc contrib/containers
mkdir test.pqc
docker run --rm --user "$(id -u):$(id -g)" \
  -v "$PWD:/src:ro" -v "$PWD/test.pqc:/src/test.pqc:rw" fd-pqc sh -ec '
    cmake -S /src -B /src/test.pqc -DCMAKE_C_STANDARD=11 \
      -DDISABLE_SCTP=ON -DBUILD_TEST_APP=ON -DBUILD_APP_DIAMEAP=ON \
      -DBUILD_EAP_TLS=ON -DBUILD_PQC_TESTS=ON
    cmake --build /src/test.pqc --parallel 2
    ctest --test-dir /src/test.pqc --no-tests=error --output-on-failure \
      -R "^(test_tls_policy|test_eap_tls|test_pqc_mldsa87|test_pqc_hybrid)$"
  '
```

The image build needs network access to Fedora repositories. Tests run as
the caller's UID, publish no ports, use ephemeral local ports, and do not
change host sysctls or need SCTP privileges. The explicit C language standard
avoids older parser declarations being interpreted as C23 by newer compilers.
The focused crypto tests take about 25 seconds on the local validation host,
excluding image creation and compilation; this is not a CI timing guarantee.

Each PQC profile:

1. Generates a short-lived ML-DSA-87 CA and identity-specific peer keys and
   certificates.
2. Starts two daemons, requires authenticated TLS 1.3 with the specified
   signature and group, and exchanges echoed Diameter requests in both
   directions.
3. Exercises the built EAP-TLS method plugin with separately generated
   credentials and CRLs, including fragmented flights and exporter checks.

The EAP method tests use an in-memory client and a stub account lookup, not
a running SQL database or Diameter-EAP-Request/Answer exchange. The peer
tests exercise the real Diameter transport independently. See
[test coverage](test-coverage.md) for precise assertions and limitations.

### Retain generated examples

Run the same scenario with a new private output directory to keep the
generated test keys, daemon configs, extension configs, CRLs and logs:

```sh
docker run --rm --user "$(id -u):$(id -g)" \
  -v "$PWD:/src:ro" -v "$PWD/test.pqc:/src/test.pqc:rw" fd-pqc \
  python3 -B tests/test_tls_crypto.py --profile hybrid \
    --daemon /src/test.pqc/freeDiameterd/freeDiameterd \
    --test-app /src/test.pqc/extensions/test_app.fdx \
    --eap /src/test.pqc/tests/test_eap_tls \
    --plugin /src/test.pqc/extensions/eap_tls.emp \
    --directory /src/test.pqc/example-hybrid
```

Use `--profile mldsa87` for the authentication-only variant. Without
`--directory`, all generated material is temporary and removed automatically.
The retained peer configs refer to paths inside this container mount. The
scenario stops its daemons before exiting; they can be restarted with
`freeDiameterd -c` and the retained configs, subject to the selected ephemeral
ports still being available. Keep the directory private, never reuse its
unencrypted test keys in production, and regenerate after their two-day
certificate or one-day CRL validity expires.

## EAP-TLS 1.3 (RFC 9190)

The outer Diameter transport and the inner EAP method are independent TLS
sessions, with independent credentials, trust stores and priorities. Protecting
the Diameter hop with PQC does not upgrade the supplicant-to-EAP-server
handshake, and EAP-TLS does not protect the rest of Diameter.

The EAP-TLS plugin now prefers TLS 1.3 with TLS 1.2 fallback. Its own
`TLS_Prio` directive may explicitly enable deprecated TLS 1.0/1.1 with the
same warning; future TLS versions remain unsupported. The directive, shown in the
[EAP-TLS sample](eap_tls_plugin.diameap.conf.sample), can select either PQC
profile above. For TLS 1.3 the implementation:

- Requires and verifies a client certificate, including client-auth purpose.
- Requires current, correctly signed issuer CRLs covering the presented
  client chain, except a self-signed trust anchor; missing, expired,
  wrong-issuer and revoked status fail closed. Configure all required issuer
  CRLs together in the PEM `CRL` file. No online OCSP fetching is implemented.
  Update CRLs and restart the daemon before expiry; live CRL reload is not
  implemented.
  Supplicants must independently verify server identity and revocation.
- Accepts an anonymous outer identity for method selection. Configure an
  active account such as `@localdomain` selecting EAP type 13, vendor 0.
  The authenticated certificate CN is looked up again as an active
  EAP-TLS account; only that account supplies authorization/accounting
  identity. The outer account must not grant access on its own.
- Sends encrypted application data `0x00` only after successful certificate
  authentication and account lookup. EAP success and keys are released only
  after the final empty acknowledgement.
- Derives the full 128-byte key material with
  `EXPORTER_EAP_TLS_Key_Material` and one-byte context `0x0d`, then splits it
  into the 64-byte MSK and EMSK. The 65-byte EAP Session-Id is type `0x0d`
  followed by `EXPORTER_EAP_TLS_Method-Id`'s 64-byte output, and is returned
  when the authenticator requests `EAP-Key-Name` with an empty value.
- Uses 1024-byte outgoing TLS fragments and bounds reassembled flights at
  64 KiB, accommodating the larger ML-DSA certificates without exceeding
  ordinary EAP packet sizes.
- Requires full authentication: resumption/tickets, early data and
  post-handshake authentication are not enabled.

TLS 1.2 and explicitly enabled legacy TLS retain the RFC 5216 key derivation
and optional exact CN/username check; the sample enables this check.
Always provision a narrowly scoped EAP
CA. Disabling the pre-TLS 1.3 username check authorizes any valid certificate
under that CA as the selected account and is not recommended.

For a database-backed example, initialize the
[DiamEAP schema](../extensions/app_diameap/diameap.sql) in a disposable
database and create active type-13/vendor-0 accounts for `@localdomain`
and `client.localdomain`. Use the retained `eap/eap.conf` (server certificate,
key, trust and CRL) when loading `eap_tls.emp`, alongside `eap_identity.emp`,
as described in the [DiamEAP guide](../extensions/app_diameap/README).
Load `dict_nasreq`, `dict_eap` and `app_diameap` in the daemon config.
Configure the supplicant with the generated client certificate/key, the
dedicated CA, expected server name `server.localdomain`, current server
revocation information and anonymous outer identity `@localdomain`.
The generated revoked and unauthorized client credentials are negative-test
fixtures, not alternative working clients. This database-backed PQC deployment
recipe is not currently an end-to-end CI scenario.

## References

- [RFC 9190: EAP-TLS 1.3](https://www.rfc-editor.org/rfc/rfc9190)
- [RFC 8996: deprecating TLS 1.0 and 1.1](https://www.rfc-editor.org/rfc/rfc8996)
- [GnuTLS release history](https://gnutls.org/news.html)
- [OpenSSL ML-DSA key documentation](https://docs.openssl.org/3.5/man7/EVP_PKEY-ML-DSA/)
