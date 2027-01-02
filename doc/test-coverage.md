# Test coverage

This document describes the behaviors exercised by the CTest plans. It is not
a statement of line, branch, or complete protocol coverage. Tests available in
a build depend on its CMake options and installed prerequisites.

## Default plan

With `BUILD_TESTING` enabled, `ctest --output-on-failure` runs the registered
tests in the build directory. The opt-in multi-peer tests below are not registered
unless explicitly enabled.

| Test | Main coverage |
| --- | --- |
| `test_find_modules` | PostgreSQL and Gcrypt CMake find modules: cached results, quiet output, and required missing dependencies. |
| `test_install_package` | Component installation and relocation followed by a separate CMake consumer build; registered for relative header and library destinations without parent-directory traversal only. |
| `test_install_paths` | On macOS, runs the installed daemon and loads `acl_wl` when enabled, after relocating the installation. Registered for relative install destinations without parent-directory traversal only. |
| `test_extension_build_tree` | Loads the built `acl_wl` module independently, when enabled, without preloading the freeDiameter libraries. |
| `testsctp` | SCTP socket operations and message streams; it does no SCTP work when built with `DISABLE_SCTP`. |
| `testostr` | Octet-string hashing and Diameter identity operations. |
| `testfifo` | FIFO operations, timeouts, concurrent access, cancellation, thresholds, and queue limits, including move rejection with blocked producers and waking them when limits change. |
| `testpeers` | Peer creation, identity lookup, forced-disconnect peer lifetime, and opt-in loopback listener configuration and filtering. |
| `test_peer_failures` | Injected clock failures in peer timers and expiry updates, expiry-list locking during peer destruction (including a concurrent expiry-thread stress case), TCP socket cleanup after a socket-option failure, and message cleanup when an OPEN state transition fails. It does not establish a connection. |
| `test_tls_list_failures` | With mocked GnuTLS imports and insertion counts, checks that CA and CRL configuration rejects incomplete or failed trust-list insertion. It does not verify actual certificates or CRLs. |
| `test_tls_policy` | Checks TLS 1.3-first defaults with a TLS/DTLS 1.2 minimum, acceptance and warnings for explicit legacy priorities, and invalid-priority rejection through the real session-preparation path. |
| `testdict` | Dictionary objects, searches, rules, and deletion. |
| `testmesg` | Message and AVP construction, serialization, parsing, dictionary and rule validation, and answers. |
| `testmesg_stress` | Repeated message construction, parsing, answer creation, and serialization. |
| `test_radgw_auth` | When the RADIUS gateway `auth` plugin is built: converts Diameter error answers through the real plugin code, checking that long, empty and NUL-containing Error-Reporting-Host values and long Failed-AVP names are bounded to a 253-byte Reply-Message and that attribute-add failures are returned. It is most useful in an AddressSanitizer build; it does not use RADIUS sockets. |
| `test_radgw_integration` | When `app_radgw`, its `auth` and `acct` plugins, `dict_nasreq`, `dict_eap` and Python are available: starts two real freeDiameterd instances, checks unknown RADIUS sources are dropped, verifies Access-Request/AA-Request and Access-Accept translation, and exercises Accounting-Start/ACR/Accounting-Response translation through the accounting listener. It does not require external RADIUS or Diameter services. |
| `testsess` | Session identifiers, state, handlers, and timeouts. |
| `testdisp` | Dispatch handlers, matching, callback ordering, and application support. |
| `testcnx` | Connection operations including TCP and TLS, plus SCTP where enabled; queued sends on entry to peer shutdown grace, blocked senders during grace, failover, and forced abort, and event queue handoff. |
| `test_cnx_move_retry` | Mocked FIFO moves and monotonic clock exercise retry, permanent errors and the deadline during connection event queue handoff. |
| `test_sctp_accept_error` | Injected SCTP status-query failures exercise accepted-child cleanup, logging and immediate or delayed retry over a TCP loopback listener, then checks that the same listener accepts a normal connection; it does not reproduce an SCTP kernel race. Does no SCTP work with `DISABLE_SCTP`. |
| `testshutdown` | Caller-selected shutdown deadlines, indefinite waits, invalid timeout rejection, first-request precedence, and watchdog cancellation after successful cleanup. |
| `testloadext` | Loading built extension libraries and resolving their entry points; it does not execute the entry points. |
| `testserver` | TCP listener behavior after connection resets, accept-error classification, and peer event queue lifetime during concurrent sends and destruction. |
| `testrouting_recovery` | Synchronous routing recovery callbacks, held-request resume, candidate retry, unregistration synchronization and shutdown; it does not use network peers. |
| `test_dbg_interactive` | When `BUILD_DBG_INTERACTIVE` is enabled: script and console operation, callbacks, synchronization, failure handling, and execution of the Python sample. |
| `test_discovery_dns` | Synthetic DNS wire responses exercise NAPTR chains and application/transport selection, SRV fallback and ordering, address and CNAME handling, TTLs, cancellation, and malformed, absent and temporary responses. It does not query live DNS or test resolver interoperability. |
| `test_discovery_manager` | With fake DNS and peer backends, checks candidate fallback, copied options, timeouts, cancellation, refresh, disconnect notifications, peer lookup, and stop/shutdown callback synchronization. It does not establish real peer connections. |
| `test_discovery_config_retry` | Mocked startup discovery checks option propagation, retry backoff and reset, and suppression after BUSY or DO_NOT_WANT_TO_TALK_TO_YOU. It does not exercise DNS or real peers. |
| `test_rt_discover_config` | Parses discovery-routing realm, peer and option configurations, including invalid and duplicate entries and transport availability. It builds the parser independently of the extension. |
| `test_rt_discover_recovery` | Mocked discovery and routing recovery checks queued requests, deadlines, retry/backoff, suppression, stop failures, saturation, and shutdown. It does not exercise a live routing exchange. |
| `test_radgw_vsa_*` | When `app_radgw`, `dict_nasreq`, `dict_eap` and the respective authentication or accounting plugin are enabled, checks Microsoft vendor sub-attribute translation, including malformed lengths, by calling each real plugin with a stubbed RADIUS client. It does not exercise the gateway's network listener, client matching or authenticator checks. |

