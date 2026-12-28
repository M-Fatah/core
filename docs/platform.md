# Platform

**Header:** `core/platform/platform.h`

Cross-platform file I/O, path utilities, native dialogs, windows, and low-level platform primitives. Implementations are provided for Windows, Linux, macOS, iOS, and Android.

---

## Platform Support

| Platform | Status | Backend |
|---|---|---|
| Windows | Supported | `platform_win32.cpp` |
| Linux | Supported | `platform_linux.cpp` |
| macOS | Supported | `platform_macos.mm` |
| iOS | Supported | `platform_ios.mm` |
| Android | Supported | `platform_android.cpp` |

A platform is supported only when its backend builds, links, and passes its platform validation.

---

## Standard Input and Output

`platform_stdin_read(void *data, U64 size, Platform_IO_Cancellation *cancellation = nullptr)` and `platform_stdout_write(const void *data, U64 size, Platform_IO_Cancellation *cancellation = nullptr)` transfer raw bytes through the process's standard streams. They use the existing OS handles without taking ownership or changing text/binary modes. Use blocking pipes or files and do not mix these operations with buffered C stdio on the same stream. Console input retains its platform terminal behavior.

Both return a `U64`: the transferred byte count, or `U64_MAX` on failure. Null data or a zero size returns zero without touching the stream. With a valid buffer and nonzero size, a read returns zero at EOF, and a write either makes progress or returns `U64_MAX`. Check for this sentinel before using the byte count. Callers must handle short transfers; retry the remaining output bytes after a successful short write. Stop on failure, since some earlier output may already have been delivered.

A read returns available pipe data without waiting to fill the supplied buffer. Calls retry interrupted POSIX system calls. A closed output pipe returns failure without changing the process-wide SIGPIPE handler; the POSIX implementation temporarily masks SIGPIPE on the calling thread, preserves pre-existing pending SIGPIPE, and restores the thread's mask. Output is not buffered by Core and needs no flush. Serialization between writers remains the caller's responsibility.

Create an optional cancellation token with `platform_io_cancellation_init()`. Another thread can call `platform_io_cancel(token)` to interrupt a pending transfer; cancellation is sticky, and later nonempty transfers using that token fail with `U64_MAX`. An operation racing cancellation may finish successfully first. Null-buffer and zero-size calls remain no-ops. The token owns its cancellation resources, not the standard-stream handle. Use one active operation per token, wait for all users to finish, and then call `platform_io_cancellation_deinit(token)`. Repeated cancellation is allowed; tokens are not reset or reused for a new session.

Cancellation requires exclusive use of that standard stream for the duration of the transfer, including through duplicated descriptors or buffered I/O. POSIX temporarily enables nonblocking mode, waits for either stream readiness or a cancellation pipe, and restores the original flags. Windows cancels the registered synchronous operation and waits for it to finish; it retries cancellation across the race between registering the thread and entering the OS call. Pipe reads/writes are interruptible. Cancellation of regular-file/device operations still depends on the operating system; do not assume a hard real-time deadline for those devices. Cancellation can follow a partial write, so failure does not imply that no bytes reached the consumer.

The `platform_stream_supports_color(void *stream)` query takes a borrowed C output stream (`FILE *`), such as `stdout` or `stderr`, and reports whether it can display ANSI colors. Redirected files and pipes return false. Windows checks the console's virtual terminal processing mode. On POSIX, the stream must be a terminal and `TERM` must differ from `dumb` when set.

## Processes

On Windows, Linux and macOS, `platform_process_run` and `platform_process_run_capture` run a program without a shell and wait for it to finish. Pass each argument separately, omitting the program name. Both inherit the working directory and environment. Use `platform_process_run` to inherit the standard streams. On Windows, this passes only the standard handles to the child and connects missing streams to `NUL`.

```cpp
const String_View arguments[] = {view_from("--version")};
Platform_Process_Result result = platform_process_run_capture(view_from("git"), view_from(arguments));
DEFER(string_deinit(result.output));
```

`platform_process_run_capture` disconnects standard input and captures standard output and standard error together in `result.output`. The final allocator argument defaults to `memory::heap_allocator()`. The string contains the bytes received, including any trailing newlines, even if the program failed. The caller owns it and must release it or reset its arena after use.

Check `result.error` for a platform error and `result.signal` for termination by a POSIX signal. When both are zero, `result.exit_code` is the program's exit status.

## File I/O

```cpp
#include <core/platform/platform.h>

// Read entire file into a String
String contents = platform_path_read_file("data/config.json");
DEFER(string_deinit(contents));

// With explicit allocator
String shader = platform_path_read_file("shader.glsl", memory::temp_allocator());

// Read into caller-owned memory through a file handle
Memory_Block block = memory::allocate(file_size, alignof(U8));
DEFER(memory::deallocate(block));

Platform_File_Handle file = platform_file_open("data.bin", PLATFORM_FILE_MODE_READ);
U64 bytes_read = 0;
if (file != PLATFORM_FILE_HANDLE_INVALID)
{
    DEFER(platform_file_close(file));
    bytes_read = platform_file_read(file, block.data, block.size);
}
U64 bytes_written = platform_path_write_file("copy.bin", block);
```

`platform_path_read_file` owns its returned `String` through the requested allocator and preserves binary bytes, including embedded nulls. For regular files it retries short reads and returns an empty string if it cannot read the full size reported by the open file. `platform_path_write_file` creates or truncates its destination. Both `platform_path_write_file` and `platform_file_write` retry short writes and return the total number of bytes written. Compare the result with the requested size to detect an incomplete write. Handle-based reads and writes operate on caller-owned memory. `platform_file_size(handle)` returns the size of an open regular file in bytes, including zero for an empty file. It returns `U64_MAX` for an invalid handle, a non-regular file, or a failed query.

