#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "core/platform/platform.h"

#include "core/validate.h"
#include "core/atomic.h"
#include "core/defer.h"
#include "core/formatter.h"
#include "core/math/u64.h"
#include "core/memory/allocator.h"

#include <stdio.h>
#include <errno.h>
#include <spawn.h>
#include <sys/wait.h>
#include <poll.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <execinfo.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/select.h>
#include <X11/Xlib-xcb.h>
#include <X11/keysym.h>
#include <X11/XKBlib.h>
#include <pthread.h>
#include <signal.h>
#include <dirent.h>
#include <dbus/dbus.h>

static char current_executable_directory[PATH_MAX] = {};

inline static Platform_Window_Orientation
_platform_linux_window_orientation(U32 width, U32 height)
{
	if (width == 0 || height == 0)
		return PLATFORM_WINDOW_ORIENTATION_UNKNOWN;
	return width >= height ? PLATFORM_WINDOW_ORIENTATION_LANDSCAPE : PLATFORM_WINDOW_ORIENTATION_PORTRAIT;
}

inline static Platform_Window_Metrics
_platform_linux_window_metrics(Display *display, U32 width, U32 height)
{
	F32 dpi_x = 96.0f;
	F32 dpi_y = 96.0f;
	I32 screen = DefaultScreen(display);
	I32 screen_width = DisplayWidth(display, screen);
	I32 screen_height = DisplayHeight(display, screen);
	I32 screen_width_mm = DisplayWidthMM(display, screen);
	I32 screen_height_mm = DisplayHeightMM(display, screen);
	if (screen_width_mm > 0)
		dpi_x = (F32)screen_width * 25.4f / (F32)screen_width_mm;
	if (screen_height_mm > 0)
		dpi_y = (F32)screen_height * 25.4f / (F32)screen_height_mm;

	return Platform_Window_Metrics {
		.content_rect = Platform_Window_Rect { .x = 0, .y = 0, .width = width, .height = height },
		.safe_area = {},
		.density_scale = dpi_x / 96.0f,
		.dpi_x = dpi_x,
		.dpi_y = dpi_y,
		.orientation = _platform_linux_window_orientation(width, height)
	};
}

inline static PLATFORM_KEY
_platform_key_from_xcb_button(xcb_button_t button)
{
	switch (button)
	{
		case XCB_BUTTON_INDEX_1: return PLATFORM_KEY_MOUSE_LEFT;
		case XCB_BUTTON_INDEX_2: return PLATFORM_KEY_MOUSE_MIDDLE;
		case XCB_BUTTON_INDEX_3: return PLATFORM_KEY_MOUSE_RIGHT;
		case XCB_BUTTON_INDEX_4: return PLATFORM_KEY_MOUSE_WHEEL_UP;
		case XCB_BUTTON_INDEX_5: return PLATFORM_KEY_MOUSE_WHEEL_DOWN;
	}
	return PLATFORM_KEY_COUNT;
}

inline static xcb_atom_t
_platform_linux_intern_atom(xcb_connection_t *connection, const char *name)
{
	xcb_intern_atom_cookie_t cookie = ::xcb_intern_atom(connection, 0, ::strlen(name), name);
	xcb_intern_atom_reply_t *reply = ::xcb_intern_atom_reply(connection, cookie, nullptr);
	if (reply == nullptr)
		return XCB_ATOM_NONE;
	DEFER(::free(reply););
	return reply->atom;
}

inline static PLATFORM_KEY
_platform_key_from_key_sym(KeySym key)
{
	switch (key)
	{
		case XK_a:            return PLATFORM_KEY_A;
		case XK_b:            return PLATFORM_KEY_B;
		case XK_c:            return PLATFORM_KEY_C;
		case XK_d:            return PLATFORM_KEY_D;
		case XK_e:            return PLATFORM_KEY_E;
		case XK_f:            return PLATFORM_KEY_F;
		case XK_g:            return PLATFORM_KEY_G;
		case XK_h:            return PLATFORM_KEY_H;
		case XK_i:            return PLATFORM_KEY_I;
		case XK_j:            return PLATFORM_KEY_J;
		case XK_k:            return PLATFORM_KEY_K;
		case XK_l:            return PLATFORM_KEY_L;
		case XK_m:            return PLATFORM_KEY_M;
		case XK_n:            return PLATFORM_KEY_N;
		case XK_o:            return PLATFORM_KEY_O;
		case XK_p:            return PLATFORM_KEY_P;
		case XK_q:            return PLATFORM_KEY_Q;
		case XK_r:            return PLATFORM_KEY_R;
		case XK_s:            return PLATFORM_KEY_S;
		case XK_t:            return PLATFORM_KEY_T;
		case XK_u:            return PLATFORM_KEY_U;
		case XK_v:            return PLATFORM_KEY_V;
		case XK_w:            return PLATFORM_KEY_W;
		case XK_x:            return PLATFORM_KEY_X;
		case XK_y:            return PLATFORM_KEY_Y;
		case XK_z:            return PLATFORM_KEY_Z;
		case XK_0:            return PLATFORM_KEY_NUM_0;
		case XK_1:            return PLATFORM_KEY_NUM_1;
		case XK_2:            return PLATFORM_KEY_NUM_2;
		case XK_3:            return PLATFORM_KEY_NUM_3;
		case XK_4:            return PLATFORM_KEY_NUM_4;
		case XK_5:            return PLATFORM_KEY_NUM_5;
		case XK_6:            return PLATFORM_KEY_NUM_6;
		case XK_7:            return PLATFORM_KEY_NUM_7;
		case XK_8:            return PLATFORM_KEY_NUM_8;
		case XK_9:            return PLATFORM_KEY_NUM_9;
		case XK_KP_0:         return PLATFORM_KEY_NUMPAD_0;
		case XK_KP_1:         return PLATFORM_KEY_NUMPAD_1;
		case XK_KP_2:         return PLATFORM_KEY_NUMPAD_2;
		case XK_KP_3:         return PLATFORM_KEY_NUMPAD_3;
		case XK_KP_4:         return PLATFORM_KEY_NUMPAD_4;
		case XK_KP_5:         return PLATFORM_KEY_NUMPAD_5;
		case XK_KP_6:         return PLATFORM_KEY_NUMPAD_6;
		case XK_KP_7:         return PLATFORM_KEY_NUMPAD_7;
		case XK_KP_8:         return PLATFORM_KEY_NUMPAD_8;
		case XK_KP_9:         return PLATFORM_KEY_NUMPAD_9;
		case XK_F1:           return PLATFORM_KEY_F1;
		case XK_F2:           return PLATFORM_KEY_F2;
		case XK_F3:           return PLATFORM_KEY_F3;
		case XK_F4:           return PLATFORM_KEY_F4;
		case XK_F5:           return PLATFORM_KEY_F5;
		case XK_F6:           return PLATFORM_KEY_F6;
		case XK_F7:           return PLATFORM_KEY_F7;
		case XK_F8:           return PLATFORM_KEY_F8;
		case XK_F9:           return PLATFORM_KEY_F9;
		case XK_F10:          return PLATFORM_KEY_F10;
		case XK_F11:          return PLATFORM_KEY_F11;
		case XK_F12:          return PLATFORM_KEY_F12;
		case XK_Up:           return PLATFORM_KEY_ARROW_UP;
		case XK_Down:         return PLATFORM_KEY_ARROW_DOWN;
		case XK_Left:         return PLATFORM_KEY_ARROW_LEFT;
		case XK_Right:        return PLATFORM_KEY_ARROW_RIGHT;
		case XK_Shift_L:      return PLATFORM_KEY_SHIFT_LEFT;
		case XK_Shift_R:      return PLATFORM_KEY_SHIFT_RIGHT;
		case XK_Control_L:    return PLATFORM_KEY_CONTROL_LEFT;
		case XK_Control_R:    return PLATFORM_KEY_CONTROL_RIGHT;
		case XK_Alt_L:        return PLATFORM_KEY_ALT_LEFT;
		case XK_Alt_R:        return PLATFORM_KEY_ALT_RIGHT;
		case XK_BackSpace:    return PLATFORM_KEY_BACKSPACE;
		case XK_Tab:          return PLATFORM_KEY_TAB;
		case XK_Return:       return PLATFORM_KEY_ENTER;
		case XK_Escape:       return PLATFORM_KEY_ESCAPE;
		case XK_Delete:       return PLATFORM_KEY_DELETE;
		case XK_Insert:       return PLATFORM_KEY_INSERT;
		case XK_Home:         return PLATFORM_KEY_HOME;
		case XK_End:          return PLATFORM_KEY_END;
		case XK_Page_Up:      return PLATFORM_KEY_PAGE_UP;
		case XK_Page_Down:    return PLATFORM_KEY_PAGE_DOWN;
		case XK_slash:        return PLATFORM_KEY_SLASH;
		case XK_backslash:    return PLATFORM_KEY_BACKSLASH;
		case XK_bracketleft:  return PLATFORM_KEY_BRACKET_LEFT;
		case XK_bracketright: return PLATFORM_KEY_BRACKET_RIGHT;
		case XK_grave:        return PLATFORM_KEY_BACKQUOTE;
		case XK_period:       return PLATFORM_KEY_PERIOD;
		case XK_minus:        return PLATFORM_KEY_MINUS;
		case XK_equal:        return PLATFORM_KEY_EQUAL;
		case XK_comma:        return PLATFORM_KEY_COMMA;
		case XK_semicolon:    return PLATFORM_KEY_SEMICOLON;
		case XK_space:        return PLATFORM_KEY_SPACE;
	}
	return PLATFORM_KEY_COUNT;
}

inline static void
_platform_linux_text_input_events_reset(Platform_Input &input)
{
	for (U64 i = 0; i < input.text_input_events.count; ++i)
	{
		string_deinit(input.text_input_events[i].text);
		input.text_input_events[i] = {};
	}
	input.text_input_events.count = 0;
}

struct Platform_Linux_Clipboard_Item
{
	String media_type;
	Array<U8> data;
	xcb_atom_t atom;
};

inline static bool
_platform_clipboard_media_type_is_text(const String &media_type)
{
	return media_type == PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8 || media_type == "text/plain";
}

inline static bool
_platform_clipboard_media_type_exists(const Array<String> &media_types, const String &media_type)
{
	for (U64 i = 0; i < media_types.count; ++i)
		if (media_types[i] == media_type)
			return true;
	return false;
}

inline static bool
_platform_linux_copy_file_data(I32 source, I32 destination)
{
	constexpr U64 BUFFER_SIZE = 8 * 1024;
	char buffer[BUFFER_SIZE];
	while (true)
	{
		I64 bytes_read = ::read(source, buffer, sizeof(buffer));
		if (bytes_read == 0)
			return true;
		if (bytes_read < 0)
			return false;

		if (::write(destination, buffer, (U64)bytes_read) != bytes_read)
			return false;
	}
}

inline static String
_platform_linux_path_string(String_View path)
{
	// An embedded null would make the OS use only the prefix of the path.
	if (string_find_first_of(path, '\0') != U64_MAX)
		return {};

	return string_from(path, memory::temp_allocator());
}

inline static bool
_platform_linux_path_stat(String_View path, struct stat *path_stat)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_linux_path_string(path);
	return path_string.data != nullptr && ::stat(path_string.data, path_stat) == 0;
}

inline static bool
_platform_linux_extension_matches(String_View file_name, String_View extension_filter)
{
	if (extension_filter.count == 0)
		return true;

	U64 extension_position = string_find_last_of(file_name, '.');
	if (extension_position == U64(-1))
		return false;

	return view_from(file_name.data + extension_position + 1, file_name.count - extension_position - 1) == extension_filter;
}

inline static String
_platform_linux_path_join(String_View directory, String_View name, memory::Allocator *allocator)
{
	if (directory.count == 0 || name.count == 0)
		return string_init(allocator);

	String result = string_with_capacity(directory.count + name.count + 2, allocator);
	string_append(result, directory);
	if (result[result.count - 1] != '/' && result[result.count - 1] != '\\')
		string_append(result, '/');
	string_append(result, name);
	string_replace(result, '\\', '/');
	return result;
}

inline static String
_platform_linux_path_parent(String_View path, memory::Allocator *allocator)
{
	String result = string_from(path, allocator);
	string_replace(result, '\\', '/');

	U64 slash = string_find_last_of(result, '/');
	if (slash == U64_MAX)
	{
		string_clear(result);
		string_append(result, '.');
	}
	else
	{
		string_resize(result, u64_max(1, slash));
	}
	return result;
}

inline static void
_platform_linux_path_list_files_recursive(Array<String> &files, const String &directory, String_View extension_filter, View<const String_View> excluded_directories, memory::Allocator *allocator)
{
	DIR *dir = ::opendir(directory.data);
	if (!dir)
		return;
	DEFER(validate(::closedir(dir) == 0, "[PLATFORM][LINUX]: Failed to close recursive directory."););

	struct dirent *entry = nullptr;
	while ((entry = ::readdir(dir)) != nullptr)
	{
		const String_View file_name = view_from((const char *)entry->d_name);
		if (file_name == "." || file_name == "..")
			continue;

		String child_path = _platform_linux_path_join(view_from(directory), file_name, memory::temp_allocator());
		if (platform_path_is_directory(child_path))
		{
			bool excluded = false;
			for (String_View name : excluded_directories)
				excluded |= file_name == name;
			if (!excluded)
				_platform_linux_path_list_files_recursive(files, child_path, extension_filter, excluded_directories, allocator);
			continue;
		}

		if (_platform_linux_extension_matches(file_name, extension_filter))
			array_push(files, string_copy(child_path, allocator));
	}
}

// API.
// C++.
bool
platform_path_is_valid(String_View path)
{
	struct stat path_stat = {};
	return _platform_linux_path_stat(path, &path_stat);
}

