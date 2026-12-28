#include <core/tester.h>
#include <core/defer.h>
#include <core/platform/platform.h>

#if !PLATFORM_WINDOWS
	#include <sys/stat.h>
	#include <unistd.h>
#endif

inline static bool
_platform_test_bytes_equal(const char *lhs, const char *rhs, U64 size)
{
	for (U64 i = 0; i < size; ++i)
		if (lhs[i] != rhs[i])
			return false;
	return true;
}

TESTER_TEST("[PLATFORM] virtual memory")
{
	U64 page_size = platform_virtual_memory_get_page_size();
	TESTER_CHECK(page_size > 0);
	TESTER_CHECK((page_size & (page_size - 1)) == 0);

	Memory_Block block = platform_virtual_memory_reserve(page_size);
	TESTER_CHECK(block.data != nullptr);
	TESTER_CHECK(block.size == page_size);

	TESTER_CHECK(platform_virtual_memory_commit(block));
	U8 *data = (U8 *)block.data;
	data[0] = 1;
	data[page_size - 1] = 2;
	TESTER_CHECK(data[0] == 1);
	TESTER_CHECK(data[page_size - 1] == 2);

	TESTER_CHECK(platform_virtual_memory_decommit(block));
	TESTER_CHECK(platform_virtual_memory_commit(block));
	platform_virtual_memory_release(block);
}

TESTER_TEST("[PLATFORM] secure random")
{
	U8 first[32] = {};
	U8 second[32] = {};

	TESTER_CHECK(platform_cryptography_random_bytes(Memory_Block{first, sizeof(first)}));
	TESTER_CHECK(platform_cryptography_random_bytes(Memory_Block{second, sizeof(second)}));

	bool different = false;
	for (U32 i = 0; i < count_of(first); ++i)
		different = different || first[i] != second[i];
	TESTER_CHECK(different);

	TESTER_CHECK(platform_cryptography_random_bytes(Memory_Block{}));
}

TESTER_TEST("[PLATFORM] callstack")
{
	constexpr U32 CALLSTACK_FRAME_COUNT = 16;
	void *callstack[CALLSTACK_FRAME_COUNT] = {};
	U32 frame_count = platform_callstack_capture(callstack, CALLSTACK_FRAME_COUNT);

	#if DEBUG
		TESTER_CHECK(frame_count > 0);

		Platform_Callstack_Frame frames[CALLSTACK_FRAME_COUNT] = {};
		platform_callstack_resolve(callstack, frames, frame_count);

		bool symbol_found = false;
		bool line_found = false;
		for (U32 i = 0; i < frame_count; ++i)
		{
			TESTER_CHECK(frames[i].address == callstack[i]);
			symbol_found = symbol_found || frames[i].symbol_found;
			line_found = line_found || frames[i].line_found;
		}
		TESTER_CHECK(symbol_found);
		#if PLATFORM_WINDOWS
			TESTER_CHECK(line_found);
		#endif
	#else
		TESTER_CHECK(frame_count == 0);
	#endif
}

TESTER_TEST("[PLATFORM] thread stack size")
{
	U8 result = 0;
	Platform_Thread *thread = platform_thread_init(Platform_Thread_Desc {
		.function = [](void *data) {
			volatile U8 bytes[1024 * 1024];
			for (U64 i = 0; i < sizeof(bytes); i += 4096)
				bytes[i] = 42;
			*(U8 *)data = bytes[sizeof(bytes) - 4096];
		},
		.data = &result,
		.stack_size = 2 * 1024 * 1024
	});
	DEFER(platform_thread_deinit(thread));
	platform_thread_join(thread);
	TESTER_CHECK(result == 42);
}

struct Platform_Thread_Test_Context
{
	U32 value;
};

inline static void
_platform_thread_test_entry(void *data)
{
	Platform_Thread_Test_Context *context = (Platform_Thread_Test_Context *)data;
	platform_thread_sleep(0);
	context->value = 42;
}

TESTER_TEST("[PLATFORM] thread")
{
	Platform_Thread_Test_Context context = {};
	Platform_Thread *thread = platform_thread_init(Platform_Thread_Desc {
		.function = _platform_thread_test_entry,
		.data = &context,
		.name = "CoreTest"
	});

	platform_thread_join(thread);
	TESTER_CHECK(context.value == 42);
	platform_thread_deinit(thread);
	TESTER_CHECK(platform_get_logical_processor_count() > 0);
}

struct Platform_Mutex_Test_Context
{
	Platform_Mutex *mutex;
	U32 *counter;
	U32 iteration_count;
};

inline static void
_platform_mutex_test_entry(void *data)
{
	Platform_Mutex_Test_Context *context = (Platform_Mutex_Test_Context *)data;
	for (U32 i = 0; i < context->iteration_count; ++i)
	{
		platform_mutex_lock(context->mutex);
		*context->counter += 1;
		platform_mutex_unlock(context->mutex);
	}
}

TESTER_TEST("[PLATFORM] mutex")
{
	constexpr U32 THREAD_COUNT = 4;
	constexpr U32 ITERATION_COUNT = 10000;

	Platform_Mutex *mutex = platform_mutex_init();
	U32 counter = 0;
	Platform_Thread *threads[THREAD_COUNT] = {};
	Platform_Mutex_Test_Context contexts[THREAD_COUNT] = {};

	for (U32 i = 0; i < THREAD_COUNT; ++i)
	{
		contexts[i] = Platform_Mutex_Test_Context {
			.mutex = mutex,
			.counter = &counter,
			.iteration_count = ITERATION_COUNT
		};
		threads[i] = platform_thread_init(Platform_Thread_Desc {
			.function = _platform_mutex_test_entry,
			.data = &contexts[i]
		});
	}

	for (U32 i = 0; i < THREAD_COUNT; ++i)
		platform_thread_deinit(threads[i]);

	TESTER_CHECK(counter == THREAD_COUNT * ITERATION_COUNT);
	platform_mutex_deinit(mutex);
}

