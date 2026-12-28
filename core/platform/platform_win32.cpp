#include "core/platform/platform.h"

#include "core/defer.h"
#include "core/formatter.h"
#include "core/validate.h"
#include "core/math/u64.h"
#include "core/memory/allocator.h"
#include "core/containers/array.h"

#define NOMINMAX
#include <Windows.h>
#include <bcrypt.h>
#include <DbgHelp.h>
#include <ShlObj.h>
#include <io.h>
#include <math.h>
#include <stdio.h>

inline static Platform_Window_Orientation
_platform_win32_window_orientation(U32 width, U32 height)
{
	if (width == 0 || height == 0)
		return PLATFORM_WINDOW_ORIENTATION_UNKNOWN;
	return width >= height ? PLATFORM_WINDOW_ORIENTATION_LANDSCAPE : PLATFORM_WINDOW_ORIENTATION_PORTRAIT;
}

inline static Platform_Window_Metrics
_platform_win32_window_metrics(HWND window, U32 width, U32 height)
{
	F32 dpi_x = 96.0f;
	F32 dpi_y = 96.0f;
	HDC dc = ::GetDC(window);
	if (dc)
	{
		dpi_x = (F32)::GetDeviceCaps(dc, LOGPIXELSX);
		dpi_y = (F32)::GetDeviceCaps(dc, LOGPIXELSY);
		::ReleaseDC(window, dc);
	}

	return Platform_Window_Metrics {
		.content_rect = Platform_Window_Rect { .x = 0, .y = 0, .width = width, .height = height },
		.safe_area = {},
		.density_scale = dpi_x / 96.0f,
		.dpi_x = dpi_x,
		.dpi_y = dpi_y,
		.orientation = _platform_win32_window_orientation(width, height)
	};
}

inline static PLATFORM_KEY
_platform_key_from_msg(MSG msg)
{
	switch (msg.message)
	{
		case WM_LBUTTONDOWN: return PLATFORM_KEY_MOUSE_LEFT;
		case WM_LBUTTONUP:   return PLATFORM_KEY_MOUSE_LEFT;
		case WM_MBUTTONDOWN: return PLATFORM_KEY_MOUSE_MIDDLE;
		case WM_MBUTTONUP:   return PLATFORM_KEY_MOUSE_MIDDLE;
		case WM_RBUTTONDOWN: return PLATFORM_KEY_MOUSE_RIGHT;
		case WM_RBUTTONUP:   return PLATFORM_KEY_MOUSE_RIGHT;
		case WM_MOUSEWHEEL:  return (GET_WHEEL_DELTA_WPARAM(msg.wParam) > 0)? PLATFORM_KEY_MOUSE_WHEEL_UP : PLATFORM_KEY_MOUSE_WHEEL_DOWN;
	}
	return PLATFORM_KEY_COUNT;
}

inline static void
_platform_win32_text_input_events_reset(Platform_Input &input)
{
	for (U64 i = 0; i < input.text_input_events.count; ++i)
	{
		string_deinit(input.text_input_events[i].text);
		input.text_input_events[i] = {};
	}
	input.text_input_events.count = 0;
}

inline static void
_platform_win32_text_input_push_utf16(Platform_Window &window, U16 &pending_surrogate, wchar_t character)
{
	if (!window.text_input.enabled)
		return;

	wchar_t text_wide[2] = {};
	I32 text_wide_count = 1;
	if (character == L'\r')
	{
		text_wide[0] = L'\n';
		pending_surrogate = 0;
	}
	else if (character >= 0xd800 && character <= 0xdbff)
	{
		pending_surrogate = (U16)character;
		return;
	}
	else if (character >= 0xdc00 && character <= 0xdfff)
	{
		if (pending_surrogate == 0)
			return;

		text_wide[0] = (wchar_t)pending_surrogate;
		text_wide[1] = character;
		text_wide_count = 2;
		pending_surrogate = 0;
	}
	else
	{
		text_wide[0] = character;
		pending_surrogate = 0;
	}

	I32 utf8_count = ::WideCharToMultiByte(CP_UTF8, 0, text_wide, text_wide_count, nullptr, 0, nullptr, nullptr);
	if (utf8_count <= 0)
		return;

	char text[8] = {};
	::WideCharToMultiByte(CP_UTF8, 0, text_wide, text_wide_count, text, utf8_count, nullptr, nullptr);
	array_push(window.input.text_input_events, Platform_Text_Input_Event {
		.type = PLATFORM_TEXT_INPUT_EVENT_COMMIT,
		.text = string_from(text, text + utf8_count)
	});
}

inline static PLATFORM_KEY
_platform_key_from_wparam(WPARAM wparam)
{
	switch (wparam)
	{
		case 'A':           return PLATFORM_KEY_A;
		case 'B':           return PLATFORM_KEY_B;
		case 'C':           return PLATFORM_KEY_C;
		case 'D':           return PLATFORM_KEY_D;
		case 'E':           return PLATFORM_KEY_E;
		case 'F':           return PLATFORM_KEY_F;
		case 'G':           return PLATFORM_KEY_G;
		case 'H':           return PLATFORM_KEY_H;
		case 'I':           return PLATFORM_KEY_I;
		case 'J':           return PLATFORM_KEY_J;
		case 'K':           return PLATFORM_KEY_K;
		case 'L':           return PLATFORM_KEY_L;
		case 'M':           return PLATFORM_KEY_M;
		case 'N':           return PLATFORM_KEY_N;
		case 'O':           return PLATFORM_KEY_O;
		case 'P':           return PLATFORM_KEY_P;
		case 'Q':           return PLATFORM_KEY_Q;
		case 'R':           return PLATFORM_KEY_R;
		case 'S':           return PLATFORM_KEY_S;
		case 'T':           return PLATFORM_KEY_T;
		case 'U':           return PLATFORM_KEY_U;
		case 'V':           return PLATFORM_KEY_V;
		case 'W':           return PLATFORM_KEY_W;
		case 'X':           return PLATFORM_KEY_X;
		case 'Y':           return PLATFORM_KEY_Y;
		case 'Z':           return PLATFORM_KEY_Z;
		case '0':           return PLATFORM_KEY_NUM_0;
		case '1':           return PLATFORM_KEY_NUM_1;
		case '2':           return PLATFORM_KEY_NUM_2;
		case '3':           return PLATFORM_KEY_NUM_3;
		case '4':           return PLATFORM_KEY_NUM_4;
		case '5':           return PLATFORM_KEY_NUM_5;
		case '6':           return PLATFORM_KEY_NUM_6;
		case '7':           return PLATFORM_KEY_NUM_7;
		case '8':           return PLATFORM_KEY_NUM_8;
		case '9':           return PLATFORM_KEY_NUM_9;
		case VK_NUMPAD0:    return PLATFORM_KEY_NUMPAD_0;
		case VK_NUMPAD1:    return PLATFORM_KEY_NUMPAD_1;
		case VK_NUMPAD2:    return PLATFORM_KEY_NUMPAD_2;
		case VK_NUMPAD3:    return PLATFORM_KEY_NUMPAD_3;
		case VK_NUMPAD4:    return PLATFORM_KEY_NUMPAD_4;
		case VK_NUMPAD5:    return PLATFORM_KEY_NUMPAD_5;
		case VK_NUMPAD6:    return PLATFORM_KEY_NUMPAD_6;
		case VK_NUMPAD7:    return PLATFORM_KEY_NUMPAD_7;
		case VK_NUMPAD8:    return PLATFORM_KEY_NUMPAD_8;
		case VK_NUMPAD9:    return PLATFORM_KEY_NUMPAD_9;
		case VK_F1:         return PLATFORM_KEY_F1;
		case VK_F2:         return PLATFORM_KEY_F2;
		case VK_F3:         return PLATFORM_KEY_F3;
		case VK_F4:         return PLATFORM_KEY_F4;
		case VK_F5:         return PLATFORM_KEY_F5;
		case VK_F6:         return PLATFORM_KEY_F6;
		case VK_F7:         return PLATFORM_KEY_F7;
		case VK_F8:         return PLATFORM_KEY_F8;
		case VK_F9:         return PLATFORM_KEY_F9;
		case VK_F10:        return PLATFORM_KEY_F10;
		case VK_F11:        return PLATFORM_KEY_F11;
		case VK_F12:        return PLATFORM_KEY_F12;
		case VK_UP:         return PLATFORM_KEY_ARROW_UP;
		case VK_DOWN:       return PLATFORM_KEY_ARROW_DOWN;
		case VK_LEFT:       return PLATFORM_KEY_ARROW_LEFT;
		case VK_RIGHT:      return PLATFORM_KEY_ARROW_RIGHT;
		case VK_SHIFT:      return PLATFORM_KEY_SHIFT_LEFT;
		case VK_LSHIFT:     return PLATFORM_KEY_SHIFT_LEFT;
		case VK_RSHIFT:     return PLATFORM_KEY_SHIFT_RIGHT;
		case VK_CONTROL:    return PLATFORM_KEY_CONTROL_LEFT;
		case VK_LCONTROL:   return PLATFORM_KEY_CONTROL_LEFT;
		case VK_RCONTROL:   return PLATFORM_KEY_CONTROL_RIGHT;
		case VK_MENU:       return PLATFORM_KEY_ALT_LEFT;
		case VK_LMENU:      return PLATFORM_KEY_ALT_LEFT;
		case VK_RMENU:      return PLATFORM_KEY_ALT_RIGHT;
		case VK_BACK:       return PLATFORM_KEY_BACKSPACE;
		case VK_TAB:        return PLATFORM_KEY_TAB;
		case VK_RETURN:     return PLATFORM_KEY_ENTER;
		case VK_ESCAPE:     return PLATFORM_KEY_ESCAPE;
		case VK_DELETE:     return PLATFORM_KEY_DELETE;
		case VK_INSERT:     return PLATFORM_KEY_INSERT;
		case VK_HOME:       return PLATFORM_KEY_HOME;
		case VK_END:        return PLATFORM_KEY_END;
		case VK_PRIOR:      return PLATFORM_KEY_PAGE_UP;
		case VK_NEXT:       return PLATFORM_KEY_PAGE_DOWN;
		case VK_OEM_2:      return PLATFORM_KEY_SLASH;
		case VK_OEM_5:      return PLATFORM_KEY_BACKSLASH;
		case VK_OEM_4:      return PLATFORM_KEY_BRACKET_LEFT;
		case VK_OEM_6:      return PLATFORM_KEY_BRACKET_RIGHT;
		case VK_OEM_3:      return PLATFORM_KEY_BACKQUOTE;
		case VK_OEM_PERIOD: return PLATFORM_KEY_PERIOD;
		case VK_OEM_MINUS:  return PLATFORM_KEY_MINUS;
		case VK_OEM_PLUS:   return PLATFORM_KEY_EQUAL;
		case VK_OEM_COMMA:  return PLATFORM_KEY_COMMA;
		case VK_OEM_1:      return PLATFORM_KEY_SEMICOLON;
		case VK_SPACE:      return PLATFORM_KEY_SPACE;
	}
	return PLATFORM_KEY_COUNT;
}