bool
platform_path_is_file(String_View path)
{
	struct stat path_stat = {};
	return _platform_linux_path_stat(path, &path_stat) && S_ISREG(path_stat.st_mode);
}

bool
platform_path_is_directory(String_View path)
{
	struct stat path_stat = {};
	return _platform_linux_path_stat(path, &path_stat) && S_ISDIR(path_stat.st_mode);
}

bool
platform_path_is_absolute(String_View path)
{
	return path.count > 0 && path[0] == '/';
}

String
platform_path_normalize(String_View path, memory::Allocator *allocator)
{
	String result = string_with_capacity(u64_max(path.count, 1) + 1, allocator);
	U64 i = 0;
	while (i < path.count && path[i] == '/')
		++i;

	// Exactly two leading slashes can identify a distinct POSIX root.
	if (i != 0)
		string_append(result, i == 2 ? "//" : "/");
	U64 root = result.count;

	while (i < path.count)
	{
		while (i < path.count && path[i] == '/')
			++i;
		U64 start = i;
		while (i < path.count && path[i] != '/')
			++i;
		if (start == i)
			break;

		String_View component = view_from(path.data + start, i - start);
		if (component == ".")
			continue;
		if (component == "..")
		{
			if (result.count > root)
			{
				U64 previous_start = result.count;
				while (previous_start > root && result[previous_start - 1] != '/')
					--previous_start;

				String_View previous = view_from<const char>(result.data + previous_start, result.count - previous_start);
				if (previous != "..")
				{
					string_resize(result, previous_start == root ? root : previous_start - 1);
					continue;
				}
			}
			if (root != 0)
				continue;
		}

		if (result.count > root)
			string_append(result, '/');
		string_append(result, component);
	}

	if (result.count == 0)
		string_append(result, '.');
	if (path.count != 0 && path[path.count - 1] == '/' && result[result.count - 1] != '/')
		string_append(result, '/');
	return result;
}

String
platform_path_get_absolute(String_View path, memory::Allocator *allocator)
{
	if (string_find_first_of(path, '\0') != U64_MAX)
		return string_init(allocator);

	char buffer[PATH_MAX] = {};
	bool resolved = false;
	{
		memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
		DEFER(memory::temp_allocator_reset_to_mark(mark));

		String path_string = string_from(path, memory::temp_allocator());
		resolved = ::realpath(path_string.data, buffer) != nullptr;
	}
	if (resolved)
		return string_from(buffer, allocator);

	String result = path.count > 0 && path[0] == '/' ? string_from("/", allocator) : platform_path_get_current_working_directory(allocator);
	for (U64 i = 0; i < path.count;)
	{
		if (path[i] == '/')
		{
			++i;
			continue;
		}
		U64 start = i;
		while (i < path.count && path[i] != '/')
			++i;
		U64 count = i - start;
		if (count == 1 && path[start] == '.')
			continue;
		if (count == 2 && path[start] == '.' && path[start + 1] == '.')
		{
			string_resize(result, u64_max(1, string_find_last_of(result, '/')));
			continue;
		}
		if (result.count > 1)
			string_append(result, '/');
		string_append(result, &path[start], count);
		if (::realpath(result.data, buffer))
		{
			string_clear(result);
			string_append(result, buffer);
		}
	}
	return result;
}

String
platform_path_get_directory(String_View path, memory::Allocator *allocator)
{
	if (path.count == 0 || string_find_first_of(path, '\0') != U64_MAX)
		return string_init(allocator);

	if (platform_path_is_directory(path))
	{
		String result = string_from(path, allocator);
		string_replace(result, '\\', '/');
		return result;
	}
	return _platform_linux_path_parent(path, allocator);
}

String
platform_path_get_current_working_directory(memory::Allocator *allocator)
{
	char buffer[PATH_MAX] = {};
	validate(::getcwd(buffer, PATH_MAX));
	return string_from(buffer, allocator);
}

String
platform_path_get_temp_directory(memory::Allocator *allocator)
{
	String result = platform_environment_variable_get("TMPDIR", allocator);
	if (result.count == 0)
		result = string_from("/tmp/", allocator);
	if (result.count > 0 && result[result.count - 1] != '/')
		string_append(result, '/');
	return result;
}

String
platform_path_get_app_data_directory(memory::Allocator *allocator)
{
	String result = platform_environment_variable_get("XDG_DATA_HOME", allocator);
	if (result.count == 0)
	{
		result = platform_environment_variable_get("HOME", allocator);
		if (result.count > 0)
		{
			if (result[result.count - 1] != '/')
				string_append(result, '/');
			string_append(result, ".local/share/");
		}
		else
		{
			result = platform_path_get_temp_directory(allocator);
		}
	}

	if (result.count > 0 && result[result.count - 1] != '/')
		string_append(result, '/');
	return result;
}

String
platform_path_get_cache_directory(memory::Allocator *allocator)
{
	String result = platform_environment_variable_get("XDG_CACHE_HOME", allocator);
	if (result.count == 0)
	{
		result = platform_environment_variable_get("HOME", allocator);
		if (result.count > 0)
		{
			if (result[result.count - 1] != '/')
				string_append(result, '/');
			string_append(result, ".cache/");
		}
		else
		{
			result = platform_path_get_temp_directory(allocator);
		}
	}

	if (result.count > 0 && result[result.count - 1] != '/')
		string_append(result, '/');
	return result;
}

inline static I32
_platform_linux_process_spawn(String_View program, View<const String_View> arguments, pid_t *process, posix_spawn_file_actions_t *actions = nullptr)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	if (program.count == 0)
		return EINVAL;

	Array<char *> argv = array_init_with_capacity<char *>(arguments.count + 2, memory::temp_allocator());
	for (U64 i = 0; i <= arguments.count; ++i)
	{
		String_View argument = i == 0 ? program : arguments[i - 1];
		for (char character : argument)
		{
			if (character == '\0')
				return EINVAL;
		}

		String text = string_with_capacity(argument.count + 1, memory::temp_allocator());
		string_append(text, argument);
		array_push(argv, text.data);
	}
	array_push(argv, (char *)nullptr);

	return posix_spawnp(process, argv[0], actions, nullptr, argv.data, environ);
}

inline static Platform_Process_Result
_platform_linux_process_wait(pid_t process, Platform_Process_Result result = {})
{
	I32 status = 0;
	while (waitpid(process, &status, 0) == -1)
	{
		if (errno == EINTR)
			continue;

		if (result.error == 0)
			result.error = (U32)errno;
		return result;
	}

	if (WIFSIGNALED(status))
		result.signal = WTERMSIG(status);
	else
		result.exit_code = (U32)WEXITSTATUS(status);
	return result;
}

Platform_Process_Result
platform_process_run(String_View program, View<const String_View> arguments)
{
	pid_t process = 0;
	I32 error = _platform_linux_process_spawn(program, arguments, &process);
	if (error != 0)
		return Platform_Process_Result{.error = (U32)error};

	return _platform_linux_process_wait(process);
}

Platform_Process_Result
platform_process_run_capture(String_View program, View<const String_View> arguments, memory::Allocator *output_allocator)
{
	pid_t process = 0;
	Platform_Process_Result result = {};
	{
		I32 descriptors[2];
		if (::pipe2(descriptors, O_CLOEXEC) != 0)
			return Platform_Process_Result{.error = (U32)errno};
		DEFER(::close(descriptors[0]));

		// The parent must release its write end before reading to EOF.
		{
			DEFER(::close(descriptors[1]));

			posix_spawn_file_actions_t actions;
			I32 error = posix_spawn_file_actions_init(&actions);
			if (error != 0)
				return Platform_Process_Result{.error = (U32)error};
			DEFER(posix_spawn_file_actions_destroy(&actions));

			error = posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
			if (error == 0)
				error = posix_spawn_file_actions_adddup2(&actions, descriptors[1], STDOUT_FILENO);
			if (error == 0)
				error = posix_spawn_file_actions_adddup2(&actions, descriptors[1], STDERR_FILENO);
			if (error != 0)
				return Platform_Process_Result{.error = (U32)error};

			error = _platform_linux_process_spawn(program, arguments, &process, &actions);
			if (error != 0)
				return Platform_Process_Result{.error = (U32)error};
		}

		// Waiting first could block the child on a full pipe.
		result.output = string_init(output_allocator);
		char buffer[BUFSIZ];
		while (true)
		{
			I64 count = ::read(descriptors[0], buffer, sizeof(buffer));
			if (count == 0)
				break;
			if (count < 0)
			{
				if (errno == EINTR)
					continue;
				result.error = (U32)errno;
				break;
			}

			string_append(result.output, buffer, count);
		}
	}

	return _platform_linux_process_wait(process, result);
}

String
platform_environment_variable_get(const String &name, memory::Allocator *allocator)
{
	const char *value = ::getenv(name.data);
	if (value == nullptr || value[0] == '\0')
		return string_literal("");
	return string_from(value, allocator);
}

void
platform_path_set_current_working_directory(String_View path)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_linux_path_string(path);
	if (path_string.data == nullptr)
		return;

	validate(::chdir(path_string.data) == 0);
}

String
platform_path_get_executable_path(memory::Allocator *allocator)
{
	char module_path_relative[PATH_MAX + 1];
	::memset(module_path_relative, 0, sizeof(module_path_relative));

	char module_path_absolute[PATH_MAX + 1];
	::memset(module_path_absolute, 0, sizeof(module_path_absolute));

	I64 module_path_relative_length = ::readlink("/proc/self/exe", module_path_relative, sizeof(module_path_relative));
	validate(module_path_relative_length != -1 && module_path_relative_length < (I64)sizeof(module_path_relative), "[PLATFORM]: Failed to get relative path of the current executable.");

	char *path_absolute = ::realpath(module_path_relative, module_path_absolute);
	validate(path_absolute == module_path_absolute, "[PLATFORM]: Failed to get absolute path of the current executable.");

	return string_from(path_absolute, allocator);
}

String
platform_path_get_current_module_path(memory::Allocator *allocator)
{
	Dl_info info = {};
	if (::dladdr((void *)&platform_path_get_current_module_path, &info) == 0 || info.dli_fname == nullptr)
		return string_literal("");

	char path_absolute[PATH_MAX + 1];
	::memset(path_absolute, 0, sizeof(path_absolute));
	char *absolute = ::realpath(info.dli_fname, path_absolute);
	if (absolute)
		return string_from(absolute, allocator);
	return string_from(info.dli_fname, allocator);
}

String
platform_path_get_file_name(String_View path, memory::Allocator *allocator)
{
	if (path.count == 0 || string_find_first_of(path, '\0') != U64_MAX)
		return string_init(allocator);

	U64 slash = string_find_last_of(path, '/');
	U64 backslash = string_find_last_of(path, '\\');
	U64 separator = backslash != U64(-1) && (slash == U64(-1) || backslash > slash) ? backslash : slash;
	return string_from(path.data + (separator == U64(-1) ? 0 : separator + 1), path.data + path.count, allocator);
}

String
platform_path_read_file(String_View path, memory::Allocator *allocator)
{
	Platform_File_Handle file = platform_file_open(path, PLATFORM_FILE_MODE_READ);
	if (file == PLATFORM_FILE_HANDLE_INVALID)
		return string_init(allocator);
	DEFER(platform_file_close(file));

	U64 file_size = platform_file_size(file);
	if (file_size == U64_MAX)
		return string_init(allocator);

	String content = string_with_capacity(file_size + 1, allocator);
	while (content.count < file_size)
	{
		U64 count = platform_file_read(file, content.data + content.count, file_size - content.count);
		if (count == 0)
		{
			string_deinit(content);
			return string_init(allocator);
		}

		content.count += count;
	}

	content.data[content.count] = '\0';
	return content;
}

U64
platform_path_write_file(String_View path, Memory_Block block)
{
	Platform_File_Handle file = platform_file_open(path, PLATFORM_FILE_MODE_WRITE);
	if (file == PLATFORM_FILE_HANDLE_INVALID)
		return 0;
	DEFER(platform_file_close(file));

	return platform_file_write(file, block.data, block.size);
}

Array<String>
platform_path_list_files(String_View directory, String_View extension_filter, memory::Allocator *allocator)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(if (allocator != memory::temp_allocator()) memory::temp_allocator_reset_to_mark(mark));

	if (string_find_first_of(directory, '\0') != U64_MAX || string_find_first_of(extension_filter, '\0') != U64_MAX)
		return array_init<String>(allocator);

	Array<String> files = array_init<String>(allocator);

	String directory_temp = string_from(directory, memory::temp_allocator());
	string_replace(directory_temp, '\\', '/');

	DIR *dir = ::opendir(directory_temp.data);
	if (!dir)
		return files;
	DEFER(validate(::closedir(dir) == 0, "[PLATFORM][LINUX]: Failed to close directory."););

	struct dirent *entry = nullptr;
	while ((entry = ::readdir(dir)) != nullptr)
	{
		if (entry->d_type == DT_DIR)
			continue;

		String_View file_name = view_from((const char *)entry->d_name);
		if (!_platform_linux_extension_matches(file_name, extension_filter))
			continue;

		array_push(files, string_from(file_name, allocator));
	}

	return files;
}

Array<String>
platform_path_list_files_recursive(String_View directory, String_View extension_filter, View<const String_View> excluded_directories, memory::Allocator *allocator)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(if (allocator != memory::temp_allocator()) memory::temp_allocator_reset_to_mark(mark));

	if (string_find_first_of(directory, '\0') != U64_MAX || string_find_first_of(extension_filter, '\0') != U64_MAX)
		return array_init<String>(allocator);

	Array<String> files = array_init<String>(allocator);
	_platform_linux_path_list_files_recursive(files, string_from(directory, memory::temp_allocator()), extension_filter, excluded_directories, allocator);
	return files;
}

