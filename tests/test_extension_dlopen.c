#include <dlfcn.h>
#include <stdio.h>

int main(int argc, char **argv)
{
	void *handle;
	if (argc != 2)
		return 1;
	handle = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!handle) {
		fprintf(stderr, "%s\n", dlerror());
		return 1;
	}
	return dlclose(handle) != 0;
}