`testappacct` is separately opt-in and requires a configured PostgreSQL
database; see [tests/CMakeLists.txt](../tests/CMakeLists.txt) and
[testappacct.c](../tests/testappacct.c).

With `dict_json` enabled, `test_dict_json` checks that replacing the dictionary
path during metadata validation does not change the opened file being read.
It also checks rejection of short reads, missing files, directories, FIFOs and
malformed JSON.

The optional `test_diameap_exchange` uses a disposable MariaDB fixture and
local Diameter peers to test EAP-MD5 success and failure, including an Identity
response with a payload longer than its EAP Length field and a truncated
EAP-MD5 response. See [database tests](../tests/README.database) for
prerequisites; memory-safety regressions are only detected in a build with
AddressSanitizer.

## TLS, PQC and EAP-TLS method tests

Building `app_diameap` and `eap_tls` registers `test_eap_tls` and requires
Python 3.6+ and OpenSSL. It loads the real EAP method plugin, uses an
in-memory GnuTLS client, and stubs only the database account lookup. It
checks default TLS 1.3/TLS 1.2 fallback and explicitly configured TLS 1.1 with
a warning, fragmented flights, premature/invalid responses,
revoked and unauthorized/prefix-mismatched client certificates, and rejection
of TLS 1.3 without current, correctly signed issuer CRL coverage. Client and
server must derive identical MSK/EMSK; TLS 1.3 additionally requires encrypted
success, an anonymous-to-authenticated identity transition and the correct
65-byte EAP Session-Id. Keys cannot be exported before authenticated success.

The policy test and the EAP TLS 1.1 subprocess use an empty, process-local
GnuTLS system-priority file to exercise legacy support independently of host
policy. This does not change host configuration or weaken daemon defaults.
These legacy checks require GnuTLS built with the corresponding protocols;
normal daemon overrides still respect system crypto policy.