String
platform_path_create_file(String_View directory, String_View name, Platform_File_Permission permission, memory::Allocator *allocator)
{
	if (string_find_first_of(directory, '\0') != U64_MAX || string_find_first_of(name, '\0') != U64_MAX)
		return string_init(allocator);

	String result = _platform_linux_path_join(directory, name, allocator);
	if (result.count == 0)
		return result;

	mode_t mode = S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH;
	if (permission == PLATFORM_FILE_PERMISSION_EXECUTE)
		mode |= S_IXUSR | S_IXGRP | S_IXOTH;

	I32 file_handle = ::open(result.data, O_WRONLY | O_CREAT | O_EXCL, mode);
	if (file_handle == -1)
	{
		string_deinit(result);
		return string_init(allocator);
	}
	validate(::close(file_handle) == 0, "[PLATFORM][LINUX]: Failed to close created file.");
	return result;
}

String
platform_path_create_directory(String_View directory, String_View name, memory::Allocator *allocator)
{
	if (string_find_first_of(directory, '\0') != U64_MAX || string_find_first_of(name, '\0') != U64_MAX)
		return string_init(allocator);

	String result = _platform_linux_path_join(directory, name, allocator);
	if (result.count == 0)
		return result;

	if (::mkdir(result.data, S_IRWXU) != 0)
	{
		string_deinit(result);
		return string_init(allocator);
	}
	return result;
}

bool
platform_path_delete_directory(String_View path, bool recursive)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String directory = _platform_linux_path_string(path);
	if (directory.count == 0)
		return false;

	while (directory.count > 1 && directory[directory.count - 1] == '/')
		string_resize(directory, directory.count - 1);

	if (!recursive)
		return ::rmdir(directory.data) == 0;

	struct stat info = {};
	if (::lstat(directory.data, &info) != 0)
		return false;
	if (S_ISLNK(info.st_mode))
		return ::unlink(directory.data) == 0;
	if (!S_ISDIR(info.st_mode))
		return false;

	{
		DIR *handle = ::opendir(directory.data);
		if (handle == nullptr)
			return false;
		DEFER(validate(::closedir(handle) == 0, "[PLATFORM][LINUX]: Failed to close directory."));

		while (true)
		{
			memory::Arena_Allocator_Mark entry_mark = memory::temp_allocator_mark();
			DEFER(memory::temp_allocator_reset_to_mark(entry_mark));

			errno = 0;
			struct dirent *entry = ::readdir(handle);
			if (entry == nullptr)
			{
				if (errno != 0)
					return false;
				break;
			}

			String name = string_literal(entry->d_name);
			if (name == "." || name == "..")
				continue;

			String child = format("{}/{}", directory, name, memory::temp_allocator());
			struct stat child_info = {};
			if (::lstat(child.data, &child_info) != 0)
				return false;
			if (S_ISDIR(child_info.st_mode))
			{
				if (!platform_path_delete_directory(child, true))
					return false;
			}
			else if (::unlink(child.data) != 0)
			{
				return false;
			}
		}
	}
	return ::rmdir(directory.data) == 0;
}

String
platform_path_rename(String_View path, String_View name, memory::Allocator *allocator)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(if (allocator != memory::temp_allocator()) memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_linux_path_string(path);
	if (path_string.data == nullptr || string_find_first_of(name, '\0') != U64_MAX)
		return string_init(allocator);

	while (path.count > 1 && path[path.count - 1] == '/')
		--path.count;

	String directory = _platform_linux_path_parent(path, memory::temp_allocator());
	String result = _platform_linux_path_join(view_from(directory), name, allocator);
	if (result.count == 0)
		return result;

	if (::rename(path_string.data, result.data) != 0)
	{
		string_deinit(result);
		return string_init(allocator);
	}
	return result;
}

String
platform_path_move(String_View path, String_View directory, memory::Allocator *allocator)
{
	constexpr auto move_file = [](const char *source, String_View directory, const char *destination) -> bool {
		struct stat info = {};
		if (::stat(source, &info) != 0 || !S_ISREG(info.st_mode))
			return false;

		I32 source_file = ::open(source, O_RDONLY);
		if (source_file == -1)
			return false;
		DEFER(::close(source_file));

		//
		// Copy beside the destination so a failed write leaves the old file intact.
		//
		String temporary = _platform_linux_path_join(directory, view_from(".core-move-XXXXXX"), memory::temp_allocator());
		I32 temporary_file = ::mkstemp(temporary.data);
		if (temporary_file == -1)
			return false;

		bool copied = _platform_linux_copy_file_data(source_file, temporary_file);
		if (copied)
			copied = ::fchmod(temporary_file, info.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO)) == 0;

		if (::close(temporary_file) != 0 || !copied || ::rename(temporary.data, destination) != 0)
		{
			::unlink(temporary.data);
			return false;
		}
		return ::unlink(source) == 0;
	};

	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(if (allocator != memory::temp_allocator()) memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_linux_path_string(path);
	if (path_string.data == nullptr || string_find_first_of(directory, '\0') != U64_MAX)
		return string_init(allocator);

	while (path.count > 1 && path[path.count - 1] == '/')
		--path.count;

	String name = platform_path_get_file_name(path, memory::temp_allocator());
	String result = _platform_linux_path_join(directory, view_from(name), allocator);
	if (result.count == 0)
		return result;

	if (::rename(path_string.data, result.data) == 0)
		return result;
	if (errno == EXDEV && move_file(path_string.data, directory, result.data))
		return result;

	string_deinit(result);
	return string_init(allocator);
}

String
platform_resource_read(const String &path, memory::Allocator *allocator)
{
	return platform_path_read_file(path, allocator);
}

Array<String>
platform_resource_list_files(const String &directory, const String &extension_filter, memory::Allocator *allocator)
{
	return platform_path_list_files(directory, extension_filter, allocator);
}

// C.
Platform_Api
platform_api_init(const char *filepath)
{
	Platform_Api self = {};

	char src_relative_path[PATH_MAX] = {};
	I32 src_relative_path_length = ::snprintf(src_relative_path, sizeof(src_relative_path), "%s.so", filepath);
	validate(src_relative_path_length > 0 && src_relative_path_length < (I32)sizeof(src_relative_path), "[PLATFORM][LINUX]: Library path is too long.");

	char dst_relative_path[PATH_MAX] = {};
	I32 dst_relative_path_length = ::snprintf(dst_relative_path, sizeof(dst_relative_path), "%s.tmp", src_relative_path);
	validate(dst_relative_path_length > 0 && dst_relative_path_length < (I32)sizeof(dst_relative_path), "[PLATFORM][LINUX]: Temporary library path is too long.");

	char src_absolute_path[PATH_MAX] = {};
	I32 src_absolute_path_length = ::snprintf(src_absolute_path, sizeof(src_absolute_path), "%s%s", current_executable_directory, src_relative_path);
	validate(src_absolute_path_length > 0 && src_absolute_path_length < (I32)sizeof(src_absolute_path), "[PLATFORM][LINUX]: Absolute library path is too long.");

	char dst_absolute_path[PATH_MAX] = {};
	I32 dst_absolute_path_length = ::snprintf(dst_absolute_path, sizeof(dst_absolute_path), "%s%s", current_executable_directory, dst_relative_path);
	validate(dst_absolute_path_length > 0 && dst_absolute_path_length < (I32)sizeof(dst_absolute_path), "[PLATFORM][LINUX]: Absolute temporary library path is too long.");

	[[maybe_unused]] bool copy_successful = platform_path_copy_file(src_relative_path, dst_relative_path);
	validate(copy_successful, "[PLATFORM]: Failed to copy library.");

	self.handle = ::dlopen(dst_absolute_path, RTLD_LAZY);
	validate(self.handle, "[PLATFORM]: Failed to load library.");

	platform_api_proc proc = (platform_api_proc)::dlsym(self.handle, "platform_api");
	validate(proc, "[PLATFORM]: Failed to get proc platform_api.");

	self.api = proc(nullptr, PLATFORM_API_STATE_INIT);
	validate(self.api, "[PLATFORM]: Failed to get api.");

	struct stat file_stat = {};
	[[maybe_unused]] I32 stat_result = ::stat(src_relative_path, &file_stat);
	validate(stat_result == 0, "[PLATFORM]: Failed to get file attributes.");

	self.last_write_time = file_stat.st_mtime;
	::strcpy(self.filepath, src_absolute_path);

	return self;
}

void
platform_api_deinit(Platform_Api *self)
{
	if (self->api)
	{
		platform_api_proc proc = (platform_api_proc)::dlsym(self->handle, "platform_api");
		validate(proc, "[PLATFORM]: Failed to get proc platform_api.");
		self->api = proc(self->api, PLATFORM_API_STATE_DEINIT);
	}

	::dlclose(self->handle);
}

void *
platform_api_load(Platform_Api *self)
{
	char dst_absolute_path[PATH_MAX] = {};
	I32 dst_absolute_path_length = ::snprintf(dst_absolute_path, sizeof(dst_absolute_path), "%s.tmp", self->filepath);
	validate(dst_absolute_path_length > 0 && dst_absolute_path_length < (I32)sizeof(dst_absolute_path), "[PLATFORM][LINUX]: Absolute temporary library path is too long.");

	struct stat file_stat = {};
	I32 stat_result = ::stat(self->filepath, &file_stat);
	validate(stat_result == 0, "[PLATFORM]: Failed to get file attributes.");

	I64 last_write_time = file_stat.st_mtime;
	if ((last_write_time == self->last_write_time) || (stat_result != 0))
		return self->api;

	::dlclose(self->handle);

	platform_path_delete_file(dst_absolute_path);

	platform_thread_sleep(100);

	bool copy_result = platform_path_copy_file(self->filepath, dst_absolute_path);

	self->handle = ::dlopen(dst_absolute_path, RTLD_LAZY);
	validate(self->handle, "[PLATFORM]: Failed to load library.");

	platform_api_proc proc = (platform_api_proc)::dlsym(self->handle, "platform_api");
	validate(proc, "[PLATFORM]: Failed to get proc platform_api.");

	self->api = proc(self->api, PLATFORM_API_STATE_LOAD);
	validate(self->api, "[PLATFORM]: Failed to get api.");

	// If copying failed we don't update last write time so that we can try copying it again in the next frame.
	if (copy_result == true)
		self->last_write_time = last_write_time;

	return self->api;
}


U64
platform_virtual_memory_get_page_size()
{
	return (U64)::sysconf(_SC_PAGESIZE);
}

U64
platform_virtual_memory_page_align(U64 size)
{
	U64 page_size = platform_virtual_memory_get_page_size();
	return u64_align_up(size, page_size);
}