struct Platform_Recursive_Mutex_Test_Context
{
	Platform_Recursive_Mutex *mutex;
	U32 counter;
};

TESTER_TEST("[PLATFORM] recursive mutex")
{
	constexpr U32 THREAD_COUNT = 4;
	constexpr U32 ITERATION_COUNT = 10000;

	Platform_Recursive_Mutex *mutex = platform_recursive_mutex_init();
	DEFER(platform_recursive_mutex_deinit(mutex));
	Platform_Recursive_Mutex_Test_Context context = {.mutex = mutex};
	Platform_Thread *threads[THREAD_COUNT] = {};
	for (U32 i = 0; i < THREAD_COUNT; ++i)
	{
		threads[i] = platform_thread_init(Platform_Thread_Desc {
			.function = +[](void *data) {
				Platform_Recursive_Mutex_Test_Context *context = (Platform_Recursive_Mutex_Test_Context *)data;
				for (U32 i = 0; i < ITERATION_COUNT; ++i)
				{
					platform_recursive_mutex_lock(context->mutex);
					platform_recursive_mutex_lock(context->mutex);
					platform_recursive_mutex_unlock(context->mutex);
					// The outer lock must still protect the counter.
					++context->counter;
					platform_recursive_mutex_unlock(context->mutex);
				}
			},
			.data = &context
		});
	}
	for (Platform_Thread *thread : threads)
		platform_thread_deinit(thread);

	TESTER_CHECK(context.counter == THREAD_COUNT * ITERATION_COUNT);
}

struct Platform_Condition_Variable_Signal_Test_Context
{
	Platform_Mutex *mutex;
	Platform_Condition_Variable *waiting_condition_variable;
	Platform_Condition_Variable *ready_condition_variable;
	bool waiting;
	bool ready;
	bool woke;
};

inline static void
_platform_condition_variable_signal_test_entry(void *data)
{
	Platform_Condition_Variable_Signal_Test_Context *context = (Platform_Condition_Variable_Signal_Test_Context *)data;

	platform_mutex_lock(context->mutex);
	context->waiting = true;
	platform_condition_variable_signal(context->waiting_condition_variable);
	while (!context->ready)
		context->woke |= platform_condition_variable_wait(context->ready_condition_variable, context->mutex, U32_MAX);
	platform_mutex_unlock(context->mutex);
}

TESTER_TEST("[PLATFORM] condition variable signal")
{
	Platform_Mutex *mutex = platform_mutex_init();
	Platform_Condition_Variable *waiting_condition_variable = platform_condition_variable_init();
	Platform_Condition_Variable *ready_condition_variable = platform_condition_variable_init();
	platform_mutex_lock(mutex);
	while (platform_condition_variable_wait(ready_condition_variable, mutex, 1))
	{}
	while (platform_condition_variable_wait(ready_condition_variable, mutex, 0))
	{}
	platform_mutex_unlock(mutex);

	Platform_Condition_Variable_Signal_Test_Context context = {
		.mutex = mutex,
		.waiting_condition_variable = waiting_condition_variable,
		.ready_condition_variable = ready_condition_variable
	};

	Platform_Thread *thread = platform_thread_init(Platform_Thread_Desc {
		.function = _platform_condition_variable_signal_test_entry,
		.data = &context
	});

	platform_mutex_lock(mutex);
	while (!context.waiting)
		platform_condition_variable_wait(waiting_condition_variable, mutex);
	context.ready = true;
	platform_condition_variable_signal(ready_condition_variable);
	platform_mutex_unlock(mutex);

	platform_thread_deinit(thread);
	TESTER_CHECK(context.woke);
	platform_condition_variable_deinit(ready_condition_variable);
	platform_condition_variable_deinit(waiting_condition_variable);
	platform_mutex_deinit(mutex);
}

struct Platform_Condition_Variable_Broadcast_Test_Context
{
	Platform_Mutex *mutex;
	Platform_Condition_Variable *waiting_condition_variable;
	Platform_Condition_Variable *ready_condition_variable;
	U32 *waiting_count;
	U32 *wake_count;
	bool *ready;
};

inline static void
_platform_condition_variable_broadcast_test_entry(void *data)
{
	Platform_Condition_Variable_Broadcast_Test_Context *context = (Platform_Condition_Variable_Broadcast_Test_Context *)data;

	platform_mutex_lock(context->mutex);
	*context->waiting_count += 1;
	platform_condition_variable_signal(context->waiting_condition_variable);
	while (!*context->ready)
		platform_condition_variable_wait(context->ready_condition_variable, context->mutex);
	*context->wake_count += 1;
	platform_mutex_unlock(context->mutex);
}

