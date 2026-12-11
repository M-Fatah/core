#include "core/tester.h"
#include "core/scheduler.h"

struct Tester
{
	Array<Tester_Test> tests = array_init<Tester_Test>();

	~Tester()
	{
		for (Tester_Test &test : tests)
			array_deinit(test.failed_checks);
		array_deinit(tests);
	}
};

Tester *
tester()
{
	static Tester instance = Tester{};
	return &instance;
}

U64
tester_add_test(Tester *self, Tester_Test test)
{
	array_push(self->tests, test);
	return self->tests.count - 1;
}

bool
tester_run(Tester *self, U32 worker_count)
{
	return tester_run(self, {}, worker_count);
}

bool
tester_run(Tester *self, String_View name, U32 worker_count)
{
	View<Tester_Test> selected = view_from(self->tests);
	if (name.count > 0)
	{
		selected = View<Tester_Test>{};
		for (Tester_Test &test : self->tests)
		{
			if (name != test.name)
				continue;

			selected = view_from(test);
			break;
		}

		if (selected.count == 0)
		{
			print_to_stderr("Unknown test '{}'.\n", name);
			return false;
		}
	}

	Scheduler *scheduler = scheduler_init(Scheduler_Desc {
		.worker_count = worker_count,
		.worker_thread_name = "tester"
	});
	DEFER(scheduler_deinit(scheduler));

	print_to_stdout("===============================================================================\n");
	print_to_stdout(PRINT_COLOR_FG_BLUE, "[TESTER]");
	print_to_stdout(" Running tests...\n");

	scheduler_parallel_for(scheduler, Scheduler_Parallel_For_Desc {
		.count = (U32)selected.count,
		.chunk_size = 1,
		.function = +[](U32 begin, U32 end, void *data) {
			Tester_Test *tests = (Tester_Test *)data;
			for (U32 i = begin; i < end; i++)
			{
				tests[i].passed_checks = 0;
				array_clear(tests[i].failed_checks);
				tests[i].function(&tests[i]);
			}
		},
		.data = selected.data
	});

	U64 tests_passed = 0;
	U64 tests_failed = 0;
	U64 checks_passed = 0;
	U64 checks_failed = 0;
	for (const Tester_Test &test : selected)
	{
		checks_passed += test.passed_checks;
		checks_failed += test.failed_checks.count;

		if (test.failed_checks.count == 0)
		{
			++tests_passed;
			continue;
		}

		++tests_failed;
		print_to_stdout("\n");
		print_to_stdout(PRINT_COLOR_BG_RED, " TEST FAILED ");
		print_to_stdout(" {}\n\n", test.name);

		for (U64 j = 0; j < test.failed_checks.count; j++)
		{
			const Tester_Check &check = test.failed_checks[j];
			print_to_stdout("  ");
			print_to_stdout(PRINT_COLOR_BG_RED, " CHECK FAILED ");
			print_to_stdout(" ");
			print_to_stdout(PRINT_COLOR_FG_WHITE_DIMMED, "{}:{}", check.file, check.line);
			print_to_stdout("\n    ");
			print_to_stdout(PRINT_COLOR_FG_RED, "{}", check.expression);
			print_to_stdout("\n");
			if (j != test.failed_checks.count - 1)
				print_to_stdout("\n");
		}
		print_to_stdout("\n");
	}

	print_to_stdout(" Tests:  ");
	print_to_stdout(PRINT_COLOR_FG_BLUE, "{:>6}", tests_passed + tests_failed);
	print_to_stdout(" | ");
	print_to_stdout(tests_passed > 0 ? PRINT_COLOR_FG_GREEN : PRINT_COLOR_DEFAULT, "{:>6} passed", tests_passed);
	print_to_stdout(" | ");
	print_to_stdout(tests_failed > 0 ? PRINT_COLOR_FG_RED : PRINT_COLOR_DEFAULT, "{:>6} failed", tests_failed);
	print_to_stdout("\n");

	print_to_stdout(" Checks: ");
	print_to_stdout(PRINT_COLOR_FG_BLUE, "{:>6}", checks_passed + checks_failed);
	print_to_stdout(" | ");
	print_to_stdout(checks_passed > 0 ? PRINT_COLOR_FG_GREEN : PRINT_COLOR_DEFAULT, "{:>6} passed", checks_passed);
	print_to_stdout(" | ");
	print_to_stdout(checks_failed > 0 ? PRINT_COLOR_FG_RED : PRINT_COLOR_DEFAULT, "{:>6} failed", checks_failed);
	print_to_stdout("\n");

	print_to_stdout(" Status: ");
	if (tests_failed == 0)
		print_to_stdout(PRINT_COLOR_FG_GREEN, "PASSED!\n");
	else
		print_to_stdout(PRINT_COLOR_FG_RED, "FAILED!\n");

	print_to_stdout("===============================================================================\n");

	return tests_failed == 0;
}