Memory_Block
platform_virtual_memory_reserve(U64 size)
{
	U64 aligned_size = platform_virtual_memory_page_align(size);
	if (aligned_size == 0)
		return Memory_Block{};

	void *data = ::mmap(nullptr, aligned_size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (data == MAP_FAILED)
		return Memory_Block{};
	return Memory_Block{.data = data, .size = aligned_size};
}

bool
platform_virtual_memory_commit(Memory_Block block)
{
	U64 page_size = platform_virtual_memory_get_page_size();
	validate(block.data != nullptr && block.size > 0, "[PLATFORM][LINUX]: Cannot commit an empty virtual memory block.");
	validate(((U64)block.data & (page_size - 1)) == 0, "[PLATFORM][LINUX]: Virtual memory block address is not page-aligned.");
	validate(block.size == platform_virtual_memory_page_align(block.size), "[PLATFORM][LINUX]: Virtual memory block size is not page-aligned.");

	return ::mprotect(block.data, block.size, PROT_READ|PROT_WRITE) == 0;
}

bool
platform_virtual_memory_decommit(Memory_Block block)
{
	U64 page_size = platform_virtual_memory_get_page_size();
	validate(block.data != nullptr && block.size > 0, "[PLATFORM][LINUX]: Cannot decommit an empty virtual memory block.");
	validate(((U64)block.data & (page_size - 1)) == 0, "[PLATFORM][LINUX]: Virtual memory block address is not page-aligned.");
	validate(block.size == platform_virtual_memory_page_align(block.size), "[PLATFORM][LINUX]: Virtual memory block size is not page-aligned.");

	I32 advise_result = ::madvise(block.data, block.size, MADV_DONTNEED);
	I32 protect_result = ::mprotect(block.data, block.size, PROT_NONE);
	return advise_result == 0 && protect_result == 0;
}

void
platform_virtual_memory_release(Memory_Block block)
{
	if (block.data == nullptr)
		return;

	U64 page_size = platform_virtual_memory_get_page_size();
	validate(((U64)block.data & (page_size - 1)) == 0, "[PLATFORM][LINUX]: Virtual memory block address is not page-aligned.");
	validate(block.size == platform_virtual_memory_page_align(block.size), "[PLATFORM][LINUX]: Virtual memory block size is not page-aligned.");

	[[maybe_unused]] I32 result = ::munmap(block.data, block.size);
	validate(result == 0, "[PLATFORM][LINUX]: Failed to release virtual memory.");
}

bool
platform_cryptography_random_bytes(Memory_Block block)
{
	if (block.size == 0)
		return true;

	validate(block.data != nullptr, "[PLATFORM][LINUX]: Cryptographic random-byte destination cannot be null.");

	U8 *data = (U8 *)block.data;
	U64 offset = 0;
	while (offset < block.size)
	{
		I64 size = (I64)::getrandom(data + offset, block.size - offset, 0);
		if (size > 0)
		{
			offset += (U64)size;
			continue;
		}
		if (size < 0 && errno == EINTR)
			continue;
		return false;
	}
	return true;
}

U32
platform_get_logical_processor_count()
{
	long count = ::sysconf(_SC_NPROCESSORS_ONLN);
	return count > 0 ? (U32)count : U32(1);
}

struct Platform_Thread
{
	pthread_t handle;
	Platform_Thread_Function function;
	void *data;
	String name;
	bool joined;
};

static void *
_platform_thread_main_routine(void *thread)
{
	Platform_Thread *self = (Platform_Thread *)thread;
	if (self->name.count != 0)
		platform_thread_set_current_name(self->name.data);
	self->function(self->data);
	return nullptr;
}

Platform_Thread *
platform_thread_init(Platform_Thread_Desc desc)
{
	validate(desc.function != nullptr, "[PLATFORM][LINUX]: Thread function is not valid.");

	Platform_Thread *self = memory::allocate_zeroed<Platform_Thread>();
	self->function = desc.function;
	self->data = desc.data;
	if (desc.name != nullptr)
		self->name = string_from(desc.name);
	pthread_attr_t attributes;
	validate(::pthread_attr_init(&attributes) == 0, "[PLATFORM][LINUX]: Failed to initialize thread attributes.");
	DEFER(::pthread_attr_destroy(&attributes));
	if (desc.stack_size != 0)
		validate(::pthread_attr_setstacksize(&attributes, desc.stack_size) == 0, "[PLATFORM][LINUX]: Invalid thread stack size.");
	validate(::pthread_create(&self->handle, &attributes, _platform_thread_main_routine, self) == 0, "[PLATFORM][LINUX]: Failed to create thread.");
	return self;
}

void
platform_thread_deinit(Platform_Thread *self)
{
	platform_thread_join(self);
	string_deinit(self->name);
	memory::deallocate(self);
}

void
platform_thread_join(Platform_Thread *self)
{
	if (self->joined)
		return;

	validate(::pthread_join(self->handle, nullptr) == 0, "[PLATFORM][LINUX]: Failed to join thread.");
	self->joined = true;
}

void
platform_thread_sleep(U32 milliseconds)
{
	struct timespec ts;
	ts.tv_sec = milliseconds / 1000;
	ts.tv_nsec = (milliseconds % 1000) * 1000 * 1000;
	nanosleep(&ts, 0);
}

void
platform_thread_set_current_name(const char *name)
{
	if (name == nullptr || name[0] == '\0')
		return;

	validate(::pthread_setname_np(::pthread_self(), name) == 0, "[PLATFORM][LINUX]: Failed to set thread name.");
}

struct Platform_Mutex
{
	pthread_mutex_t handle;
};

Platform_Mutex *
platform_mutex_init()
{
	Platform_Mutex *self = memory::allocate_zeroed<Platform_Mutex>();
	validate(::pthread_mutex_init(&self->handle, nullptr) == 0, "[PLATFORM][LINUX]: Failed to initialize mutex.");
	return self;
}

void
platform_mutex_deinit(Platform_Mutex *self)
{
	validate(::pthread_mutex_destroy(&self->handle) == 0, "[PLATFORM][LINUX]: Failed to destroy mutex.");
	memory::deallocate(self);
}

void
platform_mutex_lock(Platform_Mutex *self)
{
	validate(::pthread_mutex_lock(&self->handle) == 0, "[PLATFORM][LINUX]: Failed to lock mutex.");
}

void
platform_mutex_unlock(Platform_Mutex *self)
{
	validate(::pthread_mutex_unlock(&self->handle) == 0, "[PLATFORM][LINUX]: Failed to unlock mutex.");
}

struct Platform_Recursive_Mutex
{
	pthread_mutex_t handle;
};

Platform_Recursive_Mutex *
platform_recursive_mutex_init()
{
	pthread_mutexattr_t attributes;
	validate(::pthread_mutexattr_init(&attributes) == 0, "[PLATFORM][LINUX]: Failed to initialize mutex attributes.");
	DEFER(validate(::pthread_mutexattr_destroy(&attributes) == 0, "[PLATFORM][LINUX]: Failed to destroy mutex attributes."));
	validate(::pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE) == 0, "[PLATFORM][LINUX]: Failed to set recursive mutex type.");

	Platform_Recursive_Mutex *self = memory::allocate_zeroed<Platform_Recursive_Mutex>();
	validate(::pthread_mutex_init(&self->handle, &attributes) == 0, "[PLATFORM][LINUX]: Failed to initialize recursive mutex.");
	return self;
}

void
platform_recursive_mutex_deinit(Platform_Recursive_Mutex *self)
{
	validate(::pthread_mutex_destroy(&self->handle) == 0, "[PLATFORM][LINUX]: Failed to destroy recursive mutex.");
	memory::deallocate(self);
}

void
platform_recursive_mutex_lock(Platform_Recursive_Mutex *self)
{
	validate(::pthread_mutex_lock(&self->handle) == 0, "[PLATFORM][LINUX]: Failed to lock recursive mutex.");
}

void
platform_recursive_mutex_unlock(Platform_Recursive_Mutex *self)
{
	validate(::pthread_mutex_unlock(&self->handle) == 0, "[PLATFORM][LINUX]: Failed to unlock recursive mutex.");
}

struct Platform_Condition_Variable
{
	pthread_cond_t handle;
};

Platform_Condition_Variable *
platform_condition_variable_init()
{
	Platform_Condition_Variable *self = memory::allocate_zeroed<Platform_Condition_Variable>();
	pthread_condattr_t attributes;
	validate(::pthread_condattr_init(&attributes) == 0);
	DEFER(::pthread_condattr_destroy(&attributes));
	validate(::pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC) == 0);
	validate(::pthread_cond_init(&self->handle, &attributes) == 0, "[PLATFORM][LINUX]: Failed to initialize condition variable.");
	return self;
}

void
platform_condition_variable_deinit(Platform_Condition_Variable *self)
{
	validate(::pthread_cond_destroy(&self->handle) == 0, "[PLATFORM][LINUX]: Failed to destroy condition variable.");
	memory::deallocate(self);
}

void
platform_condition_variable_wait(Platform_Condition_Variable *self, Platform_Mutex *mutex)
{
	validate(::pthread_cond_wait(&self->handle, &mutex->handle) == 0, "[PLATFORM][LINUX]: Failed to wait for condition variable.");
}

bool
platform_condition_variable_wait(Platform_Condition_Variable *self, Platform_Mutex *mutex, U32 milliseconds)
{
	timespec deadline;
	validate(::clock_gettime(CLOCK_MONOTONIC, &deadline) == 0);
	deadline.tv_sec += milliseconds / 1000;
	deadline.tv_nsec += (long)(milliseconds % 1000) * 1000000;
	deadline.tv_sec += deadline.tv_nsec / 1000000000;
	deadline.tv_nsec %= 1000000000;
	I32 result = ::pthread_cond_timedwait(&self->handle, &mutex->handle, &deadline);
	validate(result == 0 || result == ETIMEDOUT, "[PLATFORM][LINUX]: Failed to wait for condition variable.");
	return result == 0;
}

void
platform_condition_variable_signal(Platform_Condition_Variable *self)
{
	validate(::pthread_cond_signal(&self->handle) == 0, "[PLATFORM][LINUX]: Failed to signal condition variable.");
}

void
platform_condition_variable_broadcast(Platform_Condition_Variable *self)
{
	validate(::pthread_cond_broadcast(&self->handle) == 0, "[PLATFORM][LINUX]: Failed to broadcast condition variable.");
}

struct Platform_Semaphore
{
	pthread_mutex_t mutex;
	pthread_cond_t condition_variable;
	U32 count;
};

Platform_Semaphore *
platform_semaphore_init(U32 initial_count)
{
	Platform_Semaphore *self = memory::allocate_zeroed<Platform_Semaphore>();
	validate(::pthread_mutex_init(&self->mutex, nullptr) == 0, "[PLATFORM][LINUX]: Failed to initialize semaphore mutex.");
	validate(::pthread_cond_init(&self->condition_variable, nullptr) == 0, "[PLATFORM][LINUX]: Failed to initialize semaphore condition variable.");
	self->count = initial_count;
	return self;
}

void
platform_semaphore_deinit(Platform_Semaphore *self)
{
	validate(::pthread_cond_destroy(&self->condition_variable) == 0, "[PLATFORM][LINUX]: Failed to destroy semaphore condition variable.");
	validate(::pthread_mutex_destroy(&self->mutex) == 0, "[PLATFORM][LINUX]: Failed to destroy semaphore mutex.");
	memory::deallocate(self);
}

void
platform_semaphore_wait(Platform_Semaphore *self)
{
	validate(::pthread_mutex_lock(&self->mutex) == 0, "[PLATFORM][LINUX]: Failed to lock semaphore mutex.");
	while (self->count == 0)
		validate(::pthread_cond_wait(&self->condition_variable, &self->mutex) == 0, "[PLATFORM][LINUX]: Failed to wait for semaphore condition variable.");
	--self->count;
	validate(::pthread_mutex_unlock(&self->mutex) == 0, "[PLATFORM][LINUX]: Failed to unlock semaphore mutex.");
}

void
platform_semaphore_signal(Platform_Semaphore *self, U32 count)
{
	if (count == 0)
		return;

	validate(::pthread_mutex_lock(&self->mutex) == 0, "[PLATFORM][LINUX]: Failed to lock semaphore mutex.");
	self->count += count;
	if (count == 1)
		validate(::pthread_cond_signal(&self->condition_variable) == 0, "[PLATFORM][LINUX]: Failed to signal semaphore condition variable.");
	else
		validate(::pthread_cond_broadcast(&self->condition_variable) == 0, "[PLATFORM][LINUX]: Failed to broadcast semaphore condition variable.");
	validate(::pthread_mutex_unlock(&self->mutex) == 0, "[PLATFORM][LINUX]: Failed to unlock semaphore mutex.");
}

struct Platform_Window_Context
{
	Display *display;
	xcb_connection_t *connection;
	xcb_window_t root;
	xcb_window_t window;
	xcb_atom_t wm_delete_window_atom;
	xcb_atom_t wm_protocols_atom;
	xcb_atom_t net_wm_state_atom;
	xcb_atom_t net_wm_state_fullscreen_atom;
	xcb_atom_t clipboard_atom;
	xcb_atom_t targets_atom;
	xcb_atom_t utf8_string_atom;
	xcb_atom_t text_atom;
	DBusConnection *screensaver_connection;
	dbus_uint32_t screensaver_cookie;
	Array<Platform_Linux_Clipboard_Item> clipboard_items;
	bool fullscreen;
	bool screensaver_inhibited;
	bool clipboard_owned;
};

inline static void
destroy(Platform_Linux_Clipboard_Item &item)
{
	destroy(item.media_type);
	destroy(item.data);
	item.atom = XCB_ATOM_NONE;
}

inline static void
_platform_linux_window_fullscreen_set(Platform_Window_Context *ctx, bool enabled)
{
	if (ctx->fullscreen == enabled)
		return;

	xcb_client_message_event_t event = {};
	event.response_type = XCB_CLIENT_MESSAGE;
	event.format = 32;
	event.window = ctx->window;
	event.type = ctx->net_wm_state_atom;
	event.data.data32[0] = enabled ? 1 : 0;
	event.data.data32[1] = ctx->net_wm_state_fullscreen_atom;
	event.data.data32[2] = 0;
	event.data.data32[3] = 1;

	::xcb_send_event(ctx->connection, false, ctx->root, XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY, (const char *)&event);
	::xcb_flush(ctx->connection);
	ctx->fullscreen = enabled;
}

inline static void
_platform_linux_window_keep_screen_on_set(Platform_Window_Context *ctx, bool enabled)
{
	if (ctx->screensaver_inhibited == enabled)
		return;

	if (enabled)
	{
		DBusError error = {};
		dbus_error_init(&error);
		DBusConnection *connection = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
		if (dbus_error_is_set(&error) || connection == nullptr)
		{
			dbus_error_free(&error);
			return;
		}
		dbus_connection_set_exit_on_disconnect(connection, false);

		DBusMessage *message = dbus_message_new_method_call("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver", "Inhibit");
		if (message == nullptr)
		{
			dbus_connection_close(connection);
			dbus_connection_unref(connection);
			return;
		}
		DEFER(dbus_message_unref(message););

		const char *application = "Core";
		const char *reason = "Core window requested keep screen on";
		dbus_message_append_args(message, DBUS_TYPE_STRING, &application, DBUS_TYPE_STRING, &reason, DBUS_TYPE_INVALID);

		DBusMessage *reply = dbus_connection_send_with_reply_and_block(connection, message, -1, &error);
		if (dbus_error_is_set(&error) || reply == nullptr)
		{
			dbus_error_free(&error);
			dbus_connection_close(connection);
			dbus_connection_unref(connection);
			return;
		}
		DEFER(dbus_message_unref(reply););

		dbus_uint32_t cookie = 0;
		if (!dbus_message_get_args(reply, &error, DBUS_TYPE_UINT32, &cookie, DBUS_TYPE_INVALID))
		{
			dbus_error_free(&error);
			dbus_connection_close(connection);
			dbus_connection_unref(connection);
			return;
		}

		ctx->screensaver_connection = connection;
		ctx->screensaver_cookie = cookie;
		ctx->screensaver_inhibited = true;
	}
	else
	{
		DBusMessage *message = dbus_message_new_method_call("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver", "UnInhibit");
		if (message)
		{
			DBusError error = {};
			dbus_error_init(&error);
			dbus_message_append_args(message, DBUS_TYPE_UINT32, &ctx->screensaver_cookie, DBUS_TYPE_INVALID);
			DBusMessage *reply = dbus_connection_send_with_reply_and_block(ctx->screensaver_connection, message, -1, &error);
			if (dbus_error_is_set(&error))
				dbus_error_free(&error);
			if (reply)
				dbus_message_unref(reply);
			dbus_message_unref(message);
		}

		dbus_connection_close(ctx->screensaver_connection);
		dbus_connection_unref(ctx->screensaver_connection);
		ctx->screensaver_connection = nullptr;
		ctx->screensaver_cookie = 0;
		ctx->screensaver_inhibited = false;
	}
}

