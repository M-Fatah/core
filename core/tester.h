#pragma once

#include "core/export.h"
#include "core/defines.h"
#include "core/print.h"
#include "core/containers/array.h"
#include "core/containers/view.h"
#include "core/platform/platform.h"

#define TESTER_TEST(name) _TESTER_TEST_IMPL(name, __COUNTER__)
#define _TESTER_TEST_IMPL(name, id)                                                                                                 \
	static void CONCATENATE(tester_test_function_, id)(Tester_Test *self);                                                          \
	static U64 CONCATENATE(registrar_, id) = tester_add_test(tester(), Tester_Test{name, CONCATENATE(tester_test_function_, id)});  \
	static void CONCATENATE(tester_test_function_, id)(Tester_Test *self)

#define TESTER_CHECK(...)                                                                                                           \
	do                                                                                                                              \
	{                                                                                                                               \
		if ((__VA_ARGS__))                                                                                                          \
			++self->passed_checks;                                                                                                  \
		else                                                                                                                        \
			array_push(self->failed_checks, Tester_Check{#__VA_ARGS__, __FILE__, __LINE__});                                        \
	} while (false)

struct Tester_Check
{
	const char *expression;
	const char *file;
	U32 line;
};

struct Tester_Test
{
	const char *name;
	void (*function)(Tester_Test *self);
	U64 passed_checks;
	Array<Tester_Check> failed_checks;
};

struct Tester;

CORE_API Tester *
tester();

CORE_API U64
tester_add_test(Tester *self, Tester_Test test);

CORE_API bool
tester_run(Tester *self, U32 worker_count = platform_get_logical_processor_count());

CORE_API bool
tester_run(Tester *self, String_View name, U32 worker_count = platform_get_logical_processor_count());