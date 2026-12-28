#include "core/platform/platform.h"

#include "core/validate.h"
#include "core/atomic.h"
#include "core/defer.h"
#include "core/formatter.h"
#include "core/math/u64.h"
#include "core/memory/allocator.h"

#include <dlfcn.h>
#include <errno.h>
#include <spawn.h>
#include <sys/wait.h>
#include <crt_externs.h>
#include <poll.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <execinfo.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <pthread.h>
#include <signal.h>

#include <Foundation/Foundation.h>
#include <AppKit/AppKit.h>
#include <Cocoa/Cocoa.h>
#include <Carbon/Carbon.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <mach-o/dyld.h>
#include <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <Security/SecRandom.h>
#include <dirent.h>

static char current_executable_directory[PATH_MAX] = {};

@class Content_View;
@class Window_Delegate;

struct Platform_Window_Context
{
	NSWindow *window;
	Content_View *content_view;
	Window_Delegate *window_delegate;
	Platform_Input *input;
	Platform_Text_Input_Desc text_input;
	String text_input_text;
	IOPMAssertionID power_assertion;
	bool fullscreen;
	bool edge_to_edge;
	bool power_assertion_active;
	bool should_quit;
};

inline static Platform_Window_Orientation
_platform_macos_window_orientation(U32 width, U32 height)
{
	if (width == 0 || height == 0)
		return PLATFORM_WINDOW_ORIENTATION_UNKNOWN;
	return width >= height ? PLATFORM_WINDOW_ORIENTATION_LANDSCAPE : PLATFORM_WINDOW_ORIENTATION_PORTRAIT;
}

inline static Platform_Window_Metrics
_platform_macos_window_metrics(Platform_Window_Context *ctx, U32 width, U32 height)
{
	F32 density_scale = 1.0f;
	Platform_Window_Insets safe_area = {};
	@autoreleasepool
	{
		if (ctx && ctx->content_view)
		{
			NSEdgeInsets insets = [ctx->content_view safeAreaInsets];
			safe_area.left = insets.left > 0.0 ? (U32)insets.left : 0;
			safe_area.top = insets.top > 0.0 ? (U32)insets.top : 0;
			safe_area.right = insets.right > 0.0 ? (U32)insets.right : 0;
			safe_area.bottom = insets.bottom > 0.0 ? (U32)insets.bottom : 0;
		}

		NSScreen *screen = ctx && ctx->window ? [ctx->window screen] : nil;
		if (screen == nil)
			screen = [NSScreen mainScreen];
		if (screen)
			density_scale = (F32)[screen backingScaleFactor];
	}

	U32 content_width = width > safe_area.left + safe_area.right ? width - safe_area.left - safe_area.right : 0;
	U32 content_height = height > safe_area.top + safe_area.bottom ? height - safe_area.top - safe_area.bottom : 0;
	return Platform_Window_Metrics {
		.content_rect = Platform_Window_Rect { .x = (I32)safe_area.left, .y = (I32)safe_area.bottom, .width = content_width, .height = content_height },
		.safe_area = safe_area,
		.density_scale = density_scale,
		.dpi_x = 72.0f * density_scale,
		.dpi_y = 72.0f * density_scale,
		.orientation = _platform_macos_window_orientation(width, height)
	};
}

inline static void
_platform_macos_window_keep_screen_on_set(Platform_Window_Context *ctx, bool enabled)
{
	if (ctx->power_assertion_active == enabled)
		return;

	if (enabled)
	{
		CFStringRef reason = CFSTR("Core window requested keep screen on");
		IOReturn result = IOPMAssertionCreateWithName(kIOPMAssertionTypeNoDisplaySleep, kIOPMAssertionLevelOn, reason, &ctx->power_assertion);
		if (result == kIOReturnSuccess)
			ctx->power_assertion_active = true;
	}
	else
	{
		IOPMAssertionRelease(ctx->power_assertion);
		ctx->power_assertion = 0;
		ctx->power_assertion_active = false;
	}
}

inline static void
_platform_macos_window_fullscreen_set(Platform_Window_Context *ctx, bool enabled)
{
	if (ctx->fullscreen == enabled)
		return;

	@autoreleasepool
	{
		[ctx->window toggleFullScreen:nil];
	}
	ctx->fullscreen = enabled;
}

inline static void
_platform_macos_window_edge_to_edge_set(Platform_Window_Context *ctx, bool enabled)
{
	if (ctx->edge_to_edge == enabled)
		return;

	@autoreleasepool
	{
		NSWindowStyleMask style = [ctx->window styleMask];
		if (enabled)
		{
			[ctx->window setStyleMask:style | NSWindowStyleMaskFullSizeContentView];
			[ctx->window setTitleVisibility:NSWindowTitleHidden];
			[ctx->window setTitlebarAppearsTransparent:YES];
		}
		else
		{
			[ctx->window setStyleMask:style & ~NSWindowStyleMaskFullSizeContentView];
			[ctx->window setTitleVisibility:NSWindowTitleVisible];
			[ctx->window setTitlebarAppearsTransparent:NO];
		}
	}
	ctx->edge_to_edge = enabled;
}

inline static PLATFORM_KEY
_platform_key_from_button_number(I32 button_number)
{
	switch (button_number)
	{
		case 0: return PLATFORM_KEY_MOUSE_LEFT;
		case 1: return PLATFORM_KEY_MOUSE_RIGHT;
		case 2: return PLATFORM_KEY_MOUSE_MIDDLE;
	}
	return PLATFORM_KEY_COUNT;
}