inline static bool
_platform_linux_clipboard_atom_exists(const Array<xcb_atom_t> &atoms, xcb_atom_t atom)
{
	for (U64 i = 0; i < atoms.count; ++i)
		if (atoms[i] == atom)
			return true;
	return false;
}

inline static void
_platform_linux_clipboard_push_atom(Array<xcb_atom_t> &atoms, xcb_atom_t atom)
{
	if (atom != XCB_ATOM_NONE && !_platform_linux_clipboard_atom_exists(atoms, atom))
		array_push(atoms, atom);
}

inline static Platform_Linux_Clipboard_Item *
_platform_linux_clipboard_find_item(Platform_Window_Context *ctx, xcb_atom_t atom)
{
	for (U64 i = 0; i < ctx->clipboard_items.count; ++i)
		if (ctx->clipboard_items[i].atom == atom)
			return ctx->clipboard_items.data + i;
	return nullptr;
}

inline static Platform_Linux_Clipboard_Item *
_platform_linux_clipboard_find_text_item(Platform_Window_Context *ctx)
{
	for (U64 i = 0; i < ctx->clipboard_items.count; ++i)
		if (_platform_clipboard_media_type_is_text(ctx->clipboard_items[i].media_type))
			return ctx->clipboard_items.data + i;
	return nullptr;
}

inline static void
_platform_linux_clipboard_handle_selection_request(Platform_Window_Context *ctx, xcb_selection_request_event_t *request)
{
	xcb_selection_notify_event_t response = {};
	response.response_type = XCB_SELECTION_NOTIFY;
	response.time         = request->time;
	response.requestor    = request->requestor;
	response.selection    = request->selection;
	response.target       = request->target;
	response.property     = XCB_ATOM_NONE;

	if (ctx->clipboard_owned && request->selection == ctx->clipboard_atom)
	{
		xcb_atom_t property = request->property == XCB_ATOM_NONE ? request->target : request->property;
		if (request->target == ctx->targets_atom)
		{
			Array<xcb_atom_t> targets = array_init<xcb_atom_t>(memory::temp_allocator());
			DEFER(array_deinit(targets));
			_platform_linux_clipboard_push_atom(targets, ctx->targets_atom);
			for (U64 i = 0; i < ctx->clipboard_items.count; ++i)
			{
				_platform_linux_clipboard_push_atom(targets, ctx->clipboard_items[i].atom);
				if (_platform_clipboard_media_type_is_text(ctx->clipboard_items[i].media_type))
				{
					_platform_linux_clipboard_push_atom(targets, ctx->utf8_string_atom);
					_platform_linux_clipboard_push_atom(targets, ctx->text_atom);
					_platform_linux_clipboard_push_atom(targets, XCB_ATOM_STRING);
				}
			}
			::xcb_change_property(ctx->connection, XCB_PROP_MODE_REPLACE, request->requestor, property, XCB_ATOM_ATOM, 32, (U32)targets.count, targets.data);
			response.property = property;
		}
		else if (request->target == ctx->utf8_string_atom || request->target == ctx->text_atom || request->target == XCB_ATOM_STRING)
		{
			Platform_Linux_Clipboard_Item *item = _platform_linux_clipboard_find_text_item(ctx);
			xcb_atom_t type = ctx->utf8_string_atom;
			if (request->target == XCB_ATOM_STRING)
				type = XCB_ATOM_STRING;
			if (item)
			{
				::xcb_change_property(ctx->connection, XCB_PROP_MODE_REPLACE, request->requestor, property, type, 8, (U32)item->data.count, item->data.data);
				response.property = property;
			}
		}
		else
		{
			Platform_Linux_Clipboard_Item *item = _platform_linux_clipboard_find_item(ctx, request->target);
			if (item)
			{
				::xcb_change_property(ctx->connection, XCB_PROP_MODE_REPLACE, request->requestor, property, item->atom, 8, (U32)item->data.count, item->data.data);
				response.property = property;
			}
		}
	}

	::xcb_send_event(ctx->connection, false, request->requestor, 0, (const char *)&response);
	::xcb_flush(ctx->connection);
}

Platform_Window
platform_window_init(Platform_Window_Desc desc)
{
	validate(desc.width > 0 && desc.height > 0 && desc.title != nullptr, "[PLATFORM][LINUX]: Window description requires non-zero dimensions and a title.");
	Display *display             = ::XOpenDisplay(nullptr);
	xcb_connection_t *connection = ::XGetXCBConnection(display);
	if (::xcb_connection_has_error(connection))
	{
		validate(false, "[PLATFORM]: Failed to connect to X server via XCB.");
		return {};
	}

	const struct xcb_setup_t *setup = ::xcb_get_setup(connection);
	xcb_screen_iterator_t iterator  = ::xcb_setup_roots_iterator(setup);
	xcb_screen_t *screen            = iterator.data;

	xcb_window_t window = ::xcb_generate_id(connection);

	U32 event_mask   = XCB_CW_BACK_PIXEL | XCB_CW_EVENT_MASK;
	U32 event_values = XCB_EVENT_MASK_BUTTON_PRESS   |
					   XCB_EVENT_MASK_BUTTON_RELEASE |
					   XCB_EVENT_MASK_KEY_PRESS      |
					   XCB_EVENT_MASK_KEY_RELEASE    |
					   XCB_EVENT_MASK_EXPOSURE       |
					   XCB_EVENT_MASK_POINTER_MOTION |
					   XCB_EVENT_MASK_FOCUS_CHANGE   |
					   XCB_EVENT_MASK_STRUCTURE_NOTIFY;

	U32 value_list[] = {screen->black_pixel, event_values};

	// Create the window.
	::xcb_create_window(
		connection,
		XCB_COPY_FROM_PARENT,
		window,
		screen->root,
		0,
		0,
		desc.width,
		desc.height,
		0,
		XCB_WINDOW_CLASS_INPUT_OUTPUT,
		screen->root_visual,
		event_mask,
		value_list
	);

	// Set the title.
	::xcb_change_property(
		connection,
		XCB_PROP_MODE_REPLACE,
		window,
		XCB_ATOM_WM_NAME,
		XCB_ATOM_STRING,
		8,
		::strlen(desc.title),
		desc.title
	);

	// Tell the server to notify when the window manager attempts to destroy the window.
	xcb_intern_atom_cookie_t wm_delete_cookie    = ::xcb_intern_atom(connection, 0, ::strlen("WM_DELETE_WINDOW"), "WM_DELETE_WINDOW");
	xcb_intern_atom_cookie_t wm_protocols_cookie = ::xcb_intern_atom(connection, 0, ::strlen("WM_PROTOCOLS"), "WM_PROTOCOLS");
	xcb_intern_atom_reply_t *wm_delete_reply     = ::xcb_intern_atom_reply(connection, wm_delete_cookie, nullptr);
	xcb_intern_atom_reply_t *wm_protocols_reply  = ::xcb_intern_atom_reply(connection, wm_protocols_cookie, nullptr);

	::xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window, wm_protocols_reply->atom, 4, 32, 1, &wm_delete_reply->atom);

	// Set auto repeat keys to off.
	::XAutoRepeatOff(display);

	// Map the window to the screen.
	::xcb_map_window(connection, window);

	// Flush the stream.
	I32 stream_result = ::xcb_flush(connection);
	if (stream_result <= 0)
	{
		validate(false, "[PLATFORM]: An error occurred when flusing the stream.");
		return {};
	}

	Platform_Window_Context *ctx = memory::allocate_zeroed<Platform_Window_Context>();
	ctx->display               = display;
	ctx->connection            = connection;
	ctx->root                  = screen->root;
	ctx->window                = window;
	ctx->wm_delete_window_atom = wm_delete_reply->atom;
	ctx->wm_protocols_atom     = wm_protocols_reply->atom;
	ctx->net_wm_state_atom     = _platform_linux_intern_atom(connection, "_NET_WM_STATE");
	ctx->net_wm_state_fullscreen_atom = _platform_linux_intern_atom(connection, "_NET_WM_STATE_FULLSCREEN");
	ctx->clipboard_atom        = _platform_linux_intern_atom(connection, "CLIPBOARD");
	ctx->targets_atom          = _platform_linux_intern_atom(connection, "TARGETS");
	ctx->utf8_string_atom      = _platform_linux_intern_atom(connection, "UTF8_STRING");
	ctx->text_atom             = _platform_linux_intern_atom(connection, "TEXT");

	Platform_Window self {
		.ctx = ctx,
		.width  = desc.width,
		.height = desc.height,
		.metrics = _platform_linux_window_metrics(display, desc.width, desc.height),
		.input  = {},
		.focused = true,
		.started = true,
		.surface_valid = true,
		.surface_changed = true
	};
	self.input.text_input_events = array_init<Platform_Text_Input_Event>();
	return self;
}

void
platform_window_deinit(Platform_Window *self)
{
	Platform_Window_Context *ctx = self->ctx;

	// Set auto repeat keys back to on.
	::XAutoRepeatOn(ctx->display);
	_platform_linux_window_keep_screen_on_set(ctx, false);
	if (ctx->clipboard_owned)
		::xcb_set_selection_owner(ctx->connection, XCB_NONE, ctx->clipboard_atom, XCB_CURRENT_TIME);
	destroy(ctx->clipboard_items);
	::xcb_destroy_window(ctx->connection, ctx->window);

	memory::deallocate(ctx);
	self->ctx = nullptr;
	self->metrics = {};
	self->close_requested = true;
	self->started = false;
	self->surface_valid = false;
	_platform_linux_text_input_events_reset(self->input);
	array_deinit(self->input.text_input_events);
}

bool
platform_window_poll(Platform_Window *self)
{
	Platform_Window_Context *ctx = self->ctx;
	bool surface_changed = self->surface_changed;
	self->surface_changed = false;
	self->low_memory = false;
	self->save_state_requested = false;

	for (I32 i = 0; i < PLATFORM_KEY_COUNT; ++i)
	{
		self->input.keys[i].pressed       = false;
		self->input.keys[i].released      = false;
		self->input.keys[i].press_count   = 0;
		self->input.keys[i].release_count = 0;
	}
	self->input.mouse_wheel = 0.0f;
	_platform_linux_text_input_events_reset(self->input);

	while (xcb_generic_event_t *xcb_event = ::xcb_poll_for_event(ctx->connection))
	{
		switch (xcb_event->response_type & ~0x80)
		{
			case XCB_CLIENT_MESSAGE:
			{
				xcb_client_message_event_t *xcb_client_message = (xcb_client_message_event_t *)xcb_event;
				if (xcb_client_message->data.data32[0] == ctx->wm_delete_window_atom)
				{
					self->close_requested = true;
					self->surface_valid = false;
				}
				break;
			}
			case XCB_SELECTION_REQUEST:
			{
				_platform_linux_clipboard_handle_selection_request(ctx, (xcb_selection_request_event_t *)xcb_event);
				break;
			}
			case XCB_SELECTION_CLEAR:
			{
				xcb_selection_clear_event_t *selection_clear = (xcb_selection_clear_event_t *)xcb_event;
				if (selection_clear->selection == ctx->clipboard_atom)
				{
					ctx->clipboard_owned = false;
					destroy(ctx->clipboard_items);
				}
				break;
			}
			case XCB_FOCUS_IN:  self->focused = true;  break;
			case XCB_FOCUS_OUT: self->focused = false; break;
			case XCB_BUTTON_PRESS:
			{
				xcb_button_press_event_t *xcb_mouse_press_event = (xcb_button_press_event_t *)xcb_event;

				PLATFORM_KEY key = _platform_key_from_xcb_button(xcb_mouse_press_event->detail);
				if (key != PLATFORM_KEY_COUNT)
				{
					self->input.keys[key].pressed = true;
					self->input.keys[key].down    = true;
					self->input.keys[key].press_count++;
					if (key == PLATFORM_KEY_MOUSE_WHEEL_UP)
						self->input.mouse_wheel += 1.0f;
					else if (key == PLATFORM_KEY_MOUSE_WHEEL_DOWN)
						self->input.mouse_wheel -= 1.0f;
				}
				break;
			}
			case XCB_BUTTON_RELEASE:
			{
				xcb_button_release_event_t *xcb_mouse_release_event = (xcb_button_release_event_t *)xcb_event;

				PLATFORM_KEY key = _platform_key_from_xcb_button(xcb_mouse_release_event->detail);
				if (key != PLATFORM_KEY_COUNT)
				{
					self->input.keys[key].released = true;
					self->input.keys[key].down     = false;
					self->input.keys[key].release_count++;
				}
				break;
			}
			case XCB_KEY_PRESS:
			{
				xcb_key_press_event_t *xcb_key_press_event = (xcb_key_press_event_t *)xcb_event;
				I32 shift_level = (xcb_key_press_event->state & XCB_MOD_MASK_SHIFT) ? 1 : 0;
				KeySym key_sym = ::XkbKeycodeToKeysym(ctx->display, (KeyCode)xcb_key_press_event->detail, 0, 0);
				KeySym text_key_sym = ::XkbKeycodeToKeysym(ctx->display, (KeyCode)xcb_key_press_event->detail, 0, shift_level);

				PLATFORM_KEY key = _platform_key_from_key_sym(key_sym);
				if (key != PLATFORM_KEY_COUNT)
				{
					self->input.keys[key].pressed  = true;
					self->input.keys[key].down     = true;
					self->input.keys[key].press_count++;
				}
				if (self->text_input.enabled && text_key_sym >= XK_space && text_key_sym <= XK_asciitilde)
				{
					char text = (char)text_key_sym;
					array_push(self->input.text_input_events, Platform_Text_Input_Event {
						.type = PLATFORM_TEXT_INPUT_EVENT_COMMIT,
						.text = string_from(&text, &text + 1)
					});
				}
				break;
			}
			case XCB_KEY_RELEASE:
			{
				xcb_key_release_event_t *xcb_key_release_event = (xcb_key_release_event_t *)xcb_event;
				KeySym key_sym = ::XkbKeycodeToKeysym(ctx->display, (KeyCode)xcb_key_release_event->detail, 0, 0);

				PLATFORM_KEY key = _platform_key_from_key_sym(key_sym);
				if (key != PLATFORM_KEY_COUNT)
				{
					self->input.keys[key].released = true;
					self->input.keys[key].down     = false;
					self->input.keys[key].release_count++;
				}
				break;
			}
			case XCB_CONFIGURE_NOTIFY:
			{
				xcb_configure_notify_event_t *xcb_configure_notify_event = (xcb_configure_notify_event_t *)xcb_event;
				if (self->width != (U32)xcb_configure_notify_event->width || self->height != (U32)xcb_configure_notify_event->height)
				{
					self->width  = xcb_configure_notify_event->width;
					self->height = xcb_configure_notify_event->height;
					self->metrics = _platform_linux_window_metrics(ctx->display, self->width, self->height);
					surface_changed = true;
				}
				break;
			}
			default:
				break;
		}

		::free(xcb_event);
	}

	if (self->close_requested)
		return false;

	{
		// NOTE: Mouse movement.
		xcb_query_pointer_cookie_t xcb_query_pointer_cookie = ::xcb_query_pointer_unchecked(ctx->connection, ctx->window);
		xcb_query_pointer_reply_t *xcb_query_pointer_reply  = ::xcb_query_pointer_reply(ctx->connection, xcb_query_pointer_cookie, nullptr);

		I32 window_mouse_x = xcb_query_pointer_reply->win_x;
		I32 window_mouse_y = xcb_query_pointer_reply->win_y;
		if (window_mouse_x >= 0 && (U32)window_mouse_x < self->width && window_mouse_y >= 0 && (U32)window_mouse_y < self->height)
		{
			if (window_mouse_x != self->input.mouse_x || window_mouse_y != self->input.mouse_y)
			{
				// NOTE: We want mouse coords to start bottom-left.
				U32 mouse_point_y_inverted = (self->height - 1) - window_mouse_y;
				self->input.mouse_dx = window_mouse_x - self->input.mouse_x;
				self->input.mouse_dy = self->input.mouse_y - mouse_point_y_inverted;
				self->input.mouse_x  = window_mouse_x;
				self->input.mouse_y  = mouse_point_y_inverted;
			}
		}

		::free(xcb_query_pointer_reply);
	}

	self->paused = false;
	self->surface_valid = self->width > 0 && self->height > 0;
	self->surface_changed = surface_changed;
	return !self->close_requested;
}