`platform_path_delete_directory(path, recursive = false)` removes an empty filesystem directory. Pass `true` to remove its contents and then the directory. Recursive deletion removes symbolic links and Windows reparse points without traversing their targets. The caller must own the tree and prevent concurrent changes while it is being removed. The function returns `false` for a missing path or an OS failure; recursive failure may leave a partially removed tree. Paths may be borrowed `String_View` ranges without a terminator. Empty paths and embedded nulls are rejected. This operation accepts native filesystem paths, not iOS document tokens or Android content URIs.

On iOS, normal file I/O is subject to the application sandbox. Use paths under the app-data, cache, or temporary directories for writable files. Bundled resources remain separate and must be read through `platform_resource_read`.

---

## Virtual Memory

Platform exposes page-based virtual-memory primitives. Memory policies, such as the arena allocator, consume these primitives from the platform API.

```cpp
U64 page_size = platform_virtual_memory_get_page_size();
Memory_Block block = platform_virtual_memory_reserve(page_size);

platform_virtual_memory_commit(block);
platform_virtual_memory_decommit(block);
platform_virtual_memory_release(block);
```

iOS virtual-memory reservations are committed as read/write, non-executable memory and do not require JIT entitlements.

---

## Secure Random

`platform_cryptography_random_bytes` fills a caller-owned memory block with cryptographically secure bytes from the operating system. It returns `true` only when the entire block was filled. Empty blocks succeed.

```cpp
U8 bytes[32];
bool generated = platform_cryptography_random_bytes(Memory_Block{bytes, sizeof(bytes)});
```

UUID version 4 generation uses this platform primitive.

---

## Threads

```cpp
Platform_Thread *thread = platform_thread_init(Platform_Thread_Desc {
	.function = audio_thread_entry,
	.data = audio_state,
	.name = "Audio"
});

platform_thread_join(thread);
platform_thread_deinit(thread);

platform_thread_set_current_name("Main");
platform_thread_sleep(16);
```

`Platform_Thread_Desc::name` is optional. Core copies the name during `platform_thread_init`, so the descriptor string does not need to outlive the call. Thread names are for debuggers, profilers, and platform tools; they do not affect scheduling.

`Platform_Thread_Desc::stack_size` reserves a thread stack of that many bytes; `0` keeps the platform default. Use a page-size multiple that satisfies the platform minimum. Set this explicitly for tasks whose stack requirements exceed the OS default.

Platform thread-name APIs have native length limits, especially on POSIX platforms. Passing a name rejected by the OS fails validation.

`Platform_Recursive_Mutex` serializes threads while allowing its owning thread to acquire it again, including from callbacks. Create it with `platform_recursive_mutex_init`, pair each `platform_recursive_mutex_lock` with `platform_recursive_mutex_unlock`, and release it with `platform_recursive_mutex_deinit` after all users finish. Other threads can acquire it only after the owner has unlocked every acquisition. Condition variables continue to use `Platform_Mutex`.

`platform_condition_variable_wait(condition, mutex, milliseconds)` provides a timed wait alongside the existing indefinite overload. It releases the locked mutex while waiting and reacquires it before returning. `false` means the timeout elapsed; `true` means it woke, possibly spuriously. Always recheck the protected predicate. The timeout uses a monotonic clock or the platform's relative wait API. Timeout accuracy follows the operating system's timer resolution. A zero timeout checks without waiting. Repeated relative waits do not provide a single overall deadline.

---

## Callstacks

Platform exposes callstack capture and resolve primitives. It does not log callstacks directly; callers decide how to format or report resolved frames.

```cpp
void *callstack[32] = {};
U32 frame_count = platform_callstack_capture(callstack, count_of(callstack));

Platform_Callstack_Frame frames[32] = {};
platform_callstack_resolve(callstack, frames, frame_count);
```

`Platform_Callstack_Frame` always carries the captured address. Symbol, file, and line fields are filled when the current platform and symbol data can resolve them.

---

## Path Utilities

Paths passed as `String_View` use exactly the supplied bytes. The view can end inside a larger buffer. File operations reject embedded nulls and provide a terminator to the operating system. The `String` and C string overloads forward to the `String_View` implementation for each platform.

```cpp
bool valid = platform_path_is_valid("assets/textures");
bool is_file = platform_path_is_file("assets/albedo.png");
bool is_dir  = platform_path_is_directory("assets/");
U64 file_size = platform_path_get_file_size("assets/albedo.png");

String executable = platform_path_get_executable_path();
String module = platform_path_get_current_module_path();
String cwd = platform_path_get_current_working_directory();
String temp = platform_path_get_temp_directory();
String app_data = platform_path_get_app_data_directory();
String cache = platform_path_get_cache_directory();
```

All functions accept both `String` and `const char *`.

`platform_path_is_absolute` checks filesystem path syntax without allocating, accessing the filesystem, or requiring the path to exist. Windows accepts drive-letter paths with a root separator and UNC/device paths; `C:folder` and a single leading separator remain relative to process drive state. POSIX platforms require a leading `/`. Empty paths and opaque Android/iOS document identifiers return false. This query does not validate the rest of the path.

`platform_path_is_relative` checks whether a nonempty filesystem path can be interpreted relative to a supplied directory on any host. A leading slash or backslash, an ASCII drive prefix such as `C:`, or an embedded NUL makes the result false. `.` and `..` components are allowed. The `String_View` overload uses the supplied byte count and accepts unterminated input.

