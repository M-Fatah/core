#pragma once

#include "core/export.h"
#include "core/defines.h"
#include "core/memory/allocator.h"
#include "core/containers/view.h"
#include "core/containers/string.h"

// ============================================================
// File I/O
// ============================================================

typedef void *Platform_File_Handle;
#define PLATFORM_FILE_HANDLE_INVALID nullptr

enum Platform_File_Mode
{
	PLATFORM_FILE_MODE_READ,
	PLATFORM_FILE_MODE_WRITE,
	PLATFORM_FILE_MODE_READ_WRITE,
	PLATFORM_FILE_MODE_APPEND,
};

enum Platform_File_Permission
{
	PLATFORM_FILE_PERMISSION_DEFAULT,
	PLATFORM_FILE_PERMISSION_EXECUTE,
};

enum Platform_File_Seek_Origin
{
	PLATFORM_FILE_SEEK_ORIGIN_BEGIN,
	PLATFORM_FILE_SEEK_ORIGIN_CURRENT,
	PLATFORM_FILE_SEEK_ORIGIN_END,
};

/**
 * @brief Opens a file handle.
 * On iOS, path may be an opaque core-document token returned by a Core document dialog.
 * @return an owned handle that must be closed with platform_file_close, or PLATFORM_FILE_HANDLE_INVALID on failure.
 */
CORE_API Platform_File_Handle
platform_file_open(String_View path, Platform_File_Mode mode);

inline static Platform_File_Handle
platform_file_open(const String &path, Platform_File_Mode mode)
{
	return platform_file_open(view_from(path), mode);
}

inline static Platform_File_Handle
platform_file_open(const char *path, Platform_File_Mode mode)
{
	return platform_file_open(view_from(path), mode);
}

CORE_API void
platform_file_close(Platform_File_Handle handle);

CORE_API U64
platform_file_read(Platform_File_Handle handle, void *data, U64 size);

CORE_API U64
platform_file_write(Platform_File_Handle handle, const void *data, U64 size);

CORE_API bool
platform_file_seek(Platform_File_Handle handle, I64 offset, Platform_File_Seek_Origin origin);

CORE_API U64
platform_file_tell(Platform_File_Handle handle);

// Returns the size of a regular file, or U64_MAX if the handle cannot supply one.
CORE_API U64
platform_file_size(Platform_File_Handle handle);

// Pass an open C output stream (FILE *), such as stdout or stderr.
CORE_API bool
platform_stream_supports_color(void *stream);

struct Platform_IO_Cancellation;

CORE_API Platform_IO_Cancellation *
platform_io_cancellation_init();

CORE_API void
platform_io_cancellation_deinit(Platform_IO_Cancellation *self);

CORE_API void
platform_io_cancel(Platform_IO_Cancellation *self);

CORE_API U64
platform_stdin_read(void *data, U64 size, Platform_IO_Cancellation *cancellation = nullptr);

CORE_API U64
platform_stdout_write(const void *data, U64 size, Platform_IO_Cancellation *cancellation = nullptr);

// ============================================================
// Path Utilities
// ============================================================

// Strings returned by path functions use the supplied allocator and are caller-owned.
// Arrays of strings require deinitializing each string and then the array.
// On iOS, ordinary path arguments may also be opaque core-document tokens returned by Core.
// Listings and mutations of an opaque directory return opaque child/result tokens, not filesystem paths.
// Process working-directory APIs continue to require filesystem paths.
CORE_API bool
platform_path_is_valid(String_View path);

inline static bool
platform_path_is_valid(const String &path)
{
	return platform_path_is_valid(view_from(path));
}

inline static bool
platform_path_is_valid(const char *path)
{
	return platform_path_is_valid(view_from(path));
}

CORE_API bool
platform_path_is_file(String_View path);

inline static bool
platform_path_is_file(const String &path)
{
	return platform_path_is_file(view_from(path));
}

inline static bool
platform_path_is_file(const char *path)
{
	return platform_path_is_file(view_from(path));
}

CORE_API bool
platform_path_is_directory(String_View path);

inline static bool
platform_path_is_directory(const String &path)
{
	return platform_path_is_directory(view_from(path));
}

inline static bool
platform_path_is_directory(const char *path)
{
	return platform_path_is_directory(view_from(path));
}

CORE_API U64
platform_path_get_file_size(String_View path);

inline static U64
platform_path_get_file_size(const String &path)
{
	return platform_path_get_file_size(view_from(path));
}

inline static U64
platform_path_get_file_size(const char *path)
{
	return platform_path_get_file_size(view_from(path));
}

CORE_API bool
platform_path_is_absolute(String_View path);

inline static bool
platform_path_is_absolute(const String &path)
{
	return platform_path_is_absolute(view_from(path));
}

inline static bool
platform_path_is_absolute(const char *path)
{
	return platform_path_is_absolute(view_from(path));
}

// A directory-relative spelling must work independently of the host's root and drive syntax.
inline static bool
platform_path_is_relative(String_View path)
{
	if (path.count == 0 || path[0] == '/' || path[0] == '\\')
		return false;

	if (path.count > 1 && path[1] == ':')
	{
		char drive = string_to_lowercase(path[0]);
		if ('a' <= drive && drive <= 'z')
			return false;
	}

	for (char c : path)
		if (c == '\0')
			return false;

	return true;
}