inline static PLATFORM_KEY
_platform_key_from_key_code(I32 key_code)
{
	switch (key_code)
	{
		// TODO:
		// case kVK_ANSI_Quote:
		// case kVK_ANSI_KeypadDecimal:
		// case kVK_ANSI_KeypadMultiply:
		// case kVK_ANSI_KeypadPlus:
		// case kVK_ANSI_KeypadClear:
		// case kVK_ANSI_KeypadDivide:
		// case kVK_ANSI_KeypadEnter:
		// case kVK_ANSI_KeypadMinus:
		// case kVK_ANSI_KeypadEquals:
		// case kVK_Command:
		// case kVK_RightCommand:
		// case kVK_CapsLock:
		case kVK_ANSI_A:            return PLATFORM_KEY_A;
		case kVK_ANSI_B:            return PLATFORM_KEY_B;
		case kVK_ANSI_C:            return PLATFORM_KEY_C;
		case kVK_ANSI_D:            return PLATFORM_KEY_D;
		case kVK_ANSI_E:            return PLATFORM_KEY_E;
		case kVK_ANSI_F:            return PLATFORM_KEY_F;
		case kVK_ANSI_G:            return PLATFORM_KEY_G;
		case kVK_ANSI_H:            return PLATFORM_KEY_H;
		case kVK_ANSI_I:            return PLATFORM_KEY_I;
		case kVK_ANSI_J:            return PLATFORM_KEY_J;
		case kVK_ANSI_K:            return PLATFORM_KEY_K;
		case kVK_ANSI_L:            return PLATFORM_KEY_L;
		case kVK_ANSI_M:            return PLATFORM_KEY_M;
		case kVK_ANSI_N:            return PLATFORM_KEY_N;
		case kVK_ANSI_O:            return PLATFORM_KEY_O;
		case kVK_ANSI_P:            return PLATFORM_KEY_P;
		case kVK_ANSI_Q:            return PLATFORM_KEY_Q;
		case kVK_ANSI_R:            return PLATFORM_KEY_R;
		case kVK_ANSI_S:            return PLATFORM_KEY_S;
		case kVK_ANSI_T:            return PLATFORM_KEY_T;
		case kVK_ANSI_U:            return PLATFORM_KEY_U;
		case kVK_ANSI_V:            return PLATFORM_KEY_V;
		case kVK_ANSI_W:            return PLATFORM_KEY_W;
		case kVK_ANSI_X:            return PLATFORM_KEY_X;
		case kVK_ANSI_Y:            return PLATFORM_KEY_Y;
		case kVK_ANSI_Z:            return PLATFORM_KEY_Z;
		case kVK_ANSI_0:            return PLATFORM_KEY_NUM_0;
		case kVK_ANSI_1:            return PLATFORM_KEY_NUM_1;
		case kVK_ANSI_2:            return PLATFORM_KEY_NUM_2;
		case kVK_ANSI_3:            return PLATFORM_KEY_NUM_3;
		case kVK_ANSI_4:            return PLATFORM_KEY_NUM_4;
		case kVK_ANSI_5:            return PLATFORM_KEY_NUM_5;
		case kVK_ANSI_6:            return PLATFORM_KEY_NUM_6;
		case kVK_ANSI_7:            return PLATFORM_KEY_NUM_7;
		case kVK_ANSI_8:            return PLATFORM_KEY_NUM_8;
		case kVK_ANSI_9:            return PLATFORM_KEY_NUM_9;
		case kVK_ANSI_Keypad0:      return PLATFORM_KEY_NUMPAD_0;
		case kVK_ANSI_Keypad1:      return PLATFORM_KEY_NUMPAD_1;
		case kVK_ANSI_Keypad2:      return PLATFORM_KEY_NUMPAD_2;
		case kVK_ANSI_Keypad3:      return PLATFORM_KEY_NUMPAD_3;
		case kVK_ANSI_Keypad4:      return PLATFORM_KEY_NUMPAD_4;
		case kVK_ANSI_Keypad5:      return PLATFORM_KEY_NUMPAD_5;
		case kVK_ANSI_Keypad6:      return PLATFORM_KEY_NUMPAD_6;
		case kVK_ANSI_Keypad7:      return PLATFORM_KEY_NUMPAD_7;
		case kVK_ANSI_Keypad8:      return PLATFORM_KEY_NUMPAD_8;
		case kVK_ANSI_Keypad9:      return PLATFORM_KEY_NUMPAD_9;
		case kVK_F1:                return PLATFORM_KEY_F1;
		case kVK_F2:                return PLATFORM_KEY_F2;
		case kVK_F3:                return PLATFORM_KEY_F3;
		case kVK_F4:                return PLATFORM_KEY_F4;
		case kVK_F5:                return PLATFORM_KEY_F5;
		case kVK_F6:                return PLATFORM_KEY_F6;
		case kVK_F7:                return PLATFORM_KEY_F7;
		case kVK_F8:                return PLATFORM_KEY_F8;
		case kVK_F9:                return PLATFORM_KEY_F9;
		case kVK_F10:               return PLATFORM_KEY_F10;
		case kVK_F11:               return PLATFORM_KEY_F11;
		case kVK_F12:               return PLATFORM_KEY_F12;
		case kVK_UpArrow:           return PLATFORM_KEY_ARROW_UP;
		case kVK_DownArrow:         return PLATFORM_KEY_ARROW_DOWN;
		case kVK_LeftArrow:         return PLATFORM_KEY_ARROW_LEFT;
		case kVK_RightArrow:        return PLATFORM_KEY_ARROW_RIGHT;
		case kVK_Shift:             return PLATFORM_KEY_SHIFT_LEFT;
		case kVK_RightShift:        return PLATFORM_KEY_SHIFT_RIGHT;
		case kVK_Control:           return PLATFORM_KEY_CONTROL_LEFT;
		case kVK_RightControl:      return PLATFORM_KEY_CONTROL_RIGHT;
		case kVK_Option:            return PLATFORM_KEY_ALT_LEFT;
		case kVK_RightOption:       return PLATFORM_KEY_ALT_RIGHT;
		case kVK_Delete:            return PLATFORM_KEY_BACKSPACE;
		case kVK_Tab:               return PLATFORM_KEY_TAB;
		case kVK_Return:            return PLATFORM_KEY_ENTER;
		case kVK_Escape:            return PLATFORM_KEY_ESCAPE;
		case kVK_ForwardDelete:     return PLATFORM_KEY_DELETE;
		case kVK_Help:              return PLATFORM_KEY_INSERT;
		case kVK_Home:              return PLATFORM_KEY_HOME;
		case kVK_End:               return PLATFORM_KEY_END;
		case kVK_PageUp:            return PLATFORM_KEY_PAGE_UP;
		case kVK_PageDown:          return PLATFORM_KEY_PAGE_DOWN;
		case kVK_ANSI_Slash:        return PLATFORM_KEY_SLASH;
		case kVK_ANSI_Backslash:    return PLATFORM_KEY_BACKSLASH;
		case kVK_ANSI_LeftBracket:  return PLATFORM_KEY_BRACKET_LEFT;
		case kVK_ANSI_RightBracket: return PLATFORM_KEY_BRACKET_RIGHT;
		case kVK_ANSI_Grave:        return PLATFORM_KEY_BACKQUOTE;
		case kVK_ANSI_Period:       return PLATFORM_KEY_PERIOD;
		case kVK_ANSI_Minus:        return PLATFORM_KEY_MINUS;
		case kVK_ANSI_Equal:        return PLATFORM_KEY_EQUAL;
		case kVK_ANSI_Comma:        return PLATFORM_KEY_COMMA;
		case kVK_ANSI_Semicolon:    return PLATFORM_KEY_SEMICOLON;
		case kVK_Space:             return PLATFORM_KEY_SPACE;
	}
	return PLATFORM_KEY_COUNT;
}

inline static void
_platform_macos_text_input_events_reset(Platform_Input &input)
{
	for (U64 i = 0; i < input.text_input_events.count; ++i)
	{
		string_deinit(input.text_input_events[i].text);
		input.text_input_events[i] = {};
	}
	input.text_input_events.count = 0;
}

inline static NSString *
_platform_macos_text_input_string(Platform_Window_Context *ctx)
{
	if (ctx->text_input_text.count == 0)
		return @"";
	NSString *text = [NSString stringWithUTF8String:ctx->text_input_text.data];
	return text ? text : @"";
}

inline static NSUInteger
_platform_macos_utf16_index_from_utf8_offset(const String &text, U32 offset)
{
	U64 byte_count = offset > text.count ? text.count : offset;
	if (byte_count == 0 || text.data == nullptr)
		return 0;
	String prefix = string_from(text.data, text.data + byte_count, memory::temp_allocator());
	NSString *prefix_string = [NSString stringWithUTF8String:prefix.data];
	return prefix_string ? [prefix_string length] : 0;
}

inline static NSRange
_platform_macos_text_input_range_from_utf8_offsets(Platform_Window_Context *ctx, U32 start, U32 end)
{
	NSUInteger location = _platform_macos_utf16_index_from_utf8_offset(ctx->text_input_text, start);
	NSUInteger limit = _platform_macos_utf16_index_from_utf8_offset(ctx->text_input_text, end);
	if (limit < location)
	{
		NSUInteger swap = location;
		location = limit;
		limit = swap;
	}
	return NSMakeRange(location, limit - location);
}

@interface Content_View : NSView<NSTextInputClient>
{
	Platform_Window_Context *ctx;
}

- (instancetype)
init:(Platform_Window_Context *)ctx;
@end

@implementation Content_View
- (instancetype)
init:(Platform_Window_Context *)ictx
{
	self = [super init];
	if (self != nil)
	{
		ctx = ictx;
	}
	return self;
}

- (BOOL)
canBecomeKeyView
{
	return YES;
}

- (BOOL)
acceptsFirstResponder
{
	return YES;
}

- (BOOL)
wantsUpdateLayer
{
	return YES;
}

- (BOOL)
acceptsFirstMouse:(NSEvent *)event
{
	return YES;
}

- (void)
insertText:(id)string replacementRange:(NSRange)replacementRange
{
	unused(replacementRange);
	if (ctx->input == nullptr || !ctx->text_input.enabled)
		return;

	NSString *text = [string isKindOfClass:[NSAttributedString class]] ? [(NSAttributedString *)string string] : (NSString *)string;
	const char *utf8 = [text UTF8String];
	if (utf8)
	{
		array_push(ctx->input->text_input_events, Platform_Text_Input_Event {
			.type = PLATFORM_TEXT_INPUT_EVENT_COMMIT,
			.text = string_from(utf8, utf8 + ::strlen(utf8))
		});
	}
}