`platform_path_normalize` cleans filesystem path text without accessing the filesystem, making it absolute, or resolving symbolic links. It removes repeated separators and `.` components, and collapses `..` against preceding ordinary components. Relative paths retain unmatched leading `..`; rooted paths do not climb above their root. Empty or cancelled relative paths become `.`. An existing trailing separator is retained: `./local//` becomes `local/`, while `./local` becomes `local`. The `String_View` overload accepts unterminated input; the result is a caller-owned, null-terminated `String` allocated with the supplied allocator.

On Windows, ordinary paths use `/` in the result, with drive prefixes and UNC server/share roots preserved; device paths beginning with `\\?\` or `\\.\` are copied unchanged because their namespace syntax must remain literal. On POSIX, only `/` separates components, backslashes remain filename characters, and exactly two leading slashes are preserved. This API accepts filesystem paths, not opaque document tokens or URIs. Lexical `..` cleanup can differ from filesystem resolution through symlinks; it does not establish filesystem identity.

`platform_path_get_absolute` also accepts paths that do not exist yet. On POSIX, it resolves existing components through `realpath`, removes repeated separators and `.` components, and collapses `..` without moving above the filesystem root. An existing symlink ancestor is resolved before processing following components. Missing or inaccessible components remain lexical; this is path normalization, not a check that the result exists or is accessible. Opaque Android content URIs and iOS document tokens retain their provider identity.

`platform_path_get_directory` extracts the directory portion of a filesystem path even when the file or its parent directories do not exist yet. Existing directories are returned directly. Paths without a directory component use `.`, or their drive prefix on Windows. Root separators are preserved. This supports resolving sibling paths for new files before they are saved.

`platform_path_get_app_data_directory` returns the platform's persistent app-data base directory with a trailing slash. `platform_path_get_cache_directory` returns the platform's cache-data base directory with a trailing slash. On desktop platforms these are user-level base directories, so apps should create their own product subdirectory inside them. On Android they are the package-private files and cache directories. On iOS they are the app's sandboxed `Library/Application Support` and `Library/Caches` directories; the temporary-directory API returns the sandboxed `tmp` directory.

Path mutation APIs return the resulting path. Provider-backed results remain opaque: Android can return a new `content://` URI, while iOS returns a new `core-document://` token after create, rename, or move.

On iOS, ordinary path APIs operate on filesystem paths accessible through the application sandbox and on opaque document tokens granted by a system picker. Token predicates, size and name queries, file copy/deletion, creation, rename, move, and directory listing are coordinated through the document provider. A token directory is its own directory result; a file token returns a parent token only when the provider grant also authorizes that parent. Token directory listings return child tokens that can be passed directly to every supported Core file/path API. Process working-directory APIs accept filesystem paths only. Bundle resources remain separate; use `platform_resource_read` and `platform_resource_list_files` for them.

```cpp
String file = platform_path_create_file(directory, "scene.scene", memory::temp_allocator());
String folder = platform_path_create_directory(directory, "Textures", memory::temp_allocator());
String renamed = platform_path_rename(file, "level.scene", memory::temp_allocator());
String moved = platform_path_move(renamed, folder, memory::temp_allocator());
bool copied = platform_path_copy_file(moved, "level_backup.scene");
bool deleted = platform_path_delete_file("level_backup.scene");

Array<String> pngs = platform_path_list_files_recursive(folder, "png", {}, memory::temp_allocator());
```

`platform_path_list_files_recursive` accepts an optional third argument, `View<const String_View> excluded_directories`, followed by the result allocator. Each name excludes matching child directories and their descendants before traversal, at any depth. The starting directory is always visited. Names match whole directory components, ignoring ASCII case on Windows and matching case on other platforms, including document providers. The borrowed names need not be null-terminated and remain valid for the call. An empty view preserves ordinary recursive listing.

`platform_path_create_file` and `platform_path_create_directory` create a child inside the supplied directory. `platform_path_rename` keeps the item in its current directory and changes only its name. Directory paths can end with a separator. `platform_path_move` moves the item into the supplied destination directory and keeps the current name. File copy replaces an existing destination. File deletion does not delete directories.

When a move crosses filesystems on Linux, macOS, Android or iOS, Core copies a regular file to a temporary file in the destination directory. It replaces the destination only after the copy completes and the file closes successfully. If removing the source then fails, the move returns an empty string and both copies remain. Document providers handle their own moves.

Ordinary files use `PLATFORM_FILE_PERMISSION_DEFAULT`. Pass `PLATFORM_FILE_PERMISSION_EXECUTE` before the allocator to request execute permission when creating a new file.

```cpp
String file = platform_path_create_file(directory, "tool", PLATFORM_FILE_PERMISSION_EXECUTE, memory::temp_allocator());
```

On Linux, macOS and Android, Core requests `0666` for ordinary files and `0777` for executable files. On iOS, Core requests owner-only `0600` or `0700`. The filesystem applies the creation mask and access rules. On Windows, both calls inherit the directory's normal access controls. Android content URIs and iOS document tokens do not support executable creation. The call returns an empty string for those requests.

`platform_path_replace_file(source, destination)` moves a file to a new or existing path on the same filesystem in a single rename. A failed rename leaves the previous destination intact. Both arguments must be filesystem paths. Android content URIs and iOS document tokens are unsupported.

---

## Resources

Resources are separate from normal filesystem APIs. On Windows, Linux, and macOS, resource reads use the filesystem path directly. On Android, resource reads use APK assets through Core's internal NativeActivity context. On iOS, resource paths are relative to the read-only resource directory of the main application bundle.

```cpp
String shader = platform_resource_read("shaders/basic.vert", memory::temp_allocator());
Array<String> textures = platform_resource_list_files("textures", "png", memory::temp_allocator());
```