LRESULT CALLBACK
_window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
	switch (msg)
	{
		case WM_CLOSE:
		case WM_DESTROY:
		{
			PostQuitMessage(0);
			return 0;
		}
	}

	return DefWindowProc(hwnd, msg, wparam, lparam);
}

inline static String
_platform_win32_path_string(String_View path)
{
	// An embedded null would make the OS use only the prefix of the path.
	if (string_find_first_of(path, '\0') != U64_MAX)
		return {};

	return string_from(path, memory::temp_allocator());
}

inline static DWORD
_platform_win32_path_get_attributes(String_View path)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_win32_path_string(path);
	if (path_string.data == nullptr)
		return INVALID_FILE_ATTRIBUTES;

	return ::GetFileAttributes(path_string.data);
}

inline static String
_platform_win32_path_trimmed(String_View path)
{
	String source = _platform_win32_path_string(path);
	while (source.count > 1 && (source[source.count - 1] == '/' || source[source.count - 1] == '\\'))
	{
		if (source.count == 3 && source[1] == ':')
			break;
		string_resize(source, source.count - 1);
	}

	if (source.count != path.count && !platform_path_is_directory(source))
		return {};
	return source;
}

inline static bool
_platform_win32_extension_matches(String_View file_name, String_View extension_filter)
{
	if (extension_filter.count == 0)
		return true;

	U64 extension_position = string_find_last_of(file_name, '.');
	if (extension_position == U64(-1))
		return false;

	return view_from(file_name.data + extension_position + 1, file_name.count - extension_position - 1) == extension_filter;
}

inline static String
_platform_win32_path_join(String_View directory, String_View name, memory::Allocator *allocator)
{
	if (directory.count == 0 || name.count == 0)
		return string_init(allocator);

	String result = string_with_capacity(directory.count + name.count + 2, allocator);
	string_append(result, directory);
	bool drive_relative = directory.count == 2 && directory[1] == ':';
	if (!drive_relative && result[result.count - 1] != '/' && result[result.count - 1] != '\\')
		string_append(result, '/');
	string_append(result, name);
	string_replace(result, '\\', '/');
	return result;
}

inline static String
_platform_win32_path_parent(String_View path, memory::Allocator *allocator)
{
	String result = string_from(path, allocator);
	string_replace(result, '\\', '/');

	U64 slash = string_find_last_of(result, '/');
	if (slash == U64_MAX && result.count >= 2 && result[1] == ':')
	{
		string_resize(result, 2);
	}
	else if (slash == U64_MAX)
	{
		string_clear(result);
		string_append(result, '.');
	}
	else
	{
		if (slash == 2 && result[1] == ':')
			++slash;
		string_resize(result, u64_max(1, slash));
	}
	return result;
}

inline static void
_platform_win32_path_list_files_recursive(Array<String> &files, String_View directory, String_View extension_filter, View<const String_View> excluded_directories, memory::Allocator *allocator)
{
	String search_path = string_from(directory, memory::temp_allocator());
	if (search_path.count > 0 && search_path.data[search_path.count - 1] != '/')
		array_push(search_path, '/');
	string_append(search_path, "*.*");

	WIN32_FIND_DATA find_data = {};
	HANDLE find_handle = ::FindFirstFile(search_path.data, &find_data);
	if (find_handle == INVALID_HANDLE_VALUE)
		return;
	DEFER(validate(::FindClose(find_handle), "[PLATFORM][WIN32]: Failed to close recursive find handle."););

	do
	{
		String_View file_name = view_from((const char *)find_data.cFileName);
		if (file_name == "." || file_name == "..")
			continue;

		String child_path = _platform_win32_path_join(directory, file_name, memory::temp_allocator());
		if (find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			bool excluded = false;
			for (String_View name : excluded_directories)
			{
				if (file_name.count != name.count)
					continue;

				bool equal = true;
				for (U64 i = 0; i < name.count; ++i)
					equal &= string_to_lowercase(file_name[i]) == string_to_lowercase(name[i]);

				excluded |= equal;
			}

			if (!excluded)
				_platform_win32_path_list_files_recursive(files, view_from(child_path), extension_filter, excluded_directories, allocator);

			continue;
		}

		if (_platform_win32_extension_matches(file_name, extension_filter))
			array_push(files, string_copy(child_path, allocator));

	} while (::FindNextFile(find_handle, &find_data));
}

// API.

// C++.
bool
platform_path_is_valid(String_View path)
{
	DWORD attributes = _platform_win32_path_get_attributes(path);
	return attributes != INVALID_FILE_ATTRIBUTES;
}

bool
platform_path_is_file(String_View path)
{
	DWORD attributes = _platform_win32_path_get_attributes(path);
	return (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY));
}

bool
platform_path_is_directory(String_View path)
{
	DWORD attributes = _platform_win32_path_get_attributes(path);
	return (attributes != INVALID_FILE_ATTRIBUTES && attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool
platform_path_is_absolute(String_View path)
{
	if (path.count >= 2 && (path[0] == '/' || path[0] == '\\') && (path[1] == '/' || path[1] == '\\'))
		return true;
	if (path.count < 3)
		return false;
	char drive = string_to_lowercase(path[0]);
	return drive >= 'a' && drive <= 'z' && path[1] == ':' && (path[2] == '/' || path[2] == '\\');
}

String
platform_path_normalize(String_View path, memory::Allocator *allocator)
{
	constexpr auto is_separator = [](char c) -> bool {
		return c == '/' || c == '\\';
	};

	constexpr U64 DRIVE_PREFIX_LENGTH = 2;
	constexpr U64 UNC_PREFIX_LENGTH = 2;
	constexpr U64 DEVICE_PREFIX_LENGTH = 4;
	constexpr U32 UNC_ROOT_COMPONENT_COUNT = 2;

	bool unc = path.count >= UNC_PREFIX_LENGTH && is_separator(path[0]) && is_separator(path[1]);
	// Device namespace paths use literal separators and components.
	if (unc && path.count >= DEVICE_PREFIX_LENGTH && (path[2] == '?' || path[2] == '.') && is_separator(path[3]))
		return string_from(path.data, path.data + path.count, allocator);

	String result = string_with_capacity(path.count + 2, allocator);
	U64 i = 0;
	if (unc)
	{
		string_append(result, "//");
		i = UNC_PREFIX_LENGTH;

		// Parent components cannot remove the server or share.
		for (U32 part = 0; part < UNC_ROOT_COMPONENT_COUNT; ++part)
		{
			while (i < path.count && is_separator(path[i]))
				++i;
			U64 start = i;
			while (i < path.count && !is_separator(path[i]))
				++i;
			if (start == i)
				break;

			if (part != 0)
				string_append(result, '/');
			string_append(result, view_from(path.data + start, i - start));
		}
	}
	else if (path.count >= DRIVE_PREFIX_LENGTH && path[1] == ':')
	{
		char drive = string_to_lowercase(path[0]);
		if (drive >= 'a' && drive <= 'z')
		{
			string_append(result, view_from(path.data, DRIVE_PREFIX_LENGTH));
			i = DRIVE_PREFIX_LENGTH;
		}
	}

	bool rooted = unc;
	if (i < path.count && is_separator(path[i]))
	{
		string_append(result, '/');
		rooted = true;
	}
	U64 root = result.count;

	while (i < path.count)
	{
		while (i < path.count && is_separator(path[i]))
			++i;
		U64 start = i;
		while (i < path.count && !is_separator(path[i]))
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
			if (rooted)
				continue;
		}

		if (result.count > root)
			string_append(result, '/');
		string_append(result, component);
	}

	if (result.count == root && !rooted)
		string_append(result, '.');
	if (path.count != 0 && is_separator(path[path.count - 1]) && result[result.count - 1] != '/')
		string_append(result, '/');
	return result;
}

String
platform_path_get_absolute(String_View path, memory::Allocator *allocator)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(if (allocator != memory::temp_allocator()) memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_win32_path_string(path);
	if (path_string.data == nullptr)
		return string_init(allocator);

	DWORD required_length = ::GetFullPathName(path_string.data, 0, nullptr, nullptr);
	validate(required_length > 0, "[PLATFORM][WIN32]: Failed to get absolute path length.");

	String full_path = string_with_capacity(required_length + 1, allocator);
	DWORD full_path_length = ::GetFullPathName(path_string.data, (DWORD)full_path.capacity, full_path.data, nullptr);
	validate(full_path_length > 0 && full_path_length < full_path.capacity, "[PLATFORM][WIN32]: Failed to get absolute path.");
	string_resize(full_path, full_path_length);

	string_replace(full_path, '\\', '/');

	return full_path;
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
	return _platform_win32_path_parent(path, allocator);
}

String
platform_path_get_current_working_directory(memory::Allocator *allocator)
{
	DWORD required_length = ::GetCurrentDirectory(0, nullptr);
	validate(required_length > 0, "[PLATFORM][WIN32]: Failed to get current working directory length.");

	String path_directory = string_with_capacity(required_length + 1, allocator);
	DWORD path_directory_length = ::GetCurrentDirectory((DWORD)path_directory.capacity, path_directory.data);
	validate(path_directory_length > 0 && path_directory_length < path_directory.capacity, "[PLATFORM][WIN32]: Failed to get current working directory.");
	string_resize(path_directory, path_directory_length);
	string_replace(path_directory, '\\', '/');
	return path_directory;
}

String
platform_path_get_temp_directory(memory::Allocator *allocator)
{
	DWORD required_length = ::GetTempPathA(0, nullptr);
	validate(required_length > 0, "[PLATFORM][WINDOWS]: Failed to get temp path length.");

	String path = string_with_capacity(required_length + 1, allocator);
	DWORD path_length = ::GetTempPathA((DWORD)path.capacity, path.data);
	validate(path_length > 0 && path_length < path.capacity, "[PLATFORM][WINDOWS]: Failed to get temp path.");

	string_resize(path, path_length);
	string_replace(path, '\\', '/');
	return path;
}

String
platform_path_get_app_data_directory(memory::Allocator *allocator)
{
	char path[MAX_PATH] = {};
	HRESULT result = ::SHGetFolderPathA(nullptr, CSIDL_APPDATA | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, path);
	if (SUCCEEDED(result))
	{
		String app_data = string_from(path, allocator);
		string_replace(app_data, '\\', '/');
		if (app_data.count > 0 && app_data[app_data.count - 1] != '/')
			string_append(app_data, '/');
		return app_data;
	}

	return platform_path_get_temp_directory(allocator);
}

String
platform_path_get_cache_directory(memory::Allocator *allocator)
{
	char path[MAX_PATH] = {};
	HRESULT result = ::SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, path);
	if (SUCCEEDED(result))
	{
		String cache = string_from(path, allocator);
		string_replace(cache, '\\', '/');
		if (cache.count > 0 && cache[cache.count - 1] != '/')
			string_append(cache, '/');
		return cache;
	}

	return platform_path_get_temp_directory(allocator);
}

