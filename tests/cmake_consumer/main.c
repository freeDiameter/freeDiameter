#include <freeDiameter/freeDiameter-host.h>
#include <freeDiameter/libfdcore.h>

int main(void)
{
	return fd_core_version[0] == '\0' || fd_libproto_version[0] == '\0';
}