Platform_Window_Native_Handles
platform_window_get_native_handles(Platform_Window *self)
{
	Platform_Window_Context *ctx = self->ctx;
	return Platform_Window_Native_Handles {
		.window = &ctx->window,
		.context = ctx->connection
	};
}

void
platform_window_set_title(Platform_Window *self, const char *title)
{
	Platform_Window_Context *ctx = self->ctx;

	::xcb_change_property(ctx->connection, XCB_PROP_MODE_REPLACE, ctx->window, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8, ::strlen(title), title);
}

void
platform_window_close(Platform_Window *self)
{
	Platform_Window_Context *ctx = self->ctx;
	self->close_requested = true;
	self->surface_valid = false;

	XEvent event;
	::memset(&event, 0, sizeof(event));
	event.xclient.type         = ClientMessage;
	event.xclient.window       = ctx->window;
	event.xclient.message_type = ::XInternAtom(ctx->display, "WM_PROTOCOLS", true);
	event.xclient.format       = 32;
	event.xclient.data.l[0]    = ::XInternAtom(ctx->display, "WM_DELETE_WINDOW", false);
	event.xclient.data.l[1]    = CurrentTime;
	::XSendEvent(ctx->display, ctx->window, false, NoEventMask, &event);
}

void
platform_window_presentation_set(Platform_Window &window, const Platform_Window_Presentation_Desc &desc)
{
	Platform_Window_Context *ctx = window.ctx;
	bool fullscreen = (desc.flags & (PLATFORM_WINDOW_PRESENTATION_FLAG_FULLSCREEN | PLATFORM_WINDOW_PRESENTATION_FLAG_IMMERSIVE)) != 0;
	_platform_linux_window_fullscreen_set(ctx, fullscreen);
	_platform_linux_window_keep_screen_on_set(ctx, (desc.flags & PLATFORM_WINDOW_PRESENTATION_FLAG_KEEP_SCREEN_ON) != 0);
	window.presentation = desc;
	window.surface_changed = true;
}

void
platform_window_text_input_set(Platform_Window &window, const Platform_Text_Input_Desc &desc)
{
	window.text_input = desc;
	window.text_input.text = {};
}

void
platform_set_current_directory()
{
	char module_path_relative[PATH_MAX + 1];
	::memset(module_path_relative, 0, sizeof(module_path_relative));

	char module_path_absolute[PATH_MAX + 1];
	::memset(module_path_absolute, 0, sizeof(module_path_absolute));

	[[maybe_unused]] I64 module_path_relative_length = ::readlink("/proc/self/exe", module_path_relative, sizeof(module_path_relative));
	validate(module_path_relative_length != -1 && module_path_relative_length < (I64)sizeof(module_path_relative), "[PLATFORM]: Failed to get relative path of the current executable.");

	[[maybe_unused]] char *path_absolute = ::realpath(module_path_relative, module_path_absolute);
	validate(path_absolute == module_path_absolute, "[PLATFORM]: Failed to get absolute path of the current executable.");

	char *last_slash = module_path_absolute;
	char *iterator = module_path_absolute;
	while (*iterator++)
	{
		if (*iterator == '/')
			last_slash = ++iterator;
	}
	*last_slash = '\0';

	[[maybe_unused]] I32 result = ::chdir(module_path_absolute);
	validate(result == 0, "[PLATFORM]: Failed to set current directory.");
	::strcpy(current_executable_directory, module_path_absolute);
}

U64
platform_path_get_file_size(String_View path)
{
	struct stat file_stat = {};
	if (_platform_linux_path_stat(path, &file_stat))
		return file_stat.st_size;
	return 0;
}

Platform_File_Handle
platform_file_open(String_View path, Platform_File_Mode mode)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_linux_path_string(path);
	if (path_string.data == nullptr)
		return PLATFORM_FILE_HANDLE_INVALID;

	int flags = 0;
	switch (mode)
	{
		case PLATFORM_FILE_MODE_READ:       flags = O_RDONLY;                     break;
		case PLATFORM_FILE_MODE_WRITE:      flags = O_WRONLY | O_CREAT | O_TRUNC; break;
		case PLATFORM_FILE_MODE_READ_WRITE: flags = O_RDWR   | O_CREAT;           break;
		case PLATFORM_FILE_MODE_APPEND:     flags = O_WRONLY | O_CREAT | O_APPEND; break;
	}
	int fd = ::open(path_string.data, flags, S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH);
	return fd == -1 ? PLATFORM_FILE_HANDLE_INVALID : (Platform_File_Handle)((intptr_t)fd + 1);
}

void
platform_file_close(Platform_File_Handle handle)
{
	if (handle)
		::close((int)((intptr_t)handle - 1));
}

U64
platform_file_read(Platform_File_Handle handle, void *data, U64 size)
{
	ssize_t bytes_read;
	do
	{
		bytes_read = ::read((int)((intptr_t)handle - 1), data, (size_t)u64_min(size, SSIZE_MAX));
	} while (bytes_read < 0 && errno == EINTR);

	return bytes_read < 0 ? 0 : (U64)bytes_read;
}

U64
platform_file_write(Platform_File_Handle handle, const void *data, U64 size)
{
	I32 fd = (I32)((intptr_t)handle - 1);
	U64 bytes_written = 0;
	while (bytes_written < size)
	{
		U64 bytes_to_write = u64_min(size - bytes_written, SSIZE_MAX);
		ssize_t count = ::write(fd, (const U8 *)data + bytes_written, (size_t)bytes_to_write);
		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			break;

		bytes_written += (U64)count;
	}
	return bytes_written;
}

bool
platform_file_seek(Platform_File_Handle handle, I64 offset, Platform_File_Seek_Origin origin)
{
	int whence = SEEK_SET;
	switch (origin)
	{
		case PLATFORM_FILE_SEEK_ORIGIN_BEGIN:   whence = SEEK_SET; break;
		case PLATFORM_FILE_SEEK_ORIGIN_CURRENT: whence = SEEK_CUR; break;
		case PLATFORM_FILE_SEEK_ORIGIN_END:     whence = SEEK_END; break;
	}
	return ::lseek((int)((intptr_t)handle - 1), (off_t)offset, whence) != (off_t)-1;
}

U64
platform_file_tell(Platform_File_Handle handle)
{
	return (U64)::lseek((int)((intptr_t)handle - 1), 0, SEEK_CUR);
}

U64
platform_file_size(Platform_File_Handle handle)
{
	struct stat st = {};
	if (::fstat((int)((intptr_t)handle - 1), &st) != 0 || !S_ISREG(st.st_mode))
		return U64_MAX;

	return (U64)st.st_size;
}

bool
platform_stream_supports_color(void *stream)
{
	const char *term = ::getenv("TERM");
	return ::isatty(::fileno((FILE *)stream)) != 0 && (term == nullptr || ::strcmp(term, "dumb") != 0);
}

struct Platform_IO_Cancellation
{
	I32 descriptors[2];
	Atomic<U32> cancelled;
};

Platform_IO_Cancellation *
platform_io_cancellation_init()
{
	Platform_IO_Cancellation *self = memory::allocate_zeroed<Platform_IO_Cancellation>();
	validate(::pipe(self->descriptors) == 0);
	for (I32 descriptor : self->descriptors)
	{
		validate(::fcntl(descriptor, F_SETFD, FD_CLOEXEC) == 0);
		validate(::fcntl(descriptor, F_SETFL, O_NONBLOCK) == 0);
	}
	return self;
}

void
platform_io_cancellation_deinit(Platform_IO_Cancellation *self)
{
	::close(self->descriptors[0]);
	::close(self->descriptors[1]);
	memory::deallocate(self);
}

void
platform_io_cancel(Platform_IO_Cancellation *self)
{
	if (atomic_exchange(self->cancelled, U32(1)) != 0)
		return;
	char signal = 1;
	I64 count;
	do
	{
		count = ::write(self->descriptors[1], &signal, 1);
	} while (count < 0 && errno == EINTR);
	validate(count == 1);
}

inline static I64
_platform_io_transfer(I32 descriptor, void *data, U64 size, bool writing, Platform_IO_Cancellation *cancellation)
{
	I32 flags = ::fcntl(descriptor, F_GETFL);
	if (flags < 0 || ::fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) < 0)
		return -1;
	DEFER({
		I32 error = errno;
		validate(::fcntl(descriptor, F_SETFL, flags) == 0);
		errno = error;
	});
	while (atomic_load(cancellation->cancelled) == 0)
	{
		pollfd descriptors[] = {{descriptor, (short)(writing ? POLLOUT : POLLIN), 0}, {cancellation->descriptors[0], POLLIN, 0}};
		I32 ready = ::poll(descriptors, 2, -1);
		if (ready < 0)
		{
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (descriptors[1].revents != 0)
			break;
		I64 count = writing ? ::write(descriptor, data, (size_t)u64_min(size, SSIZE_MAX)) : ::read(descriptor, data, (size_t)u64_min(size, SSIZE_MAX));
		if (count >= 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK))
			return count;
	}
	errno = ECANCELED;
	return -1;
}

U64
platform_stdin_read(void *data, U64 size, Platform_IO_Cancellation *cancellation)
{
	if (data == nullptr || size == 0)
		return 0;

	I64 count;
	do
	{
		count = cancellation ? _platform_io_transfer(STDIN_FILENO, data, size, false, cancellation) : ::read(STDIN_FILENO, data, (size_t)u64_min(size, SSIZE_MAX));
	} while (count < 0 && errno == EINTR);

	return count < 0 ? U64_MAX : (U64)count;
}

U64
platform_stdout_write(const void *data, U64 size, Platform_IO_Cancellation *cancellation)
{
	if (data == nullptr || size == 0)
		return 0;

	sigset_t blocked;
	::sigemptyset(&blocked);
	::sigaddset(&blocked, SIGPIPE);
	sigset_t previous;
	if (::pthread_sigmask(SIG_BLOCK, &blocked, &previous) != 0)
		return U64_MAX;

	DEFER(validate(::pthread_sigmask(SIG_SETMASK, &previous, nullptr) == 0));

	sigset_t pending;
	validate(::sigpending(&pending) == 0);
	bool had_sigpipe = ::sigismember(&pending, SIGPIPE) == 1;
	I64 count;
	do
	{
		count = cancellation ? _platform_io_transfer(STDOUT_FILENO, (void *)data, size, true, cancellation) : ::write(STDOUT_FILENO, data, (size_t)u64_min(size, SSIZE_MAX));
	} while (count < 0 && errno == EINTR);

	if (count < 0 && errno == EPIPE && !had_sigpipe)
	{
		validate(::sigpending(&pending) == 0);
		if (::sigismember(&pending, SIGPIPE) == 1)
		{
			I32 signal;
			validate(::sigwait(&blocked, &signal) == 0);
		}
	}

	return count <= 0 ? U64_MAX : (U64)count;
}