`platform_resource_list_files` returns file names relative to the requested directory and does not include subdirectories. iOS resource paths must be relative and cannot escape the application bundle. `platform_path_read_file` does not fall back to Android APK assets or iOS bundle resources.

---

## Environment

```cpp
String path = platform_environment_variable_get("PATH");
```

Missing environment variables return an empty `String`.

---

## Hot Reload

`platform_api_init`, `platform_api_load`, and `platform_api_deinit` provide runtime native-code hot reload on platforms that permit it. iOS does not permit Core's copy-and-load dylib workflow because application executable code must remain signed and self-contained. On iOS, initialization and loading fail validation in debug builds and return an empty API or `nullptr` in release builds; deinitialization remains safe.

---

## iOS

The root build provides an iOS-only `unittest_ios_host` application bundle and a `unittest` XCTest bundle. The host owns the `UIApplicationMain` entrypoint, configures `UIWindowScene` instances and their empty `UIWindow`, and packages a known resource into its main bundle. The XCTest bundle is the only binary in the process that links Core: it initializes a `Platform_Window`, binds it to the host window, runs the Core and iOS integration tests, and deinitializes it after the suite. The CI workflow runs this scheme against an available iPhone simulator in Debug and Release.

```bash
cmake -S . -B build-ios -G Xcode \
  -DCMAKE_SYSTEM_NAME=iOS \
  -DCMAKE_OSX_SYSROOT=iphonesimulator \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
  -DCORE_BUILD_STATIC=ON \
  -DCORE_BUILD_UNITTEST=ON

cmake --build build-ios --target unittest --config Debug
```

iOS requires iOS 13.0 or newer for the scene lifecycle and `CORE_BUILD_STATIC=ON`; the Core target validates explicitly configured deployment targets and the static-library requirement beside library creation. Select the generated `unittest_ios_host` scheme and an iOS Simulator destination in Xcode to run the bundle. A device build uses `-DCMAKE_OSX_SYSROOT=iphoneos` and requires the host application and test bundle to be signed through the consuming Xcode project.

In an application, each `UIWindowSceneDelegate` owns one `Platform_Window`. The delegate creates the Core window with the generic `platform_window_init`, creates an empty `UIWindow` for its scene, then binds both objects with `platform_window_native_connect` from `core/platform/platform.h`. Core installs and manages the root view controller and view so generic presentation and later input policy do not depend on host-specific overrides. A fresh iOS scene returns `PLATFORM_WINDOW_NATIVE_CONNECT_RESULT_CONNECTED`.

Core registers UIKit lifecycle and memory-warning observers during that handoff and reports active, inactive, foreground, background, disconnect, memory-pressure, and save-state transitions through `platform_window_poll`. The memory-pressure and save-state flags are transient and clear after one poll. UIKit retains ownership of the scene and window. The window retains Core's root view controller and view until Core removes them during scene disconnect or `platform_window_deinit`.

When `save_state_requested` is set, the application should serialize its own durable state to its sandbox before suspension. Core does not manufacture a generic state payload because it cannot know which application data is authoritative. A consuming scene delegate may additionally implement UIKit's `stateRestorationActivity(for:)` and restoration callbacks when per-scene `NSUserActivity` restoration is useful.

On iOS, connection, presentation updates, polling, and deinitialization run on the main thread because UIKit window state is main-thread state. Window dimensions, content rects, and safe-area insets use UIKit points. `metrics.density_scale` converts those values to device pixels, DPI uses the mobile logical 160-DPI baseline, and `surface_changed` reports changes to bounds, safe area, density, orientation, or surface validity.

`platform_window_get_native_handles` returns the connected `UIWindow *` as `window` and its root `UIView *` as `context`. Both are borrowed UIKit objects and must not be cached across scene disconnect, window deinitialization, or frames.

The consumer owns its rendering objects. A Metal consumer can attach its own layer to the borrowed view without adding rendering ownership to Core:

```objective-c++
Platform_Window_Native_Handles native = platform_window_get_native_handles(&window);
UIView *view = (UIView *)native.context;
CGRect bounds = [view bounds];
CGFloat scale = [[[view window] screen] scale];

CAMetalLayer *metal_layer = [[CAMetalLayer alloc] init];
[metal_layer setDevice:MTLCreateSystemDefaultDevice()];
[metal_layer setPixelFormat:MTLPixelFormatBGRA8Unorm];
[metal_layer setContentsScale:scale];
[metal_layer setFrame:bounds];
[metal_layer setDrawableSize:CGSizeMake(bounds.size.width * scale, bounds.size.height * scale)];
[[view layer] addSublayer:metal_layer];
```

Re-query the native handles after every `platform_window_poll`, update the owned layer's frame and drawable size when `surface_changed` is set, and stop requesting drawables while the application is paused or `surface_valid` is false. Remove and release the layer before the Core window disconnects or is deinitialized.

`platform_window_presentation_set` maps fullscreen to status-bar hiding, immersive mode to requested status-bar and Home-indicator hiding plus deferred system-edge gestures, and edge-to-edge mode to extended root-view layout. Keep-screen-on coordinates UIKit's application-wide idle timer across connected Core windows and restores its prior value after the final request is removed. Orientation policy is constrained by the app's `UISupportedInterfaceOrientations`; iOS 16 or newer receives an explicit scene-geometry request, while iOS 13 through 15 use UIKit's supported-orientation rotation path.

Core's root view enables UIKit multi-touch and reports up to `PLATFORM_TOUCH_MAX_COUNT` simultaneous contacts through `Platform_Window::input.touches`. Contact IDs remain stable until release, coordinates use Core's bottom-left origin in UIKit points, and `pressed`, `released`, `dx`, and `dy` describe all changes accumulated before the current `platform_window_poll`. A touch that begins and ends between polls reports both transitions in the same poll.

