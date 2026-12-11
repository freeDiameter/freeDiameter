# Security policy

## Supported versions

Security fixes are supported for the latest released version (currently 2.0.1)
and the current development branch (`master`). Older releases are not
supported; users should upgrade to a supported version.

## Reporting a vulnerability

Please do not report suspected vulnerabilities in public issues or discussions.
Use **Report a vulnerability** on the
[GitHub Security tab](https://github.com/freeDiameter/freeDiameter/security)
to submit a private report. A repository administrator must enable private
vulnerability reporting for this option to appear.

If private reporting is unavailable, email sdecugis@freediameter.net instead.
This mailbox is not read regularly, so a response may be delayed.

Reports about the daemon, libraries, extensions, or other code in this
repository are welcome. For vulnerabilities in dependencies or downstream
packages, please also consider reporting to their respective maintainers.

When possible, include:

- The affected version or commit, operating system, and relevant build options
  and extensions.
- A description of the impact and conditions needed to trigger the issue.
- Steps to reproduce, preferably with a minimal test case, and any relevant
  logs or configuration.
- Any known mitigation or suggested fix.

Remove credentials, private keys, and sensitive production data from reports.

## What to expect

Maintainers will review reports and aim to provide fixes where appropriate.
For advisories handled through GitHub Security Advisories, maintainers can
request a CVE directly, or the reporter can request one, whichever they prefer.
Response and fix times are not guaranteed. Please coordinate public disclosure
with maintainers where possible.

## Published advisories

Published security advisories are listed on the
[GitHub Security Advisories page](https://github.com/freeDiameter/freeDiameter/security/advisories).
Each advisory states the affected and patched versions, and the notes of each
[release](https://github.com/freeDiameter/freeDiameter/releases) list the
advisories fixed in it.