- (void)
setMarkedText:(id)string selectedRange:(NSRange)selectedRange replacementRange:(NSRange)replacementRange
{
	unused(selectedRange, replacementRange);
	if (ctx->input == nullptr || !ctx->text_input.enabled)
		return;

	NSString *text = [string isKindOfClass:[NSAttributedString class]] ? [(NSAttributedString *)string string] : (NSString *)string;
	const char *utf8 = [text UTF8String];
	if (utf8)
	{
		array_push(ctx->input->text_input_events, Platform_Text_Input_Event {
			.type = PLATFORM_TEXT_INPUT_EVENT_COMPOSE,
			.text = string_from(utf8, utf8 + ::strlen(utf8))
		});
	}
}

- (void)
unmarkText
{
	if (ctx->input && ctx->text_input.enabled)
	{
		array_push(ctx->input->text_input_events, Platform_Text_Input_Event {
			.type = PLATFORM_TEXT_INPUT_EVENT_COMPOSE_END
		});
	}
}

- (NSRange)
selectedRange
{
	if (!ctx->text_input.enabled)
		return {NSNotFound, 0};
	return _platform_macos_text_input_range_from_utf8_offsets(ctx, ctx->text_input.selection_start, ctx->text_input.selection_end);
}

- (NSRange)
markedRange
{
	if (!ctx->text_input.enabled || ctx->text_input.composing_start == ctx->text_input.composing_end)
		return {NSNotFound, 0};
	return _platform_macos_text_input_range_from_utf8_offsets(ctx, ctx->text_input.composing_start, ctx->text_input.composing_end);
}

- (BOOL)
hasMarkedText
{
	return ctx->text_input.enabled && ctx->text_input.composing_start != ctx->text_input.composing_end;
}

- (nullable NSAttributedString *)
attributedSubstringForProposedRange:(NSRange)range actualRange:(nullable NSRangePointer)actualRange
{
	NSString *text = _platform_macos_text_input_string(ctx);
	if (range.location == NSNotFound || range.location >= [text length])
		return nil;

	NSUInteger end = range.location + range.length;
	if (end > [text length])
		end = [text length];

	NSRange clamped_range = NSMakeRange(range.location, end - range.location);
	if (actualRange)
		*actualRange = clamped_range;
	return [[NSAttributedString alloc] initWithString:[text substringWithRange:clamped_range]];
}

- (NSArray<NSAttributedStringKey> *)
validAttributesForMarkedText
{
	return [NSArray array];
}

- (NSRect)
firstRectForCharacterRange:(NSRange)range actualRange:(nullable NSRangePointer)actualRange
{
	unused(range);
	if (actualRange)
		*actualRange = NSMakeRange(0, 0);
	if (!ctx->text_input.enabled)
		return NSMakeRect(0, 0, 0, 0);

	NSRect rect = NSMakeRect(ctx->text_input.x, ctx->text_input.y, ctx->text_input.width, ctx->text_input.height);
	return [[self window] convertRectToScreen:[self convertRect:rect toView:nil]];
}

- (NSUInteger)
characterIndexForPoint:(NSPoint)point
{
	unused(point);
	if (!ctx->text_input.enabled)
		return 0;
	return _platform_macos_utf16_index_from_utf8_offset(ctx->text_input_text, ctx->text_input.selection_end);
}
@end

@interface Window_Delegate : NSObject<NSWindowDelegate>
{
	Platform_Window_Context *ctx;
}

- (instancetype)init:(Platform_Window_Context *)ictx;
@end

@implementation Window_Delegate
- (instancetype)
init:(Platform_Window_Context *)ictx
{
	self = [super init];
	if (self != nil)
	{
		ctx = ictx;
	}
	return self;
}

- (BOOL)
windowShouldClose:(id)sender
{
	ctx->should_quit = true;
	return YES;
}

- (void)
windowDidResize:(NSNotification *)notification
{

}

- (NSSize)
windowWillResize:(NSWindow *)sender toSize:(NSSize)size
{
	return size;
}

- (void)
windowDidMove:(NSNotification *)notification
{

}

- (void)
windowDidMiniaturize:(NSNotification *)notification
{

}

- (void)
windowDidDeminiaturize:(NSNotification *)notification
{

}

- (void)
windowDidBecomeKey:(NSNotification *)notification
{

}
@end

inline static I64
_platform_macos_file_read(I32 fd, void *data, U64 size)
{
	char *cursor = (char *)data;
	U64 bytes_read = 0;
	while (bytes_read < size)
	{
		U64 bytes_to_read = u64_min(size - bytes_read, (U64)INT_MAX);
		I64 result = ::read(fd, cursor + bytes_read, (size_t)bytes_to_read);
		if (result == 0)
			break;

		if (result < 0)
		{
			if (errno == EINTR)
				continue;
			return -1;
		}

		bytes_read += (U64)result;
	}
	return (I64)bytes_read;
}

inline static I64
_platform_macos_file_write(I32 fd, const void *data, U64 size)
{
	const char *cursor = (const char *)data;
	U64 bytes_written = 0;
	while (bytes_written < size)
	{
		U64 bytes_to_write = u64_min(size - bytes_written, (U64)INT_MAX);
		I64 result = ::write(fd, cursor + bytes_written, (size_t)bytes_to_write);
		if (result == 0)
			break;

		if (result < 0)
		{
			if (errno == EINTR)
				continue;
			return bytes_written == 0 ? -1 : (I64)bytes_written;
		}

		bytes_written += (U64)result;
	}
	return (I64)bytes_written;
}

inline static bool
_platform_macos_copy_file_data(I32 source, I32 destination)
{
	constexpr U64 BUFFER_SIZE = 8 * 1024;
	char buffer[BUFFER_SIZE];
	while (true)
	{
		I64 bytes_read = _platform_macos_file_read(source, buffer, sizeof(buffer));
		if (bytes_read == 0)
			return true;
		if (bytes_read < 0)
			return false;

		if (_platform_macos_file_write(destination, buffer, (U64)bytes_read) != bytes_read)
			return false;
	}
}

inline static String
_platform_macos_path_string(String_View path)
{
	// An embedded null would make the OS use only the prefix of the path.
	if (string_find_first_of(path, '\0') != U64_MAX)
		return {};

	return string_from(path, memory::temp_allocator());
}

inline static bool
_platform_macos_path_stat(String_View path, struct stat *path_stat)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_macos_path_string(path);
	return path_string.data != nullptr && ::stat(path_string.data, path_stat) == 0;
}

inline static bool
_platform_macos_extension_matches(String_View file_name, String_View extension_filter)
{
	if (extension_filter.count == 0)
		return true;

	U64 extension_position = string_find_last_of(file_name, '.');
	if (extension_position == U64(-1))
		return false;

	return view_from(file_name.data + extension_position + 1, file_name.count - extension_position - 1) == extension_filter;
}

inline static String
_platform_macos_path_join(String_View directory, String_View name, memory::Allocator *allocator)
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
_platform_macos_path_parent(String_View path, memory::Allocator *allocator)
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
_platform_macos_path_list_files_recursive(Array<String> &files, const String &directory, String_View extension_filter, View<const String_View> excluded_directories, memory::Allocator *allocator)
{
	DIR *dir = ::opendir(directory.data);
	if (!dir)
		return;
	DEFER(validate(::closedir(dir) == 0, "[PLATFORM][MACOS]: Failed to close recursive directory."););

	struct dirent *entry = nullptr;
	while ((entry = ::readdir(dir)) != nullptr)
	{
		const String_View file_name = view_from((const char *)entry->d_name);
		if (file_name == "." || file_name == "..")
			continue;

		String child_path = _platform_macos_path_join(view_from(directory), file_name, memory::temp_allocator());
		if (platform_path_is_directory(child_path))
		{
			bool excluded = false;
			for (String_View name : excluded_directories)
				excluded |= file_name == name;

			if (!excluded)
				_platform_macos_path_list_files_recursive(files, child_path, extension_filter, excluded_directories, allocator);

			continue;
		}

		if (_platform_macos_extension_matches(file_name, extension_filter))
			array_push(files, string_copy(child_path, allocator));
	}
}