On iOS 13.4 or newer, the root view uses UIKit hover and scroll gesture recognizers for mouse and trackpad movement. Indirect pointer clicks update Core's left, middle, and right mouse-key states, while vertical scroll events accumulate in `Platform_Window::input.mouse_wheel`. Add `<key>UIApplicationSupportsIndirectInputEvents</key><true/>` to the app's `Info.plist` so iOS 13.4 through 16 report pointer clicks as `UITouchTypeIndirectPointer`; iOS 17 and newer default to this mode, but an explicit key keeps host behavior consistent across Core's supported deployment range.

On iOS 13.4 or newer, Core's root view also observes raw physical-keyboard press, release, and cancellation events. `Platform_Window::input.keys` uses UIKit HID usage codes for physical, location-oriented key state; repeated down callbacks keep a key down without adding another press transition. Keyboard-layout text and input-method composition are intentionally separate from this physical-key path.

iOS text entry uses a dedicated `UITextInput` responder owned by Core's root view. It converts the app-owned UTF-8 snapshot and byte ranges to UIKit's UTF-16 positions, exposes surrounding text to the active input method, reports marked text as composition events, and maps commit, deletion, selection, and Return-key actions back to `Platform_Text_Input_Event`. Disabling text input dismisses the software keyboard and restores the root view as the physical-key responder.

iOS document references use the versioned, self-contained `core-document://v1/<bookmark>` token format. The payload is canonical unpadded Base64URL bookmark data, so tokens require no process-global URL registry and can be persisted as ordinary strings. Tokens remain opaque to applications. File I/O and path operations resolve these tokens and coordinate access through the document provider. Whole-file and path operations release security access before returning; an open handle retains access until `platform_file_close`. The open-file and directory pickers produce the same token format. The save picker returns only completion status because it owns the complete export operation.

Before shipping an iOS app on physical devices, validate portrait and landscape safe areas, background/foreground restoration, touch and connected hardware input, multi-stage Unicode composition, clipboard privacy prompts, iCloud document access, stale bookmarks, and unavailable or offline document providers. Provider cancellation and failure must leave caller-owned data unchanged and release every security-scoped access.

The binding remains explicit and per scene. Core does not keep a global current-scene registry, `Platform_Window_Desc` does not contain UIKit context, and the scene delegate owns generic `platform_window_deinit` cleanup.

---

## Android

Android support is NDK-only. Core uses Android system APIs and does not depend on GameActivity, AndroidX, Jetpack, Gradle libraries, or `android_native_app_glue`.

Core is a library, not an APK packager. The app repo owns the raw `ANativeActivity_onCreate` entrypoint, app thread, manifest, package name, permissions, assets, signing, install, and launch steps. For Android framework features that cannot be reached from pure NDK APIs, Core generates a tiny `core.android.CoreNativeActivity` Java bridge in the build directory. The app repo compiles and packages that generated Java source with the APK.

Android uses the same host order as iOS: create a persistent `Platform_Window`, bind the native host, then start the app loop only for a fresh connection. The host mutex prevents Activity reconnection from racing window teardown:

```cpp
#include <core/platform/platform.h>
#include <core/validate.h>

#include <android/native_activity.h>
#include <pthread.h>

extern "C" void
app_main(Platform_Window *window);

inline static pthread_mutex_t _android_host_mutex = PTHREAD_MUTEX_INITIALIZER;
inline static Platform_Window _android_window = {};

inline static void *
_android_app_thread_main(void *data)
{
	Platform_Window *window = (Platform_Window *)data;
	app_main(window);

	validate(::pthread_mutex_lock(&_android_host_mutex) == 0, "[ANDROID]: Failed to lock host mutex.");
	platform_window_deinit(window);
	validate(::pthread_mutex_unlock(&_android_host_mutex) == 0, "[ANDROID]: Failed to unlock host mutex.");
	return nullptr;
}

extern "C" __attribute__((visibility("default"))) void
ANativeActivity_onCreate(ANativeActivity *activity, void *saved_state, size_t saved_state_size)
{
	(void)saved_state;
	(void)saved_state_size;

	validate(::pthread_mutex_lock(&_android_host_mutex) == 0, "[ANDROID]: Failed to lock host mutex.");
	bool initialized = _android_window.ctx == nullptr;
	if (initialized)
		_android_window = platform_window_init(Platform_Window_Desc {});

	if (_android_window.ctx == nullptr)
	{
		validate(::pthread_mutex_unlock(&_android_host_mutex) == 0, "[ANDROID]: Failed to unlock host mutex.");
		return;
	}

	PLATFORM_WINDOW_NATIVE_CONNECT_RESULT connect_result =
		platform_window_native_connect(&_android_window, activity, nullptr);
	validate(connect_result != PLATFORM_WINDOW_NATIVE_CONNECT_RESULT_FAILED, "[ANDROID]: Failed to connect NativeActivity.");
	if (connect_result == PLATFORM_WINDOW_NATIVE_CONNECT_RESULT_FAILED)
	{
		if (initialized)
			platform_window_deinit(&_android_window);
		validate(::pthread_mutex_unlock(&_android_host_mutex) == 0, "[ANDROID]: Failed to unlock host mutex.");
		return;
	}

	if (connect_result == PLATFORM_WINDOW_NATIVE_CONNECT_RESULT_RECONNECTED)
	{
		validate(::pthread_mutex_unlock(&_android_host_mutex) == 0, "[ANDROID]: Failed to unlock host mutex.");
		return;
	}

	pthread_t thread = {};
	I32 thread_result = ::pthread_create(&thread, nullptr, _android_app_thread_main, &_android_window);
	validate(thread_result == 0, "[ANDROID]: Failed to create app thread.");
	if (thread_result != 0)
		platform_window_deinit(&_android_window);
	else
		validate(::pthread_detach(thread) == 0, "[ANDROID]: Failed to detach app thread.");
	validate(::pthread_mutex_unlock(&_android_host_mutex) == 0, "[ANDROID]: Failed to unlock host mutex.");
}
```