inline static U32
_platform_win32_process_start(String_View program, View<const String_View> arguments, HANDLE input, HANDLE output, HANDLE error, HANDLE &handle)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	if (program.count == 0)
		return ERROR_INVALID_PARAMETER;

	String command = string_init(memory::temp_allocator());
	for (U64 i = 0; i <= arguments.count; ++i)
	{
		String_View argument = i == 0 ? program : arguments[i - 1];
		if (argument.count >= I32_MAX)
			return ERROR_FILENAME_EXCED_RANGE;

		if (i != 0)
			string_append(command, ' ');
		string_append(command, '"');

		// Backslashes are doubled only before a quote, including the closing one.
		I32 slashes = 0;
		for (char character : argument)
		{
			if (character == '\0' || (i == 0 && character == '"'))
				return ERROR_INVALID_PARAMETER;

			if (character == '"')
				string_append(command, '\\', slashes + 1);
			string_append(command, character);
			slashes = character == '\\' ? slashes + 1 : 0;
		}
		string_append(command, '\\', slashes);
		string_append(command, '"');
	}

	I32 count = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, command.data, -1, nullptr, 0);
	if (count == 0)
		return ::GetLastError();

	wchar_t *wide = (wchar_t *)memory::allocate(memory::temp_allocator(), count * sizeof(wchar_t), alignof(wchar_t)).data;
	if (::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, command.data, -1, wide, count) == 0)
		return ::GetLastError();

	// Restrict both launch paths so another child cannot keep a capture pipe open.
	HANDLE streams[] = {input, output, error};
	U64 inherited = 0;
	DEFER({
		for (U64 i = 0; i < inherited; ++i)
			::CloseHandle(streams[i]);
	});

	HANDLE parent = ::GetCurrentProcess();
	for (HANDLE &stream : streams)
	{
		if (stream == nullptr || stream == INVALID_HANDLE_VALUE)
		{
			SECURITY_ATTRIBUTES security = {.nLength = sizeof(SECURITY_ATTRIBUTES), .bInheritHandle = TRUE};
			stream = ::CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &security, OPEN_EXISTING, 0, nullptr);
			if (stream == INVALID_HANDLE_VALUE)
				return ::GetLastError();
		}
		else if (!::DuplicateHandle(parent, stream, parent, &stream, 0, TRUE, DUPLICATE_SAME_ACCESS))
		{
			return ::GetLastError();
		}
		++inherited;
	}

	STARTUPINFOEXW startup = {};
	startup.StartupInfo.cb = sizeof(STARTUPINFOEXW);
	startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	startup.StartupInfo.hStdInput = streams[0];
	startup.StartupInfo.hStdOutput = streams[1];
	startup.StartupInfo.hStdError = streams[2];

	constexpr DWORD attribute_count = 1;
	SIZE_T size = 0;
	::InitializeProcThreadAttributeList(nullptr, attribute_count, 0, &size);
	startup.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)memory::allocate(memory::temp_allocator(), size, alignof(void *)).data;
	if (!::InitializeProcThreadAttributeList(startup.lpAttributeList, attribute_count, 0, &size))
		return ::GetLastError();
	DEFER(::DeleteProcThreadAttributeList(startup.lpAttributeList));

	if (!::UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, streams, sizeof(streams), nullptr, nullptr))
		return ::GetLastError();

	PROCESS_INFORMATION process;
	if (!::CreateProcessW(nullptr, wide, nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &startup.StartupInfo, &process))
		return ::GetLastError();

	::CloseHandle(process.hThread);
	handle = process.hProcess;
	return 0;
}

inline static Platform_Process_Result
_platform_win32_process_wait(HANDLE handle, Platform_Process_Result result = {})
{
	DEFER(::CloseHandle(handle));

	DWORD code;
	if (::WaitForSingleObject(handle, INFINITE) == WAIT_FAILED || !::GetExitCodeProcess(handle, &code))
		result.error = ::GetLastError();
	else
		result.exit_code = code;
	return result;
}

Platform_Process_Result
platform_process_run(String_View program, View<const String_View> arguments)
{
	HANDLE input = ::GetStdHandle(STD_INPUT_HANDLE);
	HANDLE output = ::GetStdHandle(STD_OUTPUT_HANDLE);
	HANDLE error_output = ::GetStdHandle(STD_ERROR_HANDLE);
	HANDLE handle;
	U32 error = _platform_win32_process_start(program, arguments, input, output, error_output, handle);
	if (error != 0)
		return Platform_Process_Result{.error = error};

	return _platform_win32_process_wait(handle);
}

Platform_Process_Result
platform_process_run_capture(String_View program, View<const String_View> arguments, memory::Allocator *output_allocator)
{
	HANDLE handle;
	Platform_Process_Result result = {};
	{
		HANDLE reader, writer;
		if (!::CreatePipe(&reader, &writer, nullptr, 0))
			return Platform_Process_Result{.error = ::GetLastError()};
		DEFER(::CloseHandle(reader));

		U32 error = _platform_win32_process_start(program, arguments, nullptr, writer, writer, handle);
		::CloseHandle(writer);
		if (error != 0)
			return Platform_Process_Result{.error = error};

		// Drain the pipe before waiting. A child can fill it before exiting.
		result.output = string_init(output_allocator);
		char buffer[BUFSIZ];
		DWORD count;
		while (::ReadFile(reader, buffer, sizeof(buffer), &count, nullptr))
			string_append(result.output, buffer, count);

		error = ::GetLastError();
		if (error != ERROR_BROKEN_PIPE)
			result.error = error;
	}

	return _platform_win32_process_wait(handle, result);
}

String
platform_environment_variable_get(const String &name, memory::Allocator *allocator)
{
	DWORD required_length = ::GetEnvironmentVariableA(name.data, nullptr, 0);
	if (required_length == 0)
		return string_literal("");

	String result = string_with_capacity(required_length, allocator);
	DWORD length = ::GetEnvironmentVariableA(name.data, result.data, (DWORD)result.capacity);
	if (length == 0 || length >= result.capacity)
	{
		string_deinit(result);
		return string_literal("");
	}

	string_resize(result, length);
	return result;
}

void
platform_path_set_current_working_directory(String_View path)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_win32_path_string(path);
	if (path_string.data == nullptr)
		return;

	string_replace(path_string, '\\', '/');
	validate(::SetCurrentDirectory(path_string.data));
}

String
platform_path_get_executable_path(memory::Allocator *allocator)
{
	String path_executable_temp = string_with_capacity(4096, memory::temp_allocator());
	U64 path_executable_length = ::GetModuleFileName(0, path_executable_temp.data, (DWORD)path_executable_temp.capacity);
	string_resize(path_executable_temp, path_executable_length);
	string_replace(path_executable_temp, '\\', '/');
	return string_copy(path_executable_temp, allocator);
}

String
platform_path_get_current_module_path(memory::Allocator *allocator)
{
	HMODULE current_module = nullptr;
	if (!::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&platform_path_get_current_module_path, &current_module))
		return string_literal("");

	String path_module_temp = string_with_capacity(4096, memory::temp_allocator());
	U64 path_module_length = ::GetModuleFileNameA(current_module, path_module_temp.data, (DWORD)path_module_temp.capacity);
	string_resize(path_module_temp, path_module_length);
	string_replace(path_module_temp, '\\', '/');
	return string_copy(path_module_temp, allocator);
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
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_win32_path_string(path);
	if (path_string.data == nullptr)
		return 0;

	HANDLE file_handle = ::CreateFileA(path_string.data, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
	if (file_handle == INVALID_HANDLE_VALUE)
		return 0;

	DEFER(validate(::CloseHandle(file_handle), "[PLATFORM][WINDOWS]: Failed to close file handle."));

	return platform_file_write(file_handle, block.data, block.size);
}

Platform_File_Handle
platform_file_open(String_View path, Platform_File_Mode mode)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_win32_path_string(path);
	if (path_string.data == nullptr)
		return PLATFORM_FILE_HANDLE_INVALID;

	DWORD access   = 0;
	DWORD creation = 0;

	switch (mode)
	{
		case PLATFORM_FILE_MODE_READ:
			access   = GENERIC_READ;
			creation = OPEN_EXISTING;
			break;
		case PLATFORM_FILE_MODE_WRITE:
			access   = GENERIC_WRITE;
			creation = CREATE_ALWAYS;
			break;
		case PLATFORM_FILE_MODE_READ_WRITE:
			access   = GENERIC_READ | GENERIC_WRITE;
			creation = OPEN_ALWAYS;
			break;
		case PLATFORM_FILE_MODE_APPEND:
			access   = FILE_APPEND_DATA;
			creation = OPEN_ALWAYS;
			break;
	}

	HANDLE handle = ::CreateFileA(path_string.data, access, FILE_SHARE_READ, nullptr, creation, FILE_ATTRIBUTE_NORMAL, nullptr);
	return handle == INVALID_HANDLE_VALUE ? PLATFORM_FILE_HANDLE_INVALID : (Platform_File_Handle)handle;
}

void
platform_file_close(Platform_File_Handle handle)
{
	if (handle)
		::CloseHandle((HANDLE)handle);
}

U64
platform_file_read(Platform_File_Handle handle, void *data, U64 size)
{
	DWORD bytes_read = 0;
	::ReadFile((HANDLE)handle, data, (DWORD)u64_min(size, U32_MAX), &bytes_read, nullptr);
	return (U64)bytes_read;
}

U64
platform_file_write(Platform_File_Handle handle, const void *data, U64 size)
{
	U64 bytes_written = 0;
	while (bytes_written < size)
	{
		DWORD bytes_to_write = (DWORD)u64_min(size - bytes_written, U32_MAX);
		DWORD count = 0;
		if (!::WriteFile((HANDLE)handle, (const U8 *)data + bytes_written, bytes_to_write, &count, nullptr) || count == 0)
			break;

		bytes_written += count;
	}
	return bytes_written;
}

bool
platform_file_seek(Platform_File_Handle handle, I64 offset, Platform_File_Seek_Origin origin)
{
	DWORD method = FILE_BEGIN;
	switch (origin)
	{
		case PLATFORM_FILE_SEEK_ORIGIN_BEGIN:   method = FILE_BEGIN;   break;
		case PLATFORM_FILE_SEEK_ORIGIN_CURRENT: method = FILE_CURRENT; break;
		case PLATFORM_FILE_SEEK_ORIGIN_END:     method = FILE_END;     break;
	}
	LARGE_INTEGER li;
	li.QuadPart = offset;
	return ::SetFilePointerEx((HANDLE)handle, li, nullptr, method) != 0;
}