`BUILD_PQC_TESTS=ON` additionally requires `test_app`, PQC-capable GnuTLS and
OpenSSL >= 3.5. `test_pqc_mldsa87` uses ML-DSA-87 CA/endpoint certificates
with classical X25519; `test_pqc_hybrid` uses the same signatures with
X25519+ML-KEM-768. Each requires two real Diameter peers to negotiate the
specified TLS 1.3 signature/group and echo requests both ways, then runs the
EAP method checks with separate PQC credentials. There are no capability
skips or classical substitutions in these profiles. EAP tests exercise the
method boundary, not database-backed Diameter EAP messages, resumption,
online OCSP, composite signatures or DTLS PQC.

Composite certificate and handshake support is blocked by the tested
GnuTLS dependency. No composite test is registered or claimed as passing;
the [PQC guide](pqc.md) records the prerequisites and acceptance checks.

The [PQC guide](pqc.md) includes prerequisites, runnable examples and a
database-backed deployment recipe that is not itself covered end-to-end.
CI runs the four focused crypto tests in a Fedora container, replacing the
redundant TLS/TCP multi-peer matrix entry with DTLS enabled but SCTP unused.
The other TCP, SCTP, DTLS and SCTP-AUTH matrix entries are retained.

## Debian and Ubuntu package smoke checks

The separate [package-validation workflow](../.github/workflows/package-validation.yml)
runs weekly and on manual request. It builds Debian binary packages, runs
Lintian, installs the packages in matching amd64 containers, and checks daemon
startup help, selected installed files, and an installed-package CMake
consumer. Debian 11 uses archived repositories and is included for
compatibility only. These checks do not run CTest or exercise the installed
daemon against live peers or databases; see the [packaging guide](../INSTALL.Ubuntu)
for the release list and validation details.

## Opt-in multi-peer plan

For example, from the repository root:

```sh
mkdir test.multi-peer
cd test.multi-peer
cmake .. -DBUILD_MULTI_PEER_TESTS=ON -DBUILD_TEST_APP=ON \
  -DBUILD_TEST_NETEMUL=ON -DBUILD_DBG_INTERACTIVE=ON -DBUILD_DBG_DICT_DUMP_JSON=ON \
  -DBUILD_RT_EREG=ON -DBUILD_APP_REDIRECT=ON
cmake --build .
ctest -L multi-peer --output-on-failure
```

The plan requires Python 3.6 or newer. The current application scenarios
require `test_app`. Extension-specific scenarios are registered only when
their required targets are built. `dbg_interactive` requires Python development
files and SWIG; `dbg_dict_dump_json` requires jsoncpp. The redirect scenario
also requires `app_redirect`, `rt_default`, and `dbg_msg_dumps`; the rewrite
scenario requires `dbg_msg_dumps`. The balancing scenarios require `dbg_rt`
and `dbg_loglevel`, and the debug scenarios require `dbg_loglevel`. Scenarios
that inspect debug routing output are not registered in `MaxPerformance` builds,
which strip that output.
GitHub Actions runs the multi-peer plan on Ubuntu for all four combinations of
TCP/SCTP and TLS enabled/disabled. It prepares isolated network-test
prerequisites and requires the applicable TCP and DTLS/SCTP shutdown tests to
run, rather than silently pass as skipped. The AUTH-disabled DTLS/SCTP cases
are expected to skip. The SCTP-enabled OpenSSL build is used for the DTLS
interoperability tests.

The CI workflows limit repository-token permissions to reading contents; the
Coverity secret-checking job disables repository-token permissions entirely.

The Python TLS clients and server in the SCTP shared-port and outgoing-fallback
tests explicitly require TLS 1.2 or newer. Python 3.6 uses protocol-disable
flags because it lacks the minimum-version API.

`test_peer_bind_addresses` also checks an opt-in IPv4 loopback-only listener,
its CER Host-IP-Address, and the absence of a non-loopback listener. It checks
an IPv6 loopback listener and, when the system resolver accepts numeric `::1`
with `AI_ADDRCONFIG`, its outgoing CER Host-IP-Address. If not, only that
outgoing-peer check is skipped; the IPv6 listener checks still run.
When SCTP and libsctp are available, it also checks the SCTP listener's
association addresses and the absence of a non-loopback listener.