bool
platform_path_copy_file(String_View from, String_View to)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String from_string = _platform_linux_path_string(from);
	String to_string = _platform_linux_path_string(to);
	if (from_string.data == nullptr || to_string.data == nullptr)
		return false;

	I32 src_file = ::open(from_string.data, O_RDONLY);
	if (src_file < 0)
		return false;

	I32 dst_file = ::open(to_string.data, O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH);
	if (dst_file < 0)
	{
		::close(src_file);
		return false;
	}

	DEFER({
		::close(src_file);
		::close(dst_file);
	});

	return _platform_linux_copy_file_data(src_file, dst_file);
}

bool
platform_path_replace_file(String_View source, String_View destination)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String source_string = _platform_linux_path_string(source);
	String destination_string = _platform_linux_path_string(destination);
	if (source_string.data == nullptr || destination_string.data == nullptr)
		return false;

	return ::rename(source_string.data, destination_string.data) == 0;
}

bool
platform_path_delete_file(String_View path)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_linux_path_string(path);
	if (path_string.data == nullptr)
		return false;

	return ::unlink(path_string.data) == 0;
}

inline static I32
_platform_linux_hex_value(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

inline static String
_platform_linux_file_uri_to_path(const char *uri, memory::Allocator *allocator)
{
	if (uri == nullptr)
		return string_init(allocator);

	const char *prefix = "file://";
	U64 prefix_count = ::strlen(prefix);
	if (::strncmp(uri, prefix, prefix_count) != 0)
		return string_from(uri, allocator);

	const char *path = uri + prefix_count;
	if (::strncmp(path, "localhost/", 10) == 0)
		path += 9;

	String result = string_init(allocator);
	for (const char *at = path; *at != '\0'; ++at)
	{
		if (at[0] == '%' && at[1] != '\0' && at[2] != '\0')
		{
			I32 high = _platform_linux_hex_value(at[1]);
			I32 low = _platform_linux_hex_value(at[2]);
			if (high >= 0 && low >= 0)
			{
				string_append(result, (char)((high << 4) | low));
				at += 2;
				continue;
			}
		}

		string_append(result, *at);
	}
	return result;
}

inline static void
_platform_linux_portal_append_filter_patterns(DBusMessageIter *patterns_array, const char *patterns)
{
	const char *pattern = patterns;
	while (pattern && *pattern != '\0')
	{
		while (*pattern == ' ')
			++pattern;

		const char *pattern_end = pattern;
		while (*pattern_end != '\0' && *pattern_end != ';' && *pattern_end != ',')
			++pattern_end;

		if (pattern_end != pattern)
		{
			char pattern_buffer[256] = {};
			U64 pattern_count = u64_min((U64)(pattern_end - pattern), sizeof(pattern_buffer) - 1);
			::memcpy(pattern_buffer, pattern, pattern_count);

			DBusMessageIter pattern_struct = {};
			dbus_uint32_t pattern_type = 0;
			const char *pattern_string = pattern_buffer;
			dbus_message_iter_open_container(patterns_array, DBUS_TYPE_STRUCT, nullptr, &pattern_struct);
			dbus_message_iter_append_basic(&pattern_struct, DBUS_TYPE_UINT32, &pattern_type);
			dbus_message_iter_append_basic(&pattern_struct, DBUS_TYPE_STRING, &pattern_string);
			dbus_message_iter_close_container(patterns_array, &pattern_struct);
		}

		pattern = *pattern_end == '\0' ? pattern_end : pattern_end + 1;
	}
}

inline static void
_platform_linux_portal_append_filters(DBusMessageIter *options_array, const char *filters)
{
	if (filters == nullptr || filters[0] == '\0')
		return;

	DBusMessageIter dict_entry = {};
	DBusMessageIter variant = {};
	DBusMessageIter filters_array = {};
	const char *filters_key = "filters";
	dbus_message_iter_open_container(options_array, DBUS_TYPE_DICT_ENTRY, nullptr, &dict_entry);
	dbus_message_iter_append_basic(&dict_entry, DBUS_TYPE_STRING, &filters_key);
	dbus_message_iter_open_container(&dict_entry, DBUS_TYPE_VARIANT, "a(sa(us))", &variant);
	dbus_message_iter_open_container(&variant, DBUS_TYPE_ARRAY, "(sa(us))", &filters_array);

	const char *label = filters;
	while (label[0] != '\0')
	{
		const char *patterns = label + ::strlen(label) + 1;
		if (patterns[0] == '\0')
			break;

		DBusMessageIter filter_struct = {};
		DBusMessageIter patterns_array = {};
		dbus_message_iter_open_container(&filters_array, DBUS_TYPE_STRUCT, nullptr, &filter_struct);
		dbus_message_iter_append_basic(&filter_struct, DBUS_TYPE_STRING, &label);
		dbus_message_iter_open_container(&filter_struct, DBUS_TYPE_ARRAY, "(us)", &patterns_array);
		_platform_linux_portal_append_filter_patterns(&patterns_array, patterns);
		dbus_message_iter_close_container(&filter_struct, &patterns_array);
		dbus_message_iter_close_container(&filters_array, &filter_struct);

		label = patterns + ::strlen(patterns) + 1;
	}

	dbus_message_iter_close_container(&variant, &filters_array);
	dbus_message_iter_close_container(&dict_entry, &variant);
	dbus_message_iter_close_container(options_array, &dict_entry);
}

inline static void
_platform_linux_portal_append_string_option(DBusMessageIter *options_array, const char *key, const char *value)
{
	DBusMessageIter dict_entry = {};
	DBusMessageIter variant = {};
	dbus_message_iter_open_container(options_array, DBUS_TYPE_DICT_ENTRY, nullptr, &dict_entry);
	dbus_message_iter_append_basic(&dict_entry, DBUS_TYPE_STRING, &key);
	dbus_message_iter_open_container(&dict_entry, DBUS_TYPE_VARIANT, "s", &variant);
	dbus_message_iter_append_basic(&variant, DBUS_TYPE_STRING, &value);
	dbus_message_iter_close_container(&dict_entry, &variant);
	dbus_message_iter_close_container(options_array, &dict_entry);
}

inline static void
_platform_linux_portal_append_options(DBusMessageIter *args, const char *filters, bool directory, const char *current_name)
{
	DBusMessageIter options_array = {};
	dbus_message_iter_open_container(args, DBUS_TYPE_ARRAY, "{sv}", &options_array);
	if (directory)
	{
		DBusMessageIter dict_entry = {};
		DBusMessageIter variant = {};
		const char *directory_key = "directory";
		dbus_bool_t directory_value = true;
		dbus_message_iter_open_container(&options_array, DBUS_TYPE_DICT_ENTRY, nullptr, &dict_entry);
		dbus_message_iter_append_basic(&dict_entry, DBUS_TYPE_STRING, &directory_key);
		dbus_message_iter_open_container(&dict_entry, DBUS_TYPE_VARIANT, "b", &variant);
		dbus_message_iter_append_basic(&variant, DBUS_TYPE_BOOLEAN, &directory_value);
		dbus_message_iter_close_container(&dict_entry, &variant);
		dbus_message_iter_close_container(&options_array, &dict_entry);
	}
	else
	{
		_platform_linux_portal_append_filters(&options_array, filters);
	}
	if (current_name && current_name[0] != '\0')
		_platform_linux_portal_append_string_option(&options_array, "current_name", current_name);
	dbus_message_iter_close_container(args, &options_array);
}

inline static String
_platform_linux_portal_response_path(DBusMessage *message, memory::Allocator *allocator)
{
	DBusMessageIter args = {};
	if (!dbus_message_iter_init(message, &args) || dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_UINT32)
		return string_init(allocator);

	dbus_uint32_t response = 1;
	dbus_message_iter_get_basic(&args, &response);
	if (response != 0 || !dbus_message_iter_next(&args) || dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_ARRAY)
		return string_init(allocator);

	DBusMessageIter results = {};
	dbus_message_iter_recurse(&args, &results);
	while (dbus_message_iter_get_arg_type(&results) == DBUS_TYPE_DICT_ENTRY)
	{
		DBusMessageIter entry = {};
		dbus_message_iter_recurse(&results, &entry);
		if (dbus_message_iter_get_arg_type(&entry) == DBUS_TYPE_STRING)
		{
			const char *key = nullptr;
			dbus_message_iter_get_basic(&entry, &key);
			if (key && ::strcmp(key, "uris") == 0 && dbus_message_iter_next(&entry) && dbus_message_iter_get_arg_type(&entry) == DBUS_TYPE_VARIANT)
			{
				DBusMessageIter variant = {};
				dbus_message_iter_recurse(&entry, &variant);
				if (dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_ARRAY)
				{
					DBusMessageIter uris = {};
					dbus_message_iter_recurse(&variant, &uris);
					if (dbus_message_iter_get_arg_type(&uris) == DBUS_TYPE_STRING)
					{
						const char *uri = nullptr;
						dbus_message_iter_get_basic(&uris, &uri);
						return _platform_linux_file_uri_to_path(uri, allocator);
					}
				}
			}
		}

		dbus_message_iter_next(&results);
	}

	return string_init(allocator);
}

inline static String
_platform_linux_portal_file_dialog_run(Platform_Window &window, const char *method, const char *title, const char *filters, bool directory, const char *current_name, memory::Allocator *allocator)
{
	validate(window.ctx != nullptr, "[PLATFORM][LINUX]: Dialog requires an initialized platform window.");
	DBusError error = {};
	dbus_error_init(&error);
	DBusConnection *connection = dbus_bus_get(DBUS_BUS_SESSION, &error);
	if (dbus_error_is_set(&error) || connection == nullptr)
	{
		dbus_error_free(&error);
		return string_init(allocator);
	}
	DEFER(dbus_connection_unref(connection););

	DBusMessage *message = dbus_message_new_method_call("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.FileChooser", method);
	if (message == nullptr)
		return string_init(allocator);
	DEFER(dbus_message_unref(message););

	char parent_window_value[32] = {};
	::snprintf(parent_window_value, sizeof(parent_window_value), "x11:%x", (U32)window.ctx->window);
	const char *parent_window = parent_window_value;
	DBusMessageIter args = {};
	dbus_message_iter_init_append(message, &args);
	dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &parent_window);
	dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &title);
	_platform_linux_portal_append_options(&args, filters, directory, current_name);

	DBusMessage *reply = dbus_connection_send_with_reply_and_block(connection, message, 30000, &error);
	if (dbus_error_is_set(&error) || reply == nullptr)
	{
		dbus_error_free(&error);
		return string_init(allocator);
	}
	DEFER(dbus_message_unref(reply););

	const char *handle_path = nullptr;
	if (!dbus_message_get_args(reply, &error, DBUS_TYPE_OBJECT_PATH, &handle_path, DBUS_TYPE_INVALID) || handle_path == nullptr)
	{
		dbus_error_free(&error);
		return string_init(allocator);
	}

	char match_rule[1024] = {};
	::snprintf(match_rule, sizeof(match_rule), "type='signal',interface='org.freedesktop.portal.Request',member='Response',path='%s'", handle_path);
	dbus_bus_add_match(connection, match_rule, &error);
	if (dbus_error_is_set(&error))
	{
		dbus_error_free(&error);
		return string_init(allocator);
	}
	DEFER({
		dbus_bus_remove_match(connection, match_rule, nullptr);
		dbus_connection_flush(connection);
	});
	dbus_connection_flush(connection);

	while (true)
	{
		dbus_connection_read_write(connection, -1);
		DBusMessage *signal = dbus_connection_pop_message(connection);
		if (signal == nullptr)
			continue;
		DEFER(dbus_message_unref(signal););

		const char *signal_path = dbus_message_get_path(signal);
		if (signal_path && dbus_message_is_signal(signal, "org.freedesktop.portal.Request", "Response") && ::strcmp(signal_path, handle_path) == 0)
			return _platform_linux_portal_response_path(signal, allocator);
	}
}

String
platform_file_dialog_open(Platform_Window &window, const char *filters, memory::Allocator *allocator)
{
	return _platform_linux_portal_file_dialog_run(window, "OpenFile", "Open File", filters, false, nullptr, allocator);
}

bool
platform_file_dialog_save(Platform_Window &window, const String &suggested_name, View<const U8> data, const char *filters)
{
	validate(window.ctx != nullptr, "[PLATFORM][LINUX]: File save dialog requires an initialized platform window.");
	validate(data.data != nullptr || data.count == 0, "[PLATFORM][LINUX]: File save data is invalid.");

	String destination_path = _platform_linux_portal_file_dialog_run(window, "SaveFile", "Save File", filters, false, suggested_name.data, memory::temp_allocator());
	if (destination_path.count == 0)
		return false;
	DEFER(string_deinit(destination_path));

	Platform_File_Handle file = platform_file_open(destination_path, PLATFORM_FILE_MODE_WRITE);
	if (file == PLATFORM_FILE_HANDLE_INVALID)
		return false;
	DEFER(platform_file_close(file));

	U64 bytes_written = 0;
	while (bytes_written < data.count)
	{
		U64 write_size = platform_file_write(file, data.data + bytes_written, data.count - bytes_written);
		if (write_size == 0)
			return false;
		bytes_written += write_size;
	}
	return true;
}

String
platform_directory_dialog_open(Platform_Window &window, memory::Allocator *allocator)
{
	return _platform_linux_portal_file_dialog_run(window, "OpenFile", "Open Directory", nullptr, true, nullptr, allocator);
}

struct Platform_Linux_Clipboard_Data
{
	xcb_atom_t type;
	I32 format;
};

