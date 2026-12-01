freeDiameter is an implementation of the Diameter protocol.

Diameter is a protocol designed to carry Authentication, Authorization and
Accounting (AAA) payload. It is an evolution of the RADIUS protocol (as the 
name suggests).

Diameter is an extensible protocol. RFC 6733 specifies the Diameter base
protocol, superseding RFC 3588, while other documents define
the additional protocol support for specific applications. Such applications include 
for example Network Access Servers (RFC4005), EAP (RFC4072), ...


The implementation consists in several components:
 - libfdproto : this shared library provides the functions to manipulate Diameter
      messages and dictionary. This library is meant to be re-used by other projects
      that would require parsing or manipulating Diameter messages.
      
 - libfdcore : this shared library contains the core of the framework. It establishes 
      the network connections with other Diameter peers and performs the tasks described 
      in Diameter Base Protocol, such as watchdogs, basic routing, ... It also handles 
      the loading of extensions (see below).
      
 - freeDiameterd : this simple daemon parses the command line and initializes the
      freeDiameter framework. Use it for your Diameter server & agent components.
      In case of Diameter clients, you probably will prefer linking the libfdcore 
      directly with your client application that must be made Diameter-aware.
      
 - extensions : the extensions provide the mean to augment the features of the
      freeDiameterd framework. Extensions can provide the handling of a Diameter 
      server application, but also advanced routing features, peer management, etc.

## Build and test

Install the prerequisites listed in [INSTALL](INSTALL), then build and run the
local tests from a separate directory:

```sh
git clone https://github.com/freeDiameter/freeDiameter.git
cd freeDiameter
mkdir test.quickstart
cd test.quickstart
cmake .. -DBUILD_MULTI_PEER_TESTS=ON -DBUILD_TEST_APP=ON
cmake --build .
ctest --output-on-failure
```

The multi-peer test harness requires Python 3.6 or newer. This build does not
create a deployment configuration; see the
[getting-started guide](doc/getting-started.md) before running the daemon.

Start with the documentation index in doc/README.md. See INSTALL for build
instructions, and contrib/README for the status of contributed material.
Contributions are welcome; see [CONTRIBUTING.md](CONTRIBUTING.md).

freeDiameter was previously known as the "waaad" project (WIDE AAA Daemon)

This project is not related to the "freediameter" project from Sun on sourceforge.

Author: Sebastien Decugis.

See LICENSE file for legal information on this software.