The separate AddressSanitizer job runs all the C tests, including `testcnx`, and
the multi-peer scenarios with leak detection enabled, using TCP without TLS and
with SCTP disabled. The sanitizer job disables only ODR
violation detection because extensions intentionally export the same
`fd_ext_depends` symbol; it does not disable leak detection. The job also
requires the TCP shutdown and asynchronous-extension scenarios to run.

C tests using `tests.h` attempt an all-thread GDB backtrace when their
internal watchdog expires, before reporting failure. GDB must be installed and
permitted to attach (for example, Linux ptrace restrictions may prevent it).
Debugger errors are reported and capture is limited to 15 seconds; the output
is included in the test log and may contain test data. This does not cover
external CTest timeouts or tests without that watchdog. The multi-peer plan
includes `test_timeout_diagnostics` to exercise capture and failure handling;
it also checks a real GDB backtrace on Linux when attachment is permitted.

The harness starts separate daemons with distinct identities and dynamically
selected ports bound to IPv4 loopback. It waits for connections and exchanges,
applies timeouts, checks daemon shutdown, and prints peer logs on failure.
It allows each peer 25 seconds to stop. If `FD_MULTI_PEER_DIAGNOSTICS` is set
and a peer exceeds that deadline, the harness runs GDB for an all-thread
backtrace before killing it and saves the backtrace and peer logs in that
directory. GDB must be installed and permitted to attach; capture failures
are reported without preventing cleanup. The multi-peer CI job enables
debugger attachment on its GitHub-hosted runner and uploads these diagnostics
as a matrix-specific artifact. The logs and backtraces may contain test data.

The default is TCP without TLS. Set either or both options when configuring the
build to run the same scenarios with a different transport:

| CMake option | Effect |
| --- | --- |
| `-DMULTI_PEER_USE_TLS=ON` | Use TLS on a secure port. Requires `openssl`; each scenario generates a temporary CA and identity-specific peer certificates. |
| `-DMULTI_PEER_USE_SCTP=ON` | Use SCTP instead of TCP. Requires SCTP support in the build and host. |

With both options enabled, the daemon uses TLS over SCTP unless
`ENABLE_DTLS_SCTP=ON` enables DTLS over SCTP. The tests
check each side of every link's reported connection protocol and security, as
well as the message exchanges; a transport fallback is not accepted. TLS test
credentials and keys are generated in the scenario's temporary directory and
removed afterward. Tests do not contact external peers. The discovery scenario
below also tests an initial DNS failure followed by a successful retry; it does
not test reconnecting an established peer.

With `ENABLE_DTLS_SCTP`, `MULTI_PEER_USE_TLS`, and `MULTI_PEER_USE_SCTP`
enabled, additional tests exercise:

- DTLS 1.2 handshakes with OpenSSL as client and server, followed by
  application data. OpenSSL must be built with SCTP support. If the normal
  `openssl` lacks it, set `FD_DTLS_SCTP_OPENSSL` to an SCTP-enabled executable
  when running CTest. The OpenSSL command-line tools are not Diameter peers;
  these tests do not establish a Diameter peer connection.
- Packet loss followed by delay and reordering using `tc netem` in a private
  user and network namespace. The test requires `unshare`, `ip`, `tc`,
  permission to create those namespaces and raw sockets, and SCTP-AUTH. It
  never changes the host's network configuration. It checks that Linux send-queue accounting
  remains nonzero while an acknowledgment is delayed or a gap acknowledgment
  arrives first, then drains, and checks Diameter recovery and exchanges. It
  is complemented by ACK-barrier tests that hold acknowledgments during client
  and server handshakes and shutdown, and check key activation, Finished,
  old-key deletion and close-notify ordering after the queue drains. Separate
  cases keep ACKs blocked to check handshake and shutdown timeouts.
  The tests exercise one Linux kernel and local loopback paths, not vendor or
  cross-kernel interoperability.
- With `dbg_msg_dumps` built, pending-request shutdown tests briefly drop
  traffic while a request is queued, then apply 100 ms delay as the requesting
  daemon or both daemons shut down. They check bounded process termination and
  require the server to process the request and the client to receive its
  answer callback. A separate case keeps traffic blocked and requires a
  deadline report and an error callback.

