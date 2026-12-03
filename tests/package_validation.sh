#!/bin/sh
set -eu

if [ "$(id -u)" -ne 0 ]; then
	echo "Package validation must run as root in a disposable container." >&2
	exit 1
fi

workdir=$(mktemp -d)
trap 'rm -rf "$workdir"' EXIT HUP INT TERM
srcdir="$workdir/source"
mkdir "$srcdir"

. /etc/os-release
if [ "$VERSION_CODENAME" = bullseye ]; then
	# Bullseye repositories are archived now that Debian LTS has ended.
	sed -i \
		-e 's|deb.debian.org/debian-security|archive.debian.org/debian-security|g' \
		-e 's|deb.debian.org/debian|archive.debian.org/debian|g' \
		/etc/apt/sources.list
	apt-get -o Acquire::Check-Valid-Until=false update
else
	apt-get update
fi

DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
	bison \
	build-essential \
	cmake \
	debhelper \
	default-libmysqlclient-dev \
	flex \
	g++ \
	gcc \
	libgcrypt20-dev \
	libgnutls28-dev \
	libidn2-dev \
	libpq-dev \
	libsctp-dev \
	libxml2-dev \
	lintian \
	make \
	pkg-config

tar --exclude='./.git' --exclude='./build' --exclude='./test.*' -cf - . |
	tar --no-same-owner -xf - -C "$srcdir"
cd "$srcdir"
cp -a contrib/debian debian

dpkg-buildpackage -b -us -uc -j2

changes=$(find "$workdir" -maxdepth 1 -type f -name '*.changes' -print -quit)
if [ -z "$changes" ]; then
	echo "dpkg-buildpackage did not produce a .changes file." >&2
	exit 1
fi
lintian --fail-on error "$changes"

printf '#!/bin/sh\nexit 101\n' > /usr/sbin/policy-rc.d
chmod 755 /usr/sbin/policy-rc.d
set -- "$workdir"/*.deb
if [ ! -f "$1" ]; then
	echo "dpkg-buildpackage did not produce binary packages." >&2
	exit 1
fi
DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$@"

dpkg --audit
freeDiameterd --help >/dev/null
dpkg-query -L freediameter-daemon | grep -q '/systemd/system/freediameter-daemon\.service$'
dpkg-query -L freediameter-eap-server | grep -q '/eap_tls\.emp$'
dpkg-query -L freediameter-dev | grep -q '/freeDiameterConfig\.cmake$'

consumer="$workdir/consumer"
mkdir "$consumer"
cat > "$consumer/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.10)
project(freediameter_package_smoke C)
find_package(freeDiameter 2.0 CONFIG REQUIRED)
add_executable(package_smoke main.c)
target_link_libraries(package_smoke PRIVATE libfdcore)
EOF
printf 'int main(void) { return 0; }\n' > "$consumer/main.c"
cmake -S "$consumer" -B "$consumer/build"
cmake --build "$consumer/build" --parallel 2