TESTER_TEST("[PLATFORM] condition variable broadcast")
{
	constexpr U32 THREAD_COUNT = 4;

	Platform_Mutex *mutex = platform_mutex_init();
	Platform_Condition_Variable *waiting_condition_variable = platform_condition_variable_init();
	Platform_Condition_Variable *ready_condition_variable = platform_condition_variable_init();
	Platform_Thread *threads[THREAD_COUNT] = {};
	Platform_Condition_Variable_Broadcast_Test_Context contexts[THREAD_COUNT] = {};
	U32 waiting_count = 0;
	U32 wake_count = 0;
	bool ready = false;

	for (U32 i = 0; i < THREAD_COUNT; ++i)
	{
		contexts[i] = Platform_Condition_Variable_Broadcast_Test_Context {
			.mutex = mutex,
			.waiting_condition_variable = waiting_condition_variable,
			.ready_condition_variable = ready_condition_variable,
			.waiting_count = &waiting_count,
			.wake_count = &wake_count,
			.ready = &ready
		};
		threads[i] = platform_thread_init(Platform_Thread_Desc {
			.function = _platform_condition_variable_broadcast_test_entry,
			.data = &contexts[i]
		});
	}

	platform_mutex_lock(mutex);
	while (waiting_count != THREAD_COUNT)
		platform_condition_variable_wait(waiting_condition_variable, mutex);
	ready = true;
	platform_condition_variable_broadcast(ready_condition_variable);
	platform_mutex_unlock(mutex);

	for (U32 i = 0; i < THREAD_COUNT; ++i)
		platform_thread_deinit(threads[i]);

	TESTER_CHECK(wake_count == THREAD_COUNT);
	platform_condition_variable_deinit(ready_condition_variable);
	platform_condition_variable_deinit(waiting_condition_variable);
	platform_mutex_deinit(mutex);
}

TESTER_TEST("[PLATFORM] path normalization")
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	TESTER_CHECK(platform_path_normalize("", memory::temp_allocator()) == ".");
	TESTER_CHECK(platform_path_normalize(String{}, memory::temp_allocator()) == ".");
	TESTER_CHECK(platform_path_normalize(".", memory::temp_allocator()) == ".");
	TESTER_CHECK(platform_path_normalize("./", memory::temp_allocator()) == "./");
	TESTER_CHECK(platform_path_normalize("./local", memory::temp_allocator()) == "local");
	TESTER_CHECK(platform_path_normalize("./local//", memory::temp_allocator()) == "local/");
	TESTER_CHECK(platform_path_normalize("./local/./", memory::temp_allocator()) == "local/");
	TESTER_CHECK(platform_path_normalize("local/.", memory::temp_allocator()) == "local");
	TESTER_CHECK(platform_path_normalize("local/../", memory::temp_allocator()) == "./");
	TESTER_CHECK(platform_path_normalize("local/..", memory::temp_allocator()) == ".");
	TESTER_CHECK(platform_path_normalize("../local/../../shared/", memory::temp_allocator()) == "../../shared/");
	TESTER_CHECK(platform_path_normalize("a/b/../../c/../d", memory::temp_allocator()) == "d");
	TESTER_CHECK(platform_path_normalize("a/.../..", memory::temp_allocator()) == "a");
	TESTER_CHECK(platform_path_normalize("/", memory::temp_allocator()) == "/");
	TESTER_CHECK(platform_path_normalize("/../../local//./", memory::temp_allocator()) == "/local/");
	TESTER_CHECK(platform_path_normalize("/local/../../", memory::temp_allocator()) == "/");
	TESTER_CHECK(platform_path_normalize("missing/../new/file.mpl", memory::temp_allocator()) == "new/file.mpl");

	const char bytes[] = {'a', '/', '.', '/', 'b', '/', 'x'};
	String normalized = platform_path_normalize(view_from(bytes, 6));
	DEFER(string_deinit(normalized));
	TESTER_CHECK(normalized == "a/b/");
	TESTER_CHECK(normalized.data[normalized.count] == '\0');
	TESTER_CHECK(normalized.allocator == memory::heap_allocator());
	TESTER_CHECK(bytes[2] == '.' && bytes[6] == 'x');

	#if PLATFORM_WINDOWS
		TESTER_CHECK(platform_path_normalize("D:/project/./modules/../shared/", memory::temp_allocator()) == "D:/project/shared/");
		TESTER_CHECK(platform_path_normalize("C:\\local\\..\\shared\\", memory::temp_allocator()) == "C:/shared/");
		TESTER_CHECK(platform_path_normalize("C:/../../", memory::temp_allocator()) == "C:/");
		TESTER_CHECK(platform_path_normalize("C:local/../../shared", memory::temp_allocator()) == "C:../shared");
		TESTER_CHECK(platform_path_normalize("C:local/..", memory::temp_allocator()) == "C:.");
		TESTER_CHECK(platform_path_normalize("\\local\\..\\shared", memory::temp_allocator()) == "/shared");
		TESTER_CHECK(platform_path_normalize("\\\\server\\share\\local\\..\\..\\shared\\", memory::temp_allocator()) == "//server/share/shared/");
		TESTER_CHECK(platform_path_normalize("//server/share", memory::temp_allocator()) == "//server/share");
		TESTER_CHECK(platform_path_normalize("//server/share/", memory::temp_allocator()) == "//server/share/");
		TESTER_CHECK(platform_path_normalize("//server/share/../", memory::temp_allocator()) == "//server/share/");
		TESTER_CHECK(platform_path_normalize("\\\\?\\C:\\local\\..\\", memory::temp_allocator()) == "\\\\?\\C:\\local\\..\\");
		TESTER_CHECK(platform_path_normalize("\\\\.\\pipe\\local", memory::temp_allocator()) == "\\\\.\\pipe\\local");
	#else
		TESTER_CHECK(platform_path_normalize("//local/../shared/", memory::temp_allocator()) == "//shared/");
		TESTER_CHECK(platform_path_normalize("///local/", memory::temp_allocator()) == "/local/");
		TESTER_CHECK(platform_path_normalize("C:local/../shared", memory::temp_allocator()) == "shared");
		TESTER_CHECK(platform_path_normalize("local\\name/../shared\\", memory::temp_allocator()) == "shared\\");
	#endif
}