inline static bool
platform_path_is_relative(const String &path)
{
	return platform_path_is_relative(view_from(path));
}

inline static bool
platform_path_is_relative(const char *path)
{
	return platform_path_is_relative(view_from(path));
}

// Lexically normalizes filesystem paths without resolving them; preserves trailing separators.
CORE_API String
platform_path_normalize(String_View path, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_path_normalize(const String &path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_normalize(view_from(path), allocator);
}

inline static String
platform_path_normalize(const char *path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_normalize(view_from(path), allocator);
}

CORE_API String
platform_path_get_absolute(String_View path, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_path_get_absolute(const String &path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_get_absolute(view_from(path), allocator);
}

inline static String
platform_path_get_absolute(const char *path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_get_absolute(view_from(path), allocator);
}

CORE_API String
platform_path_get_directory(String_View path, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_path_get_directory(const String &path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_get_directory(view_from(path), allocator);
}

inline static String
platform_path_get_directory(const char *path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_get_directory(view_from(path), allocator);
}

CORE_API String
platform_path_get_current_working_directory(memory::Allocator *allocator = memory::heap_allocator());

CORE_API String
platform_path_get_temp_directory(memory::Allocator *allocator = memory::heap_allocator());

CORE_API String
platform_path_get_app_data_directory(memory::Allocator *allocator = memory::heap_allocator());

CORE_API String
platform_path_get_cache_directory(memory::Allocator *allocator = memory::heap_allocator());

CORE_API void
platform_path_set_current_working_directory(String_View path);

inline static void
platform_path_set_current_working_directory(const String &path)
{
	platform_path_set_current_working_directory(view_from(path));
}

inline static void
platform_path_set_current_working_directory(const char *path)
{
	platform_path_set_current_working_directory(view_from(path));
}

/**
 * @brief Sets the current working directory to the process directory.
 */
CORE_API void
platform_set_current_directory();

CORE_API String
platform_path_get_executable_path(memory::Allocator *allocator = memory::heap_allocator());

CORE_API String
platform_path_get_current_module_path(memory::Allocator *allocator = memory::heap_allocator());

CORE_API String
platform_path_get_file_name(String_View path, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_path_get_file_name(const String &path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_get_file_name(view_from(path), allocator);
}

inline static String
platform_path_get_file_name(const char *path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_get_file_name(view_from(path), allocator);
}

/** On iOS, path may be an opaque core-document token returned by a Core document dialog. */
CORE_API String
platform_path_read_file(String_View path, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_path_read_file(const String &path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_read_file(view_from(path), allocator);
}

inline static String
platform_path_read_file(const char *path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_read_file(view_from(path), allocator);
}

/** On iOS, path may be an opaque core-document token returned by a Core document dialog. */
CORE_API U64
platform_path_write_file(String_View path, Memory_Block block);

inline static U64
platform_path_write_file(String_View path, String_View content)
{
	return platform_path_write_file(path, Memory_Block{(void *)content.data, content.count});
}

inline static U64
platform_path_write_file(String_View path, const String &content)
{
	return platform_path_write_file(path, view_from(content));
}

inline static U64
platform_path_write_file(String_View path, const char *content)
{
	return platform_path_write_file(path, view_from(content));
}

inline static U64
platform_path_write_file(const String &path, Memory_Block block)
{
	return platform_path_write_file(view_from(path), block);
}

inline static U64
platform_path_write_file(const char *path, Memory_Block block)
{
	return platform_path_write_file(view_from(path), block);
}

inline static U64
platform_path_write_file(const String &path, const String &content)
{
	return platform_path_write_file(view_from(path), view_from(content));
}

inline static U64
platform_path_write_file(const String &path, const char *content)
{
	return platform_path_write_file(view_from(path), view_from(content));
}

inline static U64
platform_path_write_file(const char *path, const String &content)
{
	return platform_path_write_file(view_from(path), view_from(content));
}

inline static U64
platform_path_write_file(const char *path, const char *content)
{
	return platform_path_write_file(view_from(path), view_from(content));
}

CORE_API bool
platform_path_copy_file(String_View from, String_View to);

inline static bool
platform_path_copy_file(const String &from, const String &to)
{
	return platform_path_copy_file(view_from(from), view_from(to));
}

inline static bool
platform_path_copy_file(const String &from, const char *to)
{
	return platform_path_copy_file(view_from(from), view_from(to));
}

inline static bool
platform_path_copy_file(const char *from, const String &to)
{
	return platform_path_copy_file(view_from(from), view_from(to));
}

inline static bool
platform_path_copy_file(const char *from, const char *to)
{
	return platform_path_copy_file(view_from(from), view_from(to));
}

CORE_API bool
platform_path_replace_file(String_View source, String_View destination);

inline static bool
platform_path_replace_file(const String &source, const String &destination)
{
	return platform_path_replace_file(view_from(source), view_from(destination));
}

inline static bool
platform_path_replace_file(const String &source, const char *destination)
{
	return platform_path_replace_file(view_from(source), view_from(destination));
}

inline static bool
platform_path_replace_file(const char *source, const String &destination)
{
	return platform_path_replace_file(view_from(source), view_from(destination));
}

inline static bool
platform_path_replace_file(const char *source, const char *destination)
{
	return platform_path_replace_file(view_from(source), view_from(destination));
}

CORE_API bool
platform_path_delete_file(String_View path);

inline static bool
platform_path_delete_file(const String &path)
{
	return platform_path_delete_file(view_from(path));
}

inline static bool
platform_path_delete_file(const char *path)
{
	return platform_path_delete_file(view_from(path));
}

// Deletes an empty directory by default; recursive deletion does not follow links.
CORE_API bool
platform_path_delete_directory(String_View path, bool recursive = false);

inline static bool
platform_path_delete_directory(const String &path, bool recursive = false)
{
	return platform_path_delete_directory(view_from(path), recursive);
}

inline static bool
platform_path_delete_directory(const char *path, bool recursive = false)
{
	return platform_path_delete_directory(view_from(path), recursive);
}

CORE_API Array<String>
platform_path_list_files(String_View directory, String_View extension_filter, memory::Allocator *allocator = memory::heap_allocator());

inline static Array<String>
platform_path_list_files(const String &directory, const String &extension_filter, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_list_files(view_from(directory), view_from(extension_filter), allocator);
}

inline static Array<String>
platform_path_list_files(const String &directory, const char *extension_filter, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_list_files(view_from(directory), view_from(extension_filter), allocator);
}

inline static Array<String>
platform_path_list_files(const char *directory, const String &extension_filter, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_list_files(view_from(directory), view_from(extension_filter), allocator);
}

inline static Array<String>
platform_path_list_files(const char *directory, const char *extension_filter, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_list_files(view_from(directory), view_from(extension_filter), allocator);
}

CORE_API Array<String>
platform_path_list_files_recursive(String_View directory, String_View extension_filter, View<const String_View> excluded_directories = {}, memory::Allocator *allocator = memory::heap_allocator());

inline static Array<String>
platform_path_list_files_recursive(const String &directory, const String &extension_filter, View<const String_View> excluded_directories = {}, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_list_files_recursive(view_from(directory), view_from(extension_filter), excluded_directories, allocator);
}

inline static Array<String>
platform_path_list_files_recursive(const String &directory, const char *extension_filter, View<const String_View> excluded_directories = {}, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_list_files_recursive(view_from(directory), view_from(extension_filter), excluded_directories, allocator);
}

inline static Array<String>
platform_path_list_files_recursive(const char *directory, const String &extension_filter, View<const String_View> excluded_directories = {}, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_list_files_recursive(view_from(directory), view_from(extension_filter), excluded_directories, allocator);
}

inline static Array<String>
platform_path_list_files_recursive(const char *directory, const char *extension_filter, View<const String_View> excluded_directories = {}, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_list_files_recursive(view_from(directory), view_from(extension_filter), excluded_directories, allocator);
}

CORE_API String
platform_path_create_file(String_View directory, String_View name, Platform_File_Permission permission, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_path_create_file(String_View directory, String_View name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_file(directory, name, PLATFORM_FILE_PERMISSION_DEFAULT, allocator);
}

inline static String
platform_path_create_file(const String &directory, const String &name, Platform_File_Permission permission, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_file(view_from(directory), view_from(name), permission, allocator);
}

inline static String
platform_path_create_file(const String &directory, const char *name, Platform_File_Permission permission, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_file(view_from(directory), view_from(name), permission, allocator);
}

inline static String
platform_path_create_file(const char *directory, const String &name, Platform_File_Permission permission, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_file(view_from(directory), view_from(name), permission, allocator);
}

inline static String
platform_path_create_file(const char *directory, const char *name, Platform_File_Permission permission, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_file(view_from(directory), view_from(name), permission, allocator);
}

inline static String
platform_path_create_file(const String &directory, const String &name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_file(view_from(directory), view_from(name), allocator);
}

inline static String
platform_path_create_file(const String &directory, const char *name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_file(view_from(directory), view_from(name), allocator);
}

inline static String
platform_path_create_file(const char *directory, const String &name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_file(view_from(directory), view_from(name), allocator);
}

inline static String
platform_path_create_file(const char *directory, const char *name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_file(view_from(directory), view_from(name), allocator);
}

CORE_API String
platform_path_create_directory(String_View directory, String_View name, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_path_create_directory(const String &directory, const String &name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_directory(view_from(directory), view_from(name), allocator);
}

inline static String
platform_path_create_directory(const String &directory, const char *name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_directory(view_from(directory), view_from(name), allocator);
}

inline static String
platform_path_create_directory(const char *directory, const String &name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_directory(view_from(directory), view_from(name), allocator);
}

inline static String
platform_path_create_directory(const char *directory, const char *name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_create_directory(view_from(directory), view_from(name), allocator);
}

CORE_API String
platform_path_rename(String_View path, String_View name, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_path_rename(const String &path, const String &name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_rename(view_from(path), view_from(name), allocator);
}

inline static String
platform_path_rename(const String &path, const char *name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_rename(view_from(path), view_from(name), allocator);
}

inline static String
platform_path_rename(const char *path, const String &name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_rename(view_from(path), view_from(name), allocator);
}

inline static String
platform_path_rename(const char *path, const char *name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_rename(view_from(path), view_from(name), allocator);
}

CORE_API String
platform_path_move(String_View path, String_View directory, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_path_move(const String &path, const String &directory, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_move(view_from(path), view_from(directory), allocator);
}

inline static String
platform_path_move(const String &path, const char *directory, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_move(view_from(path), view_from(directory), allocator);
}

inline static String
platform_path_move(const char *path, const String &directory, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_move(view_from(path), view_from(directory), allocator);
}

inline static String
platform_path_move(const char *path, const char *directory, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_path_move(view_from(path), view_from(directory), allocator);
}

// ============================================================
// Environment
// ============================================================

/**
 * @return a caller-owned string using the supplied allocator, or an empty string when the variable does not exist.
 */
CORE_API String
platform_environment_variable_get(const String &name, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_environment_variable_get(const char *name, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_environment_variable_get(string_literal(name), allocator);
}

// ============================================================
// Processes
// ============================================================

struct Platform_Process_Result
{
	U32 error;
	U32 exit_code;
	I32 signal;
	String output;
};

//
// Runs a program without a shell and waits for it to finish. Arguments exclude
// the program name. The child inherits the environment and directory.
// platform_process_run inherits the standard streams.
// error reports a platform launch, capture or wait error. signal reports POSIX
// signal termination. exit_code is meaningful when both are zero.
//
CORE_API Platform_Process_Result
platform_process_run(String_View program, View<const String_View> arguments = {});

//
// Runs noninteractively with stdin disconnected. Captures stdout and stderr
// together. Release the returned output with string_deinit even on failure.
//
CORE_API Platform_Process_Result
platform_process_run_capture(String_View program, View<const String_View> arguments = {}, memory::Allocator *output_allocator = memory::heap_allocator());

// ============================================================
// Resources
// ============================================================

// Returned resource strings and arrays use the supplied allocator and are caller-owned.
// Arrays of strings require deinitializing each string and then the array.
CORE_API String
platform_resource_read(const String &path, memory::Allocator *allocator = memory::heap_allocator());

inline static String
platform_resource_read(const char *path, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_resource_read(string_literal(path), allocator);
}

CORE_API Array<String>
platform_resource_list_files(const String &directory, const String &extension_filter, memory::Allocator *allocator = memory::heap_allocator());

inline static Array<String>
platform_resource_list_files(const String &directory, const char *extension_filter, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_resource_list_files(directory, string_literal(extension_filter), allocator);
}

inline static Array<String>
platform_resource_list_files(const char *directory, const String &extension_filter, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_resource_list_files(string_literal(directory), extension_filter, allocator);
}

inline static Array<String>
platform_resource_list_files(const char *directory, const char *extension_filter, memory::Allocator *allocator = memory::heap_allocator())
{
	return platform_resource_list_files(string_literal(directory), string_literal(extension_filter), allocator);
}

// ============================================================
// Hot-Reload API
// ============================================================

typedef enum PLATFORM_API_STATE
{
	PLATFORM_API_STATE_INIT,
	PLATFORM_API_STATE_DEINIT,
	PLATFORM_API_STATE_LOAD
} PLATFORM_API_STATE;

typedef void * (*platform_api_proc)(void *api, PLATFORM_API_STATE state);

typedef struct Platform_Api
{
	char filepath[4096];
	void *handle;
	void *api;
	I64 last_write_time;
} Platform_Api;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initializes an owned hot-reload API instance.
 * Release it with platform_api_deinit.
 */
CORE_API Platform_Api
platform_api_init(const char *filepath);

CORE_API void
platform_api_deinit(Platform_Api *self);

CORE_API void *
platform_api_load(Platform_Api *self);

#ifdef __cplusplus
}
#endif

// ============================================================
// Input
// ============================================================

typedef enum PLATFORM_KEY
{
	// Mouse.
	PLATFORM_KEY_MOUSE_LEFT,
	PLATFORM_KEY_MOUSE_MIDDLE,
	PLATFORM_KEY_MOUSE_RIGHT,
	PLATFORM_KEY_MOUSE_WHEEL_UP,
	PLATFORM_KEY_MOUSE_WHEEL_DOWN,
	// Keyboard.
	PLATFORM_KEY_A,
	PLATFORM_KEY_B,
	PLATFORM_KEY_C,
	PLATFORM_KEY_D,
	PLATFORM_KEY_E,
	PLATFORM_KEY_F,
	PLATFORM_KEY_G,
	PLATFORM_KEY_H,
	PLATFORM_KEY_I,
	PLATFORM_KEY_J,
	PLATFORM_KEY_K,
	PLATFORM_KEY_L,
	PLATFORM_KEY_M,
	PLATFORM_KEY_N,
	PLATFORM_KEY_O,
	PLATFORM_KEY_P,
	PLATFORM_KEY_Q,
	PLATFORM_KEY_R,
	PLATFORM_KEY_S,
	PLATFORM_KEY_T,
	PLATFORM_KEY_U,
	PLATFORM_KEY_V,
	PLATFORM_KEY_W,
	PLATFORM_KEY_X,
	PLATFORM_KEY_Y,
	PLATFORM_KEY_Z,
	PLATFORM_KEY_NUM_0,
	PLATFORM_KEY_NUM_1,
	PLATFORM_KEY_NUM_2,
	PLATFORM_KEY_NUM_3,
	PLATFORM_KEY_NUM_4,
	PLATFORM_KEY_NUM_5,
	PLATFORM_KEY_NUM_6,
	PLATFORM_KEY_NUM_7,
	PLATFORM_KEY_NUM_8,
	PLATFORM_KEY_NUM_9,
	PLATFORM_KEY_NUMPAD_0,
	PLATFORM_KEY_NUMPAD_1,
	PLATFORM_KEY_NUMPAD_2,
	PLATFORM_KEY_NUMPAD_3,
	PLATFORM_KEY_NUMPAD_4,
	PLATFORM_KEY_NUMPAD_5,
	PLATFORM_KEY_NUMPAD_6,
	PLATFORM_KEY_NUMPAD_7,
	PLATFORM_KEY_NUMPAD_8,
	PLATFORM_KEY_NUMPAD_9,
	PLATFORM_KEY_F1,
	PLATFORM_KEY_F2,
	PLATFORM_KEY_F3,
	PLATFORM_KEY_F4,
	PLATFORM_KEY_F5,
	PLATFORM_KEY_F6,
	PLATFORM_KEY_F7,
	PLATFORM_KEY_F8,
	PLATFORM_KEY_F9,
	PLATFORM_KEY_F10,
	PLATFORM_KEY_F11,
	PLATFORM_KEY_F12,
	PLATFORM_KEY_ARROW_UP,
	PLATFORM_KEY_ARROW_DOWN,
	PLATFORM_KEY_ARROW_LEFT,
	PLATFORM_KEY_ARROW_RIGHT,
	PLATFORM_KEY_SHIFT_LEFT,
	PLATFORM_KEY_SHIFT_RIGHT,
	PLATFORM_KEY_CONTROL_LEFT,
	PLATFORM_KEY_CONTROL_RIGHT,
	PLATFORM_KEY_ALT_LEFT,
	PLATFORM_KEY_ALT_RIGHT,
	PLATFORM_KEY_BACKSPACE,
	PLATFORM_KEY_TAB,
	PLATFORM_KEY_ENTER,
	PLATFORM_KEY_ESCAPE,
	PLATFORM_KEY_DELETE,
	PLATFORM_KEY_INSERT,
	PLATFORM_KEY_HOME,
	PLATFORM_KEY_END,
	PLATFORM_KEY_PAGE_UP,
	PLATFORM_KEY_PAGE_DOWN,
	PLATFORM_KEY_SLASH,
	PLATFORM_KEY_BACKSLASH,
	PLATFORM_KEY_BRACKET_LEFT,
	PLATFORM_KEY_BRACKET_RIGHT,
	PLATFORM_KEY_BACKQUOTE,
	PLATFORM_KEY_PERIOD,
	PLATFORM_KEY_MINUS,
	PLATFORM_KEY_EQUAL,
	PLATFORM_KEY_COMMA,
	PLATFORM_KEY_SEMICOLON,
	PLATFORM_KEY_SPACE,
	PLATFORM_KEY_COUNT
} PLATFORM_KEY;

typedef struct Platform_Key_State
{
	bool pressed;  // Once we press.
	bool released; // Once we release.
	bool down;

	I32 press_count;
	I32 release_count;
} Platform_Key_State;

#define PLATFORM_TOUCH_MAX_COUNT 10

typedef struct Platform_Touch_State
{
	I32 id;
	I32 x, y;
	I32 dx, dy;
	bool pressed;
	bool released;
	bool down;
} Platform_Touch_State;

typedef enum Platform_Text_Input_Event_Type
{
	PLATFORM_TEXT_INPUT_EVENT_COMMIT,
	PLATFORM_TEXT_INPUT_EVENT_COMPOSE,
	PLATFORM_TEXT_INPUT_EVENT_COMPOSE_END,
	PLATFORM_TEXT_INPUT_EVENT_COMPOSE_REGION,
	PLATFORM_TEXT_INPUT_EVENT_DELETE_SURROUNDING,
	PLATFORM_TEXT_INPUT_EVENT_SELECTION,
	PLATFORM_TEXT_INPUT_EVENT_ACTION
} Platform_Text_Input_Event_Type;

typedef enum Platform_Text_Input_Action
{
	PLATFORM_TEXT_INPUT_ACTION_NONE,
	PLATFORM_TEXT_INPUT_ACTION_DONE,
	PLATFORM_TEXT_INPUT_ACTION_GO,
	PLATFORM_TEXT_INPUT_ACTION_SEARCH,
	PLATFORM_TEXT_INPUT_ACTION_SEND,
	PLATFORM_TEXT_INPUT_ACTION_NEXT,
	PLATFORM_TEXT_INPUT_ACTION_PREVIOUS
} Platform_Text_Input_Action;

typedef enum Platform_Text_Input_Flag
{
	PLATFORM_TEXT_INPUT_FLAG_MULTILINE      = 1 << 0,
	PLATFORM_TEXT_INPUT_FLAG_PASSWORD       = 1 << 1,
	PLATFORM_TEXT_INPUT_FLAG_NUMBER         = 1 << 2,
	PLATFORM_TEXT_INPUT_FLAG_DECIMAL        = 1 << 3,
	PLATFORM_TEXT_INPUT_FLAG_SIGNED         = 1 << 4,
	PLATFORM_TEXT_INPUT_FLAG_EMAIL          = 1 << 5,
	PLATFORM_TEXT_INPUT_FLAG_URI            = 1 << 6,
	PLATFORM_TEXT_INPUT_FLAG_NO_SUGGESTIONS = 1 << 7
} Platform_Text_Input_Flag;

typedef struct Platform_Text_Input_Event
{
	Platform_Text_Input_Event_Type type;
	Platform_Text_Input_Action action;
	String text;
	I32 delete_before;
	I32 delete_after;
	U32 selection_start;
	U32 selection_end;
	U32 composing_start;
	U32 composing_end;
} Platform_Text_Input_Event;

typedef struct Platform_Text_Input_Desc
{
	I32 x, y;
	U32 width, height;
	U32 flags;
	Platform_Text_Input_Action action;
	String text;
	U32 selection_start;
	U32 selection_end;
	U32 composing_start;
	U32 composing_end;
	bool enabled;
} Platform_Text_Input_Desc;

typedef struct Platform_Input
{
	I32 mouse_x, mouse_y;
	I32 mouse_dx, mouse_dy;
	F32 mouse_wheel;
	Platform_Key_State keys[PLATFORM_KEY_COUNT];
	Platform_Touch_State touches[PLATFORM_TOUCH_MAX_COUNT];
	Array<Platform_Text_Input_Event> text_input_events;
} Platform_Input;

// ============================================================
// Window
// ============================================================

typedef enum Platform_Window_Orientation
{
	PLATFORM_WINDOW_ORIENTATION_UNKNOWN,
	PLATFORM_WINDOW_ORIENTATION_PORTRAIT,
	PLATFORM_WINDOW_ORIENTATION_LANDSCAPE
} Platform_Window_Orientation;

typedef struct Platform_Window_Rect
{
	I32 x, y;
	U32 width, height;
} Platform_Window_Rect;

typedef struct Platform_Window_Insets
{
	U32 left, top, right, bottom;
} Platform_Window_Insets;

typedef struct Platform_Window_Metrics
{
	Platform_Window_Rect content_rect;
	Platform_Window_Insets safe_area;
	F32 density_scale;
	F32 dpi_x, dpi_y;
	Platform_Window_Orientation orientation;
} Platform_Window_Metrics;

typedef enum Platform_Window_Presentation_Flag
{
	PLATFORM_WINDOW_PRESENTATION_FLAG_FULLSCREEN     = 1 << 0,
	PLATFORM_WINDOW_PRESENTATION_FLAG_IMMERSIVE      = 1 << 1,
	PLATFORM_WINDOW_PRESENTATION_FLAG_KEEP_SCREEN_ON = 1 << 2,
	PLATFORM_WINDOW_PRESENTATION_FLAG_EDGE_TO_EDGE   = 1 << 3
} Platform_Window_Presentation_Flag;

typedef enum Platform_Window_Orientation_Policy
{
	PLATFORM_WINDOW_ORIENTATION_POLICY_SYSTEM,
	PLATFORM_WINDOW_ORIENTATION_POLICY_PORTRAIT,
	PLATFORM_WINDOW_ORIENTATION_POLICY_LANDSCAPE,
	PLATFORM_WINDOW_ORIENTATION_POLICY_SENSOR,
	PLATFORM_WINDOW_ORIENTATION_POLICY_SENSOR_PORTRAIT,
	PLATFORM_WINDOW_ORIENTATION_POLICY_SENSOR_LANDSCAPE
} Platform_Window_Orientation_Policy;

typedef struct Platform_Window_Presentation_Desc
{
	U32 flags;
	Platform_Window_Orientation_Policy orientation_policy;
} Platform_Window_Presentation_Desc;

/**
 * @brief Initial window size and title request.
 * The title is borrowed for the duration of platform_window_init.
 * Android and iOS accept the same descriptor but derive their native size and displayed title from the platform host.
 */
typedef struct Platform_Window_Desc
{
	U32 width;
	U32 height;
	const char *title;
} Platform_Window_Desc;

typedef struct Platform_Window
{
	struct Platform_Window_Context *ctx;
	U32 width, height;
	Platform_Window_Metrics metrics;
	Platform_Window_Presentation_Desc presentation;
	Platform_Input input;
	Platform_Text_Input_Desc text_input;
	bool close_requested; // Window should stop running.
	bool focused;         // Window is the active input target when the platform can report it.
	bool started;         // Window/app is in the started/visible lifecycle; true on desktop.
	bool paused;          // App/window is paused by the platform; false on desktop.
	bool low_memory;      // Transient platform memory pressure signal for this poll.
	bool save_state_requested; // Transient platform request to persist app state for this poll.
	bool surface_valid;   // Native render surface exists.
	bool surface_changed; // Native render surface or size changed since the previous poll.
} Platform_Window;

typedef struct Platform_Window_Native_Handles
{
	void *window;
	void *context;
} Platform_Window_Native_Handles;

#if defined(PLATFORM_ANDROID) || defined(PLATFORM_IOS)
/**
 * @brief Result of binding native mobile host objects to a Platform_Window.
 */
enum PLATFORM_WINDOW_NATIVE_CONNECT_RESULT
{
	PLATFORM_WINDOW_NATIVE_CONNECT_RESULT_FAILED,
	PLATFORM_WINDOW_NATIVE_CONNECT_RESULT_CONNECTED,
	PLATFORM_WINDOW_NATIVE_CONNECT_RESULT_RECONNECTED
};

/**
 * @brief Binds native mobile host objects to an initialized Platform_Window.
 * Android passes ANativeActivity as context and an optional ANativeWindow.
 * iOS passes UIWindowScene as context and its UIWindow without a root view controller as native_window;
 * Core installs and manages the root view controller and view while connected.
 * iOS connection, presentation, polling, and deinitialization must run on the main thread.
 * Core borrows the native objects until disconnection or platform_window_deinit.
 */
extern "C" CORE_API PLATFORM_WINDOW_NATIVE_CONNECT_RESULT
platform_window_native_connect(Platform_Window *window, void *context, void *native_window);
#endif

/**
 * @return an owned window that must be released with platform_window_deinit.
 */
CORE_API Platform_Window
platform_window_init(Platform_Window_Desc desc);

CORE_API void
platform_window_deinit(Platform_Window *self);

/**
 * @brief Poll events from the supplied platform window.
 * @param self a pointer to the platform window to poll.
 * Updates Platform_Window input, size, close, focus, lifecycle, memory pressure, state-save, and surface fields.
 * @return 'false' when window is closed.
 */
CORE_API bool
platform_window_poll(Platform_Window *self);

/**
 * @brief Gets native handles for the supplied platform window.
 * Returned handles are borrowed and should not be cached across frames.
 */
CORE_API Platform_Window_Native_Handles
platform_window_get_native_handles(Platform_Window *self);

CORE_API void
platform_window_set_title(Platform_Window *self, const char *title);

CORE_API void
platform_window_close(Platform_Window *self);

CORE_API void
platform_window_presentation_set(Platform_Window &window, const Platform_Window_Presentation_Desc &desc);

CORE_API void
platform_window_text_input_set(Platform_Window &window, const Platform_Text_Input_Desc &desc);

// ============================================================
// Dialogs
// ============================================================

/**
 * @brief Opens a file dialog.
 * @param window the platform window presenting the dialog.
 * @param filters a pair of null-terminated strings, that specify what to filter in the file dialog; for example, if you want to filter by models you can use "Models (*.obj)\0*.obj\0".
 * @return the caller-owned selected path, or an empty string on cancel, failure, or unsupported platforms.
 * On Android, this may be a content URI usable with Core file APIs. On iOS, this is a document token usable with Core file APIs.
 * On iOS, call this synchronous API from a non-main engine thread so UIKit remains available to present the picker.
 */
CORE_API String
platform_file_dialog_open(Platform_Window &window, const char *filters, memory::Allocator *allocator = memory::heap_allocator());

/**
 * @brief Saves data to a destination selected by the user.
 * @param window the platform window presenting the dialog.
 * @param suggested_name the editable filename initially shown in the dialog.
 * @param data bytes borrowed until the synchronous call returns.
 * @param filters a pair of null-terminated strings, that specify what to filter in the file dialog; for example, if you want to filter by models you can use "Models (*.obj)\0*.obj\0".
 * @return true when the complete data was saved, or false on cancel or failure.
 * On iOS, call this synchronous API from a non-main engine thread so UIKit remains available to present the picker.
 */
CORE_API bool
platform_file_dialog_save(Platform_Window &window, const String &suggested_name, View<const U8> data, const char *filters);

inline static bool
platform_file_dialog_save(Platform_Window &window, const char *suggested_name, View<const U8> data, const char *filters)
{
	return platform_file_dialog_save(window, string_literal(suggested_name), data, filters);
}

/**
 * @brief Opens a directory dialog.
 * @param window the platform window presenting the dialog.
 * @return the caller-owned selected directory path, or an empty string on cancel, failure, or unsupported platforms.
 * On Android, this may be a tree content URI usable with Core file APIs. On iOS, this is a directory document token usable with Core file APIs.
 * On iOS, call this synchronous API from a non-main engine thread so UIKit remains available to present the picker.
 */
CORE_API String
platform_directory_dialog_open(Platform_Window &window, memory::Allocator *allocator = memory::heap_allocator());

// ============================================================
// Clipboard
// ============================================================

#define PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8 "text/plain;charset=utf-8"
#define PLATFORM_CLIPBOARD_MEDIA_TYPE_IMAGE_PNG "image/png"
#define PLATFORM_CLIPBOARD_MEDIA_TYPE_BINARY "application/octet-stream"

typedef struct Platform_Clipboard_Item_Desc
{
	String media_type;
	View<const U8> data;
} Platform_Clipboard_Item_Desc;

/**
 * @return a caller-owned array whose strings and storage use the supplied allocator.
 */
CORE_API Array<String>
platform_window_clipboard_query_media_types(Platform_Window &window, memory::Allocator *allocator = memory::heap_allocator());

/**
 * @brief Replaces caller-owned data with the requested clipboard bytes.
 */
CORE_API bool
platform_window_clipboard_item_read(Platform_Window &window, const String &media_type, Array<U8> &data);

/**
 * The item descriptors, media types, and data are borrowed until the synchronous call returns.
 */
CORE_API bool
platform_window_clipboard_item_write(Platform_Window &window, const Platform_Clipboard_Item_Desc *items, U32 item_count);

// ============================================================
// Virtual Memory
// ============================================================

CORE_API U64
platform_virtual_memory_get_page_size();

CORE_API U64
platform_virtual_memory_page_align(U64 size);

/**
 * @return an owned reservation that must be released with platform_virtual_memory_release.
 */
CORE_API Memory_Block
platform_virtual_memory_reserve(U64 size);

CORE_API bool
platform_virtual_memory_commit(Memory_Block block);

CORE_API bool
platform_virtual_memory_decommit(Memory_Block block);

CORE_API void
platform_virtual_memory_release(Memory_Block block);

// ============================================================
// Secure Random
// ============================================================

CORE_API bool
platform_cryptography_random_bytes(Memory_Block block);

// ============================================================
// System Information
// ============================================================

CORE_API U32
platform_get_logical_processor_count();

// ============================================================
// Threads
// ============================================================

struct Platform_Thread;

using Platform_Thread_Function = void (*)(void *);

struct Platform_Thread_Desc
{
	Platform_Thread_Function function;
	void *data;
	const char *name;
	U64 stack_size;
};

/**
 * @return an owned thread that must be released with platform_thread_deinit, which joins it if needed.
 * The optional name is copied during initialization; data remains caller-owned.
 * stack_size is in bytes; zero uses the platform default. A nonzero size must
 * satisfy the platform minimum and be a multiple of the page size.
 */
CORE_API Platform_Thread *
platform_thread_init(Platform_Thread_Desc desc);

CORE_API void
platform_thread_deinit(Platform_Thread *self);

CORE_API void
platform_thread_join(Platform_Thread *self);

CORE_API void
platform_thread_sleep(U32 milliseconds);

CORE_API void
platform_thread_set_current_name(const char *name);

inline static void
destroy(Platform_Thread *self)
{
	platform_thread_deinit(self);
}

// ============================================================
// Synchronization
// ============================================================

// Synchronization init functions return owned objects released by their matching deinit or destroy function.
struct Platform_Mutex;

CORE_API Platform_Mutex *
platform_mutex_init();

CORE_API void
platform_mutex_deinit(Platform_Mutex *self);

CORE_API void
platform_mutex_lock(Platform_Mutex *self);

CORE_API void
platform_mutex_unlock(Platform_Mutex *self);

inline static void
destroy(Platform_Mutex *self)
{
	platform_mutex_deinit(self);
}

// The owning thread may lock again; every lock needs a matching unlock.
struct Platform_Recursive_Mutex;

CORE_API Platform_Recursive_Mutex *
platform_recursive_mutex_init();

CORE_API void
platform_recursive_mutex_deinit(Platform_Recursive_Mutex *self);

CORE_API void
platform_recursive_mutex_lock(Platform_Recursive_Mutex *self);

CORE_API void
platform_recursive_mutex_unlock(Platform_Recursive_Mutex *self);

inline static void
destroy(Platform_Recursive_Mutex *self)
{
	platform_recursive_mutex_deinit(self);
}

struct Platform_Condition_Variable;

CORE_API Platform_Condition_Variable *
platform_condition_variable_init();

CORE_API void
platform_condition_variable_deinit(Platform_Condition_Variable *self);

CORE_API void
platform_condition_variable_wait(Platform_Condition_Variable *self, Platform_Mutex *mutex);

CORE_API bool
platform_condition_variable_wait(Platform_Condition_Variable *self, Platform_Mutex *mutex, U32 milliseconds);

CORE_API void
platform_condition_variable_signal(Platform_Condition_Variable *self);

CORE_API void
platform_condition_variable_broadcast(Platform_Condition_Variable *self);

inline static void
destroy(Platform_Condition_Variable *self)
{
	platform_condition_variable_deinit(self);
}

struct Platform_Semaphore;

CORE_API Platform_Semaphore *
platform_semaphore_init(U32 initial_count = 0);

CORE_API void
platform_semaphore_deinit(Platform_Semaphore *self);

CORE_API void
platform_semaphore_wait(Platform_Semaphore *self);

CORE_API void
platform_semaphore_signal(Platform_Semaphore *self, U32 count = 1);

inline static void
destroy(Platform_Semaphore *self)
{
	platform_semaphore_deinit(self);
}

// ============================================================
// Timing
// ============================================================

CORE_API U64
platform_query_microseconds(void);

// ============================================================
// Callstacks
// ============================================================

#define PLATFORM_CALLSTACK_SYMBOL_LENGTH 256
#define PLATFORM_CALLSTACK_FILE_LENGTH   512

typedef struct Platform_Callstack_Frame
{
	void *address;
	char symbol[PLATFORM_CALLSTACK_SYMBOL_LENGTH];
	char file[PLATFORM_CALLSTACK_FILE_LENGTH];
	U32 line;
	bool symbol_found;
	bool line_found;
} Platform_Callstack_Frame;

CORE_API U32
platform_callstack_capture(void **callstack, U32 frame_count);

CORE_API void
platform_callstack_resolve(void **callstack, Platform_Callstack_Frame *frames, U32 frame_count);