// API.
// C++.
bool
platform_path_is_valid(String_View path)
{
	struct stat path_stat = {};
	return _platform_macos_path_stat(path, &path_stat);
}

bool
platform_path_is_file(String_View path)
{
	struct stat path_stat = {};
	return _platform_macos_path_stat(path, &path_stat) && S_ISREG(path_stat.st_mode);
}

bool
platform_path_is_directory(String_View path)
{
	struct stat path_stat = {};
	return _platform_macos_path_stat(path, &path_stat) && S_ISDIR(path_stat.st_mode);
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
	return _platform_macos_path_parent(path, allocator);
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
	String result = string_init(allocator);
	@autoreleasepool
	{
		NSArray *paths = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
		if ([paths count] > 0)
		{
			string_deinit(result);
			result = string_from([[paths objectAtIndex:0] UTF8String], allocator);
		}
	}

	if (result.count == 0)
	{
		string_deinit(result);
		return platform_path_get_temp_directory(allocator);
	}

	if (result[result.count - 1] != '/')
		string_append(result, '/');
	return result;
}

String
platform_path_get_cache_directory(memory::Allocator *allocator)
{
	String result = string_init(allocator);
	@autoreleasepool
	{
		NSArray *paths = NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES);
		if ([paths count] > 0)
		{
			string_deinit(result);
			result = string_from([[paths objectAtIndex:0] UTF8String], allocator);
		}
	}

	if (result.count == 0)
	{
		string_deinit(result);
		return platform_path_get_temp_directory(allocator);
	}

	if (result[result.count - 1] != '/')
		string_append(result, '/');
	return result;
}

inline static I32
_platform_macos_process_spawn(String_View program, View<const String_View> arguments, pid_t *process, posix_spawn_file_actions_t *actions = nullptr, posix_spawnattr_t *attributes = nullptr)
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

	return posix_spawnp(process, argv[0], actions, attributes, argv.data, *_NSGetEnviron());
}

inline static Platform_Process_Result
_platform_macos_process_wait(pid_t process, Platform_Process_Result result = {})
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
	I32 error = _platform_macos_process_spawn(program, arguments, &process);
	if (error != 0)
		return Platform_Process_Result{.error = (U32)error};

	return _platform_macos_process_wait(process);
}