TESTER_TEST("[PLATFORM] path utilities")
{
	TESTER_CHECK(!platform_path_is_relative(String{}));
	TESTER_CHECK(platform_path_is_relative("."));
	TESTER_CHECK(platform_path_is_relative("../assets/font.bin"));
	TESTER_CHECK(platform_path_is_relative("1:font.bin"));
	TESTER_CHECK(!platform_path_is_relative("/assets/font.bin"));
	TESTER_CHECK(!platform_path_is_relative("\\assets\\font.bin"));
	TESTER_CHECK(!platform_path_is_relative("\\\\server\\share\\font.bin"));
	TESTER_CHECK(!platform_path_is_relative("C:font.bin"));
	TESTER_CHECK(!platform_path_is_relative("d:/assets/font.bin"));

	const char bytes[] = {'a', 'b', '\0', 'c'};
	TESTER_CHECK(platform_path_is_relative(view_from(bytes, 2)));
	TESTER_CHECK(!platform_path_is_relative(view_from(bytes, 4)));

	TESTER_CHECK(!platform_path_is_absolute(String{}));
	TESTER_CHECK(!platform_path_is_absolute(""));
	TESTER_CHECK(!platform_path_is_absolute("."));
	TESTER_CHECK(!platform_path_is_absolute("../modules"));
	TESTER_CHECK(!platform_path_is_absolute("modules/Math.mpl"));
	TESTER_CHECK(!platform_path_is_absolute("content://provider/document"));
	TESTER_CHECK(!platform_path_is_absolute("core-document://token"));
	#if PLATFORM_WINDOWS
		TESTER_CHECK(platform_path_is_absolute("C:/modules/Math.mpl"));
		TESTER_CHECK(platform_path_is_absolute("c:\\modules\\Math.mpl"));
		TESTER_CHECK(platform_path_is_absolute("//server/share/Math.mpl"));
		TESTER_CHECK(platform_path_is_absolute("\\\\server\\share\\Math.mpl"));
		TESTER_CHECK(platform_path_is_absolute("\\\\?\\C:\\modules\\Math.mpl"));
		TESTER_CHECK(platform_path_is_absolute("\\\\.\\C:\\modules\\Math.mpl"));
		TESTER_CHECK(!platform_path_is_absolute("C:"));
		TESTER_CHECK(!platform_path_is_absolute("C:modules\\Math.mpl"));
		TESTER_CHECK(!platform_path_is_absolute("/modules/Math.mpl"));
		TESTER_CHECK(!platform_path_is_absolute("\\modules\\Math.mpl"));
		TESTER_CHECK(!platform_path_is_absolute("1:/modules/Math.mpl"));
	#else
		TESTER_CHECK(platform_path_is_absolute("/"));
		TESTER_CHECK(platform_path_is_absolute("/modules/Math.mpl"));
		TESTER_CHECK(platform_path_is_absolute("//modules/Math.mpl"));
		TESTER_CHECK(!platform_path_is_absolute("C:/modules/Math.mpl"));
		TESTER_CHECK(!platform_path_is_absolute("\\modules\\Math.mpl"));
	#endif

	String executable_path = platform_path_get_executable_path(memory::temp_allocator());
	TESTER_CHECK(executable_path.count > 0);
	TESTER_CHECK(platform_path_is_file(executable_path));
	TESTER_CHECK(executable_path.count == string_literal(executable_path.data).count);
	TESTER_CHECK(executable_path.data[executable_path.count] == '\0');

	String module_path = platform_path_get_current_module_path(memory::temp_allocator());
	TESTER_CHECK(module_path.count > 0);
	TESTER_CHECK(platform_path_is_file(module_path));
	TESTER_CHECK(module_path.count == string_literal(module_path.data).count);
	TESTER_CHECK(module_path.data[module_path.count] == '\0');

	String working_directory = platform_path_get_current_working_directory(memory::temp_allocator());
	TESTER_CHECK(working_directory.count > 0);
	TESTER_CHECK(working_directory.count == string_literal(working_directory.data).count);
	TESTER_CHECK(working_directory.data[working_directory.count] == '\0');

	String absolute_path = platform_path_get_absolute(".", memory::temp_allocator());
	TESTER_CHECK(absolute_path.count > 0);
	TESTER_CHECK(absolute_path.count == string_literal(absolute_path.data).count);
	TESTER_CHECK(absolute_path.data[absolute_path.count] == '\0');

	String missing_name = format("core missing output {}.tmp", platform_query_microseconds(), memory::temp_allocator());
	String missing_path = string_copy(working_directory, memory::temp_allocator());
	string_replace(missing_path, '\\', '/');
	if (missing_path[missing_path.count - 1] != '/')
		string_append(missing_path, '/');
	string_append(missing_path, missing_name);
	TESTER_CHECK(!platform_path_is_valid(missing_path));

	String resolved_missing_path = platform_path_get_absolute(missing_path, memory::temp_allocator());
	string_replace(resolved_missing_path, '\\', '/');
	TESTER_CHECK(resolved_missing_path == missing_path);
	TESTER_CHECK(resolved_missing_path.data[resolved_missing_path.count] == '\0');

	String resolved_relative_path = platform_path_get_absolute(missing_name, memory::temp_allocator());
	string_replace(resolved_relative_path, '\\', '/');
	TESTER_CHECK(resolved_relative_path == missing_path);
	TESTER_CHECK(resolved_relative_path.data[resolved_relative_path.count] == '\0');

	String dotted_path = format("./unused/.././{}", missing_name, memory::temp_allocator());
	String resolved_dotted_path = platform_path_get_absolute(dotted_path, memory::temp_allocator());
	string_replace(resolved_dotted_path, '\\', '/');
	TESTER_CHECK(resolved_dotted_path == missing_path);

	String nested_path = format("{}/unused//.././file.mpl", missing_path, memory::temp_allocator());
	String resolved_nested_path = platform_path_get_absolute(nested_path, memory::temp_allocator());
	string_replace(resolved_nested_path, '\\', '/');
	TESTER_CHECK(resolved_nested_path == format("{}/file.mpl", missing_path, memory::temp_allocator()));

	TESTER_CHECK(platform_path_get_directory(missing_path, memory::temp_allocator()) == working_directory);
	TESTER_CHECK(platform_path_get_directory(missing_name, memory::temp_allocator()) == ".");
	TESTER_CHECK(platform_path_get_directory(format("/{}", missing_name, memory::temp_allocator()), memory::temp_allocator()) == "/");
	#if PLATFORM_WINDOWS
		TESTER_CHECK(platform_path_get_directory(format("C:/{}", missing_name, memory::temp_allocator()), memory::temp_allocator()) == "C:/");
		TESTER_CHECK(platform_path_get_directory(format("C:{}", missing_name, memory::temp_allocator()), memory::temp_allocator()) == "C:");
	#endif
	TESTER_CHECK(platform_path_get_directory(format("{}/nested/file.mpl", missing_name, memory::temp_allocator()), memory::temp_allocator()) == format("{}/nested", missing_name, memory::temp_allocator()));
	TESTER_CHECK(platform_path_get_directory(format("{}\\nested\\file.mpl", missing_name, memory::temp_allocator()), memory::temp_allocator()) == format("{}/nested", missing_name, memory::temp_allocator()));
	TESTER_CHECK(platform_path_get_directory(working_directory, memory::temp_allocator()) == working_directory);
	TESTER_CHECK(platform_path_get_directory(String{}, memory::temp_allocator()).count == 0);

	TESTER_CHECK(platform_path_get_file_name("folder\\sub/file.txt", memory::temp_allocator()) == "file.txt");
	TESTER_CHECK(platform_path_get_file_name("file.txt", memory::temp_allocator()) == "file.txt");
	TESTER_CHECK(platform_path_get_file_name("folder/", memory::temp_allocator()).count == 0);
	TESTER_CHECK(platform_path_get_file_name(String{}, memory::temp_allocator()).count == 0);

	String missing_env = platform_environment_variable_get("__CORE_UNITTEST_MISSING_ENVIRONMENT_VARIABLE__", memory::temp_allocator());
	TESTER_CHECK(missing_env.count == 0);
}

