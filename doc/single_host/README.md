# Single-host test fixture

These are test-only examples, not production configurations. Both peer links
use `No_TLS`: Diameter messages are sent in cleartext without TLS peer
authentication. The listeners are not restricted to loopback by default;
adapt the configuration and run only in an isolated test environment.

From an out-of-tree build directory with `test_app` built, copy the two
`freeDiameter-*.conf` and `test_app*.conf` sample files into that directory, then run
`sh ../doc/single_host/make_certs.sh`. The script requires OpenSSL and creates
`single-host-certs/` in the current directory; the sample configurations
reference it. It refuses to overwrite an existing directory. If generation
fails, inspect and remove that directory before retrying. Certificates expire
after two days; the CA and private keys are solely for this fixture.

Adjust ports, listener addresses, and extension paths for the build and host,
then run two daemon instances using the corresponding configuration files.
The default ports may conflict with other services. Protect and discard the
generated private keys with the rest of the test directory.

## Test with TLS

The generated certificates can also be used for a TLS-protected local test.
They are signed by a temporary test CA, include the two peer identities, and
expire after two days. Use this only in an isolated test environment; do not
reuse these keys or this CA in production.

After copying the sample files and generating the certificates as described
above, edit the copies of the peer configuration files in the build
directory:

- In `freeDiameter-1.conf`, add `SecPort = 30869;`. In its `ConnectPeer`
  directive, remove `No_TLS` and set `port = 30879;`.
- In `freeDiameter-2.conf`, change `SecPort` to `30879;`. In its
  `ConnectPeer` directive, remove `No_TLS` and set `port = 30869;`.
- Keep the sample `TLS_Cred` and `TLS_CA` paths unchanged, or adjust them if
  the certificate directory was moved.

These are distinct secure listener ports for the two local peers. The
`ConnectPeer` port must match the other peer's `SecPort`; without `No_TLS`,
the connection uses TLS on that secure port. Start both daemons with their
respective copied configurations. The default fixture remains cleartext if
you do not make these changes.