U64
platform_file_tell(Platform_File_Handle handle)
{
	LARGE_INTEGER li     = {};
	LARGE_INTEGER result = {};
	::SetFilePointerEx((HANDLE)handle, li, &result, FILE_CURRENT);
	return (U64)result.QuadPart;
}

U64
platform_file_size(Platform_File_Handle handle)
{
	FILE_STANDARD_INFO info{};
	if (::GetFileType((HANDLE)handle) != FILE_TYPE_DISK || !::GetFileInformationByHandleEx((HANDLE)handle, FileStandardInfo, &info, sizeof(info)) || info.Directory)
		return U64_MAX;

	return (U64)info.EndOfFile.QuadPart;
}

bool
platform_stream_supports_color(void *stream)
{
	int descriptor = ::_fileno((FILE *)stream);
	if (descriptor < 0)
		return false;

	HANDLE handle = (HANDLE)::_get_osfhandle(descriptor);
	DWORD mode = 0;
	return ::GetConsoleMode(handle, &mode) && (mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
}

struct Platform_IO_Cancellation
{
	SRWLOCK mutex;
	HANDLE thread;
	CONDITION_VARIABLE finished;
	bool cancelled;
};

Platform_IO_Cancellation *
platform_io_cancellation_init()
{
	Platform_IO_Cancellation *self = memory::allocate_zeroed<Platform_IO_Cancellation>();
	::InitializeSRWLock(&self->mutex);
	::InitializeConditionVariable(&self->finished);
	return self;
}

void
platform_io_cancellation_deinit(Platform_IO_Cancellation *self)
{
	validate(self->thread == nullptr);
	memory::deallocate(self);
}

void
platform_io_cancel(Platform_IO_Cancellation *self)
{
	::AcquireSRWLockExclusive(&self->mutex);
	DEFER(::ReleaseSRWLockExclusive(&self->mutex));
	self->cancelled = true;
	while (self->thread != nullptr)
	{
		validate(::CancelSynchronousIo(self->thread) || ::GetLastError() == ERROR_NOT_FOUND);
		BOOL result = ::SleepConditionVariableSRW(&self->finished, &self->mutex, 1, 0);
		validate(result || ::GetLastError() == ERROR_TIMEOUT);
	}
}

inline static bool
_platform_io_begin(Platform_IO_Cancellation *self)
{
	::AcquireSRWLockExclusive(&self->mutex);
	DEFER(::ReleaseSRWLockExclusive(&self->mutex));
	if (self->cancelled)
		return false;
	validate(self->thread == nullptr);
	validate(::DuplicateHandle(::GetCurrentProcess(), ::GetCurrentThread(), ::GetCurrentProcess(), &self->thread, 0, false, DUPLICATE_SAME_ACCESS));
	return true;
}

inline static void
_platform_io_end(Platform_IO_Cancellation *self)
{
	::AcquireSRWLockExclusive(&self->mutex);
	validate(::CloseHandle(self->thread));
	self->thread = nullptr;
	::WakeAllConditionVariable(&self->finished);
	::ReleaseSRWLockExclusive(&self->mutex);
}

U64
platform_stdin_read(void *data, U64 size, Platform_IO_Cancellation *cancellation)
{
	if (data == nullptr || size == 0)
		return 0;

	if (cancellation && !_platform_io_begin(cancellation))
		return U64_MAX;
	DEFER(if (cancellation) _platform_io_end(cancellation));

	HANDLE input = ::GetStdHandle(STD_INPUT_HANDLE);
	while (true)
	{
		DWORD count = 0;
		if (::ReadFile(input, data, (DWORD)u64_min(size, U32_MAX), &count, nullptr))
		{
			if (count == 0 && ::GetFileType(input) == FILE_TYPE_PIPE)
				continue;

			return count;
		}

		DWORD error = ::GetLastError();
		if (error == ERROR_MORE_DATA)
			return count;

		if (error == ERROR_BROKEN_PIPE || error == ERROR_HANDLE_EOF)
			return 0;

		return U64_MAX;
	}
}

U64
platform_stdout_write(const void *data, U64 size, Platform_IO_Cancellation *cancellation)
{
	if (data == nullptr || size == 0)
		return 0;

	if (cancellation && !_platform_io_begin(cancellation))
		return U64_MAX;
	DEFER(if (cancellation) _platform_io_end(cancellation));

	DWORD count = 0;
	if (!::WriteFile(::GetStdHandle(STD_OUTPUT_HANDLE), data, (DWORD)u64_min(size, U32_MAX), &count, nullptr) || count == 0)
		return U64_MAX;

	return count;
}

Array<String>
platform_path_list_files(String_View directory, String_View extension_filter, memory::Allocator *allocator)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(if (allocator != memory::temp_allocator()) memory::temp_allocator_reset_to_mark(mark));

	if (string_find_first_of(directory, '\0') != U64_MAX || string_find_first_of(extension_filter, '\0') != U64_MAX)
		return array_init<String>(allocator);

	Array<String> files = array_init<String>(allocator);

	String search_path = string_from(directory, memory::temp_allocator());
	if (search_path.count > 0 && search_path.data[search_path.count - 1] != '/')
		array_push(search_path, '/');
	string_append(search_path, "*.*");

	WIN32_FIND_DATA find_data = {};
	HANDLE find_handle = ::FindFirstFile(search_path.data, &find_data);
	if (find_handle == INVALID_HANDLE_VALUE)
		return files;
	DEFER(validate(::FindClose(find_handle), "[PLATFORM][WIN32]: Failed to close find handle."););

	do
	{
		if (find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;

		String_View file_name = view_from((const char *)find_data.cFileName);
		if (!_platform_win32_extension_matches(file_name, extension_filter))
			continue;

		array_push(files, string_from(file_name, allocator));
	} while (::FindNextFile(find_handle, &find_data));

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
	_platform_win32_path_list_files_recursive(files, directory, extension_filter, excluded_directories, allocator);
	return files;
}

String
platform_path_create_file(String_View directory, String_View name, Platform_File_Permission, memory::Allocator *allocator)
{
	if (string_find_first_of(directory, '\0') != U64_MAX || string_find_first_of(name, '\0') != U64_MAX)
		return string_init(allocator);

	String result = _platform_win32_path_join(directory, name, allocator);
	if (result.count == 0)
		return result;

	HANDLE handle = ::CreateFileA(result.data, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (handle == INVALID_HANDLE_VALUE)
	{
		string_deinit(result);
		return string_init(allocator);
	}
	validate(::CloseHandle(handle), "[PLATFORM][WIN32]: Failed to close created file.");
	return result;
}

String
platform_path_create_directory(String_View directory, String_View name, memory::Allocator *allocator)
{
	if (string_find_first_of(directory, '\0') != U64_MAX || string_find_first_of(name, '\0') != U64_MAX)
		return string_init(allocator);

	String result = _platform_win32_path_join(directory, name, allocator);
	if (result.count == 0)
		return result;

	if (!::CreateDirectoryA(result.data, nullptr))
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

	String directory = _platform_win32_path_trimmed(path);
	if (directory.count == 0)
		return false;

	if (!recursive)
		return ::RemoveDirectoryA(directory.data);

	DWORD attributes = ::GetFileAttributesA(directory.data);
	if (attributes == INVALID_FILE_ATTRIBUTES)
		return false;
	if (attributes & FILE_ATTRIBUTE_REPARSE_POINT)
	{
		if (attributes & FILE_ATTRIBUTE_DIRECTORY)
			return ::RemoveDirectoryA(directory.data);
		return ::DeleteFileA(directory.data);
	}
	if (!(attributes & FILE_ATTRIBUTE_DIRECTORY))
		return false;

	{
		String search_path = format("{}/*", directory, memory::temp_allocator());
		WIN32_FIND_DATAA entry = {};
		HANDLE handle = ::FindFirstFileA(search_path.data, &entry);
		if (handle == INVALID_HANDLE_VALUE)
			return ::GetLastError() == ERROR_FILE_NOT_FOUND && ::RemoveDirectoryA(directory.data);
		DEFER(validate(::FindClose(handle), "[PLATFORM][WIN32]: Failed to close directory search."));

		do
		{
			memory::Arena_Allocator_Mark entry_mark = memory::temp_allocator_mark();
			DEFER(memory::temp_allocator_reset_to_mark(entry_mark));

			String name = string_literal(entry.cFileName);
			if (name == "." || name == "..")
				continue;

			String child = format("{}/{}", directory, name, memory::temp_allocator());
			if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			{
				if (!platform_path_delete_directory(child, true))
					return false;
			}
			else if (!::DeleteFileA(child.data))
			{
				return false;
			}
		} while (::FindNextFileA(handle, &entry));

		if (::GetLastError() != ERROR_NO_MORE_FILES)
			return false;
	}
	return ::RemoveDirectoryA(directory.data);
}

String
platform_path_rename(String_View path, String_View name, memory::Allocator *allocator)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(if (allocator != memory::temp_allocator()) memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_win32_path_trimmed(path);
	if (path_string.data == nullptr || string_find_first_of(name, '\0') != U64_MAX)
		return string_init(allocator);

	String directory = _platform_win32_path_parent(view_from(path_string), memory::temp_allocator());
	String result = _platform_win32_path_join(view_from(directory), name, allocator);
	if (result.count == 0)
		return result;

	if (!::MoveFileExA(path_string.data, result.data, MOVEFILE_COPY_ALLOWED))
	{
		string_deinit(result);
		return string_init(allocator);
	}
	return result;
}

String
platform_path_move(String_View path, String_View directory, memory::Allocator *allocator)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(if (allocator != memory::temp_allocator()) memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_win32_path_trimmed(path);
	if (path_string.data == nullptr || string_find_first_of(directory, '\0') != U64_MAX)
		return string_init(allocator);

	String name = platform_path_get_file_name(view_from(path_string), memory::temp_allocator());
	String result = _platform_win32_path_join(directory, view_from(name), allocator);
	if (result.count == 0)
		return result;

	if (!::MoveFileExA(path_string.data, result.data, MOVEFILE_COPY_ALLOWED))
	{
		string_deinit(result);
		return string_init(allocator);
	}
	return result;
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

	char path[sizeof(self.filepath)] = {};
	I32 path_length = ::snprintf(path, sizeof(path), "%s.dll", filepath);
	validate(path_length > 0 && path_length < (I32)sizeof(path), "[PLATFORM][WIN32]: Library path is too long.");

	char path_tmp[sizeof(self.filepath)] = {};
	I32 path_tmp_length = ::snprintf(path_tmp, sizeof(path_tmp), "%s.tmp", path);
	validate(path_tmp_length > 0 && path_tmp_length < (I32)sizeof(path_tmp), "[PLATFORM][WIN32]: Temporary library path is too long.");

	bool result = ::CopyFileA(path, path_tmp, false);
	validate(result, "[PLATFORM]: Failed to copy library.");

	self.handle = ::LoadLibraryA(path_tmp);
	validate(self.handle, "[PLATFORM]: Failed to load library.");

	platform_api_proc proc = (platform_api_proc)::GetProcAddress((HMODULE)self.handle, "platform_api");
	validate(proc, "[PLATFORM]: Failed to get proc platform_api.");

	self.api = proc(nullptr, PLATFORM_API_STATE_INIT);
	validate(self.api, "[PLATFORM]: Failed to get api.");

	WIN32_FILE_ATTRIBUTE_DATA data = {};
	result = ::GetFileAttributesExA(path, GetFileExInfoStandard, &data);
	validate(result, "[PLATFORM]: Failed to get file attributes.");

	self.last_write_time = *(I64 *)&data.ftLastWriteTime;
	::strcpy_s(self.filepath, filepath);

	return self;
}

void
platform_api_deinit(Platform_Api *self)
{
	if (self->api)
	{
		platform_api_proc proc = (platform_api_proc)GetProcAddress((HMODULE)self->handle, "platform_api");
		validate(proc, "failed to get proc platform_api");
		self->api = proc(self->api, PLATFORM_API_STATE_DEINIT);
	}

	FreeLibrary((HMODULE)self->handle);
}

void *
platform_api_load(Platform_Api *self)
{
	char path[sizeof(self->filepath)] = {};
	I32 path_length = ::snprintf(path, sizeof(path), "%s.dll", self->filepath);
	validate(path_length > 0 && path_length < (I32)sizeof(path), "[PLATFORM][WIN32]: Library path is too long.");

	WIN32_FILE_ATTRIBUTE_DATA data = {};
	bool result = ::GetFileAttributesExA(path, GetFileExInfoStandard, &data);

	I64 last_write_time = *(I64 *)&data.ftLastWriteTime;
	if ((last_write_time == self->last_write_time) || (result == false))
		return self->api;

	result = ::FreeLibrary((HMODULE)self->handle);
	validate(result, "[PLATFORM]: Failed to free library.");

	char path_tmp[sizeof(self->filepath)] = {};
	I32 path_tmp_length = ::snprintf(path_tmp, sizeof(path_tmp), "%s.tmp", path);
	validate(path_tmp_length > 0 && path_tmp_length < (I32)sizeof(path_tmp), "[PLATFORM][WIN32]: Temporary library path is too long.");

	bool copy_result = ::CopyFileA(path, path_tmp, false);

	self->handle = ::LoadLibraryA(path_tmp);
	validate(self->handle, "[PLATFORM]: Failed to load library.");

	platform_api_proc proc = (platform_api_proc)::GetProcAddress((HMODULE)self->handle, "platform_api");
	validate(proc, "[PLATFORM]: Failed to get proc platform_api.");

	self->api = proc(self->api, PLATFORM_API_STATE_LOAD);
	validate(self->api, "[PLATFORM]: Failed to get api.");

	// If copying failed we don't update last write time so that we can try copying it again in the next frame.
	if (copy_result)
		self->last_write_time = last_write_time;

	return self->api;
}


U64
platform_virtual_memory_get_page_size()
{
	SYSTEM_INFO system_info = {};
	::GetSystemInfo(&system_info);
	return system_info.dwPageSize;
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
		return {};

	void *data = ::VirtualAlloc(nullptr, aligned_size, MEM_RESERVE, PAGE_NOACCESS);
	return Memory_Block{data, data ? aligned_size : 0};
}

bool
platform_virtual_memory_commit(Memory_Block block)
{
	U64 page_size = platform_virtual_memory_get_page_size();
	validate(block.data != nullptr && block.size > 0, "[PLATFORM][WINDOWS]: Cannot commit an empty virtual memory block.");
	validate(((U64)block.data & (page_size - 1)) == 0, "[PLATFORM][WINDOWS]: Virtual memory block address is not page-aligned.");
	validate(block.size == platform_virtual_memory_page_align(block.size), "[PLATFORM][WINDOWS]: Virtual memory block size is not page-aligned.");

	return ::VirtualAlloc(block.data, block.size, MEM_COMMIT, PAGE_READWRITE) == block.data;
}

bool
platform_virtual_memory_decommit(Memory_Block block)
{
	U64 page_size = platform_virtual_memory_get_page_size();
	validate(block.data != nullptr && block.size > 0, "[PLATFORM][WINDOWS]: Cannot decommit an empty virtual memory block.");
	validate(((U64)block.data & (page_size - 1)) == 0, "[PLATFORM][WINDOWS]: Virtual memory block address is not page-aligned.");
	validate(block.size == platform_virtual_memory_page_align(block.size), "[PLATFORM][WINDOWS]: Virtual memory block size is not page-aligned.");

	return ::VirtualFree(block.data, block.size, MEM_DECOMMIT) != 0;
}

void
platform_virtual_memory_release(Memory_Block block)
{
	if (block.data == nullptr)
		return;

	U64 page_size = platform_virtual_memory_get_page_size();
	validate(((U64)block.data & (page_size - 1)) == 0, "[PLATFORM][WINDOWS]: Virtual memory block address is not page-aligned.");
	validate(block.size == platform_virtual_memory_page_align(block.size), "[PLATFORM][WINDOWS]: Virtual memory block size is not page-aligned.");

	[[maybe_unused]] bool result = ::VirtualFree(block.data, 0, MEM_RELEASE);
	validate(result, "[PLATFORM][WINDOWS]: Failed to release virtual memory.");
}

bool
platform_cryptography_random_bytes(Memory_Block block)
{
	if (block.size == 0)
		return true;

	validate(block.data != nullptr, "[PLATFORM][WINDOWS]: Cryptographic random-byte destination cannot be null.");

	U8 *data = (U8 *)block.data;
	U64 offset = 0;
	while (offset < block.size)
	{
		U64 remaining = block.size - offset;
		ULONG size = remaining > U32_MAX ? U32_MAX : (ULONG)remaining;
		NTSTATUS status = ::BCryptGenRandom(nullptr, data + offset, size, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
		if (!BCRYPT_SUCCESS(status))
			return false;
		offset += size;
	}
	return true;
}

U32
platform_get_logical_processor_count()
{
	SYSTEM_INFO system_info = {};
	::GetSystemInfo(&system_info);
	return system_info.dwNumberOfProcessors ? (U32)system_info.dwNumberOfProcessors : U32(1);
}

struct Platform_Thread
{
	HANDLE handle;
	Platform_Thread_Function function;
	void *data;
	String name;
	bool joined;
};

struct Platform_Window_Context
{
	HWND window;
	WINDOWPLACEMENT windowed_placement;
	DWORD windowed_style;
	DWORD windowed_ex_style;
	U16 text_input_pending_surrogate;
	U32 timer_resolution_period;
	bool timer_resolution_active;
	bool fullscreen;
	bool keep_screen_on;
};

inline static void
_platform_win32_timer_resolution_set(Platform_Window_Context *ctx, bool active)
{
	if (ctx->timer_resolution_active == active || ctx->timer_resolution_period == 0)
		return;

	MMRESULT result = active
		? ::timeBeginPeriod(ctx->timer_resolution_period)
		: ::timeEndPeriod(ctx->timer_resolution_period);
	validate(result == TIMERR_NOERROR, active
		? "[PLATFORM][WINDOWS]: Failed to request timer resolution."
		: "[PLATFORM][WINDOWS]: Failed to release timer resolution.");
	if (result == TIMERR_NOERROR)
		ctx->timer_resolution_active = active;
}

inline static void
_platform_win32_timer_resolution_update(Platform_Window_Context *ctx)
{
	bool active = ::GetForegroundWindow() == ctx->window &&
		::IsWindowVisible(ctx->window) &&
		!::IsIconic(ctx->window);
	_platform_win32_timer_resolution_set(ctx, active);
}

static DWORD
_platform_thread_main_routine(void *thread)
{
	Platform_Thread *self = (Platform_Thread *)thread;
	if (self->name.count != 0)
		platform_thread_set_current_name(self->name.data);
	self->function(self->data);
	return 0;
}

Platform_Thread *
platform_thread_init(Platform_Thread_Desc desc)
{
	validate(desc.function != nullptr, "[PLATFORM][WINDOWS]: Thread function is not valid.");

	Platform_Thread *self = memory::allocate_zeroed<Platform_Thread>();
	self->function = desc.function;
	self->data = desc.data;
	if (desc.name != nullptr)
		self->name = string_from(desc.name);
	self->handle = ::CreateThread(nullptr, desc.stack_size, _platform_thread_main_routine, self, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
	validate(self->handle != nullptr, "[PLATFORM][WINDOWS]: Failed to create thread.");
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

	DWORD wait_result = ::WaitForSingleObject(self->handle, INFINITE);
	validate(wait_result == WAIT_OBJECT_0, "[PLATFORM][WINDOWS]: Failed to join thread.");
	bool closed = ::CloseHandle(self->handle);
	validate(closed, "[PLATFORM][WINDOWS]: Failed to close thread handle.");
	self->handle = nullptr;
	self->joined = true;
}

void
platform_thread_sleep(U32 milliseconds)
{
	Sleep(milliseconds);
}

void
platform_thread_set_current_name(const char *name)
{
	if (name == nullptr || name[0] == '\0')
		return;

	int name_wide_count = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, nullptr, 0);
	validate(name_wide_count > 0, "[PLATFORM][WINDOWS]: Failed to convert thread name.");

	Memory_Block name_wide_block = memory::allocate((U64)name_wide_count * sizeof(wchar_t), alignof(wchar_t));
	DEFER(memory::deallocate(name_wide_block));
	wchar_t *name_wide = (wchar_t *)name_wide_block.data;
	int converted_count = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, name_wide, name_wide_count);
	validate(converted_count == name_wide_count, "[PLATFORM][WINDOWS]: Failed to convert thread name.");

	validate(SUCCEEDED(::SetThreadDescription(::GetCurrentThread(), name_wide)), "[PLATFORM][WINDOWS]: Failed to set thread name.");
}

struct Platform_Mutex
{
	SRWLOCK handle;
};

Platform_Mutex *
platform_mutex_init()
{
	Platform_Mutex *self = memory::allocate_zeroed<Platform_Mutex>();
	::InitializeSRWLock(&self->handle);
	return self;
}

void
platform_mutex_deinit(Platform_Mutex *self)
{
	memory::deallocate(self);
}

void
platform_mutex_lock(Platform_Mutex *self)
{
	::AcquireSRWLockExclusive(&self->handle);
}

void
platform_mutex_unlock(Platform_Mutex *self)
{
	::ReleaseSRWLockExclusive(&self->handle);
}

struct Platform_Recursive_Mutex
{
	CRITICAL_SECTION handle;
};

Platform_Recursive_Mutex *
platform_recursive_mutex_init()
{
	Platform_Recursive_Mutex *self = memory::allocate_zeroed<Platform_Recursive_Mutex>();
	::InitializeCriticalSection(&self->handle);
	return self;
}

void
platform_recursive_mutex_deinit(Platform_Recursive_Mutex *self)
{
	::DeleteCriticalSection(&self->handle);
	memory::deallocate(self);
}

void
platform_recursive_mutex_lock(Platform_Recursive_Mutex *self)
{
	::EnterCriticalSection(&self->handle);
}

void
platform_recursive_mutex_unlock(Platform_Recursive_Mutex *self)
{
	::LeaveCriticalSection(&self->handle);
}

struct Platform_Condition_Variable
{
	CONDITION_VARIABLE handle;
};

Platform_Condition_Variable *
platform_condition_variable_init()
{
	Platform_Condition_Variable *self = memory::allocate_zeroed<Platform_Condition_Variable>();
	::InitializeConditionVariable(&self->handle);
	return self;
}

void
platform_condition_variable_deinit(Platform_Condition_Variable *self)
{
	memory::deallocate(self);
}

void
platform_condition_variable_wait(Platform_Condition_Variable *self, Platform_Mutex *mutex)
{
	BOOL result = ::SleepConditionVariableSRW(&self->handle, &mutex->handle, INFINITE, 0);
	validate(result, "[PLATFORM][WINDOWS]: Failed to wait for condition variable.");
}

bool
platform_condition_variable_wait(Platform_Condition_Variable *self, Platform_Mutex *mutex, U32 milliseconds)
{
	DWORD timeout = milliseconds == INFINITE ? INFINITE - 1 : milliseconds;
	BOOL result = ::SleepConditionVariableSRW(&self->handle, &mutex->handle, timeout, 0);
	validate(result || ::GetLastError() == ERROR_TIMEOUT, "[PLATFORM][WINDOWS]: Failed to wait for condition variable.");
	if (!result && milliseconds == INFINITE)
		return platform_condition_variable_wait(self, mutex, 1);
	return result;
}

void
platform_condition_variable_signal(Platform_Condition_Variable *self)
{
	::WakeConditionVariable(&self->handle);
}

void
platform_condition_variable_broadcast(Platform_Condition_Variable *self)
{
	::WakeAllConditionVariable(&self->handle);
}

struct Platform_Semaphore
{
	HANDLE handle;
};

Platform_Semaphore *
platform_semaphore_init(U32 initial_count)
{
	constexpr LONG max_count = 0x7fffffff;
	Platform_Semaphore *self = memory::allocate_zeroed<Platform_Semaphore>();
	self->handle = ::CreateSemaphoreW(nullptr, (LONG)initial_count, max_count, nullptr);
	validate(self->handle != nullptr, "[PLATFORM][WINDOWS]: Failed to initialize semaphore.");
	return self;
}

void
platform_semaphore_deinit(Platform_Semaphore *self)
{
	validate(::CloseHandle(self->handle), "[PLATFORM][WINDOWS]: Failed to close semaphore handle.");
	memory::deallocate(self);
}

void
platform_semaphore_wait(Platform_Semaphore *self)
{
	DWORD wait_result = ::WaitForSingleObject(self->handle, INFINITE);
	validate(wait_result == WAIT_OBJECT_0, "[PLATFORM][WINDOWS]: Failed to wait for semaphore.");
}

void
platform_semaphore_signal(Platform_Semaphore *self, U32 count)
{
	if (count == 0)
		return;
	validate(::ReleaseSemaphore(self->handle, (LONG)count, nullptr), "[PLATFORM][WINDOWS]: Failed to signal semaphore.");
}

inline static void
_platform_win32_window_keep_screen_on_set(Platform_Window_Context *ctx, bool enabled)
{
	if (ctx->keep_screen_on == enabled)
		return;

	if (enabled)
		::SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
	else
		::SetThreadExecutionState(ES_CONTINUOUS);
	ctx->keep_screen_on = enabled;
}

inline static void
_platform_win32_window_fullscreen_set(Platform_Window_Context *ctx, bool enabled)
{
	if (ctx->fullscreen == enabled)
		return;

	HWND window = ctx->window;
	if (enabled)
	{
		ctx->windowed_style = (DWORD)::GetWindowLongPtr(window, GWL_STYLE);
		ctx->windowed_ex_style = (DWORD)::GetWindowLongPtr(window, GWL_EXSTYLE);
		ctx->windowed_placement = {};
		ctx->windowed_placement.length = sizeof(ctx->windowed_placement);
		validate(::GetWindowPlacement(window, &ctx->windowed_placement), "[PLATFORM][WINDOWS]: Failed to get window placement.");

		HMONITOR monitor = ::MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
		MONITORINFO monitor_info = {};
		monitor_info.cbSize = sizeof(monitor_info);
		validate(::GetMonitorInfoA(monitor, &monitor_info), "[PLATFORM][WINDOWS]: Failed to get monitor info.");

		::SetWindowLongPtr(window, GWL_STYLE, ctx->windowed_style & ~WS_OVERLAPPEDWINDOW);
		::SetWindowLongPtr(window, GWL_EXSTYLE, ctx->windowed_ex_style & ~(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE));
		::SetWindowPos(
			window,
			HWND_TOP,
			monitor_info.rcMonitor.left,
			monitor_info.rcMonitor.top,
			monitor_info.rcMonitor.right - monitor_info.rcMonitor.left,
			monitor_info.rcMonitor.bottom - monitor_info.rcMonitor.top,
			SWP_NOOWNERZORDER | SWP_FRAMECHANGED
		);
	}
	else
	{
		::SetWindowLongPtr(window, GWL_STYLE, ctx->windowed_style);
		::SetWindowLongPtr(window, GWL_EXSTYLE, ctx->windowed_ex_style);
		validate(::SetWindowPlacement(window, &ctx->windowed_placement), "[PLATFORM][WINDOWS]: Failed to restore window placement.");
		::SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
	}

	ctx->fullscreen = enabled;
}

Platform_Window
platform_window_init(Platform_Window_Desc desc)
{
	validate(desc.width > 0 && desc.height > 0 && desc.title != nullptr, "[PLATFORM][WINDOWS]: Window description requires non-zero dimensions and a title.");

	Platform_Window self = {};
	Platform_Window_Context *ctx = memory::allocate_zeroed<Platform_Window_Context>();

	WNDCLASSEXA wc = {};
	wc.cbSize		 = sizeof(wc);
	wc.style		 = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
	wc.lpfnWndProc   = _window_proc;
	wc.hCursor		 = LoadCursor(nullptr, IDC_ARROW);
	wc.hbrBackground = (HBRUSH)COLOR_WINDOW;
	wc.lpszClassName = "Mist_Window_Class";
	[[maybe_unused]] ATOM class_atom = RegisterClassExA(&wc);
	validate(class_atom != 0, "[PLATFORM]: Failed to register window class.");

	ctx->window = CreateWindowExA(
		0,
		wc.lpszClassName,
		desc.title,
		WS_OVERLAPPEDWINDOW | WS_VISIBLE,
		CW_USEDEFAULT, CW_USEDEFAULT, desc.width, desc.height,
		nullptr,
		nullptr,
		nullptr,
		nullptr);
	validate(ctx->window, "[PLATFORM]: Failed to create window.");

	TIMECAPS timer_capabilities = {};
	MMRESULT timer_capabilities_result = ::timeGetDevCaps(&timer_capabilities, sizeof(timer_capabilities));
	validate(timer_capabilities_result == TIMERR_NOERROR, "[PLATFORM][WINDOWS]: Failed to query timer capabilities.");
	if (timer_capabilities_result == TIMERR_NOERROR)
		ctx->timer_resolution_period = timer_capabilities.wPeriodMin;
	_platform_win32_timer_resolution_update(ctx);

	self.ctx = ctx;
	self.width  = desc.width;
	self.height = desc.height;
	self.metrics = _platform_win32_window_metrics(ctx->window, desc.width, desc.height);
	self.focused = true;
	self.started = true;
	self.surface_valid = true;
	self.surface_changed = true;
	self.input.text_input_events = array_init<Platform_Text_Input_Event>();

	return self;
}

void
platform_window_deinit(Platform_Window *self)
{
	Platform_Window_Context *ctx = self->ctx;
	_platform_win32_window_keep_screen_on_set(ctx, false);
	_platform_win32_window_fullscreen_set(ctx, false);
	_platform_win32_timer_resolution_set(ctx, false);

	bool res = false;
	res = DestroyWindow(ctx->window);
	validate(res, "[PLATFORM]: Failed to destroy window.");
	memory::deallocate(ctx);
	self->ctx = nullptr;
	self->metrics = {};
	self->presentation = {};
	self->close_requested = true;
	self->started = false;
	self->surface_valid = false;
	_platform_win32_text_input_events_reset(self->input);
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
	_platform_win32_text_input_events_reset(self->input);

	MSG msg = {};
	while (PeekMessage(&msg, 0, 0, 0, PM_REMOVE))
	{
		TranslateMessage(&msg);
		DispatchMessage(&msg);
		switch (msg.message)
		{
			case WM_QUIT:
			{
				self->close_requested = true;
				self->surface_valid = false;
				_platform_win32_timer_resolution_set(ctx, false);
				return false;
			}
			case WM_LBUTTONDOWN:
			case WM_MBUTTONDOWN:
			case WM_RBUTTONDOWN:
			case WM_MOUSEWHEEL:
			{
				SetCapture(ctx->window);

				PLATFORM_KEY key = _platform_key_from_msg(msg);
				if (key != PLATFORM_KEY_COUNT)
				{
					self->input.keys[key].pressed = true;
					self->input.keys[key].down    = true;
					self->input.keys[key].press_count++;
					if (key == PLATFORM_KEY_MOUSE_WHEEL_UP || key == PLATFORM_KEY_MOUSE_WHEEL_DOWN)
						self->input.mouse_wheel += (F32)GET_WHEEL_DELTA_WPARAM(msg.wParam) / (F32)WHEEL_DELTA;
				}
				break;
			}
			case WM_LBUTTONUP:
			case WM_MBUTTONUP:
			case WM_RBUTTONUP:
			{
				ReleaseCapture();

				PLATFORM_KEY key = _platform_key_from_msg(msg);
				if (key != PLATFORM_KEY_COUNT)
				{
					self->input.keys[key].released = true;
					self->input.keys[key].down     = false;
					self->input.keys[key].release_count++;
				}
				break;
			}
			case WM_KEYDOWN:
			case WM_SYSKEYDOWN:
			{
				PLATFORM_KEY key = _platform_key_from_wparam(msg.wParam);
				if (key != PLATFORM_KEY_COUNT)
				{
					self->input.keys[key].pressed  = true;
					self->input.keys[key].down     = true;
					self->input.keys[key].press_count++;
				}
				break;
			}
			case WM_KEYUP:
			case WM_SYSKEYUP:
			{
				PLATFORM_KEY key = _platform_key_from_wparam(msg.wParam);
				if (key != PLATFORM_KEY_COUNT)
				{
					self->input.keys[key].released = true;
					self->input.keys[key].down     = false;
					self->input.keys[key].release_count++;
				}
				break;
			}
			case WM_CHAR:
			{
				if (msg.wParam >= 0x20 || msg.wParam == L'\r' || msg.wParam == L'\t')
					_platform_win32_text_input_push_utf16(*self, ctx->text_input_pending_surrogate, (wchar_t)msg.wParam);
				break;
			}
		}
	}

	{
		// NOTE: Resizing.
		RECT rect;
		GetClientRect(ctx->window, &rect);
		U32 width = rect.right - rect.left;
		U32 height = rect.bottom - rect.top;
		if (self->width != width || self->height != height)
		{
			self->width = width;
			self->height = height;
			surface_changed = true;
		}
		self->metrics = _platform_win32_window_metrics(ctx->window, self->width, self->height);
	}

	{
		// NOTE: Mouse movement.
		POINT mouse_point;
		GetCursorPos(&mouse_point);
		ScreenToClient(ctx->window, &mouse_point);

		// NOTE: We want mouse coords to start bottom-left.
		U32 mouse_point_y_inverted = (self->height - 1) - mouse_point.y;
		self->input.mouse_dx = mouse_point.x - self->input.mouse_x;
		self->input.mouse_dy = self->input.mouse_y - mouse_point_y_inverted;
		self->input.mouse_x  = mouse_point.x;
		self->input.mouse_y  = mouse_point_y_inverted;
	}

	self->focused = GetForegroundWindow() == ctx->window;
	self->paused = false;
	self->surface_valid = !self->close_requested && self->width > 0 && self->height > 0;
	self->surface_changed = surface_changed;
	_platform_win32_timer_resolution_update(ctx);
	return !self->close_requested;
}

Platform_Window_Native_Handles
platform_window_get_native_handles(Platform_Window *self)
{
	Platform_Window_Context *ctx = self->ctx;
	return Platform_Window_Native_Handles {
		.window = ctx->window,
		.context = nullptr
	};
}

void
platform_window_set_title(Platform_Window *self, const char *title)
{
	Platform_Window_Context *ctx = self->ctx;
	SetWindowText(ctx->window, title);
}

void
platform_window_close(Platform_Window *self)
{
	Platform_Window_Context *ctx = self->ctx;
	self->close_requested = true;
	self->surface_valid = false;
	_platform_win32_timer_resolution_set(ctx, false);
	PostMessageW(ctx->window, WM_QUIT, 0, 0);
}

void
platform_window_presentation_set(Platform_Window &window, const Platform_Window_Presentation_Desc &desc)
{
	Platform_Window_Context *ctx = window.ctx;
	bool fullscreen = (desc.flags & (PLATFORM_WINDOW_PRESENTATION_FLAG_FULLSCREEN | PLATFORM_WINDOW_PRESENTATION_FLAG_IMMERSIVE)) != 0;
	_platform_win32_window_fullscreen_set(ctx, fullscreen);
	_platform_win32_window_keep_screen_on_set(ctx, (desc.flags & PLATFORM_WINDOW_PRESENTATION_FLAG_KEEP_SCREEN_ON) != 0);
	window.presentation = desc;
	window.surface_changed = true;
}

void
platform_window_text_input_set(Platform_Window &window, const Platform_Text_Input_Desc &desc)
{
	Platform_Window_Context *ctx = window.ctx;
	window.text_input = desc;
	window.text_input.text = {};
	if (desc.enabled)
		::SetFocus(ctx->window);
	else
		ctx->text_input_pending_surrogate = 0;
}

void
platform_set_current_directory()
{
	char module_path[1024];
	GetModuleFileNameA(0, module_path, sizeof(module_path));

	char *last_slash = module_path;
	char *iterator = module_path;
	while (*iterator++)
	{
		if (*iterator == '\\')
			last_slash = ++iterator;
	}
	*last_slash = '\0';

	[[maybe_unused]] bool result = SetCurrentDirectoryA(module_path);
	validate(result, "[PLATFORM]: Failed to set current directory.");
}

U64
platform_path_get_file_size(String_View path)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_win32_path_string(path);
	if (path_string.data == nullptr)
		return 0;

	WIN32_FILE_ATTRIBUTE_DATA data = {};
	if (::GetFileAttributesExA(path_string.data, GetFileExInfoStandard, &data) == false)
		return 0;

	LARGE_INTEGER size;
	size.HighPart = data.nFileSizeHigh;
	size.LowPart  = data.nFileSizeLow;
	return size.QuadPart;
}

bool
platform_path_copy_file(String_View from, String_View to)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String from_string = _platform_win32_path_string(from);
	String to_string = _platform_win32_path_string(to);
	if (from_string.data == nullptr || to_string.data == nullptr)
		return false;

	return ::CopyFileA(from_string.data, to_string.data, false);
}