TESTER_TEST("[PLATFORM] directory deletion")
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String directory = platform_path_create_directory(platform_path_get_temp_directory(memory::temp_allocator()), format("core-directory-{}", platform_query_microseconds(), memory::temp_allocator()), memory::temp_allocator());
	TESTER_CHECK(directory.count != 0);
	if (directory.count == 0)
		return;
	DEFER(platform_path_delete_directory(directory, true));

	String empty = platform_path_create_directory(directory, "empty", memory::temp_allocator());
	TESTER_CHECK(empty.count > 0);

	String trailing = format("{}//\n", empty, memory::temp_allocator());
	String renamed = platform_path_rename(view_from(trailing.data, trailing.count - 1), view_from("renamed"), memory::temp_allocator());
	TESTER_CHECK(renamed == format("{}/renamed", directory, memory::temp_allocator()));
	TESTER_CHECK(platform_path_is_directory(renamed));
	TESTER_CHECK(!platform_path_is_valid(empty));
	TESTER_CHECK(!platform_path_delete_directory(empty));
	TESTER_CHECK(!platform_path_delete_directory(empty, true));
	TESTER_CHECK(!platform_path_delete_directory(String_View{}));

	String nested = platform_path_create_directory(directory, "nested", memory::temp_allocator());
	TESTER_CHECK(nested.count > 0);

	String moved = platform_path_move(format("{}/renamed/", directory, memory::temp_allocator()), nested, memory::temp_allocator());
	TESTER_CHECK(moved == format("{}/renamed", nested, memory::temp_allocator()));
	TESTER_CHECK(!platform_path_is_valid(renamed));
	TESTER_CHECK(platform_path_delete_directory(moved.data));

	String child = platform_path_create_directory(nested, "child", memory::temp_allocator());
	TESTER_CHECK(child.count != 0);
	String file = platform_path_create_file(child, "data.bin", memory::temp_allocator());
	TESTER_CHECK(file.count != 0);
	TESTER_CHECK(!platform_path_delete_directory(file, true));
	TESTER_CHECK(!platform_path_delete_directory(nested));

	TESTER_CHECK(platform_path_rename(format("{}/", file, memory::temp_allocator()), "other", memory::temp_allocator()).count == 0);

	// A failed move must leave the existing destination alone.
	String missing = format("{}/data.bin\n", nested, memory::temp_allocator());
	TESTER_CHECK(platform_path_move(view_from(missing.data, missing.count - 1), view_from(child), memory::temp_allocator()).count == 0);
	TESTER_CHECK(platform_path_is_file(file));
	#if !PLATFORM_WINDOWS
		struct stat info = {};
		TESTER_CHECK(::stat(file.data, &info) == 0);
		TESTER_CHECK((info.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) == 0);
	#endif

	//
	// Writing and renaming a new file must preserve the permissions
	// requested when it was created.
	//
	String executable = platform_path_create_file(child, "program", PLATFORM_FILE_PERMISSION_EXECUTE, memory::temp_allocator());
	TESTER_CHECK(executable.count != 0);
	constexpr char CONTENT[] = "data";
	TESTER_CHECK(platform_path_write_file(executable, CONTENT) == sizeof(CONTENT) - 1);

	String path = format("{}/program.tmp\n", child, memory::temp_allocator());
	String_View name = view_from(path.data + child.count + 1, path.data + path.count - 1);
	String staged = platform_path_rename(view_from(path.data, executable.count), name, memory::temp_allocator());
	TESTER_CHECK(staged == format("{}.tmp", executable, memory::temp_allocator()));

	String_View extension = view_from("tmp,bin", 3);
	Array<String> files = platform_path_list_files(view_from(path.data, child.count), extension, memory::temp_allocator());
	TESTER_CHECK(files.count == 1 && files[0] == "program.tmp");

	Array<String> recursive_files = platform_path_list_files_recursive(view_from(path.data, nested.count), extension, {}, memory::temp_allocator());
	TESTER_CHECK(recursive_files.count == 1 && recursive_files[0] == staged);

	TESTER_CHECK(platform_path_replace_file(staged, file));
	#if !PLATFORM_WINDOWS
		TESTER_CHECK(::stat(file.data, &info) == 0);
		TESTER_CHECK((info.st_mode & S_IXUSR) != 0);
	#endif

	// A path view need not include the string's terminator.
	String suffix = format("{}ignored", nested, memory::temp_allocator());
	TESTER_CHECK(platform_path_delete_directory(view_from(suffix.data, nested.count), true));
	TESTER_CHECK(!platform_path_is_valid(nested));
	TESTER_CHECK(!platform_path_is_valid(file));

	#if !PLATFORM_WINDOWS
		String target = platform_path_create_directory(directory, "target", memory::temp_allocator());
		TESTER_CHECK(target.count != 0);
		String kept = platform_path_create_file(target, "kept.bin", memory::temp_allocator());
		TESTER_CHECK(kept.count != 0);
		String tree = platform_path_create_directory(directory, "tree", memory::temp_allocator());
		TESTER_CHECK(tree.count != 0);
		String link = format("{}/link", tree, memory::temp_allocator());
		TESTER_CHECK(::symlink(target.data, link.data) == 0);
		TESTER_CHECK(platform_path_delete_directory(tree, true));
		TESTER_CHECK(platform_path_is_file(kept));

		// A trailing slash must not make deletion traverse the link's target.
		String root_link = format("{}/link", directory, memory::temp_allocator());
		TESTER_CHECK(::symlink(target.data, root_link.data) == 0);
		TESTER_CHECK(platform_path_delete_directory(format("{}/", root_link, memory::temp_allocator()), true));
		TESTER_CHECK(platform_path_is_file(kept));
		TESTER_CHECK(platform_path_delete_directory(target, true));
	#endif

	TESTER_CHECK(platform_path_delete_directory(directory));
	TESTER_CHECK(!platform_path_is_valid(directory));
}

