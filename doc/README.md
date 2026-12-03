# freeDiameter documentation

These pages describe the source tree, not necessarily every downstream package.
Features and extensions depend on build options and platform prerequisites.

## Start here

- [Build and local test](getting-started.md): configure, build and run a
  two-peer test without changing system configuration.
- [Operations](operations.md): daemon configuration, peers, security,
  discovery, signals and troubleshooting.
- [TLS and PQC testbed](pqc.md): protocol-version policy, ML-DSA-87,
  hybrid ML-KEM and EAP-TLS 1.3 examples and limitations.
- [RFC 6733 compatibility](rfc6733-compatibility.md): implementation status,
  verified errata, transport qualifications and conformance limits.
- [Extensions](extensions/README.md): select, load and configure extensions.
- [Development](development.md): component boundaries, public APIs, extension
  lifecycle and tests.
- [Test coverage](test-coverage.md): what the test plans exercise and their
  limits; [database tests](../tests/README.database) and the
  [container environment](../contrib/containers/README) are optional.
- [Installation guides](../INSTALL): platform and packaging details.
- [Debian and Ubuntu packages](../INSTALL.Ubuntu): install the distribution
  package and check which suites provide it.
- [Contributed material](../contrib/README): status and caveats for optional
  tools, dictionaries and test PKI.
- [Security policy](../SECURITY.md): supported versions and private
  vulnerability reporting.

## Reference and ownership

- [Daemon configuration sample](freediameter.conf.sample) documents syntax,
  options and defaults alongside examples. Its TLS paths are placeholders;
  copy and adapt it before use.
- Other [configuration samples](./) document extension-specific syntax.
  [single_host](single_host/) is a test-only example, not a deployment recipe;
  its README describes the cleartext fixture and an optional TLS test.
- The public C contracts are in
  [libfdproto.h](../include/freeDiameter/libfdproto.h),
  [libfdcore.h](../include/freeDiameter/libfdcore.h),
  [discovery.h](../include/freeDiameter/discovery.h) and
  [extension.h](../include/freeDiameter/extension.h). The generated
  `freeDiameter-host.h` supplies build-specific definitions.
- The definitive build options and defaults are in
  [CMakeLists.txt](../CMakeLists.txt),
  [include/freeDiameter/CMakeLists.txt](../include/freeDiameter/CMakeLists.txt)
  and [extensions/CMakeLists.txt](../extensions/CMakeLists.txt).
  Use `cmake -L -N` in a configured build directory to inspect its cache.

When documentation disagrees with behavior, consult the relevant parser,
initialization code and tests, then update both the reference and the example.
See the [contributor instructions](../.github/instructions/fd.instructions.md)
for the maintenance checklist.

## Further reading

*Diameter: New Generation AAA Protocol - Design, Practice, and Applications*,
by Hannes Tschofenig, Sébastien Decugis, Jean Mahoney, and Jouni Korhonen
(Wiley, 2019; ISBN 978-1-118-87588-9), covers Diameter and AAA concepts,
security, applications, and extension design. It includes freeDiameter
examples and exercises. See the
[publisher's page](https://www.wiley.com/en-us/shop/general-introductory-electrical-electronics-engineering/diameter-new-generation-aaa-protocol-design-practice-and-applications-p-9781118875889)
for publication and availability details.