bool
platform_path_replace_file(String_View source, String_View destination)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String source_string = _platform_win32_path_string(source);
	String destination_string = _platform_win32_path_string(destination);
	if (source_string.data == nullptr || destination_string.data == nullptr)
		return false;

	return ::MoveFileExA(source_string.data, destination_string.data, MOVEFILE_REPLACE_EXISTING) != 0;
}

bool
platform_path_delete_file(String_View path)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_win32_path_string(path);
	if (path_string.data == nullptr)
		return false;

	return ::DeleteFileA(path_string.data);
}

String
platform_file_dialog_open(Platform_Window &window, const char *filters, memory::Allocator *allocator)
{
	validate(window.ctx != nullptr, "[PLATFORM][WINDOWS]: File dialog requires an initialized platform window.");
	char path[4096] = {};

	OPENFILENAME ofn = {};
	ofn.lStructSize     = sizeof(ofn);
	ofn.hwndOwner       = window.ctx->window;
	ofn.lpstrFile       = path;
	ofn.nMaxFile        = sizeof(path);
	ofn.lpstrFilter     = filters;
	ofn.nFilterIndex    = 1;
	ofn.lpstrFileTitle  = NULL;
	ofn.nMaxFileTitle   = 0;
	ofn.lpstrInitialDir = NULL;
	ofn.Flags           = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

	if (GetOpenFileName(&ofn) == TRUE)
		return string_from(path, allocator);

	return string_init(allocator);
}