These tests report as skipped when their prerequisites are unavailable. For
example, the GitHub Actions AUTH-enabled TLS/SCTP job builds an SCTP-enabled
OpenSSL to run the interoperability cases. To run them locally:

```sh
FD_DTLS_SCTP_OPENSSL=/path/to/openssl \
  ctest -R '^test_sctp_(openssl_|netem|ack_|shutdown_pending_)' --output-on-failure
```

With TCP selected, `test_tcp_shutdown_pending_*` exercises the same one-sided,
simultaneous and deadline cases, with or without TLS. These tests use private
Linux network namespaces and `tc netem`; they skip if those facilities are
unavailable. When `test_netemul` and `dbg_msg_dumps` are built,
`test_shutdown_async` also checks an extension retaining a request during
shutdown.

Shutdown stops accepting new connections and new independent local requests,
but continues admitted work and answers. It waits for tracked messages and
callbacks to drain, including a three-second quiet period, for up to ten
seconds before starting peer disconnection. Peer disconnection shares a
15-second deadline measured after listeners and peer expiry stop, followed by
up to two seconds to process failover. The peer-side DPR/DPA grace period is at least
three seconds and can extend for pending exchanges, up to 15 seconds. Deadline
expiry is logged; it cannot guarantee delivery when a peer or network fails.
Shutdown is initiated through `fd_core_shutdown()` or
`fd_core_shutdown_timeout(timeout)`, followed by
`fd_core_wait_shutdown_complete()`. The existing no-argument API disables the
forced-exit watchdog, as does a timeout of `-1`. A nonnegative timeout is a
total deadline in seconds from the request, including listener cleanup,
draining, worker joins and extension cleanup; `0` requests immediate failure
exit. The first shutdown request determines the timeout; later requests do not
change it. Values below `-1` are rejected without initiating shutdown.

The daemon's SIGINT/SIGTERM and startup-error paths explicitly request 60
seconds. Internal library or extension shutdown requests using the no-argument
API have no forced-exit watchdog. If a selected deadline expires, the watchdog
attempts to write an error to standard error and terminates the entire process
with failure, without further cleanup. This also applies when embedded as a
library, so embedders should use `-1` when forced process termination is not
appropriate. Normal shutdown disarms the watchdog. The shorter drain and
peer deadlines are unchanged; `-1` disables forced process exit, not those
best-effort protocol deadlines.

### Adding a multi-peer scenario

[multi_peer_harness.py](../tests/multi_peer_harness.py) provides a reusable
`Peers` fixture. It allocates ports and a temporary directory, starts and
stops daemons in reverse start order, waits with deadlines, and prints logs on
failure. Scenarios live in separate scripts; see
[test_two_peer_test_app.py](../tests/test_two_peer_test_app.py) and
[test_two_peer_dbg_interactive.py](../tests/test_two_peer_dbg_interactive.py).

To add an extension combination:

1. Write a scenario function taking `peers`, and invoke it with, for example,
   `run_scenario(daemon, scenario, 3, [(0, 1), (1, 2)])` for a three-peer
   chain. The count supplies identities `peer1.localdomain`, etc.; each link
   is an undirected pair of zero-based peer indexes. Only linked peers are
   configured to connect to and accept each other. Arguments supplied by CTest
   start with the daemon path.
2. Call `peers.start(index, extensions, extra_config="", env=None)` for each
   peer, in the order required by the scenario. `index` identifies the peer;
   `extensions` is a list of `(extension_path, config_path_or_None)` tuples,
   so each peer can load multiple extensions. Write per-scenario configuration
   and coordination files under `peers.directory`.
   Set `connect_neighbors=False` for a passive peer that must accept incoming
   connections without preconfigured `ConnectPeer` entries.
3. Use `peers.wait()` for readiness and scenario-specific results. Use
   `peers.wait_open(index, remote)` and `peers.wait_all_open()` to check
   directed peer states, and `peers.wait_transport()` to check all links.
   The accepting peer can remain in `STATE_OPEN_NEW` until it receives a
   message, so do not wait for both peers to reach `STATE_OPEN` before
   triggering that message.
