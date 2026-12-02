#undef TEST_TIMEOUT
#define TEST_TIMEOUT 1
#include "tests.h"

#ifdef __linux__
#include <sys/prctl.h>
#endif

int main(int argc, char *argv[])
{
#if defined(PR_SET_PTRACER) && defined(PR_SET_PTRACER_ANY)
	if (getenv("FD_TEST_ALLOW_PTRACE") &&
	    prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0) < 0)
		return 2;
#else
	if (getenv("FD_TEST_ALLOW_PTRACE"))
		return 2;
#endif
	INIT_FD();
	for (;;)
		pause();
}