bool
platform_file_dialog_save(Platform_Window &window, const String &suggested_name, View<const U8> data, const char *filters)
{
	validate(window.ctx != nullptr, "[PLATFORM][WINDOWS]: File save dialog requires an initialized platform window.");
	validate(data.data != nullptr || data.count == 0, "[PLATFORM][WINDOWS]: File save data is invalid.");

	char path[4096] = {};
	if (suggested_name.count < sizeof(path))
	{
		for (U64 i = 0; i < suggested_name.count; ++i)
			path[i] = suggested_name[i];
	}

	OPENFILENAME ofn = {};
	ofn.lStructSize     = sizeof(ofn);
	ofn.hwndOwner       = window.ctx->window;
	ofn.lpstrFile       = path;
	ofn.nMaxFile        = sizeof(path);
	ofn.lpstrFilter     = filters;
	ofn.nFilterIndex    = 1;
	ofn.lpstrFileTitle  = NULL;
	ofn.nMaxFileTitle   = 0;
	ofn.lpstrInitialDir = NULL;
	ofn.Flags           = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;

	if (GetSaveFileName(&ofn) != TRUE)
		return false;

	Platform_File_Handle file = platform_file_open(path, PLATFORM_FILE_MODE_WRITE);
	if (file == PLATFORM_FILE_HANDLE_INVALID)
		return false;
	DEFER(platform_file_close(file));

	U64 bytes_written = 0;
	while (bytes_written < data.count)
	{
		U64 bytes_to_write = u64_min(data.count - bytes_written, (U64)U32_MAX);
		U64 write_size = platform_file_write(file, data.data + bytes_written, bytes_to_write);
		if (write_size == 0)
			return false;
		bytes_written += write_size;
	}
	return true;
}