The host owns the persistent window and deinitializes it after `app_main` returns. The app loop must return when `platform_window_poll` returns false. `PLATFORM_WINDOW_NATIVE_CONNECT_RESULT_RECONNECTED` means Android rebound a recreated Activity to the existing window and app thread, so the entrypoint must not start another thread.

Android passes saved-state bytes to `ANativeActivity_onCreate`, but Core does not consume them and the host does not forward them. The app owns durable state restoration through its own save files, project files, or app-specific serialization. `Platform_Window::save_state_requested` is a one-poll signal that Android requested state persistence; use it to flush app-owned state. Core recreates platform objects such as the Activity context, native window, input queue, asset manager, and Java bridge; app/game/editor state must be rebuilt by the client.

The app shared library links Core:

```cmake
set(CORE_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(CORE_BUILD_UNITTEST OFF CACHE BOOL "" FORCE)
set(CORE_INSTALL OFF CACHE BOOL "" FORCE)

add_subdirectory(path/to/core core)

add_library(my_android_app SHARED
    src/android_native_activity_entry.cpp
    src/app.cpp
)
target_link_libraries(my_android_app PRIVATE core)

get_target_property(CORE_ANDROID_JAVA_SOURCE_DIR core CORE_ANDROID_JAVA_SOURCE_DIR)
```

The app manifest declares Core's generated `NativeActivity` subclass and names the shared library without the `lib` prefix:

```xml
<manifest xmlns:android="http://schemas.android.com/apk/res/android"
    package="com.example.myapp">

    <uses-sdk android:minSdkVersion="26" />

    <application
        android:extractNativeLibs="true"
        android:hasCode="true"
        android:label="My App">
        <provider
            android:name="core.android.CoreClipboardProvider"
            android:authorities="com.example.myapp.core.clipboard"
            android:exported="true"
            android:grantUriPermissions="true" />
        <activity
            android:name="core.android.CoreNativeActivity"
            android:configChanges="colorMode|density|fontScale|keyboard|keyboardHidden|layoutDirection|locale|mcc|mnc|navigation|orientation|screenLayout|screenSize|smallestScreenSize|touchscreen|uiMode"
            android:exported="true"
            android:label="My App">
            <meta-data
                android:name="android.app.lib_name"
                android:value="my_android_app" />
            <intent-filter>
                <action android:name="android.intent.action.MAIN" />
                <category android:name="android.intent.category.LAUNCHER" />
            </intent-filter>
        </activity>
    </application>
</manifest>
```

`CoreNativeActivity` loads the app native library named by `android.app.lib_name` before its lifecycle callbacks call Core native bridge methods. Keep that metadata on the activity even if the app also has its own package, signing, and APK build flow.

The `configChanges` list is still recommended because it avoids avoidable Activity churn while Core owns the app loop. If Android recreates `core.android.CoreNativeActivity` for a configuration change, Core preserves the existing window context, rebinds the new Activity, reapplies window presentation policy, and returns `PLATFORM_WINDOW_NATIVE_CONNECT_RESULT_RECONNECTED`. If the Activity is finishing, the existing app loop must return through `platform_window_poll`; the host then deinitializes the window before another connection can start a new thread.

APK packaging belongs in the app repo. A CMake-only app can package with Android SDK tools (`aapt2`, `zipalign`, `apksigner`, `adb`), or the app can use Gradle. Either way, package `libmy_android_app.so` into `lib/<abi>/`, package Core resources into APK `assets/`, sign the APK, install it, then launch the manifest package.

When packaging without Gradle, compile the generated Java source directory reported by `CORE_ANDROID_JAVA_SOURCE_DIR` into `classes.dex` and package it into the APK. When using Gradle, add that directory to the app's Java source set. The clipboard provider authority must be `<runtime package name>.core.clipboard`; with Gradle, `android:authorities="${applicationId}.core.clipboard"` is usually the right manifest form.

```cpp
#include <core/platform/platform.h>

extern "C" void
app_main(Platform_Window *window)
{
	while (platform_window_poll(window))
	{
		if (window->paused || !window->surface_valid)
		{
			platform_thread_sleep(16);
			continue;
		}

		Platform_Window_Native_Handles native = platform_window_get_native_handles(window);

		if (!native.window)
			continue;

		if (window->surface_changed)
		{
			// Recreate renderer surface/swapchain here.
		}
	}
}
```

`Platform_Window_Desc` supplies the initial desktop window size and title. Android and iOS keep the same construction API but derive native size from their connected host objects. Android gets its displayed app title from the Activity manifest; iOS does not apply the descriptor title to its `UIWindow`.

`platform_window_get_native_handles` returns `ANativeWindow *` as `window` and `ANativeActivity *` as `context` on Android.
Returned handles are borrowed. On Android, Core keeps the returned `ANativeWindow *` valid until the next `platform_window_poll` or `platform_window_deinit`; do not cache it across frames.
`Platform_Window::surface_valid` reports whether a native render surface currently exists. `surface_changed` is true on the first poll after window creation and when the native surface, size, content rect, or display metrics change, then is refreshed by the next poll.
`Platform_Window::metrics` reports the current content rect, safe-area insets, density scale, DPI, and portrait/landscape orientation. Rects and insets are in Core window coordinates: origin at the bottom-left, with the same units as `Platform_Window::width` and `Platform_Window::height`. On Android, safe area and content rect come from NativeActivity's content-rect callback. On iOS, they come from the connected root view's bounds and safe-area insets. Desktop content rects cover the window client/content area unless the OS reports safe insets.
`platform_window_presentation_set` requests fullscreen, immersive, keep-screen-on, edge-to-edge, and orientation policy through a generic Core API:

```cpp
Platform_Window_Presentation_Desc presentation {
	.flags = PLATFORM_WINDOW_PRESENTATION_FLAG_FULLSCREEN |
	         PLATFORM_WINDOW_PRESENTATION_FLAG_IMMERSIVE |
	         PLATFORM_WINDOW_PRESENTATION_FLAG_KEEP_SCREEN_ON |
	         PLATFORM_WINDOW_PRESENTATION_FLAG_EDGE_TO_EDGE,
	.orientation_policy = PLATFORM_WINDOW_ORIENTATION_POLICY_SENSOR_LANDSCAPE
};

platform_window_presentation_set(window, presentation);
```

`Platform_Window::presentation` stores the requested state. `Platform_Window::metrics.safe_area` stores the observed area that should stay unobstructed by system UI. On Android, fullscreen, immersive, keep-screen-on, edge-to-edge/cutout behavior, and orientation policy are applied through Core's generated `CoreNativeActivity` bridge. On iOS, Core's root view controller applies the corresponding UIKit presentation preferences and scene orientation request. On desktop, fullscreen maps to the native fullscreen path, keep-screen-on maps to the platform display-inhibit API, and orientation policy is stored but has no OS window meaning.
`Platform_Window::started` tracks Android Activity start/stop visibility and iOS scene foreground/background state; it remains true on desktop platforms.
`Platform_Window::paused` tracks Android Activity pause/resume and whether an iOS scene is inactive or in the background; it remains false on desktop platforms.
`Platform_Window::low_memory` is a one-poll platform memory-pressure signal. Android drives it from `onLowMemory` and memory-pressure `onTrimMemory` levels; iOS drives it from `UIApplicationDidReceiveMemoryWarningNotification`; it remains false on desktop.
`Platform_Window::save_state_requested` is a one-poll request to persist app-owned state. Android drives it from `onSaveInstanceState`, while iOS drives it when the connected scene enters the background. Core does not automatically serialize or restore application state on either platform.
Android windows use the normal `platform_window_init` entry point before `platform_window_native_connect`, matching the iOS application setup described above.

Android soft keyboard input uses Core's generated `CoreNativeActivity` bridge. The bridge creates the Android `InputConnection` endpoint internally; app code only enables a text-input session through Core and consumes text-input events from `platform_window_poll`.

---

## Text Input

Text input is an OS input-method transport, not a Core text editor. The app owns its text buffer, cursor, selection, validation, undo, and submit behavior. Core only asks the OS to route text input to a window and reports the commands produced by the OS input method.

```cpp
Platform_Text_Input_Desc text_input {
	.x = caret_x,
	.y = caret_y,
	.width = caret_width,
	.height = caret_height,
	.flags = PLATFORM_TEXT_INPUT_FLAG_MULTILINE,
	.action = PLATFORM_TEXT_INPUT_ACTION_DONE,
	.text = editor_text,
	.selection_start = cursor_byte_offset,
	.selection_end = cursor_byte_offset,
	.enabled = true
};
platform_window_text_input_set(window, text_input);

while (platform_window_poll(&window))
{
	for (U64 i = 0; i < window.input.text_input_events.count; ++i)
	{
		const Platform_Text_Input_Event &event = window.input.text_input_events[i];
		// Apply commit, compose, selection, delete-surrounding, or action to the app-owned text buffer.
	}

	text_input.text = editor_text;
	text_input.selection_start = cursor_byte_offset;
	text_input.selection_end = cursor_byte_offset;
	platform_window_text_input_set(window, text_input);
}

text_input.enabled = false;
platform_window_text_input_set(window, text_input);
```

`Platform_Text_Input_Desc::text` is an app-owned UTF-8 snapshot. Core consumes it during `platform_window_text_input_set`; callers do not transfer ownership. Selection and composition ranges are UTF-8 byte offsets into that snapshot. Keep the snapshot current when the app text buffer or cursor changes so IMEs can query surrounding text correctly.

`Platform_Text_Input_Event::text` is UTF-8, platform-owned, and valid until the next `platform_window_poll` for that window; copy it if it must outlive the frame. `COMMIT` is finalized text, `COMPOSE` is transient preedit/composition text, `COMPOSE_END` clears composition, `COMPOSE_REGION` marks an existing byte range as composing text, `SELECTION` moves the app-owned selection, `DELETE_SURROUNDING` requests byte deletion around the app-owned selection, and `ACTION` reports OS editor actions such as Done, Search, or Send. Coordinates in `Platform_Text_Input_Desc` use Core window coordinates.

Text input flags describe the requested OS input mode: multiline, password, number, decimal, signed, email, URI, and no-suggestions. Android maps them to `InputType`, iOS maps them to `UITextInputTraits`, macOS uses the text snapshot through `NSTextInputClient`, Windows uses `WM_CHAR`, and Linux/X11 currently reports basic key-symbol text; full Linux IME composition should be added through XIM/IBus/Fcitx integration when Core grows a Linux IME backend.

---

## Dialogs

```cpp
String path = platform_file_dialog_open(window, "Scene (*.scene)\0*.scene\0", memory::temp_allocator());

if (path.count > 0)
    load_scene(path.data);
```

```cpp
View<const U8> scene_data = serialize_scene(scene);
bool saved = platform_file_dialog_save(
	window,
	"level.scene",
	scene_data,
	"Scene (*.scene)\0*.scene\0");
```