inline static Platform_Linux_Clipboard_Data
_platform_linux_clipboard_read_target(xcb_connection_t *connection, xcb_window_t window, xcb_atom_t clipboard, xcb_atom_t target, xcb_atom_t property, Array<U8> &data)
{
	Platform_Linux_Clipboard_Data result {
		.type = XCB_ATOM_NONE,
		.format = 0
	};
	array_clear(data);

	::xcb_delete_property(connection, window, property);
	::xcb_convert_selection(connection, window, clipboard, target, property, XCB_CURRENT_TIME);
	::xcb_flush(connection);

	I32 fd = ::xcb_get_file_descriptor(connection);
	if (fd < 0)
		return result;

	while (true)
	{
		while (xcb_generic_event_t *event = ::xcb_poll_for_event(connection))
		{
			DEFER(::free(event););
			if ((event->response_type & ~0x80) != XCB_SELECTION_NOTIFY)
				continue;

			xcb_selection_notify_event_t *notify = (xcb_selection_notify_event_t *)event;
			if (notify->selection != clipboard || notify->target != target)
				continue;

			if (notify->property == XCB_ATOM_NONE)
				return result;

			xcb_get_property_cookie_t cookie = ::xcb_get_property(connection, false, window, property, XCB_GET_PROPERTY_TYPE_ANY, 0, U32_MAX / 4);
			xcb_get_property_reply_t *reply = ::xcb_get_property_reply(connection, cookie, nullptr);
			if (reply == nullptr)
				return result;
			DEFER(::free(reply););

			I32 value_length = ::xcb_get_property_value_length(reply);
			result.type = reply->type;
			result.format = reply->format;
			array_resize(data, (U64)value_length);
			if (value_length > 0)
				::memcpy(data.data, ::xcb_get_property_value(reply), (U64)value_length);
			return result;
		}

		fd_set read_fds = {};
		FD_ZERO(&read_fds);
		FD_SET(fd, &read_fds);
		timeval timeout = {};
		timeout.tv_sec = 5;
		I32 select_result = ::select(fd + 1, &read_fds, nullptr, nullptr, &timeout);
		if (select_result == 0)
			return result;
		if (select_result < 0 && errno != EINTR)
			return result;
	}
}

inline static bool
_platform_linux_clipboard_create_read_window(xcb_connection_t **connection, xcb_window_t *window)
{
	I32 screen_index = 0;
	*connection = ::xcb_connect(nullptr, &screen_index);
	if (*connection == nullptr || ::xcb_connection_has_error(*connection))
	{
		if (*connection)
			::xcb_disconnect(*connection);
		*connection = nullptr;
		return false;
	}

	const xcb_setup_t *setup = ::xcb_get_setup(*connection);
	xcb_screen_iterator_t iterator = ::xcb_setup_roots_iterator(setup);
	for (I32 i = 0; i < screen_index; ++i)
		::xcb_screen_next(&iterator);
	xcb_screen_t *screen = iterator.data;

	*window = ::xcb_generate_id(*connection);
	U32 event_mask = XCB_EVENT_MASK_PROPERTY_CHANGE;
	::xcb_create_window(*connection, XCB_COPY_FROM_PARENT, *window, screen->root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, screen->root_visual, XCB_CW_EVENT_MASK, &event_mask);
	return true;
}

inline static String
_platform_linux_clipboard_media_type_from_atom(xcb_connection_t *connection, xcb_atom_t atom, xcb_atom_t targets_atom, xcb_atom_t utf8_string_atom, xcb_atom_t text_atom, memory::Allocator *allocator)
{
	if (atom == XCB_ATOM_NONE || atom == targets_atom)
		return string_init(allocator);

	if (atom == utf8_string_atom || atom == text_atom || atom == XCB_ATOM_STRING)
		return string_from(PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8, allocator);

	xcb_get_atom_name_cookie_t cookie = ::xcb_get_atom_name(connection, atom);
	xcb_get_atom_name_reply_t *reply = ::xcb_get_atom_name_reply(connection, cookie, nullptr);
	if (reply == nullptr)
		return string_init(allocator);
	DEFER(::free(reply););

	const char *name = ::xcb_get_atom_name_name(reply);
	I32 name_length = ::xcb_get_atom_name_name_length(reply);
	for (I32 i = 0; i < name_length; ++i)
		if (name[i] == '/')
			return string_from(name, name + name_length, allocator);

	return string_init(allocator);
}

inline static Platform_Linux_Clipboard_Item *
_platform_linux_clipboard_find_item_by_media_type(Platform_Window_Context *ctx, const String &media_type)
{
	if (_platform_clipboard_media_type_is_text(media_type))
		return _platform_linux_clipboard_find_text_item(ctx);

	for (U64 i = 0; i < ctx->clipboard_items.count; ++i)
		if (ctx->clipboard_items[i].media_type == media_type)
			return ctx->clipboard_items.data + i;
	return nullptr;
}

Array<String>
platform_window_clipboard_query_media_types(Platform_Window &window, memory::Allocator *allocator)
{
	validate(window.ctx != nullptr, "[PLATFORM][LINUX]: Clipboard read requires an initialized platform window.");

	Array<String> media_types = array_init<String>(allocator);
	Platform_Window_Context *ctx = window.ctx;
	if (ctx->clipboard_owned)
	{
		for (U64 i = 0; i < ctx->clipboard_items.count; ++i)
			if (!_platform_clipboard_media_type_exists(media_types, ctx->clipboard_items[i].media_type))
				array_push(media_types, string_copy(ctx->clipboard_items[i].media_type, allocator));
		return media_types;
	}

	xcb_connection_t *connection = nullptr;
	xcb_window_t read_window = XCB_NONE;
	if (!_platform_linux_clipboard_create_read_window(&connection, &read_window))
		return media_types;
	DEFER(::xcb_disconnect(connection););
	DEFER(::xcb_destroy_window(connection, read_window););

	xcb_atom_t clipboard = _platform_linux_intern_atom(connection, "CLIPBOARD");
	xcb_atom_t targets = _platform_linux_intern_atom(connection, "TARGETS");
	xcb_atom_t utf8_string = _platform_linux_intern_atom(connection, "UTF8_STRING");
	xcb_atom_t text = _platform_linux_intern_atom(connection, "TEXT");
	xcb_atom_t property = _platform_linux_intern_atom(connection, "CORE_CLIPBOARD_READ");
	if (clipboard == XCB_ATOM_NONE || targets == XCB_ATOM_NONE || utf8_string == XCB_ATOM_NONE || property == XCB_ATOM_NONE)
		return media_types;

	Array<U8> data = array_init<U8>(memory::temp_allocator());
	Platform_Linux_Clipboard_Data result = _platform_linux_clipboard_read_target(connection, read_window, clipboard, targets, property, data);
	if (result.format != 32 || data.count == 0)
		return media_types;

	U64 atom_count = data.count / sizeof(xcb_atom_t);
	xcb_atom_t *atoms = (xcb_atom_t *)data.data;
	for (U64 i = 0; i < atom_count; ++i)
	{
		String media_type = _platform_linux_clipboard_media_type_from_atom(connection, atoms[i], targets, utf8_string, text, memory::temp_allocator());
		if (media_type.count > 0 && !_platform_clipboard_media_type_exists(media_types, media_type))
			array_push(media_types, string_copy(media_type, allocator));
	}

	return media_types;
}

bool
platform_window_clipboard_item_read(Platform_Window &window, const String &media_type, Array<U8> &data)
{
	validate(window.ctx != nullptr, "[PLATFORM][LINUX]: Clipboard read requires an initialized platform window.");
	validate(data.allocator != nullptr, "[PLATFORM][LINUX]: Clipboard read requires initialized output data.");
	array_clear(data);

	Platform_Window_Context *ctx = window.ctx;
	if (ctx->clipboard_owned)
	{
		Platform_Linux_Clipboard_Item *item = _platform_linux_clipboard_find_item_by_media_type(ctx, media_type);
		if (item == nullptr)
			return false;
		array_resize(data, item->data.count);
		if (data.count > 0)
			::memcpy(data.data, item->data.data, data.count);
		return true;
	}

	xcb_connection_t *connection = nullptr;
	xcb_window_t read_window = XCB_NONE;
	if (!_platform_linux_clipboard_create_read_window(&connection, &read_window))
		return false;
	DEFER(::xcb_disconnect(connection););
	DEFER(::xcb_destroy_window(connection, read_window););

	xcb_atom_t clipboard = _platform_linux_intern_atom(connection, "CLIPBOARD");
	xcb_atom_t utf8_string = _platform_linux_intern_atom(connection, "UTF8_STRING");
	xcb_atom_t text = _platform_linux_intern_atom(connection, "TEXT");
	xcb_atom_t property = _platform_linux_intern_atom(connection, "CORE_CLIPBOARD_READ");
	if (clipboard == XCB_ATOM_NONE || utf8_string == XCB_ATOM_NONE || property == XCB_ATOM_NONE)
		return false;

	xcb_atom_t target = _platform_linux_intern_atom(connection, media_type.data);
	Platform_Linux_Clipboard_Data result = {};
	if (target != XCB_ATOM_NONE)
		result = _platform_linux_clipboard_read_target(connection, read_window, clipboard, target, property, data);
	if (result.type == XCB_ATOM_NONE && _platform_clipboard_media_type_is_text(media_type))
		result = _platform_linux_clipboard_read_target(connection, read_window, clipboard, utf8_string, property, data);
	if (result.type == XCB_ATOM_NONE && _platform_clipboard_media_type_is_text(media_type) && text != XCB_ATOM_NONE)
		result = _platform_linux_clipboard_read_target(connection, read_window, clipboard, text, property, data);
	if (result.type == XCB_ATOM_NONE && _platform_clipboard_media_type_is_text(media_type))
		result = _platform_linux_clipboard_read_target(connection, read_window, clipboard, XCB_ATOM_STRING, property, data);

	if (result.type == XCB_ATOM_NONE || result.format != 8)
	{
		array_clear(data);
		return false;
	}
	return true;
}

bool
platform_window_clipboard_item_write(Platform_Window &window, const Platform_Clipboard_Item_Desc *items, U32 item_count)
{
	validate(window.ctx != nullptr, "[PLATFORM][LINUX]: Clipboard write requires an initialized platform window.");
	if (items == nullptr || item_count == 0)
		return false;

	Platform_Window_Context *ctx = window.ctx;
	Array<Platform_Linux_Clipboard_Item> prepared = array_init_with_capacity<Platform_Linux_Clipboard_Item>(item_count, memory::heap_allocator());
	DEFER(destroy(prepared));

	for (U32 i = 0; i < item_count; ++i)
	{
		if (items[i].media_type.count == 0 || items[i].data.count > U32_MAX || (items[i].data.count > 0 && items[i].data.data == nullptr))
			return false;

		xcb_atom_t atom = _platform_linux_intern_atom(ctx->connection, items[i].media_type.data);
		if (atom == XCB_ATOM_NONE)
			return false;

		Platform_Linux_Clipboard_Item item {
			.media_type = string_copy(items[i].media_type, memory::heap_allocator()),
			.data = array_init_with_count<U8>(items[i].data.count, memory::heap_allocator()),
			.atom = atom
		};
		if (item.data.count > 0)
			::memcpy(item.data.data, items[i].data.data, item.data.count);
		array_push(prepared, item);
	}

	::xcb_set_selection_owner(ctx->connection, ctx->window, ctx->clipboard_atom, XCB_CURRENT_TIME);
	xcb_get_selection_owner_cookie_t cookie = ::xcb_get_selection_owner(ctx->connection, ctx->clipboard_atom);
	xcb_get_selection_owner_reply_t *reply = ::xcb_get_selection_owner_reply(ctx->connection, cookie, nullptr);
	DEFER(if (reply) ::free(reply););

	if (reply == nullptr || reply->owner != ctx->window)
	{
		ctx->clipboard_owned = false;
		destroy(ctx->clipboard_items);
		return false;
	}

	destroy(ctx->clipboard_items);
	ctx->clipboard_items = prepared;
	prepared = {};
	ctx->clipboard_owned = true;
	::xcb_flush(ctx->connection);
	return true;
}

U64
platform_query_microseconds()
{
	struct timespec time;
	[[maybe_unused]] I32 result = clock_gettime(CLOCK_MONOTONIC, &time);
	validate(result == 0, "[PLATFORM]: Failed to query clock.");
	return time.tv_sec * 1000000 + time.tv_nsec * 0.001;
}

U32
platform_callstack_capture([[maybe_unused]] void **callstack, [[maybe_unused]] U32 frame_count)
{
#if DEBUG
	::memset(callstack, 0, frame_count * sizeof(*callstack));
	return ::backtrace(callstack, frame_count);
#else
	return 0;
#endif
}

#if DEBUG
inline static void
_platform_callstack_copy_string(char *dst, U64 dst_size, const char *src)
{
	if (dst_size == 0)
		return;

	U64 i = 0;
	if (src)
	{
		for (; i + 1 < dst_size && src[i] != '\0'; ++i)
			dst[i] = src[i];
	}
	dst[i] = '\0';
}
#endif

void
platform_callstack_resolve([[maybe_unused]] void **callstack, [[maybe_unused]] Platform_Callstack_Frame *frames, [[maybe_unused]] U32 frame_count)
{
#if DEBUG
	char **symbols = ::backtrace_symbols(callstack, frame_count);
	for (U32 i = 0; i < frame_count; ++i)
	{
		Platform_Callstack_Frame *frame = frames + i;
		frame->address      = callstack[i];
		frame->line         = 0;
		frame->symbol_found = symbols != nullptr;
		frame->line_found   = false;
		frame->symbol[0]    = '\0';
		frame->file[0]      = '\0';
		if (symbols)
			_platform_callstack_copy_string(frame->symbol, PLATFORM_CALLSTACK_SYMBOL_LENGTH, symbols[i]);
	}
	if (symbols)
		::free(symbols);
#endif
}