Platform_Process_Result
platform_process_run_capture(String_View program, View<const String_View> arguments, memory::Allocator *output_allocator)
{
	pid_t process = 0;
	Platform_Process_Result result = {};
	{
		I32 descriptors[2];
		if (::pipe(descriptors) != 0)
			return Platform_Process_Result{.error = (U32)errno};
		DEFER(::close(descriptors[0]));

		// The parent must release its write end before reading to EOF.
		{
			DEFER(::close(descriptors[1]));

			for (I32 descriptor : descriptors)
			{
				if (::fcntl(descriptor, F_SETFD, FD_CLOEXEC) < 0)
					return Platform_Process_Result{.error = (U32)errno};
			}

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

			// Another thread may still be setting FD_CLOEXEC on its pipe.
			posix_spawnattr_t attributes;
			error = posix_spawnattr_init(&attributes);
			if (error != 0)
				return Platform_Process_Result{.error = (U32)error};
			DEFER(posix_spawnattr_destroy(&attributes));

			error = posix_spawnattr_setflags(&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);
			if (error == 0)
				error = _platform_macos_process_spawn(program, arguments, &process, &actions, &attributes);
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

	return _platform_macos_process_wait(process, result);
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

	String path_string = _platform_macos_path_string(path);
	if (path_string.data == nullptr)
		return;

	validate(::chdir(path_string.data) == 0);
}

String
platform_path_get_executable_path(memory::Allocator *allocator)
{
	char module_path_relative[PATH_MAX + 1];
	U32 module_path_relative_size = sizeof(module_path_relative);
	::memset(module_path_relative, 0, module_path_relative_size);

	char module_path_absolute[PATH_MAX + 1];
	::memset(module_path_absolute, 0, sizeof(module_path_absolute));

	I64 module_path_relative_length = ::_NSGetExecutablePath(module_path_relative, &module_path_relative_size);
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
	content.count = platform_file_read(file, content.data, file_size);
	if (content.count != file_size)
	{
		string_deinit(content);
		return string_init(allocator);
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
	DEFER(validate(::closedir(dir) == 0, "[PLATFORM][MACOS]: Failed to close directory."););

	struct dirent *entry = nullptr;
	while ((entry = ::readdir(dir)) != nullptr)
	{
		if (entry->d_type == DT_DIR)
			continue;

		String_View file_name = view_from((const char *)entry->d_name);
		if (!_platform_macos_extension_matches(file_name, extension_filter))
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
	_platform_macos_path_list_files_recursive(files, string_from(directory, memory::temp_allocator()), extension_filter, excluded_directories, allocator);
	return files;
}

String
platform_path_create_file(String_View directory, String_View name, Platform_File_Permission permission, memory::Allocator *allocator)
{
	if (string_find_first_of(directory, '\0') != U64_MAX || string_find_first_of(name, '\0') != U64_MAX)
		return string_init(allocator);

	String result = _platform_macos_path_join(directory, name, allocator);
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
	validate(::close(file_handle) == 0, "[PLATFORM][MACOS]: Failed to close created file.");
	return result;
}

String
platform_path_create_directory(String_View directory, String_View name, memory::Allocator *allocator)
{
	if (string_find_first_of(directory, '\0') != U64_MAX || string_find_first_of(name, '\0') != U64_MAX)
		return string_init(allocator);

	String result = _platform_macos_path_join(directory, name, allocator);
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

	String directory = _platform_macos_path_string(path);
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
		DEFER(validate(::closedir(handle) == 0, "[PLATFORM][MACOS]: Failed to close directory."));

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

	String path_string = _platform_macos_path_string(path);
	if (path_string.data == nullptr || string_find_first_of(name, '\0') != U64_MAX)
		return string_init(allocator);

	while (path.count > 1 && path[path.count - 1] == '/')
		--path.count;

	String directory = _platform_macos_path_parent(path, memory::temp_allocator());
	String result = _platform_macos_path_join(view_from(directory), name, allocator);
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
		String temporary = _platform_macos_path_join(directory, view_from(".core-move-XXXXXX"), memory::temp_allocator());
		I32 temporary_file = ::mkstemp(temporary.data);
		if (temporary_file == -1)
			return false;

		bool copied = _platform_macos_copy_file_data(source_file, temporary_file);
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

	String path_string = _platform_macos_path_string(path);
	if (path_string.data == nullptr || string_find_first_of(directory, '\0') != U64_MAX)
		return string_init(allocator);

	while (path.count > 1 && path[path.count - 1] == '/')
		--path.count;

	String name = platform_path_get_file_name(path, memory::temp_allocator());
	String result = _platform_macos_path_join(directory, view_from(name), allocator);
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
	I32 src_relative_path_length = ::snprintf(src_relative_path, sizeof(src_relative_path), "%s.dylib", filepath);
	validate(src_relative_path_length > 0 && src_relative_path_length < (I32)sizeof(src_relative_path), "[PLATFORM][MACOS]: Library path is too long.");

	char dst_relative_path[PATH_MAX] = {};
	I32 dst_relative_path_length = ::snprintf(dst_relative_path, sizeof(dst_relative_path), "%s.tmp", src_relative_path);
	validate(dst_relative_path_length > 0 && dst_relative_path_length < (I32)sizeof(dst_relative_path), "[PLATFORM][MACOS]: Temporary library path is too long.");

	char src_absolute_path[PATH_MAX] = {};
	I32 src_absolute_path_length = ::snprintf(src_absolute_path, sizeof(src_absolute_path), "%s%s", current_executable_directory, src_relative_path);
	validate(src_absolute_path_length > 0 && src_absolute_path_length < (I32)sizeof(src_absolute_path), "[PLATFORM][MACOS]: Absolute library path is too long.");

	char dst_absolute_path[PATH_MAX] = {};
	I32 dst_absolute_path_length = ::snprintf(dst_absolute_path, sizeof(dst_absolute_path), "%s%s", current_executable_directory, dst_relative_path);
	validate(dst_absolute_path_length > 0 && dst_absolute_path_length < (I32)sizeof(dst_absolute_path), "[PLATFORM][MACOS]: Absolute temporary library path is too long.");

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
	validate(dst_absolute_path_length > 0 && dst_absolute_path_length < (I32)sizeof(dst_absolute_path), "[PLATFORM][MACOS]: Absolute temporary library path is too long.");

	struct stat file_stat = {};
	I32 stat_result = ::stat(self->filepath, &file_stat);
	validate(stat_result == 0, "[PLATFORM]: Failed to get file attributes.");

	I64 last_write_time = file_stat.st_mtime;
	if ((last_write_time == self->last_write_time) || (stat_result != 0))
		return self->api;

	::dlclose(self->handle);

	platform_path_delete_file(dst_absolute_path);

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
	return Memory_Block{data, aligned_size};
}

bool
platform_virtual_memory_commit(Memory_Block block)
{
	U64 page_size = platform_virtual_memory_get_page_size();
	validate(block.data != nullptr && block.size > 0, "[PLATFORM][MACOS]: Cannot commit an empty virtual memory block.");
	validate(((U64)block.data & (page_size - 1)) == 0, "[PLATFORM][MACOS]: Virtual memory block address is not page-aligned.");
	validate(block.size == platform_virtual_memory_page_align(block.size), "[PLATFORM][MACOS]: Virtual memory block size is not page-aligned.");

	return ::mprotect(block.data, block.size, PROT_READ | PROT_WRITE) == 0;
}

bool
platform_virtual_memory_decommit(Memory_Block block)
{
	U64 page_size = platform_virtual_memory_get_page_size();
	validate(block.data != nullptr && block.size > 0, "[PLATFORM][MACOS]: Cannot decommit an empty virtual memory block.");
	validate(((U64)block.data & (page_size - 1)) == 0, "[PLATFORM][MACOS]: Virtual memory block address is not page-aligned.");
	validate(block.size == platform_virtual_memory_page_align(block.size), "[PLATFORM][MACOS]: Virtual memory block size is not page-aligned.");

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
	validate(((U64)block.data & (page_size - 1)) == 0, "[PLATFORM][MACOS]: Virtual memory block address is not page-aligned.");
	validate(block.size == platform_virtual_memory_page_align(block.size), "[PLATFORM][MACOS]: Virtual memory block size is not page-aligned.");

	[[maybe_unused]] I32 result = ::munmap(block.data, block.size);
	validate(result == 0, "[PLATFORM][MACOS]: Failed to release virtual memory.");
}

bool
platform_cryptography_random_bytes(Memory_Block block)
{
	if (block.size == 0)
		return true;

	validate(block.data != nullptr, "[PLATFORM][MACOS]: Cryptographic random-byte destination cannot be null.");
	return ::SecRandomCopyBytes(kSecRandomDefault, (size_t)block.size, (U8 *)block.data) == errSecSuccess;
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
	validate(desc.function != nullptr, "[PLATFORM][MACOS]: Thread function is not valid.");

	Platform_Thread *self = memory::allocate_zeroed<Platform_Thread>();
	self->function = desc.function;
	self->data = desc.data;
	if (desc.name != nullptr)
		self->name = string_from(desc.name);
	pthread_attr_t attributes;
	validate(::pthread_attr_init(&attributes) == 0, "[PLATFORM][MACOS]: Failed to initialize thread attributes.");
	DEFER(::pthread_attr_destroy(&attributes));
	if (desc.stack_size != 0)
		validate(::pthread_attr_setstacksize(&attributes, desc.stack_size) == 0, "[PLATFORM][MACOS]: Invalid thread stack size.");
	validate(::pthread_create(&self->handle, &attributes, _platform_thread_main_routine, self) == 0, "[PLATFORM][MACOS]: Failed to create thread.");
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

	validate(::pthread_join(self->handle, nullptr) == 0, "[PLATFORM][MACOS]: Failed to join thread.");
	self->joined = true;
}

void
platform_thread_sleep(U32 milliseconds)
{
	struct timespec ts;
	ts.tv_sec = milliseconds / 1000;
	ts.tv_nsec = (milliseconds % 1000) * 1000 * 1000;
	::nanosleep(&ts, 0);
}

void
platform_thread_set_current_name(const char *name)
{
	if (name == nullptr || name[0] == '\0')
		return;

	validate(::pthread_setname_np(name) == 0, "[PLATFORM][MACOS]: Failed to set thread name.");
}

struct Platform_Mutex
{
	pthread_mutex_t handle;
};

Platform_Mutex *
platform_mutex_init()
{
	Platform_Mutex *self = memory::allocate_zeroed<Platform_Mutex>();
	validate(::pthread_mutex_init(&self->handle, nullptr) == 0, "[PLATFORM][MACOS]: Failed to initialize mutex.");
	return self;
}

void
platform_mutex_deinit(Platform_Mutex *self)
{
	validate(::pthread_mutex_destroy(&self->handle) == 0, "[PLATFORM][MACOS]: Failed to destroy mutex.");
	memory::deallocate(self);
}

void
platform_mutex_lock(Platform_Mutex *self)
{
	validate(::pthread_mutex_lock(&self->handle) == 0, "[PLATFORM][MACOS]: Failed to lock mutex.");
}

void
platform_mutex_unlock(Platform_Mutex *self)
{
	validate(::pthread_mutex_unlock(&self->handle) == 0, "[PLATFORM][MACOS]: Failed to unlock mutex.");
}

struct Platform_Recursive_Mutex
{
	pthread_mutex_t handle;
};

Platform_Recursive_Mutex *
platform_recursive_mutex_init()
{
	pthread_mutexattr_t attributes;
	validate(::pthread_mutexattr_init(&attributes) == 0, "[PLATFORM][MACOS]: Failed to initialize mutex attributes.");
	DEFER(validate(::pthread_mutexattr_destroy(&attributes) == 0, "[PLATFORM][MACOS]: Failed to destroy mutex attributes."));
	validate(::pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE) == 0, "[PLATFORM][MACOS]: Failed to set recursive mutex type.");

	Platform_Recursive_Mutex *self = memory::allocate_zeroed<Platform_Recursive_Mutex>();
	validate(::pthread_mutex_init(&self->handle, &attributes) == 0, "[PLATFORM][MACOS]: Failed to initialize recursive mutex.");
	return self;
}

void
platform_recursive_mutex_deinit(Platform_Recursive_Mutex *self)
{
	validate(::pthread_mutex_destroy(&self->handle) == 0, "[PLATFORM][MACOS]: Failed to destroy recursive mutex.");
	memory::deallocate(self);
}

void
platform_recursive_mutex_lock(Platform_Recursive_Mutex *self)
{
	validate(::pthread_mutex_lock(&self->handle) == 0, "[PLATFORM][MACOS]: Failed to lock recursive mutex.");
}

void
platform_recursive_mutex_unlock(Platform_Recursive_Mutex *self)
{
	validate(::pthread_mutex_unlock(&self->handle) == 0, "[PLATFORM][MACOS]: Failed to unlock recursive mutex.");
}

struct Platform_Condition_Variable
{
	pthread_cond_t handle;
};

Platform_Condition_Variable *
platform_condition_variable_init()
{
	Platform_Condition_Variable *self = memory::allocate_zeroed<Platform_Condition_Variable>();
	validate(::pthread_cond_init(&self->handle, nullptr) == 0, "[PLATFORM][MACOS]: Failed to initialize condition variable.");
	return self;
}

void
platform_condition_variable_deinit(Platform_Condition_Variable *self)
{
	validate(::pthread_cond_destroy(&self->handle) == 0, "[PLATFORM][MACOS]: Failed to destroy condition variable.");
	memory::deallocate(self);
}

void
platform_condition_variable_wait(Platform_Condition_Variable *self, Platform_Mutex *mutex)
{
	validate(::pthread_cond_wait(&self->handle, &mutex->handle) == 0, "[PLATFORM][MACOS]: Failed to wait for condition variable.");
}

bool
platform_condition_variable_wait(Platform_Condition_Variable *self, Platform_Mutex *mutex, U32 milliseconds)
{
	timespec duration = {(time_t)(milliseconds / 1000), (long)(milliseconds % 1000) * 1000000};
	I32 result = ::pthread_cond_timedwait_relative_np(&self->handle, &mutex->handle, &duration);
	validate(result == 0 || result == ETIMEDOUT, "[PLATFORM][MACOS]: Failed to wait for condition variable.");
	return result == 0;
}

void
platform_condition_variable_signal(Platform_Condition_Variable *self)
{
	validate(::pthread_cond_signal(&self->handle) == 0, "[PLATFORM][MACOS]: Failed to signal condition variable.");
}

void
platform_condition_variable_broadcast(Platform_Condition_Variable *self)
{
	validate(::pthread_cond_broadcast(&self->handle) == 0, "[PLATFORM][MACOS]: Failed to broadcast condition variable.");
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
	validate(::pthread_mutex_init(&self->mutex, nullptr) == 0, "[PLATFORM][MACOS]: Failed to initialize semaphore mutex.");
	validate(::pthread_cond_init(&self->condition_variable, nullptr) == 0, "[PLATFORM][MACOS]: Failed to initialize semaphore condition variable.");
	self->count = initial_count;
	return self;
}

void
platform_semaphore_deinit(Platform_Semaphore *self)
{
	validate(::pthread_cond_destroy(&self->condition_variable) == 0, "[PLATFORM][MACOS]: Failed to destroy semaphore condition variable.");
	validate(::pthread_mutex_destroy(&self->mutex) == 0, "[PLATFORM][MACOS]: Failed to destroy semaphore mutex.");
	memory::deallocate(self);
}

void
platform_semaphore_wait(Platform_Semaphore *self)
{
	validate(::pthread_mutex_lock(&self->mutex) == 0, "[PLATFORM][MACOS]: Failed to lock semaphore mutex.");
	while (self->count == 0)
		validate(::pthread_cond_wait(&self->condition_variable, &self->mutex) == 0, "[PLATFORM][MACOS]: Failed to wait for semaphore condition variable.");
	--self->count;
	validate(::pthread_mutex_unlock(&self->mutex) == 0, "[PLATFORM][MACOS]: Failed to unlock semaphore mutex.");
}

void
platform_semaphore_signal(Platform_Semaphore *self, U32 count)
{
	if (count == 0)
		return;

	validate(::pthread_mutex_lock(&self->mutex) == 0, "[PLATFORM][MACOS]: Failed to lock semaphore mutex.");
	self->count += count;
	if (count == 1)
		validate(::pthread_cond_signal(&self->condition_variable) == 0, "[PLATFORM][MACOS]: Failed to signal semaphore condition variable.");
	else
		validate(::pthread_cond_broadcast(&self->condition_variable) == 0, "[PLATFORM][MACOS]: Failed to broadcast semaphore condition variable.");
	validate(::pthread_mutex_unlock(&self->mutex) == 0, "[PLATFORM][MACOS]: Failed to unlock semaphore mutex.");
}

// TODO: Return early with error message if failed to create objects.
Platform_Window
platform_window_init(Platform_Window_Desc desc)
{
	validate(desc.width > 0 && desc.height > 0 && desc.title != nullptr, "[PLATFORM][MACOS]: Window description requires non-zero dimensions and a title.");
	Platform_Window_Context *ctx = memory::allocate_zeroed<Platform_Window_Context>();

	@autoreleasepool
	{
		NSRect rect = NSMakeRect(0, 0, desc.width, desc.height);
		NSWindow *window = [[NSWindow alloc] initWithContentRect:rect
							styleMask:NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable
							backing:NSBackingStoreBuffered
							defer:NO];
		[window makeKeyAndOrderFront:window];
		validate(window, "[PLATFORM][MACOS]: Failed to create window.");
		ctx->window = window;

		Content_View *content_view = [[Content_View alloc] init:ctx];
		validate(content_view, "[PLATFORM][MACOS]: Failed to create content view.");
		[content_view setWantsLayer:YES];

		Window_Delegate *window_delegate = [[Window_Delegate alloc] init:ctx];
		validate(window_delegate, "[PLATFORM][MACOS]: Failed to create window delegate.");

		[window setLevel:NSNormalWindowLevel];
		[window setContentView:content_view];
		[window makeFirstResponder:content_view];
		[window setTitle:@(desc.title)];
		[window setDelegate:window_delegate];
		[window setAcceptsMouseMovedEvents:YES];
		[window setRestorable:NO];

		[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
		[NSApp activateIgnoringOtherApps:YES];

		ctx->content_view    = content_view;
		ctx->window_delegate = window_delegate;
	}

	Platform_Window self {
		.ctx = ctx,
		.width  = desc.width,
		.height = desc.height,
		.metrics = _platform_macos_window_metrics(ctx, desc.width, desc.height),
		.input  = {},
		.focused = true,
		.started = true,
		.surface_valid = true,
		.surface_changed = true
	};
	self.input.text_input_events = array_init<Platform_Text_Input_Event>(memory::heap_allocator());
	return self;
}

void
platform_window_deinit(Platform_Window *self)
{
	Platform_Window_Context *ctx = self->ctx;

	@autoreleasepool
	{
		[ctx->window orderOut:nil];
		[ctx->window setDelegate:nil];
		_platform_macos_window_keep_screen_on_set(ctx, false);
		[ctx->content_view release];
		[ctx->window close];
		[ctx->window_delegate release];
		[NSApp setDelegate:nil];
	}

	if (ctx->text_input_text.capacity > 0)
		string_deinit(ctx->text_input_text);
	memory::deallocate(ctx);
	self->ctx = nullptr;
	self->metrics = {};
	self->presentation = {};
	self->close_requested = true;
	self->started = false;
	self->surface_valid = false;
	_platform_macos_text_input_events_reset(self->input);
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
	_platform_macos_text_input_events_reset(self->input);

	@autoreleasepool
	{
		ctx->input = &self->input;
		DEFER(ctx->input = nullptr;);
		while (NSEvent *event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:YES])
		{
			switch (event.type)
			{
				case NSLeftMouseDown:
				case NSRightMouseDown:
				case NSOtherMouseDown:
				{
					PLATFORM_KEY key = _platform_key_from_button_number(event.buttonNumber);
					if (key != PLATFORM_KEY_COUNT)
					{
						self->input.keys[key].pressed = true;
						self->input.keys[key].down    = true;
						self->input.keys[key].press_count++;
					}
					break;
				}
				case NSLeftMouseUp:
				case NSRightMouseUp:
				case NSOtherMouseUp:
				{
					PLATFORM_KEY key = _platform_key_from_button_number(event.buttonNumber);
					if (key != PLATFORM_KEY_COUNT)
					{
						self->input.keys[key].released = true;
						self->input.keys[key].down     = false;
						self->input.keys[key].release_count++;
					}
					break;
				}
				case NSScrollWheel:
				{
					self->input.mouse_wheel += (event.scrollingDeltaY >= 0.0f) ? 1.0f : -1.0f;
					break;
				}
				case NSKeyDown:
				{
					PLATFORM_KEY key = _platform_key_from_key_code(event.keyCode);
					if (key != PLATFORM_KEY_COUNT)
					{
						self->input.keys[key].pressed  = true;
						self->input.keys[key].down     = true;
						self->input.keys[key].press_count++;
					}
					break;
				}
				case NSKeyUp:
				{
					PLATFORM_KEY key = _platform_key_from_key_code(event.keyCode);
					if (key != PLATFORM_KEY_COUNT)
					{
						self->input.keys[key].released = true;
						self->input.keys[key].down     = false;
						self->input.keys[key].release_count++;
					}
					break;
				}
				default:
				{
					break;
				}
			}

			[NSApp sendEvent:event];
		}

		// NOTE: Window size.
		NSSize window_size = ctx->content_view.frame.size;
		U32 width = (U32)window_size.width;
		U32 height = (U32)window_size.height;
		if (self->width != width || self->height != height)
		{
			self->width = width;
			self->height = height;
			surface_changed = true;
		}
		self->metrics = _platform_macos_window_metrics(ctx, self->width, self->height);

		// NOTE: Mouse movement.
		NSPoint mouse_position = [ctx->content_view convertPoint:[ctx->window convertScreenToBase:[NSEvent mouseLocation]] fromView:nil];
		self->input.mouse_dx = mouse_position.x - self->input.mouse_x;
		self->input.mouse_dy = mouse_position.y - self->input.mouse_y;
		self->input.mouse_x  = mouse_position.x;
		self->input.mouse_y  = mouse_position.y;

		self->focused = [ctx->window isKeyWindow];
	}

	self->close_requested = ctx->should_quit;
	self->paused = false;
	self->surface_valid = !self->close_requested && self->width > 0 && self->height > 0;
	self->surface_changed = surface_changed;
	return !self->close_requested;
}

Platform_Window_Native_Handles
platform_window_get_native_handles(Platform_Window *self)
{
	Platform_Window_Context *ctx = self->ctx;
	return Platform_Window_Native_Handles {
		.window = ctx->window,
		.context = ctx->content_view
	};
}

void
platform_window_set_title(Platform_Window *self, const char *title)
{
	Platform_Window_Context *ctx = self->ctx;

	[ctx->window setTitle:@(title)];
}

void
platform_window_close(Platform_Window *self)
{
	Platform_Window_Context *ctx = self->ctx;

	self->close_requested = true;
	self->surface_valid = false;
	[ctx->window performClose:ctx->window];
}

void
platform_window_presentation_set(Platform_Window &window, const Platform_Window_Presentation_Desc &desc)
{
	Platform_Window_Context *ctx = window.ctx;
	bool fullscreen = (desc.flags & (PLATFORM_WINDOW_PRESENTATION_FLAG_FULLSCREEN | PLATFORM_WINDOW_PRESENTATION_FLAG_IMMERSIVE)) != 0;
	_platform_macos_window_fullscreen_set(ctx, fullscreen);
	_platform_macos_window_edge_to_edge_set(ctx, (desc.flags & PLATFORM_WINDOW_PRESENTATION_FLAG_EDGE_TO_EDGE) != 0);
	_platform_macos_window_keep_screen_on_set(ctx, (desc.flags & PLATFORM_WINDOW_PRESENTATION_FLAG_KEEP_SCREEN_ON) != 0);
	window.presentation = desc;
	window.surface_changed = true;
}

void
platform_window_text_input_set(Platform_Window &window, const Platform_Text_Input_Desc &desc)
{
	Platform_Window_Context *ctx = window.ctx;
	Platform_Text_Input_Desc text_input_desc = desc;
	window.text_input = text_input_desc;
	window.text_input.text = {};
	if (ctx->text_input_text.capacity > 0)
		string_deinit(ctx->text_input_text);
	ctx->text_input = text_input_desc;
	ctx->text_input.text = {};
	ctx->text_input_text = text_input_desc.enabled && text_input_desc.text.count > 0 ? string_copy(text_input_desc.text) : String {};
	if (text_input_desc.enabled)
		[ctx->window makeFirstResponder:ctx->content_view];
}

void
platform_set_current_directory()
{
	char module_path_relative[PATH_MAX + 1];
	U32 module_path_relative_size = sizeof(module_path_relative);
	::memset(module_path_relative, 0, module_path_relative_size);

	char module_path_absolute[PATH_MAX + 1];
	::memset(module_path_absolute, 0, sizeof(module_path_absolute));

	[[maybe_unused]] I64 module_path_relative_length = ::_NSGetExecutablePath(module_path_relative, &module_path_relative_size);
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
	if (_platform_macos_path_stat(path, &file_stat))
		return file_stat.st_size;
	return 0;
}

inline static Platform_File_Handle
_platform_macos_file_handle_from_fd(I32 fd)
{
	return (Platform_File_Handle)(intptr_t)(fd + 1);
}

inline static I32
_platform_macos_file_handle_to_fd(Platform_File_Handle handle)
{
	return (I32)((intptr_t)handle - 1);
}

Platform_File_Handle
platform_file_open(String_View path, Platform_File_Mode mode)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_macos_path_string(path);
	if (path_string.data == nullptr)
		return PLATFORM_FILE_HANDLE_INVALID;

	I32 flags = 0;
	switch (mode)
	{
		case PLATFORM_FILE_MODE_READ:       flags = O_RDONLY;                      break;
		case PLATFORM_FILE_MODE_WRITE:      flags = O_WRONLY | O_CREAT | O_TRUNC;  break;
		case PLATFORM_FILE_MODE_READ_WRITE: flags = O_RDWR   | O_CREAT;            break;
		case PLATFORM_FILE_MODE_APPEND:     flags = O_WRONLY | O_CREAT | O_APPEND; break;
	}

	I32 fd = -1;
	if (mode == PLATFORM_FILE_MODE_READ)
		fd = ::open(path_string.data, flags);
	else
		fd = ::open(path_string.data, flags, S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH);
	return fd == -1 ? PLATFORM_FILE_HANDLE_INVALID : _platform_macos_file_handle_from_fd(fd);
}

void
platform_file_close(Platform_File_Handle handle)
{
	validate(!handle || ::close(_platform_macos_file_handle_to_fd(handle)) == 0, "[PLATFORM][MACOS]: Failed to close file handle.");
}

U64
platform_file_read(Platform_File_Handle handle, void *data, U64 size)
{
	I64 bytes_read = _platform_macos_file_read(_platform_macos_file_handle_to_fd(handle), data, size);
	return bytes_read < 0 ? 0 : (U64)bytes_read;
}

U64
platform_file_write(Platform_File_Handle handle, const void *data, U64 size)
{
	I64 bytes_written = _platform_macos_file_write(_platform_macos_file_handle_to_fd(handle), data, size);
	return bytes_written < 0 ? 0 : (U64)bytes_written;
}

bool
platform_file_seek(Platform_File_Handle handle, I64 offset, Platform_File_Seek_Origin origin)
{
	I32 whence = SEEK_SET;
	switch (origin)
	{
		case PLATFORM_FILE_SEEK_ORIGIN_BEGIN:   whence = SEEK_SET; break;
		case PLATFORM_FILE_SEEK_ORIGIN_CURRENT: whence = SEEK_CUR; break;
		case PLATFORM_FILE_SEEK_ORIGIN_END:     whence = SEEK_END; break;
	}
	return ::lseek(_platform_macos_file_handle_to_fd(handle), (off_t)offset, whence) != (off_t)-1;
}

U64
platform_file_tell(Platform_File_Handle handle)
{
	off_t offset = ::lseek(_platform_macos_file_handle_to_fd(handle), 0, SEEK_CUR);
	return offset == (off_t)-1 ? 0 : (U64)offset;
}

U64
platform_file_size(Platform_File_Handle handle)
{
	struct stat st = {};
	if (::fstat(_platform_macos_file_handle_to_fd(handle), &st) != 0 || !S_ISREG(st.st_mode))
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
	sigemptyset(&blocked);
	sigaddset(&blocked, SIGPIPE);
	sigset_t previous;
	if (::pthread_sigmask(SIG_BLOCK, &blocked, &previous) != 0)
		return U64_MAX;

	DEFER(validate(::pthread_sigmask(SIG_SETMASK, &previous, nullptr) == 0));

	sigset_t pending;
	validate(::sigpending(&pending) == 0);
	bool had_sigpipe = sigismember(&pending, SIGPIPE) == 1;
	I64 count;
	do
	{
		count = cancellation ? _platform_io_transfer(STDOUT_FILENO, (void *)data, size, true, cancellation) : ::write(STDOUT_FILENO, data, (size_t)u64_min(size, SSIZE_MAX));
	} while (count < 0 && errno == EINTR);

	if (count < 0 && errno == EPIPE && !had_sigpipe)
	{
		validate(::sigpending(&pending) == 0);
		if (sigismember(&pending, SIGPIPE) == 1)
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

	String from_string = _platform_macos_path_string(from);
	String to_string = _platform_macos_path_string(to);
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

	return _platform_macos_copy_file_data(src_file, dst_file);
}

bool
platform_path_replace_file(String_View source, String_View destination)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String source_string = _platform_macos_path_string(source);
	String destination_string = _platform_macos_path_string(destination);
	if (source_string.data == nullptr || destination_string.data == nullptr)
		return false;

	return ::rename(source_string.data, destination_string.data) == 0;
}

bool
platform_path_delete_file(String_View path)
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String path_string = _platform_macos_path_string(path);
	if (path_string.data == nullptr)
		return false;

	return ::unlink(path_string.data) == 0;
}

String
platform_file_dialog_open(Platform_Window &window, const char *filters, memory::Allocator *allocator)
{
	validate(window.ctx != nullptr && window.ctx->window != nil, "[PLATFORM][MACOS]: File dialog requires an initialized platform window.");
	@autoreleasepool
	{
		NSApplication *application = [NSApplication sharedApplication];
		[application setActivationPolicy:NSApplicationActivationPolicyAccessory];

		// TODO: Fix filters.
		NSOpenPanel *open_panel = [NSOpenPanel openPanel];
		open_panel.allowsMultipleSelection = false;
		open_panel.canChooseDirectories    = false;
		open_panel.canChooseFiles          = true;
		open_panel.allowedContentTypes     = [UTType typesWithTag:@(filters) tagClass:UTTagClassFilenameExtension conformingToType:nil];

		if ([open_panel runModal] == NSModalResponseOK)
		{
			NSURL *url = [[open_panel URLs] objectAtIndex:0];
			return string_from([url.path UTF8String], allocator);
		}
	}

	return string_init(allocator);
}

bool
platform_file_dialog_save(Platform_Window &window, const String &suggested_name, View<const U8> data, const char *filters)
{
	validate(window.ctx != nullptr && window.ctx->window != nil, "[PLATFORM][MACOS]: File save dialog requires an initialized platform window.");
	validate(data.data != nullptr || data.count == 0, "[PLATFORM][MACOS]: File save data is invalid.");

	@autoreleasepool
	{
		NSApplication *application = [NSApplication sharedApplication];
		[application setActivationPolicy:NSApplicationActivationPolicyAccessory];

		// TODO: Fix filters.
		NSSavePanel *save_panel = [NSSavePanel savePanel];
		save_panel.canCreateDirectories = true;
		save_panel.allowedContentTypes  = [UTType typesWithTag:@(filters) tagClass:UTTagClassFilenameExtension conformingToType:nil];
		if (suggested_name.count > 0)
		{
			NSString *suggested_name_string = [NSString stringWithUTF8String:suggested_name.data];
			if (suggested_name_string)
				save_panel.nameFieldStringValue = suggested_name_string;
		}

		if ([save_panel runModal] == NSModalResponseOK)
		{
			NSURL *url = [save_panel URL];
			String destination_path = string_literal([url.path UTF8String]);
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
	}

	return false;
}

String
platform_directory_dialog_open(Platform_Window &window, memory::Allocator *allocator)
{
	validate(window.ctx != nullptr && window.ctx->window != nil, "[PLATFORM][MACOS]: Directory dialog requires an initialized platform window.");
	@autoreleasepool
	{
		NSApplication *application = [NSApplication sharedApplication];
		[application setActivationPolicy:NSApplicationActivationPolicyAccessory];

		NSOpenPanel *open_panel = [NSOpenPanel openPanel];
		open_panel.allowsMultipleSelection = false;
		open_panel.canChooseDirectories    = true;
		open_panel.canChooseFiles          = false;
		open_panel.canCreateDirectories    = true;

		if ([open_panel runModal] == NSModalResponseOK)
		{
			NSURL *url = [[open_panel URLs] objectAtIndex:0];
			return string_from([url.path UTF8String], allocator);
		}
	}

	return string_init(allocator);
}

inline static NSString *
_platform_macos_clipboard_type_from_media_type(const String &media_type)
{
	if (media_type == PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8 || media_type == "text/plain")
		return NSPasteboardTypeString;
	if (media_type == PLATFORM_CLIPBOARD_MEDIA_TYPE_IMAGE_PNG)
		return @"public.png";
	return [NSString stringWithUTF8String:(media_type.data ? media_type.data : "")];
}

inline static String
_platform_macos_clipboard_media_type_from_type(NSString *type, memory::Allocator *allocator)
{
	if ([type isEqualToString:NSPasteboardTypeString])
		return string_from(PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8, allocator);
	if ([type isEqualToString:@"public.png"])
		return string_from(PLATFORM_CLIPBOARD_MEDIA_TYPE_IMAGE_PNG, allocator);
	if ([type isEqualToString:@"public.tiff"])
		return string_from("image/tiff", allocator);
	return string_from([type UTF8String], allocator);
}

Array<String>
platform_window_clipboard_query_media_types(Platform_Window &, memory::Allocator *allocator)
{
	Array<String> media_types = array_init<String>(allocator);
	@autoreleasepool
	{
		NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
		for (NSString *type in [pasteboard types])
			array_push(media_types, _platform_macos_clipboard_media_type_from_type(type, allocator));
	}
	return media_types;
}

bool
platform_window_clipboard_item_read(Platform_Window &, const String &media_type, Array<U8> &data)
{
	validate(data.allocator != nullptr, "[PLATFORM][MACOS]: Clipboard read requires initialized output data.");
	array_clear(data);

	@autoreleasepool
	{
		NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
		NSString *type = _platform_macos_clipboard_type_from_media_type(media_type);
		if (type == nil)
			return false;

		if (media_type == PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8 || media_type == "text/plain")
		{
			NSString *text = [pasteboard stringForType:type];
			if (text == nil)
				return false;

			const char *text_data = [text UTF8String];
			if (text_data == nullptr)
				return false;
			array_resize(data, ::strlen(text_data));
			if (data.count > 0)
				::memcpy(data.data, text_data, data.count);
			return true;
		}

		NSData *clipboard_data = [pasteboard dataForType:type];
		if (clipboard_data == nil)
			return false;

		array_resize(data, [clipboard_data length]);
		if (data.count > 0)
			::memcpy(data.data, [clipboard_data bytes], data.count);
	}

	return true;
}

bool
platform_window_clipboard_item_write(Platform_Window &, const Platform_Clipboard_Item_Desc *items, U32 item_count)
{
	if (items == nullptr || item_count == 0)
		return false;
	for (U32 i = 0; i < item_count; ++i)
		if (items[i].media_type.count == 0 || (items[i].data.count > 0 && items[i].data.data == nullptr))
			return false;

	@autoreleasepool
	{
		NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
		for (U32 i = 0; i < item_count; ++i)
			if (_platform_macos_clipboard_type_from_media_type(items[i].media_type) == nil)
				return false;
		[pasteboard clearContents];

		for (U32 i = 0; i < item_count; ++i)
		{
			NSString *type = _platform_macos_clipboard_type_from_media_type(items[i].media_type);
			if (type == nil)
				return false;

			if (items[i].media_type == PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8 || items[i].media_type == "text/plain")
			{
				NSString *text = [[NSString alloc] initWithBytes:items[i].data.data length:items[i].data.count encoding:NSUTF8StringEncoding];
				if (text == nil)
					return false;
				DEFER([text release];);

				if (![pasteboard setString:text forType:NSPasteboardTypeString])
					return false;
			}
			else
			{
				NSData *data = [NSData dataWithBytes:items[i].data.data length:items[i].data.count];
				if (![pasteboard setData:data forType:type])
					return false;
			}
		}
	}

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