File dialogs require an explicit `Platform_Window &` presenter. Windows uses its HWND as the dialog owner, Linux passes its X11 window identifier to `xdg-desktop-portal`, Android presents through the Activity associated with the window, and macOS currently runs the panel application-modally. Linux uses the portal because it is toolkit-neutral and works across modern X11, Wayland, and sandboxed desktops; helper executables such as `zenity` are intentionally avoided.

`platform_file_dialog_save` borrows the data until the synchronous call returns. The suggested name is only the editable filename initially shown by the dialog; the user chooses the final name and destination. The function returns `true` only after writing the complete data, and `false` on cancellation or failure. Empty data is valid.

On iOS, Core writes the borrowed bytes to a unique temporary sandbox file, presents that file through the system export picker as a copy, and removes the staging file and directory after success or cancellation. The staged basename is the suggested editable name. Its extension is also UIKit's export type hint; iOS does not expose a separate export-filter control. Call the synchronous save API from a non-main engine thread so the UIKit main thread remains available. Core returns `true` only after the picker reports a new copy at the selected destination.

Android dialogs use the system Storage Access Framework through Core's generated `CoreNativeActivity` bridge. Selected open and directory values are `content://` URIs, not normal filesystem paths. Pass those URIs back into Core file APIs such as `platform_path_read_file`, `platform_path_write_file`, and `platform_file_open`; do not pass them to non-Core POSIX APIs. Save destinations remain internal to `platform_file_dialog_save`. Android extension filters are best effort because SAF filters by MIME type. Some `content://` providers expose stream-like file descriptors that cannot seek; `platform_file_seek` returns false for those handles, and `platform_file_tell` returns 0 when the provider rejects tell/seek.

On iOS, `platform_file_dialog_open` presents `UIDocumentPickerViewController` from the supplied window and returns a `core-document://` bookmark token. Pass that token back into Core file and path APIs; it is intentionally not a POSIX path. Core translates filename-extension filters to document types on a best-effort basis and falls back to all data files. Because the public API is synchronous while UIKit presentation is asynchronous, call it from a non-main engine thread; Core dispatches presentation to the main thread and waits only on the calling engine thread. Cancellation, unavailable presentation, and bookmark failure return an empty string.

```cpp
String directory = platform_directory_dialog_open(window, memory::temp_allocator());
Array<String> files = platform_path_list_files(directory, "png", memory::temp_allocator());
```

On Android, `platform_directory_dialog_open` returns a tree `content://` URI with persistable read/write prefix permission when the selected provider grants it. `platform_path_list_files` and `platform_path_list_files_recursive` return child document URIs for tree content URIs; pass those child URIs back into Core file APIs. `platform_path_create_file`, `platform_path_create_directory`, `platform_path_rename`, and `platform_path_move` use Android document APIs and return the resulting URI. `platform_path_delete_file` uses Android document deletion for content URIs.

On iOS, `platform_directory_dialog_open` restricts the document picker to folders and returns a security-scoped directory token. Listing functions return bookmark tokens for children, and the document-token create, rename, move, copy, and delete operations work within the selected directory scope. The same non-main-thread calling rule and empty-result cancellation behavior as the open-file picker apply.

---

## Clipboard

```cpp
Array<String> media_types = platform_window_clipboard_query_media_types(window, memory::temp_allocator());

Array<U8> data = array_init<U8>(memory::temp_allocator());
if (platform_window_clipboard_item_read(window, string_literal(PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8), data))
{
	// data contains UTF-8 bytes and may be empty.
}
```

```cpp
String text = string_literal("Copied from Core");
Platform_Clipboard_Item_Desc item {
	.media_type = string_literal(PLATFORM_CLIPBOARD_MEDIA_TYPE_TEXT_UTF8),
	.data = view_from((const U8 *)text.data, text.count)
};

platform_window_clipboard_item_write(window, &item, 1);
```

Clipboard APIs take a `Platform_Window &` because Linux/X11 clipboard ownership is window-based: Core owns the `CLIPBOARD` selection through that window, keeps copied items alive, answers `SelectionRequest` events from `platform_window_poll`, and clears ownership on `SelectionClear`. Wayland should be handled separately through its data-device protocol once Core has a Wayland backend.

Clipboard reads use a caller-owned initialized `Array<U8>`, reuse its capacity, and clear it on failure. A successful read may contain zero bytes. Clipboard item descriptions passed to `platform_window_clipboard_item_write` are non-owning and Core copies their contents before returning. Clipboard items use standard media type strings such as `text/plain;charset=utf-8`, `image/png`, and `application/octet-stream`. Core transports bytes; the caller owns interpretation, encoding, decoding, and validation. Windows, Linux/X11, macOS, iOS, and Android support exact media-type byte items. iOS stores all descriptors from one write as representations of one system pasteboard item. Its media-type query only inspects representation types, but an item read may cause the system paste notification or permission UI when iOS cannot infer user intent. On Android, non-text clipboard writes are backed by Core's generated `CoreClipboardProvider`, so the app manifest must include the provider entry shown above.

---

## Platform Macros

The build system defines these so you can conditionally compile:

| Macro | Platform |
|---|---|
| `PLATFORM_WINDOWS` | Windows |
| `PLATFORM_LINUX` | Linux |
| `PLATFORM_MACOS` | macOS |
| `PLATFORM_IOS` | iOS |
| `PLATFORM_ANDROID` | Android |
| `COMPILER_MSVC` | MSVC |
| `COMPILER_CLANG` | Clang / Apple Clang |
| `COMPILER_GCC` | GCC |
| `DEBUG` | Debug / RelWithDebInfo builds |
| `RELEASE` | Release / MinSizeRel builds |