TESTER_TEST("[PLATFORM] file")
{
	U32 write_data[1024] = {};
	for (U32 i = 0; i < 1024; ++i)
		write_data[i] = i;

	Memory_Block write_mem = {(void *)write_data, sizeof(write_data)};

	String temp_directory = platform_path_get_temp_directory(memory::temp_allocator());
	String filepath = string_copy(temp_directory, memory::temp_allocator());
	string_append(filepath, "test.platform");
	String copy_filepath = string_copy(temp_directory, memory::temp_allocator());
	string_append(copy_filepath, "test_copy.platform");
	String empty_filepath = string_copy(temp_directory, memory::temp_allocator());
	string_append(empty_filepath, "test_empty.platform");
	String missing_filepath = string_copy(temp_directory, memory::temp_allocator());
	string_append(missing_filepath, "test_missing.platform");
	if (platform_path_is_valid(missing_filepath))
		TESTER_CHECK(platform_path_delete_file(missing_filepath));
	TESTER_CHECK(!platform_path_is_valid(missing_filepath));

	// Both paths end at a line break in the same buffer.
	String paths = format("{}\n{}\n", filepath, copy_filepath, memory::temp_allocator());
	String_View source = view_from(paths.data, filepath.count);
	String_View destination = view_from(paths.data + filepath.count + 1, copy_filepath.count);

	platform_path_delete_file(filepath);
	U64 written_size = platform_path_write_file(source, write_mem);
	TESTER_CHECK(written_size == write_mem.size);
	TESTER_CHECK(platform_path_is_valid(filepath));
	TESTER_CHECK(platform_path_is_file(source));
	TESTER_CHECK(platform_path_get_file_name(source, memory::temp_allocator()) == "test.platform");
	TESTER_CHECK(platform_path_get_absolute(source, memory::temp_allocator()) == platform_path_get_absolute(filepath, memory::temp_allocator()));
	#if !PLATFORM_WINDOWS
		struct stat info = {};
		TESTER_CHECK(::stat(filepath.data, &info) == 0);
		TESTER_CHECK((info.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) == 0);
	#endif

	U64 file_size = platform_path_get_file_size(filepath);
	TESTER_CHECK(file_size == write_mem.size);

	String read_content = platform_path_read_file(source);
	DEFER(string_deinit(read_content));
	TESTER_CHECK(read_content.allocator == memory::heap_allocator());
	TESTER_CHECK(read_content.count == written_size);
	TESTER_CHECK(read_content.data[read_content.count] == '\0');
	TESTER_CHECK(_platform_test_bytes_equal(read_content.data, (const char *)write_data, written_size));

	U8 copy_padding[sizeof(write_data) + 1] = {};
	Memory_Block copy_padding_mem = {copy_padding, sizeof(copy_padding)};
	TESTER_CHECK(platform_path_write_file(copy_filepath, copy_padding_mem) == copy_padding_mem.size);

	bool copy_result = platform_path_copy_file(source, destination);
	TESTER_CHECK(copy_result == true);

	String copy_content = platform_path_read_file(copy_filepath.data, memory::temp_allocator());
	DEFER(string_deinit(copy_content));
	TESTER_CHECK(copy_content.allocator == memory::temp_allocator());
	TESTER_CHECK(copy_content.count == written_size);
	TESTER_CHECK(_platform_test_bytes_equal(copy_content.data, (const char *)write_data, written_size));

	paths[filepath.count] = '\0';
	TESTER_CHECK(!platform_path_is_file(view_from(paths)));

	constexpr char TRUNCATED_CONTENT[] = "short";
	U64 truncated_size = platform_path_write_file(copy_filepath.data, TRUNCATED_CONTENT);
	TESTER_CHECK(truncated_size == sizeof(TRUNCATED_CONTENT) - 1);

	String truncated_content = platform_path_read_file(copy_filepath.data);
	DEFER(string_deinit(truncated_content));
	TESTER_CHECK(truncated_content.count == truncated_size);
	TESTER_CHECK(_platform_test_bytes_equal(truncated_content.data, TRUNCATED_CONTENT, truncated_size));

	U64 empty_size = platform_path_write_file(empty_filepath, Memory_Block{});
	TESTER_CHECK(empty_size == 0);
	TESTER_CHECK(platform_path_is_valid(empty_filepath));
	TESTER_CHECK(platform_path_get_file_size(empty_filepath) == 0);

	String empty_content = platform_path_read_file(empty_filepath.data);
	DEFER(string_deinit(empty_content));
	TESTER_CHECK(empty_content.count == 0);
	TESTER_CHECK(empty_content.data[0] == '\0');

	String missing_content = platform_path_read_file(missing_filepath.data);
	DEFER(string_deinit(missing_content));
	TESTER_CHECK(missing_content.count == 0);
	TESTER_CHECK(missing_content.data[0] == '\0');

	TESTER_CHECK(platform_path_replace_file(copy_filepath, missing_filepath));
	TESTER_CHECK(!platform_path_is_valid(copy_filepath));
	TESTER_CHECK(platform_path_read_file(missing_filepath, memory::temp_allocator()) == TRUNCATED_CONTENT);

	TESTER_CHECK(platform_path_replace_file(missing_filepath, filepath));
	TESTER_CHECK(!platform_path_is_valid(missing_filepath));
	TESTER_CHECK(platform_path_read_file(filepath, memory::temp_allocator()) == TRUNCATED_CONTENT);

	TESTER_CHECK(!platform_path_replace_file(missing_filepath, filepath));
	TESTER_CHECK(platform_path_read_file(filepath, memory::temp_allocator()) == TRUNCATED_CONTENT);

	TESTER_CHECK(platform_path_delete_file(filepath));
	TESTER_CHECK(platform_path_delete_file(empty_filepath));
	TESTER_CHECK(!platform_path_is_valid(filepath));
	TESTER_CHECK(!platform_path_is_valid(empty_filepath));
}