4. Register scenario-specific failure files with `peers.watch_error_file()`,
   cleanup actions with `peers.on_stop()`, and checks that need flushed logs
   with `peers.after_stop()`. The fixture reports cleanup failures and still
   stops the daemons if a cleanup action fails.
5. In [tests/CMakeLists.txt](../tests/CMakeLists.txt), condition registration
   on the required extension targets and call `ADD_MULTI_PEER_TEST` with the
   test name, script name, and `$<TARGET_FILE:...>` for each extension. The
   helper supplies the daemon path, the `multi-peer` label, and a CTest timeout.
   Update this document with the scenario's actual assertions and limits.

The fixture uses the selected TCP/SCTP and TLS options with IPv4 loopback;
tests requiring other transports or security must extend that setup.
`test_multi_peer_harness` checks multiple extension declarations, topology
validation and configuration, link state checks, TLS/SCTP configuration and
fallback detection, failure handling and cleanup, and protection against using
previous `test_app` exchange output.

### Compiled dictionary extension scenarios

The `test_dictionary_dict_*` tests load each compiled dictionary extension,
its required dictionary dependencies, and `dbg_dict_dump_json` into a daemon.
Each checks one representative AVP's name, code and vendor in the resulting
dictionary. They cover `dict_nasreq`, `dict_eap`, `dict_dcca`,
`dict_dcca_3gpp`, `dict_dcca_starent`, `dict_sip`, `dict_rfc5777`,
`dict_mip6a`, `dict_mip6i`, `dict_nas_mipv6` and `dict_rfc7944`. These
checks do not validate every AVP, rule, or command.
`test_dictionary_combined` loads all eleven extensions together in dependency
order and checks the same representative AVPs in the combined dictionary.

### `test_multi_peer_acl_wl`

An unconfigured incoming peer is allowed by an exact or wildcard whitelist
entry and can exchange a `test_app` message. An unlisted peer is rejected.
The test also checks that a matching entry without `ALLOW_IPSEC` accepts TLS
but rejects a clear connection, and that a reloaded whitelist accepts a
subsequent connection. Cleartext `ALLOW_IPSEC` cases exercise the policy flag
only; the fixture does not establish an IPsec tunnel.

### `test_multi_peer_discovery`

This test is registered only on Linux with `BUILD_MULTI_PEER_TESTS` and
`MULTI_PEER_USE_TLS` enabled and the `test_app`, `acl_wl`, and `rt_discover`
targets built. It requires OpenSSL and a C compiler at runtime. It uses two
loopback daemons and forces TLS/TCP, even if the general fixture selects
SCTP. A child-process resolver interposition library supplies synthetic DNS
responses and blocks nonnumeric NSS lookups; it does not change system DNS.

Startup `DiscoverPeer` and routing-triggered `rt_discover` scenarios check
NAPTR-to-SRV and direct SRV fallback paths, TLS/TCP connections and echoed
`test_app` answers, including a different destination realm. A startup case
checks retry after an initial DNS failure. Rejection cases check unauthorized
peer identity, certificate name or cross-realm certificate mismatch, restricted
Origin-Realm, and an invalid TLS priority. A no-opt-in case checks that a
failed routing request causes neither discovery queries nor an open peer.
Query logs also verify the expected NAPTR, SRV and A lookups.

These are controlled local fixtures, not live DNS, external-peer, DTLS/SCTP,
or exhaustive certificate-validation tests. The retry case does not cover
failure or reconnection after an established peer disconnects.

### `test_multi_peer_relay`

Three peers form a chain: a `test_app` client, a relay with no application
extension, and a `test_app` server. Only adjacent peers are configured to
connect. The test checks both links and their transport, sends a request to
the server through the relay, and verifies the server callback, echoed value,
success result and answer origin. It also checks that the endpoints did not
connect directly. It does not cover routing failures or alternate routes.

### `test_multi_peer_netemul`

A relay running `test_netemul` forwards a `test_app` request with 1000 ms
latency, zero deviation and duplication disabled. The test verifies a
successful echoed answer and a minimum 900 ms elapsed time. A second exchange
sets duplication probability to one and verifies the server receives multiple
requests. The elapsed-time check can also include unrelated scheduling delays.