String
platform_directory_dialog_open(Platform_Window &window, memory::Allocator *allocator)
{
	validate(window.ctx != nullptr, "[PLATFORM][WINDOWS]: Directory dialog requires an initialized platform window.");
	char path[4096] = {};
	HRESULT com_result = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	bool com_initialized = SUCCEEDED(com_result);
	DEFER({
		if (com_initialized)
			::CoUninitialize();
	});

	BROWSEINFOA browse_info = {};
	browse_info.hwndOwner = window.ctx->window;
	browse_info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;

	LPITEMIDLIST item_list = SHBrowseForFolderA(&browse_info);
	if (item_list == nullptr)
		return string_init(allocator);
	DEFER(::CoTaskMemFree(item_list););

	if (::SHGetPathFromIDListA(item_list, path))
		return string_from(path, allocator);

	return string_init(allocator);
}

String
_platform_win32_clipboard_media_type_from_format(UINT format, memory::Allocator *allocator)
{
	if (format == CF_UNICODETEXT)
		return string_from(PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8, allocator);

	UINT png_format = ::RegisterClipboardFormatA("PNG");
	if (format == png_format)
		return string_from(PLATFORM_CLIPBOARD_MEDIA_TYPE_IMAGE_PNG, allocator);

	char format_name[256] = {};
	if (::GetClipboardFormatNameA(format, format_name, sizeof(format_name)) <= 0)
		return string_init(allocator);

	for (const char *at = format_name; *at != '\0'; ++at)
		if (*at == '/')
			return string_from(format_name, allocator);

	return string_init(allocator);
}

inline static UINT
_platform_win32_clipboard_format_from_media_type(const String &media_type)
{
	if (media_type.count == 0)
		return 0;

	if (media_type == PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8 || media_type == "text/plain")
		return CF_UNICODETEXT;

	if (media_type == PLATFORM_CLIPBOARD_MEDIA_TYPE_IMAGE_PNG)
		return ::RegisterClipboardFormatA("PNG");

	return ::RegisterClipboardFormatA(media_type.data);
}

inline static bool
_platform_clipboard_media_type_exists(const Array<String> &media_types, const String &media_type)
{
	for (U64 i = 0; i < media_types.count; ++i)
		if (media_types[i] == media_type)
			return true;
	return false;
}