TESTER_TEST("[PLATFORM] file handle")
{
	constexpr char INITIAL_DATA[] = "0123456789";
	constexpr char REPLACEMENT_DATA[] = "AB";
	constexpr char APPEND_DATA[] = "XY";
	constexpr U64 INITIAL_DATA_SIZE = sizeof(INITIAL_DATA) - 1;
	constexpr U64 REPLACEMENT_DATA_SIZE = sizeof(REPLACEMENT_DATA) - 1;
	constexpr U64 APPEND_DATA_SIZE = sizeof(APPEND_DATA) - 1;

	String temp_directory = platform_path_get_temp_directory(memory::temp_allocator());
	String filepath = string_copy(temp_directory, memory::temp_allocator());
	string_append(filepath, "test_handle.platform");
	platform_path_delete_file(filepath);
	DEFER(platform_path_delete_file(filepath););

	Platform_File_Handle directory = platform_file_open(temp_directory, PLATFORM_FILE_MODE_READ);
	TESTER_CHECK(platform_file_size(directory) == U64_MAX);
	if (directory != PLATFORM_FILE_HANDLE_INVALID)
		platform_file_close(directory);

	Platform_File_Handle file = platform_file_open(filepath, PLATFORM_FILE_MODE_READ);
	TESTER_CHECK(file == PLATFORM_FILE_HANDLE_INVALID);
	TESTER_CHECK(platform_file_size(file) == U64_MAX);
	if (file != PLATFORM_FILE_HANDLE_INVALID)
		platform_file_close(file);

	file = platform_file_open(filepath, PLATFORM_FILE_MODE_WRITE);
	TESTER_CHECK(file != PLATFORM_FILE_HANDLE_INVALID);
	if (file == PLATFORM_FILE_HANDLE_INVALID)
		return;
	TESTER_CHECK(platform_file_size(file) == 0);
	TESTER_CHECK(platform_file_tell(file) == 0);
	TESTER_CHECK(platform_file_write(file, INITIAL_DATA, INITIAL_DATA_SIZE) == INITIAL_DATA_SIZE);
	TESTER_CHECK(platform_file_tell(file) == INITIAL_DATA_SIZE);
	TESTER_CHECK(platform_file_size(file) == INITIAL_DATA_SIZE);
	platform_file_close(file);
	#if !PLATFORM_WINDOWS
		struct stat info = {};
		TESTER_CHECK(::stat(filepath.data, &info) == 0);
		TESTER_CHECK((info.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) == 0);
	#endif

	String suffix = format("{}ignored", filepath, memory::temp_allocator());
	file = platform_file_open(view_from(suffix.data, filepath.count), PLATFORM_FILE_MODE_READ);
	TESTER_CHECK(file != PLATFORM_FILE_HANDLE_INVALID);
	if (file == PLATFORM_FILE_HANDLE_INVALID)
		return;
	TESTER_CHECK(platform_file_size(file) == INITIAL_DATA_SIZE);
	char read_data[INITIAL_DATA_SIZE] = {};
	TESTER_CHECK(platform_file_read(file, read_data, 4) == 4);
	TESTER_CHECK(_platform_test_bytes_equal(read_data, "0123", 4));
	TESTER_CHECK(platform_file_tell(file) == 4);
	TESTER_CHECK(platform_file_seek(file, 2, PLATFORM_FILE_SEEK_ORIGIN_CURRENT));
	TESTER_CHECK(platform_file_tell(file) == 6);
	TESTER_CHECK(platform_file_read(file, read_data, 2) == 2);
	TESTER_CHECK(_platform_test_bytes_equal(read_data, "67", 2));
	TESTER_CHECK(platform_file_seek(file, -2, PLATFORM_FILE_SEEK_ORIGIN_END));
	TESTER_CHECK(platform_file_tell(file) == INITIAL_DATA_SIZE - 2);
	TESTER_CHECK(platform_file_read(file, read_data, 2) == 2);
	TESTER_CHECK(_platform_test_bytes_equal(read_data, "89", 2));
	TESTER_CHECK(platform_file_seek(file, 0, PLATFORM_FILE_SEEK_ORIGIN_BEGIN));
	TESTER_CHECK(platform_file_read(file, read_data, INITIAL_DATA_SIZE) == INITIAL_DATA_SIZE);
	TESTER_CHECK(_platform_test_bytes_equal(read_data, INITIAL_DATA, INITIAL_DATA_SIZE));
	TESTER_CHECK(platform_file_read(file, read_data, 1) == 0);
	platform_file_close(file);

	file = platform_file_open(filepath, PLATFORM_FILE_MODE_READ_WRITE);
	TESTER_CHECK(file != PLATFORM_FILE_HANDLE_INVALID);
	if (file == PLATFORM_FILE_HANDLE_INVALID)
		return;
	TESTER_CHECK(platform_file_seek(file, 4, PLATFORM_FILE_SEEK_ORIGIN_BEGIN));
	TESTER_CHECK(platform_file_write(file, REPLACEMENT_DATA, REPLACEMENT_DATA_SIZE) == REPLACEMENT_DATA_SIZE);
	TESTER_CHECK(platform_file_tell(file) == 6);
	TESTER_CHECK(platform_file_size(file) == INITIAL_DATA_SIZE);
	TESTER_CHECK(platform_file_seek(file, 0, PLATFORM_FILE_SEEK_ORIGIN_BEGIN));
	TESTER_CHECK(platform_file_read(file, read_data, INITIAL_DATA_SIZE) == INITIAL_DATA_SIZE);
	TESTER_CHECK(_platform_test_bytes_equal(read_data, "0123AB6789", INITIAL_DATA_SIZE));
	platform_file_close(file);

	file = platform_file_open(filepath, PLATFORM_FILE_MODE_APPEND);
	TESTER_CHECK(file != PLATFORM_FILE_HANDLE_INVALID);
	if (file == PLATFORM_FILE_HANDLE_INVALID)
		return;
	TESTER_CHECK(platform_file_write(file, APPEND_DATA, APPEND_DATA_SIZE) == APPEND_DATA_SIZE);
	TESTER_CHECK(platform_file_size(file) == INITIAL_DATA_SIZE + APPEND_DATA_SIZE);
	platform_file_close(file);

	file = platform_file_open(filepath, PLATFORM_FILE_MODE_READ);
	TESTER_CHECK(file != PLATFORM_FILE_HANDLE_INVALID);
	if (file == PLATFORM_FILE_HANDLE_INVALID)
		return;
	char final_data[INITIAL_DATA_SIZE + APPEND_DATA_SIZE] = {};
	TESTER_CHECK(platform_file_read(file, final_data, sizeof(final_data)) == sizeof(final_data));
	TESTER_CHECK(_platform_test_bytes_equal(final_data, "0123AB6789XY", sizeof(final_data)));
	platform_file_close(file);

	file = platform_file_open(filepath, PLATFORM_FILE_MODE_WRITE);
	TESTER_CHECK(file != PLATFORM_FILE_HANDLE_INVALID);
	if (file == PLATFORM_FILE_HANDLE_INVALID)
		return;
	TESTER_CHECK(platform_file_size(file) == 0);
	platform_file_close(file);
}

TESTER_TEST("[PLATFORM] clipboard item description")
{
	U8 source[] = {1, 2, 3};
	Platform_Clipboard_Item_Desc item {
		.media_type = string_literal(PLATFORM_CLIPBOARD_MEDIA_TYPE_BINARY),
		.data = view_from(source)
	};
	TESTER_CHECK(item.media_type == PLATFORM_CLIPBOARD_MEDIA_TYPE_BINARY);
	TESTER_CHECK(item.media_type.allocator == nullptr);
	TESTER_CHECK(item.data.data == source);
	TESTER_CHECK(item.data.count == count_of(source));
	TESTER_CHECK(item.data[0] == source[0]);
	TESTER_CHECK(item.data[2] == source[2]);
}

TESTER_TEST("[PLATFORM] window description")
{
	Platform_Window_Desc desc {
		.width = 1280,
		.height = 720,
		.title = "Core"
	};
	TESTER_CHECK(desc.width == 1280);
	TESTER_CHECK(desc.height == 720);
	TESTER_CHECK(desc.title == string_literal("Core"));
}