The accompanying `test_netemul_process` test controls the random inputs to
check varying latency and deadline-based queue reordering, as well as duplicate
counts, retransmission flags, source identities and copied AVP values. It does
not check the statistical distribution or observe reordering over a live
network connection.

### Routing extension scenarios

These scenarios use a client, a relay, and one or two servers. They check
connections and transport as well as the following extension behavior:

| Test | Behavioral assertions |
| --- | --- |
| `test_multi_peer_rt_default`, `test_multi_peer_rt_ereg` | A User-Name rule selects one of two servers; after reloading the rule, the other server answers. Both answers echo the request value. |
| `test_multi_peer_rt_deny_by_size` | A request above the configured limit receives `DIAMETER_UNABLE_TO_COMPLY` with the relay's origin identity and does not reach the server; after increasing the limit and reloading, an exchange succeeds. |
| `test_multi_peer_rt_busypeers` | A suspended server triggers a relay timeout and `DIAMETER_TOO_BUSY`; after resuming the server, a subsequent exchange succeeds. |
| `test_multi_peer_rt_redirect` | A redirecting peer returns a redirect indication, the relay retries to the indicated connected server, and the server returns the echoed value. |
| `test_multi_peer_rt_rewrite` | A User-Name AVP is mapped to a Class AVP with the same bytes and removed from the forwarded request. |
| `test_multi_peer_rt_ignore_dh` | A request addressed to a virtual host reaches a different server, and the answer returns with the virtual host restored as Origin-Host. |
| `test_multi_peer_rt_randomize`, `test_multi_peer_rt_load_balance` | With two idle, equally scored servers, the observed routing scores show the expected boost and the higher-scored server answers. |

These are focused examples, not exhaustive tests of routing rules, busy-peer
retries, redirect caching, rewrite operations, or balancing under unequal
load. The size test checks rejection and acceptance at two configured limits,
not the precise boundary.

### Debug extension scenarios

The three-peer debug scenarios exchange an application request through the
instrumented relay. The dictionary dump tests inspect base AVPs in the text
or parsed JSON output; the loglevel test checks a runtime reload; and the
monitor test checks its signal-triggered config, extension, and dictionary
dumps. The message dump, timing, and routing tests check for corresponding
records during a forwarded exchange. They do not exhaustively validate every
dump format, hook, timing value, or monitoring interval.

### `test_two_peer_test_app`

Both daemons load `test_app` in client-and-server mode. The test:

1. Waits for peer 2 to reach `STATE_OPEN` for peer 1.
2. Uses `SIGUSR1` to request an application message from peer 2 to peer 1.
   It checks the server callback, the echoed `Test-AVP` value, result code
   `DIAMETER_SUCCESS` (2001), and the answer's origin host and realm.
3. Checks that both peers have reached `STATE_OPEN` for one another. The
   accepting peer may enter `STATE_OPEN_NEW` first and reach `STATE_OPEN`
   after receiving the application message.
4. Triggers and verifies the same application exchange in the reverse
   direction, with peer 1 as the client and peer 2 as the server.

This exercises the default test application identifiers, explicit
destination-host routing, signal-triggered clients, and both server callbacks.
It does not cover benchmark mode, configurable identifiers, long payloads,
error answers, or all configuration options.

### `test_two_peer_dbg_interactive`

Peer 1 loads [dbg_interactive.py.sample](dbg_interactive.py.sample), and peer 2
loads `test_app`. After the sample registers its application, the harness
establishes the connection and verifies:

1. A `test_app` request from peer 2 is handled by the sample's Python dispatch
   callback, with a successful answer and matching test value.
2. Both peers reach `STATE_OPEN`.
3. The sample's Python client sends a request to peer 2 and its answer callback
   checks the echoed value, success result, origin host, and origin realm.

The sample's optional timeout, peer-addition, and other network-dependent
examples are not exercised by this test.

### `test_multi_peer_rt_ignore_dh`

With `rt_ignore_dh` and `dbg_loglevel` built, a client sends to a virtual
destination through a relay. The test checks the server's echoed answer, the
restored Origin-Host, and the stowed and restored host names in the relay's
debug logs.