Array<String>
platform_window_clipboard_query_media_types(Platform_Window &, memory::Allocator *allocator)
{
	Array<String> media_types = array_init<String>(allocator);
	if (!::OpenClipboard(nullptr))
		return media_types;
	DEFER(::CloseClipboard(););

	UINT format = 0;
	while ((format = ::EnumClipboardFormats(format)) != 0)
	{
		String media_type = _platform_win32_clipboard_media_type_from_format(format, memory::temp_allocator());
		if (media_type.count > 0 && !_platform_clipboard_media_type_exists(media_types, media_type))
			array_push(media_types, string_copy(media_type, allocator));
	}

	return media_types;
}

bool
platform_window_clipboard_item_read(Platform_Window &, const String &media_type, Array<U8> &data)
{
	validate(data.allocator != nullptr, "[PLATFORM][WIN32]: Clipboard read requires initialized output data.");
	array_clear(data);

	if (!::OpenClipboard(nullptr))
		return false;
	DEFER(::CloseClipboard(););

	UINT format = _platform_win32_clipboard_format_from_media_type(media_type);
	if (format == 0 || !::IsClipboardFormatAvailable(format))
		return false;

	HANDLE clipboard_data = ::GetClipboardData(format);
	if (clipboard_data == nullptr)
		return false;

	if (format == CF_UNICODETEXT)
	{
		wchar_t *text_wide = (wchar_t *)::GlobalLock(clipboard_data);
		if (text_wide == nullptr)
			return false;
		DEFER(::GlobalUnlock(clipboard_data););

		I32 utf8_count_with_null = ::WideCharToMultiByte(CP_UTF8, 0, text_wide, -1, nullptr, 0, nullptr, nullptr);
		if (utf8_count_with_null <= 0)
			return false;

		array_resize(data, (U64)utf8_count_with_null);
		if (::WideCharToMultiByte(CP_UTF8, 0, text_wide, -1, (char *)data.data, utf8_count_with_null, nullptr, nullptr) != utf8_count_with_null)
		{
			array_clear(data);
			return false;
		}
		--data.count;
		return true;
	}

	U64 data_size = (U64)::GlobalSize(clipboard_data);
	if (data_size == 0)
		return true;

	void *clipboard_bytes = ::GlobalLock(clipboard_data);
	if (clipboard_bytes == nullptr)
		return false;
	DEFER(::GlobalUnlock(clipboard_data););

	array_resize(data, data_size);
	::memcpy(data.data, clipboard_bytes, data_size);
	return true;
}

struct Platform_Win32_Clipboard_Data
{
	UINT format;
	HGLOBAL data;
};

inline static HGLOBAL
_platform_win32_clipboard_data_from_text(const View<const U8> &text)
{
	if (text.count > I32_MAX)
		return nullptr;
	const char *text_data = text.data ? (const char *)text.data : "";
	I32 text_count = text.data ? (I32)text.count : 0;
	I32 wide_count = ::MultiByteToWideChar(CP_UTF8, 0, text_data, text_count, nullptr, 0);
	if (wide_count < 0)
		return nullptr;
	HGLOBAL clipboard_data = ::GlobalAlloc(GMEM_MOVEABLE, ((U64)wide_count + 1) * sizeof(wchar_t));
	if (clipboard_data == nullptr)
		return nullptr;

	wchar_t *text_wide = (wchar_t *)::GlobalLock(clipboard_data);
	if (text_wide == nullptr)
	{
		::GlobalFree(clipboard_data);
		return nullptr;
	}

	::MultiByteToWideChar(CP_UTF8, 0, text_data, text_count, text_wide, wide_count);
	text_wide[wide_count] = L'\0';
	::GlobalUnlock(clipboard_data);
	return clipboard_data;
}

inline static HGLOBAL
_platform_win32_clipboard_data_from_bytes(const View<const U8> &data)
{
	HGLOBAL clipboard_data = ::GlobalAlloc(GMEM_MOVEABLE, data.count);
	if (clipboard_data == nullptr)
		return nullptr;
	if (data.count == 0)
		return clipboard_data;

	void *clipboard_bytes = ::GlobalLock(clipboard_data);
	if (clipboard_bytes == nullptr)
	{
		::GlobalFree(clipboard_data);
		return nullptr;
	}

	::memcpy(clipboard_bytes, data.data, data.count);
	::GlobalUnlock(clipboard_data);
	return clipboard_data;
}

bool
platform_window_clipboard_item_write(Platform_Window &, const Platform_Clipboard_Item_Desc *items, U32 item_count)
{
	if (items == nullptr || item_count == 0)
		return false;

	Array<Platform_Win32_Clipboard_Data> prepared = array_init_with_capacity<Platform_Win32_Clipboard_Data>(item_count, memory::temp_allocator());
	DEFER({
		for (U64 i = 0; i < prepared.count; ++i)
			if (prepared[i].data)
				::GlobalFree(prepared[i].data);
		array_deinit(prepared);
	});

	for (U32 i = 0; i < item_count; ++i)
	{
		if (items[i].media_type.count == 0 || (items[i].data.count > 0 && items[i].data.data == nullptr))
			return false;

		UINT format = _platform_win32_clipboard_format_from_media_type(items[i].media_type);
		if (format == 0)
			return false;

		HGLOBAL data = format == CF_UNICODETEXT ? _platform_win32_clipboard_data_from_text(items[i].data) : _platform_win32_clipboard_data_from_bytes(items[i].data);
		if (data == nullptr)
			return false;

		array_push(prepared, Platform_Win32_Clipboard_Data{format, data});
	}

	if (!::OpenClipboard(nullptr))
		return false;
	DEFER(::CloseClipboard(););

	if (!::EmptyClipboard())
		return false;

	for (U64 i = 0; i < prepared.count; ++i)
	{
		if (::SetClipboardData(prepared[i].format, prepared[i].data) == nullptr)
			return false;
		prepared[i].data = nullptr;
	}

	return true;
}


U64
platform_query_microseconds()
{
	LARGE_INTEGER frequency;
	LARGE_INTEGER ticks;
	validate(QueryPerformanceFrequency(&frequency) != false, "[PLATFORM]: Failed to query performance frequency.");
	validate(QueryPerformanceCounter(&ticks) != false, "[PLATFORM]: Failed to query performance counter.");
	return ticks.QuadPart * 1000000 / frequency.QuadPart;
}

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

inline static void
_platform_callstack_append_symbol_path_entry(String &symbol_path, const String &entry)
{
	if (entry.count == 0)
		return;

	if (symbol_path.count > 0)
		string_append(symbol_path, ';');
	string_append(symbol_path, entry);
}

inline static void
_platform_callstack_get_symbol_path(char *symbol_path, U64 symbol_path_size)
{
	if (symbol_path_size == 0)
		return;

	symbol_path[0] = '\0';

	memory::Allocator *allocator = memory::temp_allocator();
	String result = string_with_capacity(symbol_path_size, allocator);

	String executable_path = platform_path_get_executable_path(allocator);
	String executable_directory = platform_path_get_directory(executable_path, allocator);
	_platform_callstack_append_symbol_path_entry(result, executable_directory);

	String module_path = platform_path_get_current_module_path(allocator);
	String module_directory = platform_path_get_directory(module_path, allocator);
	_platform_callstack_append_symbol_path_entry(result, module_directory);

	String current_directory = platform_path_get_current_working_directory(allocator);
	_platform_callstack_append_symbol_path_entry(result, current_directory);

	String environment_symbol_path = platform_environment_variable_get("_NT_SYMBOL_PATH", allocator);
	_platform_callstack_append_symbol_path_entry(result, environment_symbol_path);

	_platform_callstack_copy_string(symbol_path, symbol_path_size, result.data);
}

struct Callstack
{
	bool initialized;

	Callstack()
	{
		HANDLE process = ::GetCurrentProcess();

		char symbol_path[4096] = {};
		_platform_callstack_get_symbol_path(symbol_path, sizeof(symbol_path));

		::SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES | SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS);
		initialized = ::SymInitialize(process, symbol_path[0] ? symbol_path : nullptr, TRUE) != FALSE;
		if (!initialized && ::GetLastError() == ERROR_INVALID_PARAMETER)
			initialized = true;

		if (initialized)
		{
			if (symbol_path[0])
				::SymSetSearchPath(process, symbol_path);
			::SymRefreshModuleList(process);
		}
	}
};

inline static bool
_platform_callstack_init()
{
	static Callstack callstack;
	return callstack.initialized;
}

U32
platform_callstack_capture([[maybe_unused]] void **callstack, [[maybe_unused]] U32 frame_count)
{
#if DEBUG
	_platform_callstack_init();
	::memset(callstack, 0, frame_count * sizeof(*callstack));
	return CaptureStackBackTrace(1, frame_count, callstack, NULL);
#else
	return 0;
#endif
}

void
platform_callstack_resolve([[maybe_unused]] void **callstack, [[maybe_unused]] Platform_Callstack_Frame *frames, [[maybe_unused]] U32 frame_count)
{
#if DEBUG
	bool can_resolve = _platform_callstack_init();
	HANDLE process = ::GetCurrentProcess();
	if (can_resolve)
		::SymRefreshModuleList(process);

	// Windows lays symbol info in memory in the form [struct][name buffer].
	constexpr U64 MAX_NAME_LENGTH = PLATFORM_CALLSTACK_SYMBOL_LENGTH - 1;
	alignas(SYMBOL_INFO) U8 symbol_buffer[MAX_NAME_LENGTH + sizeof(SYMBOL_INFO)] = {};

	SYMBOL_INFO *symbol_info = (SYMBOL_INFO *)symbol_buffer;
	symbol_info->MaxNameLen   = (DWORD)MAX_NAME_LENGTH;
	symbol_info->SizeOfStruct = sizeof(SYMBOL_INFO);

	for (U64 i = 0; i < frame_count; ++i)
	{
		Platform_Callstack_Frame *frame = frames + i;
		frame->address      = callstack[i];
		frame->line         = 0;
		frame->symbol_found = false;
		frame->line_found   = false;
		frame->symbol[0]    = '\0';
		frame->file[0]      = '\0';

		IMAGEHLP_LINE64 line = {};
		line.SizeOfStruct = sizeof(line);

		DWORD64 address = (DWORD64)callstack[i];
		DWORD64 lookup_address = address > 0 ? address - 1 : address;
		DWORD displacement = 0;
		DWORD64 symbol_displacement = 0;
		if (can_resolve && ::SymFromAddr(process, lookup_address, &symbol_displacement, symbol_info))
		{
			frame->symbol_found = true;
			_platform_callstack_copy_string(frame->symbol, PLATFORM_CALLSTACK_SYMBOL_LENGTH, symbol_info->Name);
		}

		if (can_resolve && ::SymGetLineFromAddr64(process, lookup_address, &displacement, &line))
		{
			frame->line_found = true;
			frame->line       = line.LineNumber;
			_platform_callstack_copy_string(frame->file, PLATFORM_CALLSTACK_FILE_LENGTH, line.FileName);
		}
	}
#endif
}