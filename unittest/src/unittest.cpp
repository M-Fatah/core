#include <core/tester.h>

#include <core/platform/platform.h>

I32
main(I32, char **)
{
	if (!tester_run(tester(), platform_get_logical_processor_count()))
		return EXIT_FAILURE;
	return EXIT_SUCCESS;
}