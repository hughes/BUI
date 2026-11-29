# Changelog

All notable changes to **blenderui** (BUI). The format follows
[Keep a Changelog](https://keepachangelog.com); versions follow
[Semantic Versioning](https://semver.org).

## [Unreleased]

### Fixed
- Replacing, clearing or freeing a context header now drops references to its nodes, including undo, focus and popups, while preserving the body and its history.
- `BK_configure` now lays out pending tree changes at an unchanged window size, so rebuilt nodes have current geometry before rendering. Its return value still reports only a window-size change.

### Added
- **Native Windows Bazel build:** Bazel 7.4.1 builds the engine's C kit, core, GPU renderer, FreeType and animation directly, with an opt-in Vulkan configuration and software-only CPU test suite. This path needs no CMake, Ninja or MSYS; optional codecs, media, shell, accessibility, file-browser implementations and language bindings are excluded. CMake remains available for other profiles and bindings. See [the Bazel guide](docs/bazel.md).
- **Vulkan language integration:** opt-in Windows Cargo `vulkan` features, `GpuApi::Vulkan`, actual-device queries and typed unsafe `ash` borrowed-device declarations with C ABI checks. Python, Lua, C#, Go, Ruby and D expose GPU selection and raster attachment/query/release. Source-built JavaScript, React, Svelte and Vue share the native backend and actual `window.gpuApi()` query; the source-only QuickJS `vulkan` runtime is separate from published runtime packages. Explicit Vulkan smokes reject fallback. See [build and test commands](docs/vulkan-bindings.md).
- **Vulkan hosting for native applications:** `GPU_vulkan.h` borrows an existing Vulkan 1.1 device and host frame slots, records native kit drawing into host command buffers, and imports read-only sampled image views with no CPU backing. Imported linear RGB can be encoded by the built-in mesh shader. The host keeps submission, fences and ownership of all borrowed handles, submitting frames once in order on the same graphics queue. The standalone `bui_vulkan_host` example shows imported scene images, three frame slots, resize and composition into UNORM and sRGB targets. See [the hosting contract](docs/vulkan-host.md) for image-view requirements and recovering from a discarded recording.
- **Experimental Windows Vulkan 1.1 renderer**, built with `-DBUI_GPU_VULKAN=ON` (off by default) and selected with `BUI_GPU=1 BUI_GPU_API=vulkan` or `BUI_gpu_set_api(BUI_GPU_API_VULKAN)`. It shares the existing batching, atlases and HLSL widget shaders, with native-window and offscreen rendering, textured meshes, effects and render targets. Building needs the Vulkan SDK, `glslc` and shaderc headers. The Vulkan loader is loaded at run time; an unavailable device uses the software raster. Effects additionally use `shaderc_shared.dll` beside the application. Native transparent windows require a surface with premultiplied-alpha support; otherwise they use the software raster. Linux Vulkan is not implemented.

## [0.6.0] - 2026-11-26

### Added
- **`precision` on number fields and sliders** (`.precision(2)`): the decimals shown, as a Blender property's precision. A field whose step turns fractional shows its decimals again (it kept none).
- **`Window::text_field_focused()`** is public: keys typed into a Blender text field still reach page listeners (as in a browser), and this tells a shortcut to stand aside.
- **`WeakEntity::listener`**: the listener `cx.listener` makes, from a `Copy` handle, for elements built away from `render`'s context (a `Screen`'s editor factories). `cx.listener` is now this.
- **Touch screens and trackpad gestures, one model on every platform.** The kit turns a host's contacts into what its widgets know (`BK_touch(ctx, id, BK_TOUCH_DOWN/MOVE/UP/CANCEL, x, y, time_ms, mods)`, `kit/intern/kit_touch.c`), with Android's numbers: a finger on a widget that drags (sliders, fields, scrollbars, the node editor) is the pointer at once; anywhere else a tap is a click, half a second held still is the context menu (a right press), and a move past the 8 dp touch slop scrolls exactly as far as the finger went (from just past the slop) and flings on along `OverScroller`'s curve. A second finger cancels what the first did (as `BK_cancel`) and the two pan (Blender's `MOUSEPAN`), magnify (`MOUSEZOOM`) and rotate (`MOUSEROTATE`) about their centre. Trackpad pinches and turns come in through `BK_magnify` / `BK_rotate` (GHOST's `GHOST_kTrackpadEventMagnify` / `Rotate`); custom nodes get them as `BK_CUSTOM_MAGNIFY` / `ROTATE` and "events" nodes as `BK_EV_GESTURE`, and events made from a finger carry `BK_FROM_TOUCH`. `BK_custom_set_touch(node, BK_TOUCH_MODE_SCROLL / POINTER / RAW)` says what a finger does on a custom node (RAW: every contact as `BK_CUSTOM_TOUCH`; the Dear ImGui adapter uses POINTER). In the node editor two fingers pan the view and a pinch zooms about them. Hosts only forward: Windows through `WM_POINTER` (touch only; no promoted mouse clicks or press-and-hold right click; `WM_POINTERCAPTURECHANGED` cancels), X11 through XInput 2.2 touch (libXi loaded at run time) and XInput 2.4 pinches, Wayland through `wl_touch` and `zwp_pointer_gestures_v1`, macOS through `magnifyWithEvent:` / `rotateWithEvent:`, and Android hands every pointer over (its own touch code is gone). Rust: `on_pan(|e: &PanEvent, ..|)` (before the scroll; `cx.stop_propagation()` takes the drag), `on_pinch(|e: &PinchEvent, ..|)`, `on_rotate(|e: &RotateEvent, ..|)` (rsx `onPan` / `onPinch` / `onRotate`) and, headless, `App::simulate_touch`, `simulate_magnify`, `simulate_rotate`. Details that a plain mapping gets wrong: a two-finger update waits until both fingers moved, so a pan does not wobble the zoom or angle; a finger that lands on a fling stops it without clicking; a finger's double tap may land one widget unit away (the mouse's 4 px is too tight); a finger's drag never warps the system pointer; no hover stays behind a lifted finger; `BK_cancel` now cancels an unmoved press too (a box select a second finger interrupted deselects nothing) and every contact, and a window that loses the focus cancels them; a cancelled link drag in the node editor puts back the link it took off an input (`node_link_cancel`), and `Delete` / `X` do nothing mid link or value drag. Rust's `ScrollWheelEvent::position` now comes from the event (a finger's scroll moves no pointer), and a diagonal finger scroll no longer loses an axis. Docs: [docs/touch.md](docs/touch.md). **C API changes:** the `BK_window_wm(win, "touch_drag", 1, 0)` key is removed; call `BK_custom_set_touch(node, BK_TOUCH_MODE_POINTER)` on the custom node instead. A raw `BK_EV_WHEEL` event's text is now `"mods button phase x y"` (where the scroll is, relative to the node).
- **Android scrolling the way Android does it, a rubber band past the ends, and an opt-in smooth wheel.** The touch fling is a port of Android's: `VelocityTracker`'s least squares fit of the last 100 ms of touches (batched touches included) and `OverScroller`'s spline fling with its friction (`kit/intern/kit_fling.c`), not an exponential decay on a two-point velocity; a drag starts from just past the touch slop, so the content no longer jumps by it. New: `BK_scroll_phase` (`BK_SCROLL_WHEEL`/`DRAG`/`FLING`/`END`) tells a view how a scroll came, and Rust's `ScrollWheelEvent::phase` carries it. `Options::overscroll` (off by default, as in Blender) makes a list stretch past either end with UIScrollView's curve while the finger drags (a fling's momentum stretches it less) and spring back when it lifts; the Android demo turns it on. `Options::smooth_wheel` (off by default) eases a wheel notch in over a few frames, as macOS does, instead of scrolling at once. A scroll now moves a list exactly as far as asked in both directions: it used to be turned into a position through estimated heights, so going up through items not yet measured moved the content by whatever the estimates were off by (10 % too far in a test from the middle of 200 000 messages, while down was exact); the list now walks the distance item by item from the anchor at the next layout, measuring what it passes (`view/relative.rs`). The Android Rust demo's chat is a million messages. Checked on a 90 Hz phone: dragging past the top stretches the first message about 400 px and it settles back at rest.
- **Android runs at the display's fastest refresh rate.** Some phones (ColorOS) held the app to 60 Hz on a 90 Hz panel. `kit_window_android.c` now names the fastest mode (at the current size, whatever the panel offers) on the window with `preferredDisplayModeId` / `preferredRefreshRate`, in JNI from the activity's `onWindowFocusChanged` callback (it runs on the UI thread, so no Java class is needed), and also votes with `ANativeWindow_setFrameRate`. An animating pass that drew nothing no longer spins the loop (it waits `IDLE_FRAME_MS`). `-DBUI_ANDROID_FRAME_LOG` logs frames and CPU time per second to logcat (tag `BUI`). Checked on a 90 Hz phone: 60 Hz before, 90 Hz after.
- **Inline layout, as browsers do it.** A block's inline content is laid out in lines by an algorithm of its own (`tree/inline.rs`, `layout/inline.rs`, `linebreak.rs`), not as a wrapping flex row of words. The builder collects the content into one string (white space collapsing across elements; a segment break removed between ideographs or next to U+200B; only space, tab, newline, CR and FF collapsible), finds its line-break opportunities once with UAX #14 (`unicode-linebreak`), tailored by `word-break: break-all | keep-all`, `line-break: anywhere | loose | normal | strict` (small kana, iteration marks), `hyphens` and `overflow-wrap` (a last resort), and the `white-space` of the nearest common ancestor at an element boundary; an atomic inline breaks as an ideograph. Lines fill greedily; spaces at a line's end hang (`pre-wrap`) or go (collapsible), `break-spaces` breaks after each one, `pre` keeps them; a line box is its strut and its items on the baseline, or at its top, middle or bottom (`vertical-align`); `text-align: start | end` (by `direction`), `justify` (the free space shared over the spaces), `justify-all`, `match-parent` and `text-align-last`; preserved tabs advance to the next tab stop (`tab-size`) from the line's start; a soft hyphen breaks and shows a hyphen there; `text-wrap: balance` evens a paragraph of up to 6 lines; `text-autospace` puts 1/8 em between ideographs and Latin letters or digits; `text-transform: full-width | full-size-kana`. Inline boxes with margin, border and padding take room at their edges and paint each line's fragment (background, borders). The `ch` unit is the font's "0"; the root's background paints under negative z-index layers (it is the canvas's). Han characters in a Japanese or Korean paragraph keep its faces word by word (`BUI_FONT_HAN_JA` / `BUI_FONT_HAN_KO` text flags). Web-platform-tests: **4,860 of 7,135 that run pass (68.1%)** (from 1,978 of 6,172), now with the scripted tests running (below).
- **Grid lanes size every lane, subgrids keep their own tracks, and sizing keywords, containment and replaced elements size as CSS does.** In grid lanes, an auto-placed item counts towards every lane it could go in, by stand-ins of it in the other lanes during the measuring pass, and the lanes keep those sizes when the items are placed; `repeat(auto-fill, auto)` (intrinsic lanes) counts its repetitions from a hypothetical layout; dense packing follows the spec (a gap higher than the normal position, within `fit-tolerance`, leaves the cursor alone); items next to a gap, and the last of each lane, align in it (to the container's end); percentages in the stacking axis resolve against the container; a subgrid item shares the lanes it spans. A subgrid in one axis (`tree/subgrid/tracks.rs`, shared by grids and grid lanes) has its items size the parent's tracks, then lays out with them and keeps tracks of its own in the other axis, its own `gap` centered on the parent's. `min-` / `max-width` / `-height: min-content | max-content | fit-content | stretch` (`tree/sizing.rs`), `contain: size | inline-size | strict` and `contain-intrinsic-size` (`-width`, `-height`, `-inline-size`, `-block-size`). Images, videos and canvases are measured (their natural size, or through their ratio), so they keep their ratio as flex and grid items; a `<canvas>`'s attributes are its natural size and an undrawn one is transparent. `flex-wrap: balance` / `wrap-reverse balance` and `flex-line-count`; `justify-content: left | right`; `white-space: nowrap` keeps inline blocks on one line; `vertical-align: top | middle | bottom`; floats and absolutely positioned boxes are blockified; whitespace-only text is never a flex or grid item; `order` takes integers only, `flex-grow` / `-shrink` no negatives. Gradient stops take lengths, `calc()` and two positions, missing ones spaced as CSS says, and a hard stop paints hard. A class the page's own CSS styles is not also compiled as a Tailwind utility.
- **Grid lanes (masonry), baselines and font metrics.** `display: grid-lanes` / `inline-grid-lanes` (CSS Grid 3) stack items in the lane where each ends up highest, with `fit-tolerance`, `grid-lanes-direction` (`row`, `fill-reverse`, `track-reverse`), `grid-lanes-pack: dense`, definite and spanning lanes, the last item of a lane aligning in the rest of it, and `flow-start` / `flow-end` alignment (`tree/lanes.rs`: the container lays out as a grid twice, once to size the lanes and measure the items, once with each item in its lane). Text leaves report their baselines, and line boxes align words and inline boxes on them (`vertical-align: baseline`), as flex and grid `align-items: baseline` now do; an inline block that clips its overflow sits on its bottom margin edge. `line-height: normal` and the baseline come from the font's own ascent, descent and line gap: `BUI_text_vmetrics(family, flags, &ascent, &descent, &gap)` (both text engines) returns them in em; the UI font keeps 1.3 em. `white-space: break-spaces` breaks after each preserved space (a tab whole), `pre-wrap` keeps every space (it kept one), and `<br><br>` makes an empty line. A box with an `aspect-ratio` is at least as tall as its content (CSS Sizing 4 §5.2), `aspect-ratio: auto <ratio>` lets an image's natural ratio win, and a ratio with a zero term is valid (as `auto`). SVG images draw sharp at any size (the decode is no longer capped at the SVG's own size, and follows the box's ratio, letterboxed or stretched by `preserveAspectRatio`), and `BKImageInfo.flags` says when an SVG has no natural width, height or ratio (`BK_IMAGE_INFO_*`), so a `background-image` without one takes its `viewBox` ratio (`auto` as `contain`) or fills the area.
- **Scripted WPT pages run.** The harness runs a page's scripts in QuickJS against a small DOM (`tests/wpt/dom.js`: tree mutation, selector queries, inline style, class lists, `innerHTML`, timers and animation frames on a virtual clock, named access to ids, `focus()`, scrolling, a canvas's `fillRect`), reading layout from a render of the page as it loaded, so the 987 tests that need script or `reftest-wait` count.
- **More CSS, as the specs and browsers have it.** `position: sticky` (sticks within its scrollport, stays in its containing block); `overflow: hidden` scrolls from script; the root scrolls as the viewport (`window.scrollTo`); `display: contents` lends its children to its parent's line boxes and flex/grid items; `display: run-in`; `margin-trim` on block containers (through self-collapsing children and collapsed-through margins); `width` / `height: stretch(<length-percentage>)`; `min-` / `max-width: fit-content(<length-percentage>)`; the canvas's background is the root's or `<body>`'s (CSS Backgrounds 2.11.2) and `<body>`'s clipping `overflow` is the viewport's; the HTML `dir` attribute (`dir=auto` from the first strong character, `<bdi>`, `<bdo>`); `left` / `right` in `justify-*` swap right to left and are invalid in `align-*`; `last baseline` falls back to `safe end`; `inherit` for the layout properties; `flex-basis: content`; an empty grid keeps its explicit tracks; replaced elements and controls align as replaced boxes in grid, block and abspos layout; inline-flex, inline-grid and fixed-size inline-blocks have baselines; flex and grid items paint in `order`; an absolutely positioned box that was inline takes an inline static position; `ch` is the element's own font's; box shadows: `currentcolor` by default, the first on top, empty boxes' spread, sharp corners and filled inset shadows; `background-position: left 10px` is x and y; grid-lanes `track-reverse` places spans from the lane they end in; `position-area: center bottom`; `focus_id()` puts its ancestors within focus (`:focus-within`).
- **Text draws in runs.** Words of a line that look alike (one text, or texts of the same font, colour and decorations at their natural spacing) draw as one string, as a browser draws a text run, so a line split across elements looks like the same line written as one; a word's trailing spaces are measured with it. SVG pictures (backgrounds, `<img>`) are rasterized at the exact scale they are drawn at. The form pseudo-classes (`:required`, `:optional`, `:read-only`, `:read-write`, `:placeholder-shown`) apply to the controls they describe; `visibility: collapse` on flex items; `dialog:modal`; a run-in holding a table cell still runs in; `revert-layer` rolls back to the layer below's own result; `margin-trim` reaches through inline boxes.
- **More of CSS, measured against web-platform-tests.** Gradients are sized, positioned and repeated as background images (a repeated tile is drawn once and reused); `background-repeat: space | round`; `background-attachment: local`; colours that use `currentcolor` (`background-color: currentcolor`, `rgb(from currentcolor ...)`) are resolved with each element's own `color` and inherit as such; the `lh` unit is the element's line height; `ch` is measured at the size used; percentage `text-indent`; `wrap-inside: avoid`; `white-space-trim`; `word-space-transform: space | ideographic-space` (and `<wbr>` is a break opportunity); trailing ideographic, Ogham and other space separators hang in collapsible white space; bidi formatting characters take no room; logical `*-inline-start` / `-end` margins, paddings, borders and insets follow `direction`; inline `<svg>` is a replaced element drawn from its markup; `position-visibility` (`anchors-visible`, `anchors-valid`, `no-overflow`), implicit anchors of `::before` / `::after` (`position-anchor: auto | normal`), and anchors seen through their transforms; `revert` and `revert-layer`; popovers (`Window::show_popover`, `:popover-open`, the top layer's position); `last baseline` falls back to `end`; percentage heights in a float or abspos box of definite height resolve while it is measured; alpha blending rounds to the nearest (60% black over white is 102).
- **CSS correctness is measured against web-platform-tests.** `tools/wpt_fetch.py` checks out a pinned WPT commit (blob-filtered and sparse: 14 CSS directories plus the Ahem font, `/css/support`, `/css/reference` and `/images`) into the git-ignored `.wpt/`, and `cargo test -p blenderui --test wpt -- --ignored wpt_run` renders each of its 7,206 reftests and their references off-screen at 800 x 600 and compares the pixels, within each test's `<meta name="fuzzy">`. Test files are parsed with html5ever (through `scraper`, a dev-dependency), linked stylesheets and `@import`s are inlined and URLs made paths into the checkout; tests that need script, `reftest-wait`, frames or paged media are skipped and counted by reason. Tests run in worker processes, so a test that crashes or hangs the engine costs only itself. First measurement: **1,978 of 6,172 tests that run pass (32.0%)**, from 68% in css-color and 58% in selectors to 5% in css-box; `bindings/rust/blenderui/tests/wpt/results.md` has every directory, and `expectations.txt` the passing tests, so a test that stops passing fails the run (`WPT_UPDATE=1` rewrites both).
- **Images: TIFF, OpenEXR, AVIF, JPEG XL and HEIC**, in the C kit for every binding (`kit/intern/image`), each a feature of the build (`features.json`: `tiff`, `exr`, `avif`, `jxl`, `heic`). TIFF through libtiff 4.7.2 (with zlib 1.4's inflate, and the kit's libjpeg-turbo for JPEG-in-TIFF): the first page, every photometric libtiff's RGBA interface converts, the Orientation tag. OpenEXR through OpenEXRCore 3.5.5 (the C library of the project Blender reads EXR with) and its libdeflate: scanlines or tiles, half, float or uint, the plain or first named layer, every compression but zstd and HTJ2K, shown like Radiance HDR (Blender's Standard view). AVIF through libavif 1.4.2 and dav1d 1.5.5 (C, no assembly): any bit depth and subsampling, alpha, grids, `irot` / `imir`, and image sequences that play like animated WebP. JPEG XL through libjxl 0.13.0's decoder on Highway 1.4.0 (C++; no Brotli or CMS needed): lossless and lossy, alpha, orientation, animations. HEIC through the OS, loaded at run time like `<video>` and never vendored (HEVC patents): WIC on Windows (with the HEIF Image and HEVC Video Extensions), ImageIO on macOS, libheif on Linux; where the system has no decoder, a HEIC file reads as no image. TIFF (about 0.45 MB) and HEIC (a few KB) are on by default; OpenEXR, AVIF and JPEG XL (about 0.9, 0.9 and 1.3 MB) are opt-in (`cargo --features exr,avif,jxl`, `-DBUI_IMAGE_EXR=ON`), and all five are in `bui build`'s `media` and `full` runtimes. Every decoder checks sizes against the kit's limits before it allocates, runs single-threaded on the kit's workers, and is fuzzed by `tests/image_test.c` (truncations and bit flips). The orientation of TIFF and AVIF goes through the same path as JPEG's EXIF (`BKImFileType::orientation`), and EXR shares HDR's view transform (`imb_srgb`). New `BK_IMAGE_TIFF`, `_EXR`, `_AVIF`, `_JXL`, `_HEIC`.
- **The desktop shell: tray icons with menus, notifications, taskbar progress and recent files**, in the C kit for every binding (`kit/intern/shell`). A tray icon (`BK_tray_new`) takes an image file or a Blender icon's name, a tooltip and a menu of `BKMenuSpec` items (separators, check marks, submenus, disabled items); clicks, double clicks and menu items come back as kit events (`BK_EV_CLICK`, `BK_EV_DOUBLE`, `BK_EV_CALL`) through one listener (`BK_shell_set_callbacks`), and so does a click on a notification (`BK_notify`, `BK_EV_ACTIVATE`). `BK_window_set_progress` puts a progress on the window's taskbar button (normal, paused, error, indeterminate, none) and `BK_shell_add_recent` adds a file to the system's recent documents, as Blender's GHOST does (`setProgressBar` / `endProgressBar`, `addToSystemRecentFiles`). Windows: `Shell_NotifyIconW` with `TrackPopupMenu`, notifications as the tray icon's balloon (Windows 10 and 11 show it as a toast), `ITaskbarList3`, `SHAddToRecentDocs`; shell32 and ole32 are loaded at run time, so linking needs nothing more. Linux: StatusNotifierItem with com.canonical.dbusmenu, org.freedesktop.Notifications and the Unity launcher entry over D-Bus, with libdbus-1 loaded at run time (the window loops wait on its socket), and GTK's `recently-used.xbel`. macOS: `NSStatusItem` + `NSMenu`, `UNUserNotificationCenter` (bundled apps), the Dock icon's progress and `NSDocumentController` (written, not yet run on a Mac). `BK_shell_features()` reports what the build and system have; the new `shell` feature (`BUI_SHELL`, on by default) leaves it all out. Rust: `blenderui::shell` (`Tray`, `MenuItem`, `notify`, `add_recent_document`, `set_app_id`, `App::on_shell_event`, `Window::set_taskbar_progress`; `examples/tray.rs`); JavaScript: `app.createTray()`, `app.notify()`, `app.addRecentDocument()`, `win.setProgressBar()` with Electron's names; Python: `buipy.Tray`, `buipy.notify`, `buipy.add_recent_file`, `KitWindow.set_progress`. Tests: `tests/shell_test.c` (with `tests/shell_dbus_host.py`, a desktop's side of the D-Bus protocols, on Linux), `tests/suite/shell.rs`, `bindings/python/tests/test_shell.py`.
- **CSS: `subgrid`, anchor positioning and view transitions** (Rust and JavaScript). `grid-template-rows: subgrid` (or columns) gives a grid item its parent's tracks: the parent lays the subgrid's items out as its own (they size its tracks, the subgrid's padding and border added at its edges), so cards line up their headers and bodies (`tree/subgrid.rs`; taffy has no subgrids). Anchor positioning (`anchor.rs`): `anchor-name`, `position-anchor`, `anchor()` in the insets (fallbacks, `calc(anchor() ± length)`), `anchor-size()`, `position-area`, `anchor-center` and `position-try-fallbacks` (`flip-block`, `flip-inline`, area options); an anchored box reads its anchor's place from the last layout and the window lays out again when it moved, as `@container` does. View transitions (`transition.rs`): `Window::start_view_transition()` pictures the page, then the next render's boxes with a `view-transition-name` move and resize from their old place while the old pictures fade out and the page cross-fades, timed by `::view-transition-group()` / `-old()` / `-new()` rules (by name, `*` or `.class`). Tests: `tests/suite/css_spec.rs`.
- **C# binding** (`bindings/csharp`, first slice): `Bui.Interop.Native` holds every `BK_*` function, struct and constant of `BUI_kit.h`, generated by ClangSharp with no marshalling stubs (`DisableRuntimeMarshalling`, `delegate* unmanaged` callbacks); `Bui` has `Node`, `Frame`, `Button`, `Label`, `Context`, `Window` and `Kit`, with nodes kept alive by their parents through the kit's ref hooks; `-DBUI_BUILD_CSHARP_BINDINGS=ON` builds the kit as one shared library (`bui_kit.dll` with MSVC, its exports generated from the functions the binding imports; `libbui_kit.dylib`; `libbui_kit.so`). A headless suite (`tests/Bui.Tests`) and `examples/Hello`. CI builds and tests it on Linux, macOS (arm64 and x64) and Windows; `release.yml` publishes `BlenderUI` to NuGet with trusted publishing, the kit for each platform under `runtimes/<rid>/native/`.
- **Accessibility: screen readers see BUI apps on Windows, through [AccessKit](https://accesskit.dev).** The kit keeps one accessibility tree per window: its widgets add themselves (role, name, value, states, bounds; menus, tabs, enum, list and tree rows as items), and the Rust HTML engine adds the page under its canvas, with roles and names mapped as browsers map HTML and ARIA (HTML-AAM, accname: `aria-labelledby`, `aria-label`, `<label for>`, `alt` ...; `display:none`, `visibility:hidden` and `aria-hidden` left out). Readers' requests come back as real input: press, toggle, set a value, increment and decrement, expand and collapse, focus, context menu. The new `platform/a11y/` crate (`bui-a11y`) is the only code that uses AccessKit: it validates the kit's flat nodes, sends only changed ones and runs UI Automation through the window's `WM_GETOBJECT`. Nothing is built until a reader asks, so apps nobody inspects pay nothing (`bench_frames`: no change). C API: `BK_a11y_set_subtree`, `BK_a11y_tree`, `BK_a11y_action`, `BK_ROLE_*`, `BK_A11Y_*` in `BUI_kit.h`; the `a11y` feature is on for Rust (and Node) and optional for the C kit's CMake build, where it needs cargo. `examples/a11y.rs` is a small app to try with Narrator. macOS and Linux are next.
- **Windows: a Direct3D 12 renderer, opt-in.** `Application::gpu_api(GpuApi::D3d12)` (C: `BUI_gpu_set_api`), `BUI_GPU_API=d3d12` or `bui build --gpu d3d12` start the GPU renderer on Direct3D 12; Direct3D 11 stays the default, and a device that can't start on 12 starts on 11. Both backends now share one core (`gpu/intern/gpu_device.c`) and fill a table of 15 device operations; the frames they draw are byte-identical. Direct3D 12 costs about 0.4 to 1 ms more CPU per presented frame here, so it is for apps that embed BUI in Direct3D 12 or profile it with Nsight's GPU Trace. `BUI_GPU_DEBUG=2` turns on the Direct3D 12 debug layer.
- **`bui` CLI: Windows releases as MSIX, and the Direct3D to start with.** `bui build app.jsx --msix` makes an MSIX package (the installable, Store-ready form of a Win32 app) instead of a bare `.exe`; `--gpu d3d11|d3d12` sets the Direct3D the GPU renderer starts with, stored in the executable. `bui package app.exe --msix` / `--gpu` releases any BUI executable the same way, so Rust and C apps get it too. The package takes `--name`, `--version`, `--display-name`, `--description`, `--publisher`, `--icon`, `--include` and `--cert` (unsigned without one: `Add-AppxPackage -AllowUnsigned` installs it); `makeappx` comes from the Windows SDK.
- **Windows: `BUI_GPU_ADAPTER=high-performance` renders on the discrete GPU.** Direct3D took the display's adapter, on a hybrid laptop the integrated GPU, where NVIDIA Nsight and other vendor profilers see nothing; this asks DXGI for the high-performance one (`EnumAdapterByGpuPreference`). The default stays the display's GPU, which uses less power. An app can choose in code too: `Application::gpu_adapter(GpuAdapter::HighPerformance)` (C: `BUI_gpu_set_adapter`), which the variable overrides.
- **Android: real apps in Rust.** `blenderui::android_main!(run)` writes the entry point the NativeActivity shell calls, so the app crate has no `unsafe`; before `run` it gives the activity's JNI handles to `ndk-context` (cpal and other crates that call into Java need them) and sends stdout, stderr and panics to logcat (tag `bui`). The kit points `HOME` at the app's files folder and `XDG_CACHE_HOME` / `TMPDIR` at its cache folder on attach (`dirs::cache_dir()` worked nowhere), and `BK_android_activity()` gives the `ANativeActivity *`. `build.py` takes `--label`, `--package` and `--permission` (repeatable: `INTERNET` for an app that goes online) and links the system libraries the Rust staticlib needs (rustc's `native-static-libs`, through `cargo rustc`, so dependencies don't build again): an app that plays sound through cpal links AAudio. Characters Roboto lacks come from the phone's Noto fonts (`/system/fonts`, `/product/fonts` in the font folders). SpotiTube's Android build is the first app that uses it.
- **Back on Android walks back through an app's screens.** `App::prevent_default()` in a key listener marks the key as taken (`BK_key_taken` in C, for any binding that sees raw key events): `BK_key` returns 1 and nothing else acts on it. Back is the key `Escape`, so a listener that closes a screen on it keeps the app open, and only a Back that nothing took finishes the activity.
- **WebAssembly frames copy twice as fast.** The kit's pixels become the canvas's RGBA bytes in a loop the compiler vectorizes: a 1280 x 800 redraw drops from about 10 ms to 5 ms under Node.js. `examples/wasm/bench.mjs` times it.
- **WebAssembly: a blenderui app in a web page.** `blenderui-web` (new crate) with `blenderui_web::export!` and `js/bui-web.js` runs a blenderui app compiled to `wasm32-wasip1` in a `<canvas>`: BUI's C kit is built for WebAssembly (`platform/wasm/wasi.cmake`, clang and wasi-libc, no threads or exceptions; `blenderui-sys` drives it), `Application::start` keeps a headless application alive for a host that has no event loop of its own, `App::frame_if_needed`, `App::window_ids` and `App::set_canvas_size` give it frames, `python platform/wasm/build.py CRATE` builds the module and writes the page (`--fetch-sysroot` downloads the WASI sysroot, `--serve` serves it). The counter (`examples/wasm/counter`) is a 4.2 MB module (1.6 MB gzipped) that renders, counts clicks and takes typing in Microsoft Edge and under Node.js (`examples/wasm/smoke.mjs`). Software raster, one thread, the primary pointer button, wheel and keyboard; see docs/wasm.md for the limits. The page script cancels a press the browser cancels (`pointercancel`, lost capture: `bui_pointer_cancel`, which ends it with no motion and no release, so a dragged slider goes back as on Escape, nothing is clicked and the next press is not a double click), releases one whose primary button went up during a chord, and pins an unstyled canvas's CSS size (not while it has no layout, `display: none`, so `fit` follows its CSS once shown); ratios below 1 (page zoom out) are kept; the no-flag error detection covers `log(a, b)` and `smoothstep`. `App::shutdown` (also on drop) frees an application a host started, `App::set_canvas_size` takes the pixel ratio, and `Application::start` windows animate on the real clock. The page script ignores non-primary buttons and pointers, scrolls the right way, keeps the canvas's CSS size at the logical size and stops (and reports) on a trap. The build script needs clang 21 or newer (the sysroot's libc++ does not compile with clang 19), extracts the sysroot atomically and finds the `.wasm` through cargo. A few portability fixes in the C and Rust sources came with it (`try`/`catch` in Blender's containers compile out without exceptions, the expression evaluator works out its floating-point error flags where the platform has none, FreeType's rasterizer splits a band on a full cell pool without `longjmp`, the image loader decodes inline without worker threads, `blenderui-vlist` builds for 32-bit targets without positional file reads).
- **A title bar you draw.** With `WindowDecorations::Client`, mark the parts of your bar with `window_control_area(WindowControlArea::Drag | Min | Max | Close)` (gpui's API) or CSS `app-region` (`drag`, `no-drag`, and `minimize`, `maximize`, `close`; `-webkit-app-region` too). A drag area moves the window and a double click maximizes it; anything in it that takes clicks stays the app's. On Windows the window keeps the system's resize edges, Aero Snap, shadow and rounded corners, and Windows 11 shows its snap layouts over the maximize button: the kit asks the app's new `hit_test` window callback from `WM_NCHITTEST`, as Windows Terminal does. On X11, Wayland and macOS the window has no frame and a press on a drag area starts the window manager's move (`_NET_WM_MOVERESIZE`, `xdg_toplevel_move`, `performWindowDragWithEvent`), with no resize edges yet; the window manager takes the pointer, so the press clicks nothing (the same for `start_window_move` and `"move"` everywhere). `start_window_move` from a press listener ends the press there, since its release never comes: nothing stays pressed or `:active`, and a scrollbar drag lets go. The `Min`, `Max` and `Close` areas work on any element, form controls such as `button()` included. New on `Window`: `minimize_window`, `zoom_window`, `is_maximized`, `start_window_move`, `remove_window`; closing from the Close area, `remove_window` (in a listener or a `WindowHandle::update`) or `App::close_window` (a close hook closing another window too) runs the `on_window_closed` hooks once, as a close by the user does. In C: `BK_window_wm(win, "override", 2, 0)`, `"move"`, and `BKWindowCallbacks.hit_test`; X11 and Wayland now answer `wm_get("state")` with maximized. Example: `cargo run --example titlebar`.
- **Rust: hover and copy on painted lists.** `VariableList::on_item_hover(|item, list| ..)` reports the item under the pointer (`None` when it leaves the list or is over the scrollbar) and repaints without rendering the view, and `on_copy(|state| ..)` puts the text it returns on the clipboard on Ctrl+C. `Window::repaint()` paints the last frame again with no render or layout, for state a painted element reads. A list now fits its size right after layout in the same frame, instead of rendering a second frame once its box is known.
- **Sound without a picture.** `BK_sound_*` (Rust `blenderui::Sound`) plays an audio file or url (m4a/AAC, MP3, WAV ... whatever the platform's video backend decodes) on the default output with no element: play, pause, seek, volume, `time`, `duration` and the same states as a video (`BK_SOUND_ENDED` once it played to its end). It is a `<video>`'s sound without the frames: the same reader decodes on the output's thread, so no call waits on a decoder, a disk or the network. The audio player in `intern/audio` now builds in every configuration (silent where there is no device backend), which also fixes the link errors (`bk_audio_*` unresolved) of builds without the `video` feature. Codecs gained an optional `audio_duration` hook, which Media Foundation, GStreamer and AVFoundation implement. A sound with no output to play to (none connected, the sound server down) reports `BK_SOUND_NO_OUTPUT` (Rust `VideoState::NoOutput`) instead of loading forever, and plays on once one is there. A read that fails mid-track reports `BK_SOUND_ERROR` once what came before it is heard (`BK_SOUND_ENDED` is the end of the track only). AVFoundation and GStreamer open a url as a url (they took every source for a file path), for video too. `BK_sound_free` returns at once unless the system can't start a thread, when it closes the output itself.
- **Go bindings** (`bindings/go`), in two packages. `bui` is the C kit over cgo: nodes by type and property name, contexts, native windows (`bui.NewWindow`, `Run`, `RunOnMain`, `Window.Update` from other goroutines), headless rendering into a `Raster`, menus that run Go functions, canvas items, text areas, trees, images and themes. `ui` builds the same widgets with [MyGo](https://github.com/egoist/mygo)'s syntax: a view function of the app's state (`ui.Column(c).Gap(8).Children(func() { ... })`), controls bound to pointers that write the user's edit as their constructor returns (`ui.Checkbox(c, &app.sync, "Sync")`, `Slider`, `Select`, `Radio`, `TextInput`, ...), `Clicked` / `Changed` / `Submitted` and `OnClick` / `OnChange`, `c.Key` for collections, `c.Shortcut`, rows and columns with `Gap`, `Padding`, `Grow`, `Justify` and `AlignItems` on the kit's packer, Blender panels as `Collapsible`, and a headless `Tester` on which MyGo's own counter test passes. `go generate ./bui` builds the kit with cgo's compiler (gcc; MinGW-w64 on Windows). Examples: `counter`, `todos`, `hello`, `headless`; CI runs the tests on Ubuntu and Windows. `Window.Free`, `Context.Free` and `Node.Free` inside a callback (a window's or a node handler's) free from the loop, or as the headless `Context` call returns, once no callback runs, as the kit still uses them after the callback returns; `Context.Free` panics while a window shows the context; `Window.Free` frees the context and root `NewWindow` made, never a `Root` it was given. Every event kind has a handler (`EventMove` for a dragged panel, `EventArea`, `EventResize`), and a kind newer than the package is passed only to `Context.OnEvent`. `go generate` configures CMake again after a failed configure or a change of compiler or generator, and the kit's headers are part of `kit_hash.go`. On X11 a wake (`RunOnMain`, a deferred free) runs on the turn it comes in, a pump's or one with events waiting too, as on Wayland, not on the next idle wait. `OnRequest` counts as a callback (the kit asks for it inside a press or a setter, still using what a handler freed), so a `Render` there leaves those frees for later; the setters (`SetNum`, `SetStr`, `SetColor`, `SetStrs`) run them as they return, as the input calls do.
- **Kit: `BK_node_move(parent, child, index)`** moves a child among its parent's children without taking it out, so it keeps the keyboard focus and a text edit (a remove and an add end them). The Go `ui` package reorders keyed rows with it.
- **The `bui` command** (`tools/bui`, a Rust program): `bui new` / `bui init` ask what to write in (Rust, JavaScript or TypeScript with React, Svelte or plain DOM on Bun, npm or pnpm, Python with Blender components, Qt or tkinter syntax, Lua, C), check that the language's tools are installed and offer the commands that install the newest one, write a project with that language's lints and formatter (Clippy pedantic and rustfmt, Biome and strict TypeScript, Ruff, Luacheck and StyLua, clang-format and clang-tidy) and install the newest BUI with the language's own package manager. `bui dev` and `bui build` run the project; `bui doctor` finds what is wrong with the least work (the project's own checks first, `--all` for every toolchain, `--json`) and offers the fix for each problem before running anything; `bui update` updates `bui` from the release (progress bar, checksum) and the project's packages; `bui docs`, `bui completions`; `bui dev -- ARGS` and `bui build -- ARGS` hand arguments to the tool underneath; `bui` alone lists every command with its options. `bui new` says which packages it will install, with the exact commands, and asks before writing anything. Installed with `curl -LsSf https://bui.preetham.top/install.sh | sh` or `irm https://bui.preetham.top/install.ps1 | iex` (`website/public/install.sh`, `install.ps1`). `.github/workflows/cli.yml` tests it on the three systems and attaches `bui-<target>` archives (six targets, with checksums) to every release; `tools/bump_version.py` and `check_versions.py` move and check its version with the rest. Nothing is installed or changed without a prompt, `--fix` or `--install-tools`. `bui init` in a folder with a `package.json` adds only the missing scripts (and stops on a manifest it cannot read), `bui build` checks for Bun (the bundler of `@blender-ui/native`), `bui update --cli-only` updates only `bui` (what `bui doctor --fix` runs) and a failed required update step is an error; the Unix installer replaces an existing `bui` atomically and the Windows installer by backup and rollback (an installer killed between its two moves leaves `bui.exe.old` to rename back), `bui init` also stops on an unreadable `package.json` or one with `"type": "module"` in a React and TypeScript project (its `tsx` entry cannot import the CommonJS `@blender-ui/react` as an ES module), BUI's `FetchContent_Declare` in a C project is found with spaces before the parenthesis and ignoring comments (a `#` inside a quoted or bracket argument is not one, a comment between `GIT_TAG` and its value is skipped, `GIT_TAG` counts only as a whole unquoted argument, a `)` inside a quoted or bracket argument does not end the declaration, a CMakeLists ending in `#` no longer crashes `bui doctor`, and moving the tag edits exactly the bytes it was read from, so a commented-out copy of the declaration before BUI's is left alone and a CMakeLists changed since is not edited), `bui update` stages the new binary in a private file beside the old one, and C projects declare C, C++ and Objective-C (macOS). The install commands `bui` offers fetch over HTTPS only (the Bun and Scoop installers on Windows went out over plain HTTP). A C project sets its build type: `bui build` configures `build-release` with `CMAKE_BUILD_TYPE=Release` (it was unoptimized under Ninja and Make, which ignore `--config`) and `bui dev` builds Debug in `build`, so switching between them rebuilds nothing; Visual Studio and Xcode still get `--config`. A Lua project checks for CMake (the rock builds BUI with it) and runs LuaRocks with `--lua-version=5.4`, so a LuaRocks that defaults to another Lua installs the rock for 5.4. `bui doctor --fix` finishes a JavaScript or Python project made with `--no-install`: it runs the commands that add BUI and the tooling (`bun add ...`, `uv add blenderui`), where it ran `install` / `uv sync`, which had nothing to install. BUI's packages and the tooling are checked apart, so a tooling add (`tsx`, Biome ...) that failed after BUI's is offered again. A Python project is one whose `pyproject.toml` lists `blenderui` as a dependency (`[project]` dependencies or optional ones, `[dependency-groups]`, Poetry's), not one that has the word anywhere (its own name, a comment). `bui dev -- ARGS` in a pnpm project no longer puts a `--` before the arguments (pnpm 9 to 12 hand it to the script as an argument; only npm needs it). Every command `bui` runs gets the `PATH` it searches itself (the terminal's, then where installers put programs), so a tool installed a moment ago works in the next step (npm right after fnm installed Node.js failed). A `bui.toml` that does not parse is reported with the parse error (every command stops on it) instead of being skipped for a project further up, or none. `bui update` and `bui doctor`'s fix move a Rust or JavaScript project to a new 0.x release: they run `cargo add blenderui@NEWEST` and `add @blender-ui/...@latest` (as a C project's tag is moved), where `cargo update` and `npm update` stayed inside `^0.5`. The Unix installer adds `bui` to the login shell's own file, making it if it is missing (a new Mac has no `~/.zshrc`, and zsh does not read `~/.profile`, so `bui` was not found), and to `~/.bash_profile` when there is one (with `SHELL` unset, only to the files there are and `~/.profile`); it looks for the line of the folder it installs into, so a second install into another `BUI_INSTALL_DIR` is put on `PATH` too. On Linux and macOS the compiler check looks for a C++ compiler too (`c++`, `g++` or `clang++`): BUI's kit is C++, and a machine with only `gcc` passed the check and failed the build. `bui new` looks up the newest BUI release only for a C project (the one template that names it), so the other languages do not wait on crates.io.
- **`bui` makes Vue, D, C#, Go and Ruby apps** (`tools/bui`): `--framework vue` (Vue 3 single-file components through `@blender-ui/vue`, on Bun or on Node.js 22.15+, in plain JavaScript like Svelte; `bui doctor` checks the Node.js version of the Svelte and Vue loaders), and `--language d|csharp|go|ruby`, each as the existing languages work. D is a `dub.json` that `dub add blenderui` fills in (the newest comes from code.dlang.org; built with LDC); C# is a `net8.0` project that `dotnet add package BlenderUI` fills in (the newest comes from nuget.org); Go keeps one shallow checkout of the newest BUI release in `~/.bui/BUI` (the Go module needs the C sources beside it) and writes the `require` and `replace` lines into `go.mod`, then runs `go generate` to build the kit; Ruby is a Gemfile and `bundle add blenderui` into `vendor/bundle`. Each has its tools checked and offered for install (LDC and DUB, the .NET 8 SDK, Go 1.22+ with gcc or MinGW-w64 and the X11 headers on Linux, Ruby 3.1+ and Bundler), `bui doctor` and `bui update` check and move BUI to the newest version, and `bui init` adds the BUI dependency to an existing `go.mod`, `Gemfile`, `.csproj` or `dub.json` without touching the rest.
- **Ruby** (issue #5): the `blenderui` gem in `bindings/ruby`, a C extension over the kit's public C API (no FFI, nothing from the kit's internals). `BUI::Node` (properties by name, children, events by kind, Tk's `pack` / `grid` / `place`, menus, canvas items, text areas, images), `BUI::TreeItem`, `BUI::Context` and `BUI::Raster` (layout, input and rendering without a window, `save_png`), `BUI::Window` and `BUI.run` (native windows; the loop gives up the GVL while it waits, so other threads run, and `Window#update` / `BUI.on_main` reach the kit from them; Ctrl+C stops it), `BUI::Image`, themes, icons, `BUI.eval_number` and `BUI.file_dialog`, and `BUI::Builder`, which builds interfaces from blocks (`column { button("+") { ... } }`). The kit holds Ruby objects only as ids into a table the GC marks (objects may move); an exception in a handler comes out of the call that ran it, never through the kit's C frames; a handler may free its own node, its window or its context. `extconf.rb` builds the kit with CMake and Ruby's own compiler; `rake gem` packs the kit's sources (`vendor_c.py --dest`, which empties only a folder it made, marked `.vendored`, or an empty one). A menu action whose `respond_to?` frees the menubutton, the context or the owner raises `BUI::FreedError` instead of using it freed, and a window frees the root it made even when freeing its context raises. Tested headless, with native windows, under AddressSanitizer and with the GC running at every allocation and compacting. Examples: `counter.rb`, `todos.rb`, `hello.rb`, `headless.rb`.
- **Android: Dear ImGui.** `build.py --imgui [app.cpp]` builds a C++ ImGui app (`bindings/imgui`, any file that defines `bui_app_main`; the default is `platform/android/imgui_app.cpp`, a window with widgets and the demo; about 1.8 MB). Tap, slider drag and checkboxes run on the emulator. `bui_app.h` is usable from C++.
- **Android: JavaScript.** `python platform/android/build.py --js app.jsx` runs a React, Vue or Svelte (or plain `@blender-ui/native`) app on QuickJS in the APK (about 2.8 MB): `bui bundle app.jsx -o main.js` (new, bindings/node) makes the one script, `blenderui-qjs` is a library now (`blenderui_qjs::run`, the executable is a thin shim over it; `console.log` goes to logcat on Android) and `platform/android/js` is the staticlib that runs `assets/main.js`. Run on the emulator (counter in each framework). `bui bundle` and `bui build` refuse an output that is the entry itself (`bui bundle main.js` wrote the bundle over `main.js`).
- **Rust `app()`**: the root of an app, a `styled` `body` with no margin as tall as the window that scrolls when its content is taller (the window is not a scrolling document). `bindings/rust/blenderui/tests/app_root.rs`.
- **Android: smooth touch scrolling and a list demo.** The content follows the finger exactly (`BK_scroll_px`, new: the distance in pixels, not a wheel notch per touch event; raw `BK_EV_WHEEL` events carry it in `b`, Rust's `ScrollWheelEvent::pixels`, and scroll containers and the vlist follow it 1:1) and keeps going after the finger lifts with iOS's deceleration (0.998 per millisecond, the velocity of the last 100 ms). A touch at the right edge of a custom node is the app's own press and drag, so a vlist's scrollbar thumb drags by touch. The keyboard opens through the input method manager (the activity's view is not a text editor, so `showSoftInput` was ignored). The Rust demo has three tabs: the widgets, 10 000 000 rows and a chat of 100 000 messages (`blenderui::vlist`, only the visible rows exist). A press that turns into a scroll, and a touch the system cancels, end through `BK_cancel` (no click; a dragged value goes back) instead of a release far off the screen, which a dragged slider followed.
- **Android** (`platform/android`, `kit/intern/kit_window_android.c`, docs/android.md): the kit's native window host on a `NativeActivity` (no Java, no Gradle), implementing `BK_window_*` like the Windows and Linux hosts, so C, Lua and Rust apps are the code they would be on a desktop (`bui_app_main` is the only Android-specific entry; `Application::run` and `bui.open` work unchanged). Damage-driven software rendering that converts and locks only the damaged rectangles (idle: no CPU), touch (a tap clicks, a drag scrolls unless the widget drags, two fingers scroll), the soft keyboard, system-bar insets, system fonts (Inter left out), dp scale. `python platform/android/build.py [--lua DIR | --rust CRATE]` builds arm64-v8a and x86_64 and signs an APK (arm64: C 1.1 MB, Lua 1.4 MB, Rust 2.0 MB). `blenderui-sys` builds the kit for Android targets (`ANDROID_ABI`). Only Android-only branches and `if(ANDROID)` blocks changed elsewhere. Run on an x86_64 emulator; the arm64 builds were not run, and there is no GPU renderer or IME composition yet. A frame the surface does not take (a failed lock or post) is drawn whole again 32 ms later, or with the next frame that draws, without keeping the loop awake meanwhile.
- **Blender's screen: areas, regions and the operators on them** (`kit/intern/screen`, ported from Blender's `editors/screen`: `screen_geometry.cc`, `screen_edit.cc`, `area.cc`, `screen_ops.cc`, `screen_draw.cc`). A `"screen"` node holds `"area"` nodes on Blender's graph of shared vertices and edges. The user drags the edge between areas to resize them (Shift moves every aligned edge, Ctrl snaps to 24ths and to other edges, Escape or right-click cancels, areas keep `AREAMINX` and the header height), drags an area's corner to split it (Ctrl snaps), join it into a neighbor (overhangs are trimmed and closed), dock it beside or into any other area with Blender's preview, swap two areas (Ctrl) or take it out of the window (`BK_AREA_WINDOW`); right-click on an edge or a header opens Blender's area menus; Ctrl+Space maximizes and Ctrl+Alt+Space is focus mode. An area's children are regions (`"areaheader"`, `"sidebar"`, or a `"region"` of `header`, `tool_header`, `footer`, `asset_shelf`, `channels`, `nav_bar`, `toolbar`, `sidebar`, `execute`, `hud`) laid out by `region_rect_recursive`: they resize from their inner edge (toolbars snap to their columns), hide when dragged closed and come back from their tab, toggle with a `"hotkey"`, flip sides, and float over the main view where Blender's do (`"overlap"`). An area also works on its own. The arrangement is saved and restored as JSON (`"layout"`), drawn with Blender's rounded area corners and the theme's new `editor_border`, `editor_outline` and `editor_outline_active` colors. C API: `BK_area_split`, `BK_area_join`, `BK_area_dock`, `BK_area_swap`, `BK_area_close`, `BKScreenAxis`, `BKDock`, `BK_AREA_NEW` / `_CLOSE` / `_WINDOW`, and the events `BK_EV_AREA`, `BK_EV_MOVE` (a panel dragged to a new place) and `BK_EV_RESIZE` (a region resized). `tests/screen_test.c`.
- **Python: `Screen`, `Area`, `AreaSplit`, `Editor`, `Region`** in `bui.components` (new module `bui.components.screen`): a screen built from an `AreaSplit` tree or a saved layout, the areas the user makes filled by one factory per editor (which also list the header's editor-type menu), `on_change(layout)`, `on_window(area)`, regions with `size`, `hidden`, `side`, `overlap`, `resizable`, `maxsize`, `hotkey` and `on_resize(size, hidden)`, and `Area.split` / `join` / `dock` / `swap` / `close` / `maximize` / `focus` / `restore`. `Panel(pinned=, on_pin=, on_move=)`. `buipy.KitNode._take` gives a node the kit made a Python object.
- **`examples/screen_demo.py`**: seven editors (3D Viewport, Geometry Node Editor, Outliner, Properties, Timeline, Text Editor, Spreadsheet) with their regions in a Blender-like layout, saved between runs, to try every screen operation by hand.
- **Panels pin and report moves**: in a sidebar with category tabs, Shift+click on a header pins the panel (shown under every tab, `"pinned"`, `PNL_PIN`), a click on its pin unpins it, and a panel dragged by its grip to a new place reports `BK_EV_MOVE` (old and new index).
- **Rust and JavaScript screens**: `blenderui::screen` (`Screen`, `Editors`, `Editor`, `Region`, `AreaSplit`, `AreaRef`, `Axis`, `Dock`, `Side`; `<Screen editors={..} layout={..} saved={..} on_change={..} />` in `rsx!`), and `Screen`, `Editor`, `Region`, `AreaSplit` for React, Vue and Svelte, `createScreen` / `editorElement` in the native DOM API. The kit lays the areas and regions out (a transparent screen over the page draws the edges and takes the drags) and each region's HTML is placed at its rect, one render behind as container queries are. JavaScript has no area operations from code yet. A screen that goes forgets every area the kit has under it, those split since its last render too, so an `AreaRef` to one does nothing instead of reading a freed area. `tests/screen.rs`, `bindings/node/test/screen.test.js`.
- **Lua**: `area:split`, `join`, `dock`, `swap`, `close`, the `EV_AREA` / `EV_MOVE` / `EV_RESIZE` and `AREA_*` constants; `examples/split.lua` is a screen now (it used the uiLayout `split` node as if it were a split pane). **D**: `Node.split`, `join`, `dock`, `swap`, `close`, `onArea`, `onMove`, `onResize` and the declarations.
- **Rust: selecting text.** Text in elements is selectable like in a browser: press and drag across words, lines, elements and paragraphs, double-click a word, triple-click a block, `Shift`+click to extend, `Ctrl+A` (Cmd on macOS) for all, `Ctrl+C` to copy, `Esc` or a click elsewhere to clear. The highlight is the theme's `selection` color, drawn behind the text on the CPU and GPU renderers (while something is selected each text line holds one rectangle slot, so a change damages only the lines that changed; with nothing selected there is no extra work), the pointer is the I-beam over selectable text, and a drag that selected text does not click. `user-select` (`none`, `auto`, `text`, `all`, with `-webkit-user-select` / `-moz-user-select` and Tailwind `select-none` / `select-auto` / `select-text` / `select-all`) is implemented and no longer in the accepted-but-ignored list: `auto` follows the parent as in CSS UI 4. Text fields and other widgets keep their own selection; painted lists (`vlist`, `chat_list`) and canvases are not selectable and there is no autoscroll. `Window::selected_text`, `select_all`, `clear_selection`, `on_selection_change` and `read_clipboard` expose it; `examples/selectable.rs` and `tests/selection.rs` show and test it.
- **Editor extensions** (`addons/`): `bui-vscode` (a TextMate injection grammar for `rsx!` / `view!` bodies in Rust files, with Tailwind-aware `class` strings, snippets and class completion) and `bui-zed` (a BUI RSX language for `.rsx` files and snippets; Zed cannot extend its built-in Rust macro injections, so `rsx!` inside `.rs` files is not highlighted there). Both GPL-3.0-or-later.
- **GPU render targets: effects that draw into textures, with feedback.** `RenderTarget::new(w, h, TargetFormat::Rgba16F)` (C: `BUI_target_create`) is a texture an effect draws into instead of the window, the way Blender draws into a `GPUTexture` attachment through a `GPUFramebuffer`. It is a registry texture (same ids, `BUI_texture_free` frees it) with no CPU copy, in `Rgba8`, `Rgba16F` or `Rgba32F`, made on the device on first use. `Painter::effect_to` (kit: `BK_ITEM_PASS`, C: `BUI_raster_effect_to`, `BUI_raster_target_clear`) records a pass; passes run in order with the frame's other draws, so a pass that fills a target comes before the pass that samples it, and a feedback loop (a simulation: burn state, fluid, velocity) ping-pongs between two targets. A pass runs when its whole canvas is redrawn, once, before the canvas's ordinary items; one that names its own target as an input is refused. The effect dialect gains `input_raw(i, texel)` (bilinear, not premultiplied: data, not pictures) and `input_load(i, texel)` (one exact texel). `GpuTarget::draw_to` and `clear_target` do the same off-screen, for tests (`tests/render_target.rs`). Direct3D 11 is tested; the OpenGL backend (Linux) has the same code and has not been run. Sprite (point) draws, which the original WebGL burn used for sparks and ash, are not here yet.
- **GPU effects: run your own shader.** A canvas item (`BK_ITEM_EFFECT`, Rust `Painter::effect`) runs a pixel shader of the app's over its box on the GPU renderers, in paint order, clipped and premultiplied like the rest. The source is one portable dialect, GLSL with a small compat set (`vec4 effect(vec2 p)`, `box_size`, `U[i]` floats, `input_color(i, texel)` over up to 8 BUI textures); Direct3D 11 compiles it at run time through `d3dcompiler_47.dll` loaded dynamically (nothing to link, no SDK), OpenGL through the driver, and the compile/link log is returned by `BK_effect_error` / `ShaderEffect::error`. Where the GPU cannot run it (software raster, no compiler, a compile error) the item's image is drawn instead, so an effect has a CPU path too (the distortion wave, `bui-wave`, renders the same frames on the CPU, over every core, and on the GPU through this item; the two agree to within 1/255). `BK_effect_create` / `BK_effect_free` (= `BUI_effect_*`), `BUI_raster_effect`, Rust `ShaderEffect`, `Painter::effect`, `Painter::is_gpu` and `GpuTarget` (off-screen GPU frames). The macOS renderer has no effects yet (it draws the fallback).
- **Rust: the virtualized list takes your own items.** `blenderui::vlist` is presented and re-exported as a general variable-height view (feeds, logs, cards, chats): a `Record` carries opaque `data` bytes, `ItemPainter::hit` and `VariableList::on_item_hit` tell you which part of an item was pressed, `Measurer::estimator` has a default, and `examples/vlist_cards.rs` is a non-chat list of task cards, with the chat as one shipped look.
- **Rust: the pointer over plain content renders nothing.** Moving over, pressing and releasing on elements nothing answers to (no listeners, `.hover()` / `.active()` / `.focus()` refinements or Motion props on them, no `:hover` / `:active` / `:focus` rule in the sheet; the user-agent sheet's `a:hover` counts) no longer renders the whole window: each hover change and each press and release used to rebuild, cascade and lay out everything. Clearing a selection with a click on a page of 12,000 words takes 3 ms instead of 31, a drag-select across it 11 ms instead of 61 to 108. A selection change is drawn on the next frame as a redraw is (it did not reach a native window by itself: the hover renders hid that).
- **Windows: an animated window can be dragged.** A window that asked for a frame every frame left its title-bar drag (and a resize) without a mouse to follow: posted frames come before input, and the frame loop took the move loop's own mouse messages. Frames asked for inside the user's move or resize loop now come on a timer, which is served after input, and the loop's messages are left to it.
- **Themes carry keys of your own.** A color or a number in a theme's `colors` that BUI has no field for (`"muted.foreground": "#8696A0"`, `"bubble.radius": 14`) is kept as the theme's own and read back by that key with `theme_color` / `BK_theme_color` and `theme_value` / `BK_theme_num` while the theme is in use, so an app's colors live in the same file. They are not drawn by BUI and `BK_theme_ignored()` still counts them.
- **Textareas that grow, and fields that take their CSS colors.** `field-sizing: content` (`field-sizing-content`) makes a browser-look `<textarea>` wrap at its width and be as tall as its lines (at least `rows`, at most `max-height`), so a message box starts as one line and grows. Browser-look `<input>` and `<textarea>` take their own CSS `color` (a `text-white` equal to the parent's was dropped before) and `background-color`; a textarea with `border-style: none` draws no frame, as an input does. A growing textarea shows whole lines up to its `max-height` (no half-drawn line at the edge, no gap under the last one). A growing textarea's CSS padding is the inset of its text (the box was the lines plus the padding, with the text drawn at the top, leaving a gap below). The textarea's `rows` attribute now applies (it was ignored in markup), and a growing textarea that reaches `max-height` shows Blender's text-box scroller (drag it, or use the wheel). Textareas without `field-sizing: content` are unchanged.
- **Rust: props as a struct.** `#[component] fn chat(ChatProps { title, .. }: ChatProps)` uses a `#[derive(Props)]` struct as the component's props (the builder and its missing-prop errors come from the derive), so props are declared once; `<chat ... />` is the tag.
- **Rust: optional component props take an `Option`.** `<C x={maybe} />` passes an `Option<T>` through and `x={None}` leaves the prop out, next to the plain `x="lit"`. A missing required prop is now reported on the tag (`<Card />`) as ``missing required prop: `title` `` instead of on the whole `rsx!` with the builder's type name.
- **Rust: `Option<T>` is an element.** `None` renders nothing (siblings stay in place) and `Some(x)` renders `x`, in the builder API (`.child(cond.then(|| div()))`) and in `rsx!` (`{ cond.then(|| <p>"hi"</p>) }`, `{ maybe_title }`), so conditionals are one-liners and an `else { div() }` placeholder is not needed.
- **Controls inside node-editor nodes** (issue #38): a node can hold a push button, a checkbox and a dropdown in its body,
  between the outputs and the inputs, as Blender's node buttons do (`node_update_basis_buttons`, `draw_buttons`). The kit's
  node items take `"b|Label"`, `"c|Label|0 or 1"` and `"d|Label|index|Option;Option"`; a press or change is a node
  `BK_EV_CHANGE` with `a = 5` and `b` the control's index. Python: `Node(..., controls=[("button", "Run"),
  ("checkbox", "Wireframe", True), ("dropdown", "Mode", ["Fast", "Exact"], 0)])`, `node.control_value(i)` and
  `on_change(node, "control", (i, value))`. A class can now take the item picked from a menu it opened (`popup_pick`).
  Arbitrary child layouts in a node are not done yet.
- **Python components:** `TextArea(value="", *, rows=None)` puts the kit's multi-line `textarea` in `bui.components`
  (`value`, `set_value`, `on_change` on every edit; the node's `ta_*` methods edit by byte offset), and
  `FileBrowser(directory, *, file, mode, multiple, filters, button, on_change, on_submit)` embeds Blender's File
  Browser in any layout (`directory`, `file`, `hidden`, `state`, `result`, `execute()`, `cancel()`, `refresh()`);
  `bui.filebrowser.ask` now builds its window from the same component. Every component can edit its children after
  it is built: `insert(index, child)`, `remove(child)`, `replace(old, new)` and `clear()`, working where `add` does
  (a `Panel` or `Popover` edits its body). This is what a renderer that keeps a live tree in sync with a changing
  description (for example an A2UI surface) needs.
- **Node editor height:** the `nodeeditor` node's natural height follows its `"height"` (units; 14 when unset)
  instead of always 14 units, and `NodeEditor(height=...)` sets it.
- **JavaScript: `@blender-ui/vue`**, Vue 3 in native windows. A custom renderer (Vue's `createRenderer`) over `@blender-ui/native`, so Vue's own runtime and compiler run unchanged: `.vue` single-file components (`<script setup>`, TypeScript, scoped `<style>`), refs, `v-model` (inputs, checkboxes, radios, selects and the Blender widgets), `v-if` / `v-for`, slots, `provide` / `inject`, plugins through `createApp(...).use()`, `Teleport`, and Blender's widgets as components. `node --import @blender-ui/vue/register`, Bun and `bui build` (a Bun plugin) compile `.vue` files, cached in `node_modules/.cache/@blender-ui/vue` (a cached start never loads Vue's compiler: Node.js reaches its first frame in 125 ms, not 209); `require()` and `import` both work. Benchmarks (`bench/cells.js --vue`, `bench/startup.js --vue`) and a Vue task-list screenshot are in the docs. `<Transition>`, `v-html` and DOM-based component libraries don't work; bindings/vue/README.md lists it.
- **`@blender-ui/native`:** `el.style.display = 'none'` and the other CSS properties as camelCase properties of `el.style`, as in a browser (they were silently ignored); `host.styleRegistry()`, the registry of components' scoped `<style>` blocks that the Svelte and Vue bindings share.
- **D: `dub add blenderui`.** A root `dub.json` (a thin recipe that hands over to `bindings/d`, so there is one recipe to keep up to date) lets code.dlang.org serve the package from the repository at each `v*` tag, and a path dependency on the repository root works as well as one on `bindings/d`. The release is checked by consuming it the way a registry user does (`"bui": "~>x.y.z"`).
- **D bindings** (`bindings/d`): a DUB package with raw `extern(C)` declarations for the whole kit, GPU and stable C API, plus idiomatic wrappers for nodes, contexts, windows, menus, rasters, images, video, canvases, trees, text areas, custom nodes and themes. The kit is built through CMake from `preGenerateCommands`, ownership follows the Python binding's reference-hook model, and `dub run --config=test` covers the wrappers, raw API, events, menus and host errors end to end. Examples: `hello.d` and `headless.d`.
- **D HTML, CSS and RSX** (`bindings/d`): `bui.html` adds an `Element` tree and tag constructors, `bui.css` a selector cascade with a practical CSS subset, and `bui.rsx` a compile-time `rsx!` mixin that lowers markup and `{expression}` values to `Element` calls. `Document` realises the styled tree as kit nodes with flex, grid and table layout, widgets, dynamic `:hover`/`:active` states through `Element.setState` and `Document.restyle`, and in-place text updates through `Element.setText`. Tag constructors use `body_`, `template_`, `object_` and `select_` where D or the existing API already uses the name; markup keeps the HTML spelling. `dub run --config=rsx` opens the new example, and `--config=test` covers the cascade, realiser and RSX. The D wrappers also follow the kit's current header: focus callbacks, `Context.hitAt`, custom theme files, text shadows, font size and transparent rasters.
- **Lua bindings follow the kit's header** (`bindings/lua`): custom nodes got their callbacks (`on_event` with a table of `type` / `x` / `y` / `button` / `mods` / `clicks` / `wheel_x` / `wheel_y` / `text` / `keysym`, `on_frame`, `on_draw` drawing through the new `bui.draw_widget` on a window's `win:raster()`, `on_free`), canvas items got `canvas_add` / `canvas_put` / `canvas_truncate` and the image and effect fields (`rgba`, `imbuf`, `src`, `fit`, `frame`, `video`, `family`, `text_flags`, `clip`, `no_hit`, `effect`, `effect_inputs`, `effect_floats`, `bui.ITEM_EFFECT`), and the module gained `bui.effect_create` / `effect_free` / `effect_error` and `bui.texture_free` (GPU effects), `bui.file_dialog`, the recent-searches calls, the IME trio on the context (`ime_event` / `ime_state` / `ime_composing`), `ctx:configure`, `node:ctx()`, `bui.set_font_size` / `font_size`, `bui.set_text_shadow` / `text_shadow`, `bui.text_width`, `bui.theme_mode` / `theme_generation` / `theme_ignored` (a theme's own keys read back by `theme_color` / `theme_value`), `bui.set_gpu_default` / `gpu_default`, `bui.wake_init` / `wake` / `set_keep_alive` / `set_stop_check`, `bui.image_from_rgba` / `image_from_argb`, `imbuf:texture` / `texture_update`, `video:set_listener` / `texture`, `bui.Anim(data)` stepping a GIF frame by frame, and the window's `on_focus` / `on_timer` callbacks. New constants: `ITEM_EFFECT`, `CUSTOM_*`, `IME_*`, the full `WIDGET_*` / `WS_*` set with `CORNERS_ALL`, the missing cursors, image formats and `FONT_*` text flags. `tests/test_kit.lua` covers the new surface; every suite passes.
- **Qt syntax:** containers drawn the Blender way (`QStackedWidget`, `QToolBox` as Blender panels, `QSplitter` with region edges to drag, `QToolBar`, `QDockWidget`, `QTabBar`, and `QMainWindow.addToolBar` / `addDockWidget` / `setStatusBar`); model/view (`QStandardItemModel`, `QStringListModel`, the abstract models, `QListView`, `QTreeView`, `QTableView` in Blender's tree list); real `QMessageBox` and `QInputDialog` dialogs; `QSettings` (an INI file with Qt's groups and arrays), `QKeySequence`, `QShortcut` and `QClipboard`; `blockSignals`, dynamic properties, `findChildren`, point mapping, `showEvent` / `hideEvent` and the descriptive properties on every widget. Actions shared by menus, tool buttons and shortcuts (`QAction` with visibility, data, tips and shortcuts bound on its window, `QActionGroup`, a real `QToolButton`, menu sections and corner widgets, `triggered` up to the menu bar), `QButtonGroup` ids, Qt's full layout API (`QBoxLayout` directions, `insert*`, `takeAt`, `replaceWidget`, `QSpacerItem`, grid cell queries and minimum sizes, `QFormLayout` rows), `QDialogButtonBox` (which `QMessageBox` and `QInputDialog` now use), `QAbstractSpinBox`, validators and `maxLength` on `QLineEdit`, spin box prefix / wrapping / special value text, slider tracking and page steps, combo box icons, models and popups, checkable `QGroupBox`, `QFrame` boxes and lines, a `QStatusBar` with permanent widgets, window states, opacity and size limits through the host, `startTimer`, `QFontMetrics`, `QPalette` from Blender's theme, `QCursor.pos`, `QScreen`, and the context-menu policies. Dates and times: `QDate`, `QTime`, `QDateTime` with Qt's format strings, `QDateTimeEdit` / `QDateEdit` / `QTimeEdit` as Blender's aligned number fields, and `QCalendarWidget`. Measured by the new `tools/qt_coverage.py` against Qt's headers: 57% of the core widget classes' methods (was 21% by the same count), 37% across all 142 classes.
- **Kit:** a `select` node flag draws a button held in (Blender's `UI_SELECT`, for checked push buttons), and a separator with `vertical` draws its line across a row (`uiButSeparatorLine.is_vertical`).
- **Sound in video.** A `<video>` plays its audio track on the default output (WASAPI on Windows, CoreAudio on
  macOS, PulseAudio / PipeWire on Linux, each loaded at run time), decoded by the same OS backend as its frames,
  and the frames follow the sound as Blender's AV-sync does. The sound plays on while the video is off screen and
  the picture catches up when it shows again; sound that starts late (an output waking up) moves to where the picture
  is, never the other way round; on Windows the stream skips the system's audio effects (RAW) so it opens in about half the time
  (opt in with `audio_effects`: `BK_video_set_audio_effects`, Python `audio_effects=`, Rust `set_audio_effects`,
  the `audioeffects` attribute, Lua; or `BUI_AUDIO_EFFECTS=1` for every video), and only about 20 ms is queued ahead of the speakers, so pausing is heard
  almost at once. New `BK_video_set_muted` / `muted`, `BK_video_set_volume` / `volume` and `BK_video_has_audio`, in Rust
  (`Video::set_muted`, ...; the HTML `muted` attribute), Python (`muted`, `volume`, `has_audio`; the component's
  `muted=` and `volume=`) and Lua; the Blender-style controls get a mute button. Videos autoplay with sound now
  (they were silent): mute one with `muted`. Tested on Windows; the macOS and Linux outputs are written against
  their documented APIs and untried.
- **Rust: `on_key_press`, `scroll` from any source, and what leaves the tree.** `keypress` follows `keydown` for a key that
  types. `scroll` fires for every scroll container that moved (also `set_scroll_offset` or a layout change), not only the wheel.
  When the element that holds the pointer is removed, `pointercancel` and `lostpointercapture` go out and the capture ends;
  a removed focused element no longer keeps the focus.
- **JavaScript: the whole set of HTML events.** `addEventListener` now takes `dblclick`, `auxclick`, `contextmenu`, `mouseover`/`mouseout`,
  every `pointer*` event, `keypress`, `focus`/`blur`/`focusin`/`focusout`, `scroll` and Blender's `pressdrag`, with the capture
  phase (`{ capture: true }`, `once`, `event.eventPhase`), `buttons`, `pointerId` / `pointerType`, and `el.setPointerCapture()` /
  `releasePointerCapture()` / `hasPointerCapture()`. The native listener mask is now two words (`LISTEN` carries 62 bits), and the
  window's own `focus` / `blur` are told from an element's by the target.
- **Rust: Blender's press-drag.** `on_press_drag` (`PressDragEvent`, `DragDirection`, `DRAG_THRESHOLD`): once per press, from the first
  move more than 3 pixels from where the button went down, with the direction to the nearest of eight, as Blender's
  `KM_PRESS_DRAG` and `WM_event_drag_direction` (`wm_event_system.cc`, `wm_event_query.cc`).
- **Rust: every HTML event, with capture and bubbling.** A listener for each `on*` event: `on_double_click`,
  `on_aux_click`, `on_context_menu`, `on_mouse_enter` / `leave` / `over` / `out`, the pointer events
  (`on_pointer_down` / `up` / `move` / `enter` / `leave` / `over` / `out` / `cancel` and the pointer capture pair, with a
  `PointerEvent`), `on_focus` / `blur` / `focus_in` / `focus_out`, `on_scroll` and `on_wheel`, and a `_capture` twin of
  each (`onClickCapture` in `rsx!`) for the pass from the root down to the target. `cx.stop_propagation()` ends the pass it
  is in. `window.set_pointer_capture(cx)` holds the pointer for an element, so a drag keeps hearing the moves and the
  release outside it; `on_mouse_event` / `on_key_event` / `on_window_event` hear every event of a kind in the window, in
  both passes, as gpui's `on_mouse_event` does (`DispatchPhase::Capture` / `Bubble`). A press fires `pointerdown` before
  `mousedown`, and a move `pointermove` before `mousemove`. One listener list per element holds them all (a frame
  skips the walk for kinds nothing listens for). The touch and trackpad gestures (`on_pan`, `on_pinch`, `on_rotate`) go
  through both passes too, with their `_capture` twins. Not there yet: the `touch*` events, drag-and-drop, clipboard, media
  and CSS animation events. `App::simulate_button` clicks with the middle or secondary button in tests.
- **Animation: GSAP and Motion on one engine** (feature `anim`, on by default; `BUI_ANIM` in CMake). One C engine
  in the kit (`kit/intern/anim`, `BUI_anim.h`) runs every animation, so Rust, JavaScript, Python, Lua and C animate
  the same way and none carries its own. Eases: every name of GSAP, Motion, CSS and Blender, `cubic-bezier()`,
  `steps()`, `linear()`, SVG paths and registered curves (bezier curves are a 256-point table; the powers and
  `cos` are polynomials). Springs (stiffness, damping, mass, or `duration` and `bounce`) and inertia are solved in
  closed form, so a frame reads the value at its time and the result doesn't depend on the frame rate; an
  interrupted motion hands its position and velocity to the next. Tweens and timelines take GSAP's position strings
  (`"<"`, `"+=1"`, labels, `"50%"`), stagger, repeat, yoyo, time scale, overwrite and callbacks, and the engine keeps
  them in one dense array with a per-target index (killing a target's motions touches only those). Reduced motion
  makes every motion jump to its end.
  - **Rust:** `<motion.div>` in `rsx!` with `initial`, `animate`, `exit`, `transition`, `variants`, `whileHover`,
    `whileTap`, `whileFocus`, `whileInView`, `whileDrag`, `drag` (with `dragConstraints`, `dragElastic`,
    `dragMomentum`) and `layout`; `presence` (AnimatePresence); motion values (`use_motion_value`, `use_spring`,
    `use_transform`, `use_velocity`, `use_scroll`); `gsap::to / from / from_to / set / timeline` and
    `motion::animate`. `{{ }}` (and `vars!{}` outside `rsx!`) is an object of values; one made of literals is a
    `static` read once per call site. A frame that only animates skips the view render, the cascade and layout
    and repaints only the elements that changed; it is not allocation-free yet (see "What a frame costs" in
    `docs/animation-api.md`; the Rust side is being tightened). `examples/site_motion.rs`.
  - **JavaScript and React:** `@blender-ui/native/gsap` and `@blender-ui/native/motion` (`animate`, `motionValue`,
    `stagger`), Motion's props on every element (`el.setMotion`), `@blender-ui/react/motion` (`motion.div`,
    `useMotionValue`, `useSpring`, `useTransform`), and `el.animate()` (Web Animations) now runs for real.
    `app.advanceClock(ms)` steps animations frame-exactly in tests. An element removed while it has an `exit` animates out before it goes (`AnimatePresence`); no `layoutId` yet.
  - **Python:** `bui.gsap` and `bui.motion`; `QPropertyAnimation`, `QVariantAnimation`, the animation groups and
    `QEasingCurve` of Qt syntax run on the engine too. Components take `initial`, `animate` and `transition`.
  - **Lua:** `bui.gsap` and `bui.motion`. **C:** `BK_tween`, `BK_timeline`, `BK_spring_*`, `BK_ease_*`, and
    `BK_anim_node` for kit widgets.
  - Docs: the website's Motion and GSAP pages for Rust, JavaScript, Python and Lua (with Svelte transitions in the JavaScript page); `docs/animation-api.md` (status of every entry point, the numbers contract, what a frame costs).
  - Examples: `examples/animation/` (a hero intro, a card grid, magnetic buttons, a marquee with drag and an equalizer).

### Changed
- **Rust: boxes lay out at fractional positions, as in a browser.** A flex item a quarter of 190px is 47.5px wide (it was rounded to 48), and `element_bounds` reports what `getBoundingClientRect` would. Painting snaps each edge of a box's background, border and image to its nearest device pixel, so edges stay crisp and neighbouring boxes still meet; a canvas's own drawing stays anti-aliased, as a browser canvas.
- **Rust: pointer events cost less.** The hit test keeps an index of every box's subtree and the rectangle around it
  (built on the first hit test of a frame, dropped when a redraw or a scroll moves boxes) and skips the subtrees a point is
  not in; an event kind nothing in the frame listens for skips the walk, window-wide listeners have a list of their own, and
  a move that ends over the same elements stops after the hit test without allocating. 3000 boxes: a move 46 to 12 µs, a
  click 130 to 57 µs (`examples/events_bench.rs`, headless, release, against main before the event API).
- **Kit: a layout arranges only the nodes that changed.** A node is arranged again when it or a node under it measured again, or when its place changed; the rest keep their places. A frame where one label changes among 3300 nodes: 0.26 ms instead of 0.31 ms. A change of theme, scale or font still arranges every node.
- **Kit: a layout change redraws only what moved.** A layout used to redraw the whole window. Now each widget's
  place on screen is compared with where the last frame drew it, and only widgets that moved, resized, appeared or
  disappeared are damaged, at both places (only a window resize still redraws everything). One label that grows in
  a 1280×1440 column: 0.14 ms instead of 4.5 ms. `BUI_CHECK_DAMAGE=1` draws each partial frame again in full and
  reports missed pixels; `tests/damage_test.c` checks added, removed, hidden, collapsed and tab-switched widgets
  (with the check off, whatever the environment). A property that changes what a widget draws but can keep its
  place (`icon`, `font_scale`, a tab, `scroll`, a grid view's `tile`, a text area's padding, a file browser's
  folder or filters) redraws the widget as well.
- **Kit: a changed node measures again, not the whole tree.** The natural-size cache no longer restarts on every layout. A property write, a value change, an animation step or a child change marks the node and its ancestors stale (a write before its setter runs, since a change handler may free the node); theme, scale and font changes still reset every node. A frame where one label changes does about 20% less work (3000 rows, measured by instruction count); a frame where every label changes is unchanged, because each label is measured once either way. No extra memory: `nat_gen` is the mark.
- **Rust: layout styles by index, declarations in one allocation.** The layout tree held its shared taffy styles
  behind reference counts; they are entries of a table the tree owns, and a node holds an index (the table drops
  the styles no node uses once it holds 4,096, then twice what it kept, so a page of more live styles does not
  compact every frame). An element's style calls reserve room for twelve declarations
  instead of eight, so the nine of a typical cell are one allocation, not two. A grid of 3,000 cells runs 2.0%
  fewer instructions per frame and touches 130 fewer pages. Nothing changes in the API or in what is drawn;
  `compacting_the_style_table_keeps_frames_equal` checks frames while the table is compacted.
- **Rust: declaration and child buffers are reused between frames.** An element's style calls and child list
  each took a heap allocation that the next frame's build freed; the built elements now give the buffers back
  (up to 8,192 of each, a few bytes per element) and the next render takes them. A grid of 3,000 cells that
  changes every frame runs 2.1% fewer instructions and uses 8% less CPU per frame. Nothing changes in the API or
  in what is drawn. A pointer shortcut for equal CSS strings saved 0.35% of the instructions and was not kept.
- **Rust: boxes outside the view are not painted.** A box whose bounds, with its shadows, outline and (for text) a
  margin of one em and its letter spacing per byte and its decorations' offset, thickness and style, lie outside the window and its clip makes no paint items. Frames with effect layers,
  an active text selection, list markers and widgets are painted as before. A page of 3,000 cells in a clipped
  container uses 6% less CPU per frame; a page that fits the window is unchanged. The paint order is kept between
  frames, not allocated again. `boxes_outside_the_view_leave_the_view_unchanged` compares the view with the same
  page drawn with all of it in view.
- **Rust: smaller boxes and layout nodes.** A box held its widget spec inline (320 bytes) although few boxes are
  widgets: it is behind a pointer now, and a box is 240 bytes instead of 528. Layout nodes shared nothing: each
  held its own 560-byte taffy style; nodes with the same computed style and form point at one (`Rc`, in our own
  tree, taffy is not changed), and a node is 696 bytes instead of 1,248. A grid of 3,000 cells touches 9% fewer
  pages and 3 MB less memory, and its first frame takes about 3 ms less (47.5 to 44.4 ms median); a frame that
  follows runs 2.6% fewer instructions. `box_node_stays_small` and `node_stays_small` keep the sizes.
- **Rust: the interaction state uses the crate's fast hasher.** The hover, active and focus sets, the scroll,
  checked and `details` maps and the box-by-key map used the standard library's SipHash, looked up about three
  times per element per frame; they use foldhash like every other map now (`KeySet` next to `KeyMap`). A grid of
  3,000 cells runs 1.4% fewer instructions per frame.
- **Rust: style sharing hashes a declaration as one number.** The cascade looked a style up by hashing every
  declaration token by token (about 140 instructions each, with the unit text hashed byte by byte); each declaration
  is one cheap fingerprint now, and equal declarations still hash equal, borrowed text or owned. A grid of 3,000
  cells runs about 6% fewer instructions per frame; the GPU renderer's frame time drops by about 4%, the CPU
  renderer's does not change within the measurement noise.
- **Rust: an element's first child reserves one slot, not four.** `.child()` on an element without children
  allocated four 136-byte slots (544 bytes) for the common single text child; a leaf now takes 136 bytes. A grid of
  3,000 cells allocates 1.2 MB less per frame.
- **Qt `QSplitter` and tkinter `PanedWindow` are screens**: their panes are areas with Blender's edges between them (rounded corners, the editor border, the edge highlight, Escape cancels), dragged by the kit instead of Python sash widgets (`_Sash` is gone). Sizes asked for (`setSizes`, `paneconfigure(width=)`) are placed exactly once the splitter has a size, the last pane taking the rest; after that the edges move as Blender's do, proportionally with the window. `handleWidth()` is Blender's border; `setHandleWidth`, stretch factors, `sashwidth` and `minsize` no longer change the layout.
- **Python's `Area` is the kit's `"area"` node** and lives in `bui.components.screen` (still exported from `bui.components`; `bui.components.containers.Area` / `AreaHeader` / `EDITOR_TYPES` are gone). Its header is a region now, and it takes regions (`toolbar=`, `sidebar=`, ...).
- **Lua's `node:set` returns whether the node took the value** (it returned nothing).
- Keys reach what is under the pointer when no widget is hovered (Blender's area and region keymaps), and the right button cancels a drag as Escape does.
- A panel dragged by its grip only moves among the panels shown (in a tabbed sidebar it could land after a panel of another tab).
- **Breaking default: videos play with sound.** A `<video>` / `BK_video` autoplays with its audio track now (it
  was silent): set `muted` (HTML attribute, `BK_video_set_muted`, `Video(muted=True)`, `Video::set_muted`) for a
  silent one. Closing a video no longer waits for its audio device (the stream is released on a thread of its
  own); a video with no output at the time retries every 5 s; a Rust `<video>` element that leaves the tree stops its
  sound; platforms without PulseAudio / GStreamer (not Linux or BSD) build with silent video. Only the first
  audio track plays and each video with sound owns one stream and thread.
- **Rust: CSS animations and transitions are redraws, as Motion's values are.** A frame of an animation of values that only paint (opacity, colours, shadows, filters, `transform`, `translate`, `rotate`, `scale`) no longer renders the view, cascades or lays out: the keyframes are resolved against the element's style once, at a full frame, and each frame looks up a segment, blends, and repaints the boxes that changed. 300 rows with running transitions cost 0.6 ms a frame of BUI work, 40 rows of animated `scale` 0.13 ms. Values that change layout, and inherited values on an element with child elements (`text-decoration-color` among them), still render full frames. Motion's values go over the CSS values of the same frame (a CSS rotation under a Motion scale keeps turning), animations move on while a scroll glides, and a discrete value at an explicit 100% key holds at the end. [docs/effects-performance.md](docs/effects-performance.md)
- **Rust: a transform that only moves and scales is drawn as vectors.** `scale` and axis-aligned `transform`s map what the element paints (text at the scaled size, rectangles, images, radii, clips: a clip through the transforms of the box that clips) instead of rasterizing its subtree into a CPU layer and resampling it; turns, skews and mirrors still take a layer, and so does a non-uniform scale over text (a text item scales by one size).
- **Rust: blur is fast.** A wide blur works at its own resolution (σ/3: the 64 px blur of a 1680×1200 cover is 441 times fewer pixels, rasterized, filtered and turned, and drawn stretched by the renderer); narrow blurs are three integer box blurs on planes of bytes that the compiler vectorizes; layers stay in premultiplied ARGB (the kit's image format) from the rasterizer to the image, with no division; and layers are cached in three stages (raster, filtered, image) by keys relative to the layer, so a layer that only moves is never blurred again, a turning one only turns, and an animated radius reuses its raster (radii rounded to ¼ device pixel). The turning blurred cover went from 5 s a frame to 2.1 ms, an animated radius on 7 lines from 155 ms to 4.7 ms. `BK_canvas_rasterize` (internal, declared in the sys crate) now writes premultiplied ARGB words. `tests/perf_effects.rs` measures it.
- **Rust: turns and skews on the GPU.** A layer with a `rotate`, a skewed or mirrored `transform` (any 2×3 matrix) is turned by the GPU renderer (a `BK_ITEM_EFFECT` shader over the layer's texture of premultiplied texels, sampled bilinearly as the CPU samples them, so faded edges don't darken; the display list that draws it holds the texture, so another window's paints can't free it) instead of being resampled on the CPU each frame: the layer is rasterized and filtered once, and a turning frame only moves four corners. Without a GPU the CPU turn is used. `tests/gpu_turn.rs` checks that both agree.
- **Rust: `Window::scroll_into_view(id, at, glide)`.** Scrolls the element's scroll container so the element sits at `at` (0 top, 0.5 middle) of it, resolved after layout in the same frame, either as a jump or as a glide of `glide` seconds (eased like `cubic-bezier(0.25, 1, 0.5, 1)`, cancelled by the wheel or a scrollbar drag). It replaces reading `bounds_of` and setting the scroll in a second render. Scroll frames stay cheap while animations run.
- **Rust: `hooks::update_untracked`.** Sets a signal without rendering its readers (for values that only an event handler reads back).
- **Rust: `scrollbar-width: none`.** A scroll container with it scrolls with no bar drawn and no bar to grab.
- **Rust: `App::resize_window(id, size)`.** Resizes a window as a user drag does (a headless window at once), for tests and benchmarks of resizing.
- **`BUI_PROFILE=each`.** Prints every frame's phase times and their total, not a 60-frame average, so one slow frame (a resize, a first open) shows.

### Fixed
- **Closed windows were never freed.** A window kept its kit tree, context, raster (about 15 MB at 2x), caches and root view until the app quit, so an app that opens and closes windows grew without end (a run rendering the 871 chart examples one window each died at about 475). A closed window is freed now once its close hooks have run and the system has destroyed it, its root view with it (`tests/window_memory.rs`: 200 windows return every C block and all but a few bytes each). Also: `children(..)` takes its list from the spare pool as `child` does (each frame kept one more), the computed-style store is capped at a few times what a page needs instead of 20,000 styles, and the image-crop cache no longer answers for a freed image whose address was reused.
- **A checkbox or radio the user clicked ignored the app from then on.** The user's state held over `checked` for good (a browser's "dirty" checkedness), so radios kept in app state showed the wrong one after a click and a later change from code. The user's state now holds only until the app gives the control another `checked`; from then the app's value does, as a framework controls an input.
- **A highlighted span hid its later words.** The words of a text draw as one run from the first word, and each later word painted its inline box's fragment (a background, a border) after that, over the run's text: `<span style="background:…">sel only text</span>` showed "sel". A word whose inline box paints a fragment starts a run of its own now.
- **Simulated input reached listeners late.** `App::simulate_*` queued the kit's events until the kit call returned, so a key listener's `prevent_default` came after Blender had already acted on the key (a hovered slider reset by Backspace, a widget undo on Ctrl+Z). The kit's events reach the listeners during the call now, as the native loop delivers them, so headless runs behave as windows do.
- **A field replaced by its own Enter crashed a headless run.** A listener that re-keys the field it handles (a composer cleared after a send) re-rendered at once, freeing the widget the kit was still handling. A render waits until the kit's call returns now, as a window's next frame does.
- **Keys were lost after a click rebuilt the widget under the pointer.** A button whose click replaced it (a "New page" that rebuilds its region) left the kit hovering nothing, so the keys typed next reached no listener until the pointer moved. A key goes to what is under the pointer then, as Blender sends it to the region under the cursor.
- **A drag jumped to (0, 0) when the pointer came off one of Blender's widgets.** The kit's enter event carries no position, and the page took it for a move to the window's corner (pointer and mouse moves, a hover test there). An enter moves nothing now; the motion after it does.
- **Anonymous boxes repeated their owner's `overflow`, `clip` and `translate`.** Inline content after a block (a canvas, loose text) sits in an anonymous line box that carries its owner's style, and that box clipped to itself again (a canvas in an `overflow: hidden` box with a sibling block painted nothing), scrolled again and moved again by the owner's `translate`. Only boxes with a style of their own (`owns_style`) apply them now.
- **Rounded gradients came out square in a layer, and layers slowed to a crawl.** A clip under a device pixel tall is empty; `BK_canvas_rasterize` (what draws a layer: a turned, scaled, filtered or clipped box) took an empty clip as no clip at all, so each thin row that rounds a gradient's corners drew the whole gradient. Turned and blurred rounded boxes lost their corners, and a page of them took seconds a frame (minutes headless). It skips them now, as the screen always did.
- **`box-shadow` drew in bands and filled empty boxes.** An outer shadow was up to eight stacked rounded boxes of one alpha each, and it showed through a transparent box. It is now one item (`BK_ITEM_SHADOW`, `BUI_raster_box_shadow`): the box moved and spread, blurred by a Gaussian of half the blur radius (exact along one axis, Evan Wallace's rounded-box integral along the other), drawn only outside its box (CSS Backgrounds 3 §7.1.1), the same on the CPU and the GPU (`bui_ui.hlsl`, the GL shader). Menu shadows draw as they did.
- **`radial-gradient()` ignored its position and size, and darkened its fades.** It was 48 stacked ovals centred in the box, so translucent rings added up and a fade to `transparent` went grey. It is drawn a colour a pixel now (kept as an image) with its shape, `closest-side` ... `farthest-corner` or radii, and `at` position; every gradient mixes its stops in premultiplied alpha (CSS Images 4 §3.5.4).
- **`border-radius` with different corners drew the largest on all four.** Backgrounds and solid borders with corners of their own are now one anti-aliased polygon (corners shrunk together where they would overlap, CSS Backgrounds 3 §5.5); one radius still draws as the kit's rounded box.
- **`overflow: hidden` on a rounded box let its children's corners out.** What a box under it paints into a corner is cut to the curve: a filled box or a convex polygon exactly (anti-aliased), anything else (images, text, canvases, shaders) in rows one device pixel tall. Gradients are cut the same way, so their corners are anti-aliased too.
- **`text-shadow` kept only its first shadow, ignored its blur, and drew one run under letter-spaced text.** It is a list now (animated as `box-shadow`'s is), each shadow the text's own run moved, a blurred one rasterized once, blurred and kept as an image.
- **GPU effects: GLSL that Direct3D refused.** `atan(y, x)` (GLSL's two-argument arc tangent) is `atan2` for HLSL, and names HLSL reserves but GLSL doesn't (`line`, `point`, `sample`, `half`, `noise` ...) are renamed for it, so one source compiles on both.
- **`text-overflow: ellipsis` cut most real text mid-glyph.** Only "simple" text (printable ASCII without hyphens, brackets, slashes ...) took the one-leaf text path that ellipsizes; anything else, like a song title with a dash, curly quotes or Devanagari, went through inline layout, which clips without the ellipsis. A `white-space: nowrap` line with `text-overflow: ellipsis` never breaks, so any left-to-right text of it now takes the one-leaf path too (`layout.rs`, `ellipsized_line`); right-to-left text stays inline, where it is reordered.
- **Android: Indic, symbol and Greek or Cyrillic text found no font.** The fallback lists named fonts Android does not ship (`NotoSansDevanagari-Regular.ttf`, `NotoSans-Regular.ttf`), so Hindi, Punjabi, Telugu ... drew as empty boxes. The Indic group now lists Noto's font per script, static (Linux) and variable (`-VF`, Android), the symbols group Android's subset Noto symbols, and the last group Roboto (`gpu_fonts.c`); a group may name 16 files (`GROUP_FILES`).
- **web-platform-tests harness:** a test's several `match` references are alternatives (one matching passes), as in WPT; XML comments in `.xhtml` styles are dropped; class names the page's CSS styles no longer also compile as Tailwind utilities.
- **Borders were drawn half their width inside where they belong:** a uniform border (and `outline`) was inset by half its width for a centered stroke, but the kit draws outlines inside their rectangle, so an 8px border covered pixels 4 to 12 of the box instead of 0 to 8 (81 web-platform-tests). taffy's leaf layout made a `box-sizing: content-box` box with `aspect-ratio` and horizontal padding at least its *border-box* width over the ratio, even past the height its parent gave it.
- **Found by web-platform-tests:** a no-break space (U+00A0, U+2007, U+202F) right after a collapsed space made layout panic (it stepped back one byte into a multi-byte character); no-break spaces now stay inside their word instead of splitting it. Animating `box-shadow` from `none` (or between lists of different lengths) panicked. A negative `hsl()` saturation now clamps to 0.
- **CSS (Rust): the cascade, selectors and `rem` follow the specifications.** Found by checking the engine against the specs, with Lean proofs of specificity and cascade order in `proofs/`:
  - `!important` declarations in `@layer`s reverse the layer order (an earlier layer beats a later one, and a layered one beats an unlayered one), and UA `!important` beats author `!important`. They were applied in the normal order.
  - `! important` (with a space) and `!IMPORTANT` count as important, in stylesheets and in `css!`.
  - `:has()` counts as its most specific argument, like `:is()` and `:not()` (it counted as one class).
  - `:scope` inside `@scope (root)` is the scoping root (it was the document's root).
  - `:empty` sees the element's children: every element matched it, since rules match before the children are built.
  - `:has(+ x)` and `:has(~ x)` see the element's following siblings (they never matched).
  - `rem` (and `rlh`, `rex`, `rch`, `rcap`, `ric`) uses the root element's font size, not a fixed 16px.
  - Out-of-range `rgb()` channels clamp (`rgb(300 -20 0)` is red) instead of being gamut-mapped.
  - `:nth-last-child(An+B of S)` counts the following siblings that match `S` (it saw none, since they aren't built when rules match; `S` may name the element's ancestors).
  - `light-dark()`, the system colors (`Canvas`, `LinkText` ...) and `@media (prefers-color-scheme)` follow the theme's mode (they were always dark). Light mode uses a browser's light system colors. Windows re-render when the theme changes, with no `notify_all()` needed.
- **Windows: the system's maximize button maximizes again.** The kit took every press on a maximize button as the app's, so on a window with the system's title bar the press went to the app and Windows never maximized; only a title bar the app draws (`WindowDecorations::Client`) hands its maximize button's presses to the app now.
- **Rust: an element the layout moved under a pointer that stayed still was never entered** (`mouseenter`, `mouseover`,
  `pointerenter`, `on_hover` and their leave twins didn't fire; only `:hover` followed): the hover update after each frame fires events now.
- **Rust: `cx.notify()` in a listener didn't render the window it ran in** (that window is out of the list while it runs):
  every call that lends a window out renders it again after a `notify`, not only `WindowHandle::update`.
- **Rust: a `render` that reads `window.is_hovered(..)` or `focused_id()` follows them.** Since a hover or a press over
  plain content renders nothing, a view that read them kept the old answer; it renders again when what it read changes.
- **Android: the app runs again after Back.** The host's state (`g_quit`, the wake callback, keep-alive, the stop check) starts over on each `BK_android_attach`, so a relaunch in the same process is not a dead window; the activity is `singleTask`, so a second launch brings the running one back instead of attaching a second activity. `BK_android_detach` (new; `android_main` calls it before the glue frees the app) ends wakes from other threads, which used the freed looper. A Lua script that fails after opening its window shows its error (the error window came back NULL and crashed). A second finger joining a one-finger scroll no longer jumps it; `BK_window_timer` returns -1 (not 0) when the window's timers are full, as `BUI_kit.h` says; a failed window allocation returns NULL (the C demo checks it); a frame whose post fails is redrawn. `build.py` aligns the APK with `zipalign 4` (the libraries are deflated: `-P 16` aligned nothing and failed on build-tools 34) and builds a Rust app's crate with `--lib`.
- **WebAssembly: an unstyled canvas keeps its size after a zoom.** At a pixel ratio of 1 its CSS size was not pinned, so after a zoom or a move to a retina screen it grew on every frame; every resize now sizes the backing store and pins it. `build.py --serve` serves `.wasm` and `.js` with their web types on Windows (the override was set on a `functools.partial`, where it did nothing). The wasm workflow runs on changes to the kit, the GPU raster, core and blenderui too, and the smoke test's click check compares against the hovered button, so it can fail.
- **QuickJS (`bui run`, `bui build`, Android `--js`): timers set from promise jobs run.** A `setTimeout` made in a `.then` was missed (a headless app quit with it pending, a windowed one stalled until the next event); timers now run one task at a time with the promise jobs after each, as in HTML's event loop, and the next deadline is read after the last job. A pump that runs out of rounds with work left schedules the next one. `setTimeout(f, Infinity)` (or `NaN`, negative, past 2^31-1 ms) is a 0 ms delay, as in browsers, instead of panicking the runtime.
- **Rust: windows, scrolling, clips and lists.** A window frees its kit context when it goes, with its tree, screens and canvases (the context leaked; it is freed before the root and the raster it last rendered into, as the kit asks). `App::shutdown` called from an event handler or a render waits for that callback to return instead of panicking (a render's ends the frame's pass over the windows, which indexed past the emptied list), and events queued for a window that has closed are dropped. A touch or trackpad drag over a `scroll-snap-type: mandatory` container follows the finger instead of jumping a whole snap step per event; wheel notches and Page Up / Down still snap. `scroll_into_view`'s jump is placed before the in-view states, scroll-linked values and screens are worked out, so they see where the container scrolled to. A box that clips (`overflow`, `clip`), moved by a CSS or Motion animation under a clip that stays, clips to the overlap of both (its moved clip was used whole, for painting and hit testing), and `whileInView` under it is judged on that clip too (it was judged before the frame was placed again), also when a CSS animation moved the clip and Motion's values moved none. A mask, clip path, filter or backdrop under an ancestor's `scale` (or any transform that only moves and scales) is drawn where the scale puts its box (the ancestor is a pixel layer then): it used the unscaled bounds. Boxes under a vector transform outside the view no longer force a full repaint every frame, and cached layers are released when a page stops using layers. A painted list (`variable_list`, `chat_list`) stops Ctrl+C from reaching its ancestors when it copies, and one less than a pixel tall draws nothing (it drew its last layout). A `<Screen>`'s `on_change` gets only the screen's own changes, its layouts: a text field inside it whose change nobody handled was handed over as the layout (whatever its text: the event's target is checked, not its value).
- **Screens: the host hears of new areas once the operation is done.** `BK_AREA_NEW` was sent in the middle of a split, a dock or a layout restore, so a handler that closed the new area or set another layout left the operation using freed areas and vertices. The notices now go out with the screen's `BK_EV_CHANGE`, after the edit, as Blender queues its notifiers (`WM_event_add_notifier`); an area made and closed by the same edit is never announced, and `BK_area_split` returns NULL when the handler closed the new area. A close from a close handler no longer drops the outer close's guard, and a region's resize handler may close its area.
- **Screens: the notices of an edit come after it, and nested closes close once.** A host's `BK_node_remove` of an area sent `BK_EV_CHANGE` while the area was still a child, so a handler saving `"layout"` stored it with vertices of `-1`; the screen now tells the host once the area is unlinked (a new `detached` class hook in the kit, after the parent's children are updated), as Blender's `area_close_exec` adds its notifier after `screen_delarea`; a host may free the area in that handler (`BK_node_remove` reads what it releases before the notice). Each area carries whether it is closing, so a chain of close handlers that comes back to an area already closing (three deep, or more) neither sends a second `BK_AREA_CLOSE` nor frees it twice; `BK_area_split` / `_join` / `_dock` / `_close` refuse a closing area, and no closing area takes another's place. An edit made from a close handler (`BK_area_close`, `_split`, `_join`, `_dock`, or the host's `BK_node_remove` of another area) leaves the cleanup and the notice to the close further up: it freed the vertices the closing area still named, so a render from that handler read freed memory and a layout saved then named vertex `-1`. A restore run from a `BK_AREA_NEW` handler keeps the notice owed to an area it takes over, `BK_area_split` finds the area it made by its id (never by an address a later area can reuse), and a region the user resized sends its notices through the same code as one hidden or flipped. D: a D-owned area that closes hands its nodes' handlers to itself, as `remove()` does, so a close button whose handler holds the area no longer keeps it alive.
- **Screens: removing a maximized or focused area gives the others back.** The screen went back to normal first only for its own operators; a host's `BK_node_remove` left the other areas hidden.
- **Screens: a saved layout keeps region settings the host hasn't applied yet.** `"layout"` read right after a restore (a host saving on `BK_EV_CHANGE`) left out the regions the host had not made yet, so their size and visibility were lost on the next launch. Region sizes are stored as Blender stores them (`area.cc`, whenever the region is more than a pixel across), and a region `"size"` of NaN is refused.
- **Kit: a number field resizes when its value is set from code** (its width follows its text; it changed only at the next layout), and **`BK_node_move` redraws a z-order change** that moves no rect (overlapping placed children).
- **Kit: a sideways scroll no longer scrolls the window vertically.** A horizontal wheel tilt or touchpad swipe goes to the widgets as Shift + wheel; with no widget taking it, the root region (which only scrolls vertically) moved. As in Blender's View2D, it doesn't now.
- **Kit: canvas text drawn in bands never measures on a worker thread** (the glyph cache is not thread-safe), and a panel's pin and move handlers may free the panel.
- **Images: drawing never reads a file on the UI thread.** The size of an image not yet decoded was read from its header when it was first drawn or prefetched; the image worker now reads it from the file it decodes and works out the decode's size there, so it is still one decode. An SVG drawn larger than its intrinsic size is decoded once at that size (the cache asked for one decode per scale step, and the decoder, which never upscales, gave the same pixels each time).
- **Sound: a read error stays reported.** `BK_SOUND_ERROR` was cleared by the next fill of the output.
- **C API: a node can no longer be added under itself.** `BK_node_add` of a node to one of its own descendants made the tree a cycle, which every walk over it then followed for ever; it returns 0 now, as it does for a node added to itself.
- **C API: menu items only go to menu buttons.** `BK_menubutton_set_items` on another kind of node wrote a menu into that node's own data (a list's, a canvas's), and leaked it on a node with none; it does nothing now.
- **C API: no stale raster after a render.** `BK_render` left the raster it drew into in the kit's draw state, so a host that freed that raster and later drew a widget with `BK_draw_widget` set a clip on freed memory (Lua's `ctx:render` did, with a raster made for each call). The draw state now names a raster only while it is drawn into. The context still keeps its last frame for the eyedropper, which `BUI_kit.h` now says: keep it alive until the next render into another raster or `BK_context_free`.
- **Lua: `ctx:render` keeps one raster per context** (freed with it) instead of making and freeing one per call: the eyedropper read the freed one, and a render that redraws only what changed now returns the whole frame rather than the changes on a blank one.
- **Python: the Dear ImGui module's types** keep their names, slots and getset tables in storage that lives with the process instead of allocations that were dropped (LeakSanitizer reported them).
- **Rust: `WindowBounds::Maximized` minimized the window.** It asked for window state 1 (iconic) instead of 3 (zoomed).
- **Windows: GPU effects drawn from two threads at once** (two windows' devices, or parallel tests) could report "d3dcompiler_47.dll is not available": the shader compiler was marked loaded before it was. It loads once now, and other threads wait for it.
- **GDI text (`gdi-text`) and CSS font lists.** A list such as `"Brand", Consolas, monospace` was handed to GDI as one face name, so every multi-family stack drew in GDI's default font. It now draws with the first family of the list that is installed or registered with `BUI_text_add_font` (a private font GDI doesn't list), with `sans-serif`, `monospace` and `serif` (and their `ui-` forms) mapped to Segoe UI, Consolas and Times New Roman. `ui-monospace`, `ui-serif` and `ui-sans-serif` on their own also find their generic family again on the default engine.
- **Text: fallback faces no longer run out.** Each fallback face takes a font slot per size and weight, and there were 48: past them, glyphs drew as empty boxes, and a page that needed more emptied the table and rebuilt every text run each frame. There are now 240 (still a byte per glyph), and a lookup that may empty the table does so while a run's fallbacks still fit (16 slots), so a run is never built short. `tests/font_fallback.rs` measures Hangul at 120 sizes in both weights.
- **Text: Han characters follow their own line.** The face for a Han character came from whichever Hangul, kana or Han text was drawn last, so a Chinese line after a Japanese one took the Japanese forms. A run with kana is now Japanese, one with Hangul Korean, and any other Chinese.
- **Text: an installed font is itself before a stand-in.** `font-family: Arial` (or `Consolas`, `Times New Roman`, any name with a generic family's stand-ins) drew Segoe UI, DejaVu and the like even with Arial installed; the installed family is used now, its stand-ins only when it is missing. A family of a list that isn't installed gives way to the next (it took a registered font instead), and the rest of a list is looked up only when a character needs it, so a list's unused fonts no longer fill the face table; two places in it are kept for the embedded Inter, which always opens. Tk's named fonts are the default face in every lookup: `TkSmallCaptionFont`, `TkIconFont` and `TkTooltipFont` were generic to one and unknown to the other, so in a list they gave way to the next family and `BUI_FONT` did not apply to them (the generic names are kept once, for both).
- **Text: synthetic italic on the GPU glyph atlas.** A fallback face with no italic of its own drew upright in an italic run when the atlas drew it (only Slug applied the slant, and whether a run used Slug was decided from its first glyph). Each glyph now picks its own renderer, and a slanted glyph Slug won't draw takes the run's slanted mask.
- **Text: cached widths follow the fonts.** The kit's width cache kept widths across a font added or the run cache flushed (`BUI_text_generation`).
- **Text: finding a font by name no longer stalls the UI thread.** The first unknown family scanned every font folder on the UI thread. The folders are now read on a thread of their own when the first font opens, and the list is kept in the user's cache folder (`%LOCALAPPDATA%\bui`, `~/Library/Caches/bui`, `$XDG_CACHE_HOME/bui`) until a font folder, a folder inside one, or a font file changes (each file's size and time are kept: a font overwritten in place changes no folder). A lookup that comes before the thread is done waits for it, and text calls from several threads still read the folders once. The list is published only when it was written whole (a full disk no longer leaves a cut-short list in place).
- **Text: font files are mapped, not read.** A 10 to 20 MB CJK fallback font costs only the pages its glyphs are in, which the system can drop under memory pressure (faces stay loaded: glyph caches name them).
- **Rust: a turned layer that moved lands where it should.** A cached layer turned on the GPU or CPU was turned from the device grid of where it sat, with the content offset of where it was drawn first, so it could land up to one layer pixel off (about 21 px under a 64 px blur, which works at a twenty-first of the resolution). The offset is now part of its key, to a quarter pixel.
- **Rust: painting and CSS redraws allocate nothing per frame.** The paint order, transforms, subtree tour and layer lists, and the CSS redraw's per-box marks, are kept between frames; layer keys hash their filters without making strings.
- **Images are no longer redrawn at every render.** The canvas compared image items as always changed, so any render (a click, a hover that rendered, a timer) repainted every `<img>` on screen, and with them everything under them. An image item is now the same when its source, fit, frame and fade are. `tests/images.rs` checks that a render that changes only text leaves an image's area undamaged.
- **Resizing reuses decoded images.** The image cache kept one decode per exact drawn size, so each step of a window resize asked every image that changed size for a new decode, and drew nothing until it came: images blinked out and decoders ran on every step. A decode is now the whole image at its drawn scale rounded up to a step of 2^(1/4) (never above its own size, but for an SVG, which is rasterized sharp at the size drawn), cropped for `object-fit` when drawn. A box resized within a step draws the same decode, and while a new size decodes, the last size drawn is shown. A file that could not be read when first asked for gets its size once it decodes.
- **Rust: `aspect-ratio` on `<img>` and other replaced elements.** It was ignored for them: the picture's own ratio always won. The CSS `aspect-ratio`, then the `width` / `height` attributes' ratio, then the picture's own are used in that order, and a size given on one side gives the other.
- **A closed window stops drawing frames.** Its CSS animations, transitions and Motion values kept running (and costing a frame each) after `close_window`.
- **Rust: content scaled inside a pixel layer is no longer cut at the layer's box.** A layer covers what its content painted, including a nested layer's image.
- **Rust: layers out of view, fading or under a clip cost nothing.**
  - A layer off the window or outside its clip is not drawn.
  - A layer's opacity is applied when its image is drawn: a new `BKCanvasItem::fade` field, 0 by default (the D binding initializes it: D's floats start as NaN), fades an image item. A fully faded file is not decoded.
  - A layer's outer clip is applied to its image, not its raster, where it draws: under a scaled ancestor that is the scaled clip (a blurred child of a scaled scroller was cut at the unscaled size).
  - A layer's raster has a size of the content's alone (a pixel over its span), not of where it falls on the device grid: a raster kept from another position of a fractional scroll or glide could be a pixel short and cut its last row or column. A glide still reuses it. A span of the whole raster limit (8192 device pixels) is held to it, not dropped for its pixel over, and so is the layer around it (its filters' margin): a layer past it is cut, not allocated whole.
  - Layer results are kept for three paints without use.
  - A box with no area no longer stretches its layer to the page's corner. That bug made every blurred line of a list as big as the page.
  - Subtree tests use an Euler tour instead of walking up from each box, which was quadratic.

  Opening a 300-line page of blurred lyrics while it fades in went from over a minute per frame to 4 ms of paint.
- **Text: per-glyph font fallback and fonts by name.**
  - A `font-family` list is passed whole to the text engine. The first family found draws, and the others fill in the glyphs it lacks, followed by the system's fonts for the character's script, the first one installed that has the glyph: Hangul, kana, Han, Thai, Indic, symbols, then a few general fonts (not every installed font). Names in a list are trimmed of spaces and quotes from C too, a generic family that isn't installed gives way to the next, and a list keeps at most eight fallback faces. A glyph keeps its own face's metrics in a run's mask, and synthetic bold goes to the glyphs whose face needs it. The fallback picks a bold face for bold text (Malgun Gothic Bold, Yu Gothic Bold, Microsoft YaHei Bold) and synthesizes bold only when it has to.
  - Installed fonts are found by their own family names, read from each font file's `name` table on the first lookup (`gpu/intern/gpu_fonts.c`), so `font-family: "Malgun Gothic"` finds `malgun.ttf`.
  - Collections (`.ttc`) load any of their faces and share one copy of the file.
- **Kit: the color ramp's end stops leave no marks.** A stop marker at either end of the band draws past the widget, outside the area that was redrawn; the damage now covers it (`BUI_CHECK_DAMAGE=1` found 9 pixels in the component tests).
- **Kit: a menu search placed the popup with the old size.** `menu_filter` placed the popup before it marked the layout, so the popup used the size from before the new filter.
- **macOS: `BK_window_timer` with every timer slot taken** returned an id that never fired; it returns -1 now.
- **`bui build` of an npm-installed app.** The JavaScript bundler left `*.node` files out of the bundle but not the platform package `@blender-ui/native-<platform>` that holds one, so Bun stopped with "Loading .node files won't work in the browser"; it is left out now.
- **Svelte on Bun, with a cold compile cache.** `bun --preload @blender-ui/svelte/register` stopped with "compiler.compile is not a function" the first time a component was compiled (a new project, a changed component): the Bun plugin served `svelte/compiler`, a UMD file, as an ES module with no exports. The compiler is left to Bun's own loader now (it already worked once the components were cached, which is why the tests did not catch it; there is a test with an empty cache).
- **Rust: text wraps once, not once per use.** A wrapped paragraph is remembered by (text, size, font, width, break mode), and
  layout's measure, its placement and the paint share it instead of each wrapping it again; building a line no longer
  allocates a string per word, and text that no transform or right-to-left order changes is no longer copied. A page of 400
  paragraphs (2,800 elements) rendered again after a one-number state change takes 6.2 ms per frame instead of 12.4 (76,449
  heap allocations per frame down to 4,842); a 300-paragraph page with a new width each frame (a window drag) takes 4.4 ms
  instead of 13.0 (125,431 down to 13,586). `examples/bench_frames.rs` measures these (off-screen 1000x800, render, layout,
  paint and the software raster, medians of 5 runs).
- **Rust: scrolling places the last frame again instead of rendering the view.** A wheel tick, a page key or a scrollbar
  drag moves the offsets of the last frame (positions, clips, paint) and skips the view, the cascade and the layout, so
  scrolling 1,500 plain rows takes 5.0 ms per frame instead of 17.9 (45,051 allocations per frame down to 17). A view that
  reads a scroll position (`Window::scroll_offset`, `bounds_of`), a window with CSS animations, Motion elements or
  `useScroll`, and `data-stick` containers still render, and so does a scroll that changes which element a
  `:hover` / `.hover()` row answers to (1,500 rows with hover styles: 19.6 ms instead of 32.6, from the text change above).
  `tests/scroll_replace.rs` checks the pixels equal a full render's.
- **Rust: CSS animations and transitions copy less per frame.** An element's `animation-*` / `transition-*` list is shared
  between the copies the sampler makes of its style, instead of deep-copied each frame: 250 animated elements take 3.5 ms
  per frame instead of 5.0 (39,759 allocations per frame down to 9,759).

### Fixed
- **Screens in JavaScript, React, Vue and Svelte keep their editors.** Each area has an identity (`areas` of `screenChange` are `{ id, editor, rect }`) that stays with it while its neighbors are split, joined or closed, so a component keeps its state; dragging an edge no longer rebuilds an editor (a text field keeps its draft) and areas that close are released in the DOM API. A `change` from a nested screen is ignored by the outer one, an editor named `constructor` no longer resolves to `Object`, names with a newline reach the layout intact, a Vue `<Region overlap>` is true, and `createScreen`/`editorElement` are typed to return `Element`.
- **Lua: a close handler cannot free the area it was told about.** `node:free()` on an area (or its screen) inside its `AREA_CLOSE` handler raises an error; the screen frees the area right after the notice. `node:remove()` and `node:add()` (which takes a child from its old parent first) refuse the area or its screen there too, as the screen detaches the area itself. D: `Node.close()` keeps the handlers of D-owned nodes inside the area; Python: `area_swap` raises a callback's error and a `Panes` in a screen only a few pixels wide keeps every pane.
- **Android: partial redraw stays inside the raster.** A locked buffer's widened dirty rectangle is clipped to the content before it is copied, wake requests from other threads use an atomic flag, and an app with no surface sleeps instead of polling. `build.py` finds the Rust staticlib from cargo's own output (any target directory), sets `LIBCLANG_PATH` to the NDK's `lib` on Linux and macOS (a value you set wins), and a bare `--imgui` goes back to the demo; the Lua and JavaScript hosts survive a missing asset manager, an unreadable asset and a non-string script error.
- **A button or input keeps its height in a short flex column**: a control got its intrinsic height but could still shrink to nothing when a column of a definite height held more than fit; its automatic minimum height is now its own.
- **Corner radius of browser-look controls.** `<textarea>`, `<input>`, `<button>`, checkboxes and selects drew a fixed 2px radius and ignored `border-radius` / Tailwind `rounded-*`. Nodes now take a `"radius"` (CSS px; negative restores the default 2px) that the browser look draws, and Rust forwards the element's `border-radius` (the largest corner; 0 keeps the browser's 2px). Blender-look widgets still take their roundness and corners from the theme (`text_field.roundness`, `text_field.corners.*`).
- **Rust: Tailwind `text-sm` / `text-xs` / `text-lg` line heights.** A unitless `calc()` line height (`calc(1.25 / 0.875)`, what the Tailwind theme sets) was read as pixels (1.4 px), so the text sat about 9 px above its box and a parent with `overflow: hidden` (`truncate`) cut it. It is now a factor of the font size, like a number.
- **Rust: `text-overflow: ellipsis` on a clipping block.** A `nowrap` text in a block with `overflow: hidden` (`truncate`) was laid out as line-box words, so it was clipped without the `…`. A block holding only text now lays it out as one measured run whatever its `overflow` (except scrolling ones), clips it to the content box and ends it with `…`; `text-overflow` takes effect only when `overflow-x` is not `visible`, as in CSS.
- **Windows window exposure and resizing:** a window dragged back from outside the screen, restored from minimize or uncovered
  could show black where nothing had been composed (a flip-model swap chain only updates the dirty rects of a present). A move,
  a show, a restore, a `WM_PAINT` and a dropped (`DXGI_STATUS_OCCLUDED`) present now give the next present the whole frame, before
  the next refresh; a minimized window is no longer laid out at 0x0. Resizing rendered about 2.5 frames per size (the stale tree at the
  new size, the app's rebuild, then a `WM_PAINT` render): the size reaches the app first (`BK_configure`, new), `WM_PAINT` only
  requests a present, and size changes render once per refresh. The GPU target and swap chain grow in 256 px steps (no
  `ResizeBuffers` and texture re-creation per size) and the software frame buffers are reused. A 200-step drag on the
  chat-list app went from 513 to 208 renders and 5.3 to 0.6 ms average per render (GPU), 603 to 206 renders (software).
  `BUI_PROFILE=1` also prints a size/render summary at exit.
- **Windows smooth resize:** while the user drags a window edge, each size renders and presents from its `WM_SIZE`, so the frame
  DWM composes for the new window size is already at that size (before, it came up to a refresh later: a stale-sized frame cropped
  or with black bars, and text that snapped late). With a real mouse drag of the corner of the chat-list app, the frame seen right
  after a step differed from the settled frame in 19 of 24 steps on the GPU before and 2 of 24 after (software: 1, then 0).
- **Python components:** `NodeEditor` follows `add`, `insert`, `remove`, `replace` and `clear` (its `nodes` and `links` went stale when
  children were edited that way, and a link now keeps naming the same nodes when an earlier one is inserted or removed);
  `replace(old, new)` puts an earlier sibling in `old`'s place, not the slot after it; `FileBrowser.directory = same_folder` no longer
  navigates (and calls `on_change`) again; a `TextArea` written with the text it already holds keeps its selection and spans.
- **Node editor height:** an infinite, huge or not-a-number `"height"` no longer overflows the float-to-int conversion (capped at 1000 units; unset or invalid is 14).
- **D bindings**: `[attr*=x]` no longer crashes on a value shorter than `x`; `onKey` fires once per key press; `grid-template-columns: 1fr 1fr` counts two tracks; `Image.fromRgba` rejects negative strides; `TreeItem.add` rejects cycles and items that already have a parent; a `Window` stays rooted until freed and `Context.free()` throws while a window uses it; in `Document`, radios sharing a `name` are exclusive, number inputs are no longer clamped at 0, column flex containers no longer share a row between buttons, button labels use descendant text, hidden table rows are skipped and `rowspan` reserves its columns. Tree operations reject non-tree nodes; `Video.texture` returns the texture ID; `Document` rebinds state callbacks when an element tree is remounted and gains `dispose()`, which clears every element's node wrappers (hidden elements included) before freeing the root; freeing a root node closes the popups it owns. Handlers added through a cached borrowed wrapper (a panel body, a popup, a picker part) now run and are stored on the topmost D-owned wrapper, so a handler never keeps the owning panel alive and an attached child cannot root its ancestor through one; freeing a borrowed wrapper drops its handlers for good, an owned child keeps its subtree's handlers after its parent is freed, each detached survivor takes only its own subtree's entries so one sibling's handlers cannot pin another, movement and cleanup walk the native tree so a handler left behind by a node the kit destroyed (a closed popup) is never read as a live node, and moving an intermediate ancestor no longer loses handlers below it; `Document.dispose()` is a no-op when called again and an older document only clears wrappers it still owns, so it cannot disturb a newer mount of the same element tree, while a failed mount restores the previous document's state hooks. Window callbacks keep their exceptions for `Window.pendingError()` / `Window.check()` even when the handler frees the window; RSX raw strings keep their backslashes and delimited `q` strings may contain quotes and braces; tree parents come from the kit, `setRoots` detaches a batch of promoted roots in one pass, a tree's selection and an open rename retain their item across promotion (a rename keeps its target when the source rows shift or shrink, and a target promoted out of the source still renames but emits no event), promoting rows invalidates the tree that lost them, and removing roots clears cached ownership for the whole removed subtree; the native build runs from `preGenerateCommands` with the `.bui/lib` libraries as dependencies, so DUB cannot skip it as up to date.
- **Qt syntax:** `QStandardItemModel.setRowCount` with a negative count no longer hangs and `setColumnCount` drops the extra cells; closing a `QMessageBox` window now closes it; `QSettings.sync` writes atomically; `setRange` clamps the value (and emits `valueChanged`); `startTimer` ids are never reused; `QGridLayout.addWidget(w, r, c, alignment)` reads the fourth argument as the alignment; `QInputDialog.getText` honours `QLineEdit.Password` (`setEchoMode` works); `QShortcut.setKey` stops the old key firing; `QInputDialog.getItem` survives a bad `current`.
- **Qt syntax:** `QMessageBox.information` / `question` / ... returned `Ok` or `Yes` without showing anything, and `QStackedWidget` was a plain `QWidget`; `QAbstractButton.setShortcut`, `QWidget.setFocusPolicy` and `QApplication.setApplicationName` did nothing. All work now, as do `setWindowFlags` (stay on top), `setMinimumSize` / `setMaximumSize`, `setFocus`, `setMaxLength`, `setValidator`, `setPageStep`, `setTracking`, `setDefault` / `setFlat`, `setFrameShape` and the scroll area's vertical bar policy, which were accepted and ignored.
- **Qt syntax:** setting a value from code emitted nothing: `setValue` (sliders, spin boxes), `QComboBox.setCurrentIndex`, `QLineEdit.setText` and `setChecked` on check boxes and radio buttons now emit `valueChanged`, `currentIndexChanged`, `textChanged` and `toggled` / `stateChanged` when the value changes, as Qt does, and a radio button turned off by its sibling says so. A click on the checked button of an exclusive group no longer unchecks it; a button or action removed from a group or menu and added again no longer fires twice; `Ctrl++` showed as `Ctrl` in menus; an integer spin box accepted `3.5`.
- **Qt syntax:** `QSpinBox` was a `QAbstractSlider`; it is a `QAbstractSpinBox` now. Spin box `suffix()`, `decimals()` and `placeholderText()` read back empty.
- **tkinter:** a vertical `ttk.Separator` drew a horizontal line in a tall box.
- **Video sound:** in a looping video whose sound was far ahead of the picture (a long pause, a slow decode), the picture froze until the sound came round; it now seeks to the sound. Two `<video>` elements of one file with different `loop`, `muted`, `poster` or `audioeffects` (Rust) no longer undo each other every render (each has its own player). Python's `Video.player` setters (`volume`, `rate`, `muted`, ...) no longer change the player when the value does not convert.
- **Rust Motion: gap audit.** Letting go of a drag after a pause no longer throws the element (only the last 100 ms of pointer movement count, over at least 8 ms); a `layout` element under a parent that moves (a drag, an animated `x`) or scrolls no longer animates against it (its box is measured relative to the parent); `use_transform`, `use_velocity` and a `use_spring` of a motion value follow their source without a render (they are read through it, and springs retarget each frame); a selector with combinators or pseudo-classes (`"ul > li"`, `"a:hover"`) is an error from `Targets::selector` instead of silently matching wrongly, and one that matches nothing is counted by `motion::unmatched_selectors()` (and logged in debug builds); a NaN duration or delay is refused and a negative one is zero; made-up property and variant names are bounded (4096) instead of leaking for ever. A redraw of moving values walks only the animated elements and what is under them, not every box of the page.
- **Animation engine: robustness** (PR #36 audit). A callback that kills a sibling or its own timeline (`onComplete`,
  `onUpdate`) or starts a motion no longer leaves the render walking freed memory; a killed motion stays killed
  (`play`, `resume`, `reverse`, `seek` and `add` do nothing to it, and `BK_anim_exit` can't hang on one). One contract
  for numbers, in C, for every binding: a negative duration, delay or repeat delay is 0 (Python used to raise), NaN and
  infinity are errors in the binding's idiom (`ValueError`, a Lua error), `repeat` of any size is at most
  `BK_MOTION_MAX_REPEAT` (1,000,000; `-1` and `math.huge` are for ever; Python's `2**32` is no longer 0), totals don't
  overflow, and a repeat for ever of a zero-length motion ends instead of keeping the host drawing. Timeline positions
  are exactly GSAP's grammar (a number, `+=n`, `-=n`, `<`, `>`, `<n`, `>n`, labels with `+=n`, `n%`): anything else, or
  a label that doesn't exist, is an error instead of a label made at the end. Ease tables are shared by content,
  capped at 65,535 (a full pool refuses the ease instead of wrapping its id), checked after `BK_anim_exit`, and
  `expoScale` from 0 or NaN/inf eases are safe. `BK_tween` refuses tracks without values or keys, and non-finite values.
  Motion's default duration and ease live in one C function (`BK_motion_vars_motion_defaults`) that Rust, Python and
  Lua call. A spring's settle time is a closed form instead of up to 2,400 `exp`/`sin`/`cos` steps per property (it is
  the last time outside the rest thresholds: up to about 1.2x later than the old stepping's early stop for slowly
  oscillating springs); killing a timeline measures it once.
- **Animation: review fixes.** Adding a timeline to itself or to one of its own children is refused instead of recursing forever; a nested `exiting_scope` restores the outer scope; a canvas item's clip and a line's thickness count in `hititems` hit testing; the JS view frees removed nodes once nothing is leaving; a Motion prop nested too deeply is skipped in the QuickJS host without dropping its commit.
- **Rust: form widgets and overlays** (issue #35). An element painted after a `<TextArea>`, `<Button>` or other form widget
  (a dialog with `z-index`, a later sibling) now draws over it and takes the pointer there: widgets sit on the canvas
  their paint order puts them on, above what comes before and below what overlaps them. A widget partly cut by an
  ancestor's `overflow: hidden` or a scroller is cut there too (a clip rectangle on the kit node, `clipx` / `clipy` /
  `clipw` / `cliph` in `BK_geom_set`), and an overlay with `pointer-events: none` lets the pointer through to the widget
  below it (`BKCanvasItem.no_hit`).
- **Rust: `whileInView`** counts what a scroller clips as out of view, so a row below a scroller's edge animates when
  it is scrolled in, not at mount. A CSS or Motion translate that moves an element into view (or out of it) in a
  frame of moving values alone now switches its in-view state too (an element starting at `opacity: 0` stayed
  hidden); that frame is still a redraw, and only a change renders.
- **Rust: widgets and Motion.** A frame of moving values (no layout) freed every form widget; it keeps them now.
- **Windows: a window that animates for ever ignored the mouse, the keyboard and its title bar.** The frames of an animation are
  posted messages (`WM_BK_RENDER`, one after another), and Windows hands a thread its posted messages before hardware input and
  timers, so with an endless animation (a loop, a spinner, a marquee) none of them got through: no hover, no drag, no maximize,
  no alt-tab, and the busy cursor over the window. Between two frames the host now takes the input, paint and timer messages
  that are waiting.
- **Windows (and every native window): ghosts of moved things after `getBoundingClientRect()` and `screenshot()`.** Both
  rendered the window into its own raster without presenting it, so the kit's record of what is on the screen moved on while the
  screen didn't: whatever had changed since the last present (a dragged square's old place) stayed painted for good. `bounds`
  now only brings the layout up to date (`App::layout`), and `draw` on a native window renders into a raster of its own and
  asks the window to repaint everything.
- **`repeat: -1` in a timeline** (and so on every element or selector, which GSAP-style calls run through a timeline): a
  child that repeats for ever counted as zero long, so its timeline ended at once and it never moved. The timeline now plays
  until it is killed.
- **Text in a translated box moved twice** when it was a `white-space: pre` (or otherwise line-boxed) run: the words carried
  their owner's `translate` as well as the box that held them. Animated `x` / `y` and CSS `translate` on such text are right now.
- **QuickJS (`bui run`, `bui build`):** the runtime rejected `commit` calls that passed `undefined` for the motion props, so
  every app drew nothing.

## [0.5.1] - 2026-11-13

### Added
- **LuaRocks:** `luarocks install blenderui`, then `require("bui")`. The rockspec (`bindings/lua/blenderui-<version>-1.rockspec`)
  builds the C kit and the `_bui` module with CMake against the Lua that runs the rock (Lua 5.4; it needs CMake and a C and C++20 compiler, and on Linux the X11 headers for native windows) and installs them with
  the `bui.lua` wrapper; the new CMake option `BUI_LUA_ROCK` builds only the module (nothing is fetched, no `bui-lua`
  executable). CI builds and loads the rock on Linux and macOS (`luarocks` job in `ci.yml`); `release.yml` uploads the
  rockspec on a tag (secret `LUAROCKS_API_KEY`), and `tools/bump_version.py`, `check_versions.py` and `release.py` move,
  check and verify it with the other registries.
- **Custom themes.** A theme file (JSON, in gpui-kit's shape, with Blender's own names for the colors) adds your
  own themes to Dark and Light: `bui.load_theme(path_or_text)`, `blenderui::load_theme` / `load_theme_file`,
  `app.loadTheme`, `bui.load_theme` (Lua), `BK_theme_load_file` / `BK_theme_load_json` (C), then `set_theme(name)`.
  A key is plain English (`button.background`) or Blender's (`user_interface.wcol_regular.inner`), both from one
  table that `tools/gen_theme_keys.py` writes from Blender's theme XML (782 keys; BUI uses what it has widgets for
  and ignores the rest, so a theme from Blender loads whole). Short palette names (`background`,
  `primary.background`, ...) fill in many keys; a key the theme sets itself wins. Single values change at run time
  (`set_theme_color`, `set_theme_value`), and every widget takes `roundness`, `corners.top_left` / `top_right` /
  `bottom_left` / `bottom_right`, `border.width`, `emboss.enabled` and the gradient keys; a theme also sets
  `font.family`, `font.size`, `shadow` and `radius`. The Rust `styled` sheet follows the theme. Errors name the line
  and column and add no themes. `docs/theming.md`, `docs/theme-keys.md`, `docs/theme-schema.json` (for editor
  completion) and `docs/themes/catppuccin.json` (an example); the website's Theming page.
- **Rust:** `<input live>` (and `<textarea live>`): the field reports every keystroke to `on_input` / `on_change`, not only on Enter or blur,
  so a view can follow the typing (a search box, a date field that lights up a calendar).
- **Linux window requests** that Win32 and Cocoa already had, through `BK_window_wm` (Python `Window.wm`):
  `"state"` 2 and 0 hide and show a window on X11 and Wayland; `"override"` removes the frame (`_MOTIF_WM_HINTS`
  on X11, client-side decorations on Wayland) and `"topmost"` keeps an X11 window above others
  (`_NET_WM_STATE_ABOVE`), both ported from `GHOST_WindowX11`.
- **Transparent windows on Linux:** `wm "transparent"` before `show` gives per-pixel alpha, with no region
  background, through a 32-bit ARGB visual on X11 and ARGB8888 buffers on Wayland. The software raster can keep
  premultiplied alpha (`BUI_raster_set_alpha`, `BUI_raster_alpha`, `BUI_raster_clear`); opaque frames are
  unchanged byte for byte and draw as fast as before. The OpenGL renderer draws transparent windows too: a GLX config for the
  32-bit visual, frames cleared to alpha 0 and `BUI_raster_clear` as a GPU clear of the redrawn rect (`ROP`: premultiplied
  `ONE, ONE_MINUS_SRC_ALPHA` for colour and alpha, as in Blender's `GPU_BLEND_ALPHA_PREMULT`).
- **Transparent windows on Windows and macOS:** `wm "transparent"` gives per-pixel alpha with the software
  raster. Windows shows the premultiplied frame through a layered window (`UpdateLayeredWindow`, `AC_SRC_ALPHA`; the
  window has no frame and `"alpha"` scales the whole window); macOS draws it in a non-opaque window with a clear
  background. Rust `WindowBackgroundAppearance::Transparent` and JavaScript `transparent: true` use it there too.
  With the Direct3D 11 renderer the window uses DWM blur-behind (`DwmEnableBlurBehindWindow` over the client area, the
  surface cleared to zero alpha) and a bitblt-model swap chain, as SDL does (no copy to the CPU, `ClearView` for the
  redrawn rect); without the device it falls back to `UpdateLayeredWindow`. A window that is not transparent keeps the
  flip-model swap chain with `DXGI_ALPHA_MODE_IGNORE`.
- **Layer-shell windows on Wayland:** `wm "layer"` (layer 0 background to 3 overlay, keyboard interactivity) and
  `"anchor"` (edges, exclusive zone) make a wlr-layer-shell surface, on KDE Plasma, wlroots compositors and
  COSMIC (not GNOME). `wm_get("layer")` says whether the compositor has it. The protocol file (MIT) is in
  `kit/extern/wayland_protocols`.
- **Focus callback:** `BKWindowCallbacks.on_focus` reports when a window gets or loses the keyboard focus, on
  Win32, Cocoa, X11 and Wayland (Python `Window.on_focus`). Losing it cancels an open pie, as Blender's
  `WINDEACTIVATE` does. In Python the callback is queued behind a running callback, like the timers.
- **Hit test:** `BK_hit_at(ctx, x, y)` gives the interactive node under a point (Python `ctx.hit`, Lua `ctx:hit`).
- **Pie menus as in Blender** (`pie_handler`, `pie_menu_begin`): opened while a key is held, releasing the key
  picks the item in the pointer's direction, and a quick tap keeps the pie open for a click; an item with a
  submenu opens a sub-pie at the pointer; past 8 items, the 8th is "More" with the rest
  (`pie_menu_level_create`); items get underlined accelerator letters (`menu_block_set_keyaccels`); and the
  items grow out of the center over 60 ms (`pie_animation_timeout`, off with reduced motion).
- **Rust:** `App::on_window_activation(|id, active, cx| ...)` reports keyboard focus, and `WindowOptions.window_background =
  WindowBackgroundAppearance::Transparent` opens a transparent window on Linux, Windows and macOS.
- **JavaScript** (Node, Bun and `bui build` apps): `app.window({ transparent: true })` and the window events `focus` and
  `blur`.
- **Window kinds in Rust and JavaScript:** Rust `WindowOptions.kind` (`WindowKind::Floating`, `PopUp` and
  `LayerShell(LayerShellOptions)`) and `window_decorations` (`WindowDecorations::Client`), and JavaScript
  `app.window({ alwaysOnTop, frame: false, layerShell: { layer, anchor, exclusiveZone, keyboard } })`, send the
  `topmost`, `override`, `layer` and `anchor` window requests that Python reaches through `Window.wm`. Topmost works on
  Windows, macOS and X11; a Wayland toplevel cannot ask for it, so use the layer shell there.
- **Dear ImGui:** `ImGui_ImplBUI_AbandonFrame()` (C: `cImGui_ImplBUI_AbandonFrame`) ends a frame that a binding's
  callback left early on an error, with Dear ImGui's error recovery.

### Changed
- **Text fields:** in the HTML look (browser-style inputs and text areas) the caret blinks like a browser's (about every 530 ms, solid right after it
  moves or the text changes); Blender's own fields keep Blender's solid caret. The window wakes only for the next toggle, so an idle window still sleeps.
- `BK_open_pie` takes the pie's center (`at_x`, `at_y`; `-100000` for the pointer, as in `BK_open_menu`).
  Python `PieMenu.show(..., at=(x, y))` and `ctx.open_pie(..., at=)`, Lua `ctx:open_pie(items, title, x, y)`.
- Pie number keys are directions on the numpad (8 north, 6 east, 2 south, 4 west, the diagonals on 7, 9, 1 and 3),
  as in Blender. They were item positions.
- **Python text has no shadow:** Blender's UI text shadow made small text look soft. The Python binding turns it off at import;
  `buipy.kit_set_text_shadow(True)` brings it back. Other bindings keep it. The switch is `BK_set_text_shadow(on)` in C.
- **Wayland cursors** go through the cursor-shape protocol when the compositor has it (KDE, wlroots, GNOME 46+), as in
  Blender's GHOST: the compositor draws the cursor and no cursor theme is loaded. Elsewhere the theme loads on the first
  cursor change, not at start-up. Builds with wayland-protocols older than 1.32 keep the theme.
- `BKWindowCallbacks` has the new `on_focus` member, and so has the Rust `blenderui-sys` struct.
- **GPU renderer header:** `BuiGpuX11Window` has the new `visual` member (the window's VisualID, 0 for the default one),
  and `BUI_raster_clear` clears on a GPU raster too. Call `BUI_raster_set_alpha` before attaching a GPU renderer: it
  reads the setting when it starts.

### Fixed
- **Crash at exit on Wayland:** `exit` on another thread closed libwayland-client while the event loop still called into
  it (SIGSEGV in about 1 of 15 benchmark exits). The library now stays loaded until the process ends.
- **X11 frame pacing:** an animation frame is due one refresh after the previous frame started, so the render time is part
  of the interval, as the docs say. The loop slept a full refresh after each frame, so a 3000-cell animation on the GPU
  renderer ran at 24 fps instead of 49 fps.
- **Wayland start:** `BK_window_supported` only connects and asks for the globals; the first window waits for them, so
  the compositor answers while the program sets up (as GTK does). It no longer opens an X11 connection first in a Wayland
  session. While a new Wayland window waits for its first configure, the UI font and its ASCII glyphs load, so the first
  frame does not: about 2 ms less from configure to the first frame.
- **Rust: one hasher, a word at a time.** Style, layout and paint keys hashed with two copies of a byte-at-a-time FNV;
  they now share foldhash (already in the dependency tree). 3000 animated cells: the cascade 3.0 to 4.7 ms per frame,
  now 2.2 to 2.7 ms.
- **Rust: elements are 136 bytes, not 176.** Every builder call moves the element; its rarely used parts (a canvas paint
  callback, an image or video, deferred work) are one boxed field now, allocated only when used. A replaced element
  shows the last source it was given.
- **A display list that changes everywhere** (`BK_canvas_put_item` each frame) compared and damaged every item one by one.
  Once the damage covers half the canvas, or the window redraws whole, the canvas redraws whole and items are no longer
  compared, as Blender's `ED_region_tag_redraw_partial` does. 3000 animated cells: 1.5 ms of flush per frame, 0.5 ms now.
- **Closing a pie during its open animation** freed it while the animation still pointed at it, so the next render read freed
  memory (`bui_lua_context` crashed in CI). Closing a popup now clears everything that refers into it through `bk_forget`.
- **Wayland frames copied the whole window every frame** after the first full one: the double-buffer copy kept
  its own full copy as the next frame's damage. It copies and reports only what changed now.
- **Setting a node's geometry or a flag property** (`visible`, `enabled` ...) **to the value it already has** relaid out
  and redrew the whole window. Unchanged values do nothing now. The Rust binding sets every widget's place each frame,
  so each Rust frame was a full redraw: 2.7 ms of CPU per frame at 941x982 on Wayland, 0.43 ms now.
- **`BK_canvas_put_item` / `BK_canvas_truncate`** (display lists rebuilt each frame) redrew the whole canvas. Only items
  that changed, moved or went away are redrawn now.
- **Python Tk host on X11:** a held key no longer sends a release on each auto-repeat, so holding a pie key keeps the pie open
  until the key is up (the native X11 host already did this).
- **Lua bindings** set_menus on menubar fix; ctx:free() no-ops fix; widget tests
- **Browser-look text fields** take the CSS `color` and `font-size` the field itself is given (one that differs from its parent's); without them they keep Chrome's black 13.33px, as before.
- **Browser-look form controls** drew their text with Blender's UI drop shadow, which made it look heavy next to the page's text. They draw none now, as in a browser.
- **macOS:** the npm `bui-runtime` (and the release build of the addon) failed to link with `Undefined symbols: ___isPlatformVersionAtLeast`: the
  Cocoa host asked for ProMotion with `@available`, which needs a symbol from clang's runtime that a Rust binary linked with
  `-nodefaultlibs` does not have. It asks by selector now.
- **Wayland:** a new window drew nothing until a later turn of the event loop, because the host did not wait for
  the compositor's first configure. It waits now, as `GHOST_WindowWayland` does (`buipy_render` failed on
  Wayland sessions).
- **Dear ImGui from Python:** an exception after `Begin()` in a frame callback aborted the process in builds with
  asserts ("Missing End()"). The frame is unwound now and the exception reaches Python.
- Pies with more than 8 items dropped the rest; they now get Blender's "More" item.
- **IME:** committed text was handed to the key handler as a key name, so composing "left" or "return" moved the cursor or pressed Enter instead of typing the word. It is inserted as text now.
- **C API:** `bui_version_string()` and `BUI_VERSION_*` were stuck at 0.1.0; they follow the kit version now (a test keeps them equal, and so do the Python and Lua tests).
- `BK_context_free` leaked every undo entry (about 60 KB per context with text history).
- **Vector fields:** Ctrl+Alt+C on a vector with many wide components overflowed a 512-byte stack buffer.
- **Lua:** a window's `on_close` callback was given a copy of the window userdata; when the copy was collected it freed the live window. It gets the window itself now, errors in it are reported instead of unwinding through the loop, and a window keeps its Context alive. New `window:on_frame(fn)`; freeing a window from inside its own callback closes it and frees it once the callback is done. A window with callbacks is collected once it is closed (it used to stay alive for as long as the Lua state did).
- **Windows:** a frame callback that closed its window crashed the host: the Win32 backend rendered the closed window (X11, Wayland and Cocoa already returned).
- **Lua:** the loadable module (`_bui.dll`/`.so`) could not be loaded: it exported `luaopen_bui` but Lua looks for `luaopen__bui`; also fixed the MinGW file name, and Lua built from source (Linux, macOS) now has `package.loadlib`, so `require` can load C modules.
- **CI:** the crates.io dry run always failed (`[ ... ] && sleep` under `bash -e`); the PyPI wheels workflow now checks the tag against the versions in the repo before building or publishing.

## [0.5.0] - 2026-11-08

### Added
- **Lua bindings** (`BUI_BUILD_LUA_BINDINGS`, off by default; pull requests #19 and #20 by seclorum). A standalone
  `bui-lua` executable (with a REPL) and a `bui.so`/`bui.dll` loadable module for stock Lua 5.4, LuaJIT or LuaRocks.
  Every BUI widget, event, tree view, file browser, menu (submenus included) and node editor is available from
  `require("bui")`, the bindings check the kit version at load time and expose `bui._VERSION`, and seven test
  suites (`bui_lua_*`) run under `ctest`. 26 example scripts in `bindings/lua/examples/`: `hello`, `counter`,
  `todos`, `gallery`, `forms`, `dashboard`, `anim`, `lua_table_editor`, `editor_screenshot`, `box`, `canvas`,
  `curve`, `enum`, `grid`, `histogram`, `listview`, `menubar`, `popover`, `ramp`, `split`, `textarea`, `menus`,
  `color_picker`, `filebrowser_demo`, `image_viewer` and `data_table`. CI builds and tests it on Linux and Windows, and it
  now builds on Windows (a `linenoise` stand-in and a `setenv` shim).
- **npm on Linux and macOS:** the prebuilt addon and `bui-runtime` ship for Linux x64 (glibc 2.35 or later) and
  macOS (arm64 and x64) as well as Windows x64, one package per platform: `@blender-ui/native-<tag>`
  (`bindings/node/platform.js`). `@blender-ui/native` lists them as `optionalDependencies`, so an install gets
  only its own (about 29 MB). The install command does not change. With `--omit=optional` the addon is missing,
  and the load error says so. `release.yml` builds them on `ubuntu-22.04`, `macos-15`, `macos-15-intel` and
  Windows, then publishes the platform packages before `@blender-ui/native`. On macOS, JavaScript still runs
  headless. (concprog, pull request #16)
- **Native Wayland windows (experimental).** `kit/intern/kit_window_wayland.c` is a Wayland host with the same
  `BK_window_*` API, modelled on Blender's `GHOST_SystemWayland`: xdg-shell toplevels with server-side
  decorations when offered, a `wl_seat` with xkbcommon (keys, key repeat), the pointer, the clipboard through
  `wl_data_device`, cursors, the output's buffer scale, and `wl_surface.frame` pacing into `wl_shm` buffers
  (only damaged rectangles are copied). It uses Blender's `wayland_dynload` (`kit/extern/wayland_dynload`), so
  libwayland loads at run time and nothing is linked; libxkbcommon is `dlopen()`ed. A Wayland session gets it;
  `BUI_WINDOW_BACKEND=x11|wayland` picks one. It draws on the CPU, so with the GPU renderer on (`BUI_GPU=1`, or
  `BUI_gpu_set_default(1)` before the first window) the session keeps X11 (XWayland): the X11 host and its GPU start
  (the worker-thread device, the idle switch) are unchanged. Builds without the Wayland headers,
  `wayland-scanner` and `wayland-protocols` (or with `-DBUI_WAYLAND=OFF`) are X11 only, as before. Not done:
  IME, client-side decorations (no title bar on GNOME), pointer warping.
- **Input methods (IME) on Windows**, ported from Blender (`GHOST_ImeWin32`, the text button's IME handling in
  `interface_handlers.cc` and its drawing in `interface_widgets.cc`). Chinese, Japanese and Korean input now
  works in text fields and text areas: the composition is drawn underlined at the caret (a thicker line under
  the clause being converted), the candidate window follows the caret instead of the top left corner of the
  window (issue #14, reported by YuFu-Onship), and the result is typed in like any other text. The IME is on only while a field is being
  edited, so shortcuts keep working with a CJK keyboard; number fields and password fields take no IME, as in
  Blender. A composition that is still going when another field takes over stays in the field it was in.
- **C API changes:** one platform independent IME API for every window host and binding: `BKImeEvent`,
  `BK_ime_event()`, `BKImeState`, `BK_ime_state()` and `BK_ime_composing()` (`BUI_kit.h`). Only the Win32 host
  uses it so far; X11 and Cocoa do nothing and are unchanged. `bench/ime_bench.c` measures what it costs
  (nothing measurable on the paths that did not change: keystroke + repaint 18.5 vs 18.4 us, idle frame 35 ns,
  the host's poll 7 ns).

### Changed
- **Website:** the benchmarks page has a Windows / Linux switch, with the Linux numbers (start time and battery, frame
  times, JavaScript, React and Svelte, and Rust compile times); the docs have a Lua section, a Wayland section on the
  window hosts page and a macOS that is no longer marked experimental; the README's first-app and language-guide
  sections collapse (`<details>`).
- **Linux GPU renderer start** is 50 to 80 percent sooner (the first frame no longer waits for the OpenGL driver):
  for example Rust 169 to 61 ms, JavaScript 207 to 101 ms, Python components 216 to 96 ms, and the same gpui code
  110 to 23 ms. CPU renderer start, frame time and memory are unchanged. The numbers are in the website's
  benchmarks page, the Linux tab.
- **Lua host:** CI builds `bui-lua` and runs its `bui_lua_*` tests on Linux and Windows (a new `lua` job); the option
  is in the CMake options tables (README, `docs/`, the website) and the website has a Lua page; the lowercase
  `find_package(lua)` fallback is config-mode only, which removes CMake's package-name warning.
- **macOS is no longer labelled experimental.** Three people have tried the Cocoa host by hand and it works, so
  the README, the website and the docs say so (the platform tables, the FAQ, the limits, the roadmap, the landing
  page). What is still true there is unchanged: the CPU raster only (no Metal renderer), and JavaScript windows
  are headless. The native Wayland host is now the only experimental window host.
- **macOS docs:** three people have now tried the Cocoa host by hand: two Apple Silicon Macs and an Intel MacBook Pro
  ([piaoboo](https://github.com/piaoboo), issue #17: the PyPI wheel works, the source build passes 25/25 tests). The
  guide and the README, website and docs that said "two Apple Silicon Macs" or "nobody has tried an Intel Mac" now
  say so. [DanNoby](https://github.com/DanNoby)'s 2026-11-07 log (issue #6) confirms the duplicate Objective-C class
  fix: `test_cocoa_classes_come_from_buipy` and the other 20 `buipy_imgui` tests pass and there is no `objc:` warning.
  The Xcode toolchain note now says it depends on Command Line Tools older than the SDK, not on the macOS version.
- **README and website:** the FAQ says macOS has been tried by hand on two Apple Silicon Macs (it said nobody
  had checked), and a new FAQ entry and the roadmap list what people asked for: Vue and Angular (adapters
  over `@blender-ui/native`), and Lua (a community pull request is in review), Ruby and Go through cgo
  (over the C kit). None of them exists yet.
- **Linux GPU start:** the OpenGL context and device are created on a worker thread, as on Direct3D 11. The first frames draw on the CPU. A window switches to the GPU when the device is ready, also when it is idle (Linux and Windows; `BUI_raster_gpu_pending`). (concprog, pull request #10)
- **Benchmarks on Linux:** `bindings/rust/bench/common/measure.rs` measures CPU time (`CLOCK_PROCESS_CPUTIME_ID`) and memory (`/proc/self/status`) on Linux, so `bui-bench`, `bench_frames` and `cargo test` build there; Windows is unchanged. (concprog, pull request #10)

### Fixed
- **Browser-look text fields** take the CSS `color` and `font-size` the field itself is given (one that differs from its parent's); without them they keep Chrome's black 13.33px, as before.
- **Browser-look form controls** drew their text with Blender's UI drop shadow, which made it look heavy next to the page's text. They draw none now, as in a browser.
- **Python: an intermittent crash (access violation) when a native window and Tk share a thread.** The C callbacks the kit
  makes into Python (host hooks, window timer and close, reference counting) ran without the GIL when a window message
  was dispatched from inside Tk's `update()`, which releases the GIL around Tcl and whose notifier dispatches every
  window message of the thread. They now take the GIL first. It showed as `buipy_tk_compat` failing about one run in
  ten on Windows CI (and one in forty on v0.4.1); it passed 120 runs in a row after the fix.
- **Node: no window and no message.** When the addon could not get a window system (no `DISPLAY` or a display that
  does not answer, no Wayland socket) it fell back to headless silently, and a window that could not be created
  was dropped without a word: the app ran with nothing on screen and nothing in the log. The addon now prints why
  to stderr (and a window that cannot open is reported closed, so the app can end). `BK_window_supported` on Linux also
  asks Wayland only when the session prefers it, so it no longer says yes through a default Wayland socket that the
  window host would not use.
- **Node and Bun:** a relative `BUI_NODE_ADDON` path starts at the working directory, not at the package folder. The load error now shows the cause. (concprog, pull request #16)
- **Rust windows:** a dirty window with a pending frame request waits for that frame instead of a 0 ms timer, so `requestAnimationFrame` callbacks run once per frame. (concprog, pull request #10)
- **X11:** a frame callback that closes its window no longer renders into the closed window. (concprog, pull request #10)
- **X11:** a window that closes while its GPU device starts releases the device before the X window is destroyed (`BUI_raster_gpu_release`), so Mesa no longer prints `failed to create drawable`. (concprog, pull request #10)
- **CSS colors:** `color-mix()` in `hsl`, `hwb`, `lch` and `oklch` treats the hue of white, grays, black and `transparent` as missing (CSS Color 4 powerless hue), so the mix keeps the other color's hue: `color-mix(in hsl, white, blue)` is a light blue, not pink. (HEOJUNFO, pull request #18)
- **CMake subprojects:** `BUI_kit.h`'s include path is found when BUI is built as a subproject of another CMake
  project (Francis Giraldeau, pull request #12).
- **Debug builds:** `core/intern/list_sort_impl.h` (Blender's `list_sort`) declares its helpers `inline`, which in C99
  gives the linker nothing to call: a debug link failed. They are now `BLI_INLINE`, Blender's `static inline` (concprog, pull request #15).
- **Windows CI:** the Python Tk-compatibility test is no longer flaky (the GIL fix above), and the image-cache test no
  longer requires a timing-dependent number of cancelled decodes.

### Thanks
- [seclorum](https://github.com/seclorum): the Lua bindings and their examples (#19, #20).
- [concprog](https://github.com/concprog): the Linux GPU start, X11 frame pacing and Linux benchmarks (#10), the debug
  link fix (#15), and the npm packages for Linux and macOS with the `BUI_NODE_ADDON` fix (#16).
- [HEOJUNFO](https://github.com/HEOJUNFO): `color-mix()` and powerless hues (#18).
- [giraldeau](https://github.com/giraldeau): building BUI as a CMake subproject (#12).
- [YuFu-Onship](https://github.com/YuFu-Onship): the input method (IME) report that led to IME support (#14).
- [piaoboo](https://github.com/piaoboo): the Intel Mac test report (#17).
- [DanNoby](https://github.com/DanNoby): macOS testing and the Objective-C log (#6), and everyone who reported problems on
  Discord, including the Linux Mint user whose silent Node app led to the error messages.

## [0.4.1] - 2026-11-06

### Added
- **The C API is versioned.** `BUI_kit.h` has `BUI_KIT_VERSION_MAJOR` / `_MINOR` / `_PATCH`,
  `BUI_KIT_VERSION_STRING`, `BUI_KIT_VERSION` (0.4.0 is 400) and `BUI_KIT_VERSION_AT_LEAST`, the library
  reports its own with `BK_version()` and `BK_version_string()` (Python: `buipy.kit_version()`), and
  `BUI_DEPRECATED` is there for the day a function is retired. The number is BUI's own: `check_versions.py`
  refuses a release when the header differs, and `bump_version.py` moves it. The stability policy (no
  promise before 1.0, semantic versioning after, what counts as ABI) is in the header and in the C API
  guide. Changes that break the C API are listed here under "C API changes" from now on.
- **Third-party notices** (`THIRD_PARTY_NOTICES.md`), shipped with the wheels, the npm packages and the crates.

### Changed
- **License, following Blender's own wording:** BUI as a whole is under the GNU GPL, version 3 or
  later (the `LICENSE` file was already the GPLv3 text), and individual files keep their compatible
  `GPL-2.0-or-later` header, as Blender's do. The Python package, the Rust crates, the npm packages,
  the README and the website said `GPL-2.0-or-later` for the whole; they now say `GPL-3.0-or-later`.
- **README:** a lead-in sentence before each screenshot that isn't the output of the snippet above it,
  plainer headings ("Pick your language", "Python", "Rust: HTML and CSS, without a browser"), and a
  corrected "Who wrote it?" (the code is written by agents, a human directs and reviews it).
- **Limitations, said plainly:** a list in the README (Status and roadmap) and a new website page,
  covering accessibility (none yet), text and input methods, the non-native look, GPU backends,
  platforms, retained mode with no visual editor, and that the numbers come from one machine. The
  FAQ answers "is it immediate mode?" and "is it accessible?"; accessibility joins the roadmap.

- **macOS:** the testing guide now lists both testers ([Krish Kalaria](https://github.com/krishkalaria12): issue #3, fixed by
  pull request #4; [DanNoby](https://github.com/DanNoby): 17/17 tests, issue #6), explains the Command Line Tools versus
  SDK mismatch (`ld: tapi error: malformed file`: select the full Xcode toolchain and delete
  `build/`), and records a bug from his log (fixed below: Objective-C printed "Class BUIKitView is
  implemented in both"). The docs and the website say two Apple Silicon Macs.
- **Python:** Dear ImGui (`blenderui.imgui`) is compiled into the `buipy` extension; the separate
  `_buiimgui` extension is gone (the module is still named `_buiimgui`, created by
  `buipy.imgui_module()`). The public API is unchanged.
- **CI:** the Apple Silicon runner is `macos-15` (GitHub retired `macos-14`).
- **Releases:** `tools/bump_version.py --npm patch` moves every published npm package by that kind from its
  own version (native 0.3.0 to 0.3.1, svelte 0.1.0 to 0.1.1; a package that isn't on npm yet keeps its first
  version), and `release.yml` skips a package that is not on npm yet with a clear warning instead of failing
  (a new package's first publish is manual, then it gets a trusted publisher; `tools/release.py` shows it as
  MANUAL). A release is also refused when `THIRD_PARTY_NOTICES.md` is out of date.
- **Svelte** now publishes from CI like the other npm packages (its trusted publisher is set up).

### Fixed
- **Browser-look text fields** take the CSS `color` and `font-size` the field itself is given (one that differs from its parent's); without them they keep Chrome's black 13.33px, as before.
- **Browser-look form controls** drew their text with Blender's UI drop shadow, which made it look heavy next to the page's text. They draw none now, as in a browser.
- **Backspace over a Blender value resets it to its default, not to zero** (number fields, sliders,
  vector fields, checkboxes; the right-click "Reset to Default Value" already did, and the docs always
  said Backspace resets to the default). A widget's default is the value it was made with, or an
  explicit `default`, in every language: the kit records the first value a widget gets as its default
  (`NF_DEFAULT_SET`) and the dead "zero" flag of `reset` is gone. Text fields still clear.
- **Website:** the interactive panel on the home page is labelled as a browser sketch, and it now does
  what the text next to it says: dragging down across X, Y and Z edits all three, and Ctrl+C / Ctrl+V
  over a field copy and paste a value.
- **macOS:** Python printed `objc: Class BUIKitView is implemented in both buipy... and
  _buiimgui...` (also `BUIKitNSWindow`, `BUIKitWindowDelegate`, `BUIKitAppDelegate`) when both
  extensions were loaded: each linked the whole kit, Cocoa host included, so the classes were
  registered twice (reported by [DanNoby](https://github.com/DanNoby), issue #6). A process now
  holds one kit: `buipy` and Dear ImGui are one binary on every platform, which also means one
  theme and one set of kit state instead of two.

## [0.4.0] - 2026-11-06

### Added
- **Video, in every language** (`kit/intern/image`: `video.c`, `movie*.c`). One codec
  interface for GIF, WebP and video (Blender's MovieReader shape: open, output size, next,
  seek, close) and one clock (`play.c`: pause, seek, rate, loop, end). The OS decodes,
  loaded at run time so a machine without it still starts: Windows Media Foundation
  (`IMFSourceReader` with a DXVA Direct3D 11 device manager; decoding and scaling on the
  GPU), Linux GStreamer (`decodebin ! videoconvert ! videoscale ! appsink`, `dlopen`ed;
  VA-API through its `va` plugin), macOS AVFoundation (written, **untested**: no Mac).
  Frames are NV12 at the size drawn, two per player reused (no allocation per frame), in
  one GPU texture pair per player updated in place (YCbCr to RGB in the Direct3D 11 and
  OpenGL shaders; the software raster converts what it draws); off screen, clipped or in a
  window that isn't rendering, nothing is decoded. C: `BK_video_*` (new, play, pause,
  seek, rate, loop, poster, controls, state, time, duration, size, listener, texture,
  backends), the `"video"` node with Blender-style controls (play/pause button, scrubber
  with the time; `BK_node_set_video`), canvas items' `video`. Rust: `<video src loop
  poster autoplay>`, `video().video(handle)`, `blenderui::Video` (play, pause, seek,
  set_rate, set_loop, time, duration, state, `on_state`, texture), `Painter::video`.
  Python: `bui.Video` and the `Video` component (`controls`, `on_ended`). React /
  @blender-ui/native / `bui build`: `<video>`. Dear ImGui: `BK_video_texture`. Muted
  autoplay by default; no audio yet.
- **GPU NV12 pixmaps and stream textures**: `BuiPixmap.format` (`BUI_PIXMAP_NV12_BT601`
  / `_BT709`) and `.stream` (frames of one stream update one texture in place), and
  `BUI_pixmap_read`. The GPU parity test covers them (Direct3D 11 and OpenGL).
- **Pay only for what you use: one feature table** (`features.json`): image formats,
  video, the GPU renderers, FreeType, the file browser and Dear ImGui are CMake options
  (`features.cmake`), cargo features of `blenderui-sys` and `blenderui` (same names;
  build.rs maps them and checks the list), and what `bui build` reads. Off, a part isn't
  compiled; its API stays. `bui build` links the smallest prebuilt runtime (`base`,
  `media`, `full`) with the features an app uses: `--features`, then package.json
  `"bui": {"features": [...]}`, then detection in the bundle (`<video>`, media file
  extensions, `gpu:`, file dialogs).
- `bench/video` (`bui_video_bench`, `make_clips.sh`) and `tests/video_test.c`,
  `bindings/rust/blenderui/tests/video.rs` (counting allocator), `features.rs`,
  `bindings/python/tests/test_video.py`.
- **Images, once in C for every binding** (`kit/intern/image`, after Blender's imbuf: one
  image type, `BKImBuf`, and a format table): PNG, GIF (animated), BMP, TGA and QOI with
  Wuffs (memory-safe), JPEG with libjpeg-turbo 3.1.2 (EXIF orientation, CMYK, DCT-scaled
  thumbnails), WebP with libwebp 1.6.0 (lossy, lossless, animated), Radiance HDR (after
  Blender's), PNM (ASCII and binary) and SVG (the kit's nanosvg; `BUI_IMAGE_SVG`, on).
  Decoded at the size drawn into premultiplied pixels, on a worker pool (visible first,
  prefetch, cancellation), into one memory-budgeted cache (`BK_image_set_budget`, 256 MiB);
  an arriving image redraws only its rectangle, and layout uses the header's size.
  C: `BK_imbuf_*`, `BK_image_*`, `BK_node_set_image_source`, `BK_node_set_imbuf`,
  canvas items with `src` / `imbuf` / `fit`. Rust: `<img>` and CSS background images in
  every format, `Image::open` / `decode` / `from_rgba` / `texture`,
  `Painter::image_file(_cover)`, `image_stats`, `set_image_budget`, an image column in the
  data table (`CellRender::Image`), chat-list media (`Record::media`), and a
  `PaintSink::image`. Python: `blenderui.image_decode` / `image_probe` / `image_texture` /
  `texture_free` / `image_stats` / `set_image_budget`, the `Image` component, and tkinter
  `PhotoImage` reading JPEG, WebP, BMP, TGA, QOI, HDR and SVG too (`format="gif -index n"`
  picks a frame). Dear ImGui: textures from images (`image_texture`, `BK_imbuf_texture`).
- Blender's `MEM_get_memory_in_use` / `MEM_get_memory_blocks_in_use` leak counters, and
  its condition variables and thread pool (`BLI_condition_*`, `BLI_threadpool_*`) in core.
- `bench/images`: the decoder comparison and the thumbnail-grid benchmark (`bui_image_bench`).
- **Animated GIF and WebP play**, decoded one frame at a time at the size drawn (the cache
  holds the shown frame, the next one and the decoder; no all-frames limit), each frame for
  its delay, looping as the file says (GIF disposal and blending, WebP's canvas). Frames
  advance on the context's frame timer and repaint only their rectangle; an animation off
  screen, clipped away, in a row that isn't shown or in a window that isn't rendering
  pauses (no decoding, timers or renders). `frame` holds one frame: the `<img frame>`
  attribute (Rust, React), `Painter::image_file_frame`, `Image(frame=)`,
  `BK_node_set_image_frame`, canvas items' `frame`. Reduced motion holds them all:
  `blenderui::set_reduced_motion` (CSS `prefers-reduced-motion: reduce` then matches),
  `bui.set_reduced_motion`, `BK_set_animations(0)`. Stepping animations yourself (Dear
  ImGui): `BK_anim_open` / `BK_anim_next` / `BK_imbuf_texture_update`, Rust
  `blenderui::Animation` and `Image::update_texture`, Python `blenderui.AnimatedTexture`.
  One frame alone: `BK_imbuf_decode_frame`, `image_decode_frame` (tkinter `-index n` uses it).
- **Images over 2047 px on the GPU**: a texture of their own on Direct3D 11 and OpenGL
  (tiled only past the device limit; `BUI_GPU_MAX_TEXTURE` forces it for tests), freed
  when the kit frees the image (`BUI_image_forget`) or after 120 unused frames, within
  256 MiB. The parity test compares them with the CPU raster, whole and tiled.
- `BKImageStats.decode_ms` (time the workers spent decoding) and `MEM_get_allocations_total`.
- `bench/images`: `bui_image_bench <dir> anim <count>`, many animations at once.
- **Svelte** (new npm package `@blender-ui/svelte` 0.1.0, Svelte 5.57): Svelte 5 components in
  native windows, with feature parity with `@blender-ui/react`: `render(Component, options)`,
  `createRoot(window)`, `act(fn)`, Blender's ten widgets as components, BUI's signals (each a
  Svelte store, `$count`), headless tests and screenshots, Node.js (`--import
  @blender-ui/svelte/register`), Bun (`--preload`) and `bui build` / `bui run`. Runes, snippets,
  bindings, keyed `{#each}`, `{#await}`, `{#key}`, context, lifecycle and scoped `<style>`
  blocks work; transitions run their start and end without animating in between. Svelte has
  no custom-renderer API, so its compiled components run on `@blender-ui/native`'s DOM.
- **`@blender-ui/native`, a fuller DOM:** a window-less `document` whose nodes are detached until
  inserted into a window's tree (then created natively with their subtree), `DocumentFragment`,
  `Comment` (an anchor that takes no space), `cloneNode`, `before` / `after` / `append` /
  `prepend` / `replaceWith`, `contains`, `isConnected`, `el.style` with `cssText` /
  `setProperty` / `removeProperty`, `el.classList`, DOM properties that reflect attributes
  (`disabled`, `hidden`, `value`, `checked`, `type` ...) on `HTMLElement`, `dispatchEvent`,
  `event.composedPath()` and `cancelBubble`. Nodes made by `document` are freed natively once
  removed and dropped.
- **A shared layer for framework bindings:** `@blender-ui/native/host` (`open`, `blenderWidgets`,
  `applyProps`: what React's binding did on its own), `@blender-ui/native/globals` (the browser
  globals DOM frameworks read), and `bui build` bundling with the Bun plugin of every
  `@blender-ui/*` package that declares one (`"bui": { "bunPlugin" }`). A binding for another
  framework is a thin adapter over these.
- **Benchmarks:** `bench/cells.js --svelte [--signals]` and `bench/startup.js --svelte`;
  `cells.js` also reports `js_us_per_update` (500 updates back to back, each applied by the
  framework and sent to the UI thread: the JavaScript cost of an update alone) and `heap_mb`.
- **Svelte, faster updates:** compiled components import `@blender-ui/svelte/internal`, which
  serves Svelte's runtime with `set_text`, `set_attribute`, `set_class`, `set_style` and `clsx`
  writing straight into BUI's nodes (each used only while Svelte's own has the shape it was
  written for; a test compares them on the same inputs). A BUI signal passed as a value
  (`{label}`, `style={style}`, `class={cls}`) binds its node: a write updates it without Svelte
  running, as React's signal props do.
- **Svelte, faster start on Node.js and Bun:** with Bun installed, `register` bundles Svelte's
  client runtime once (per Svelte version) into `node_modules/.cache/@blender-ui/svelte` and
  serves it from there; the compile cache is found from the working directory up, and cache
  keys no longer load `node:crypto`.
- **`@blender-ui/native`, slimmer nodes:** attributes are a flat array made by the first one
  (not a `Map` per element), `tagName` is derived from `localName`, and children, signal
  bindings, listeners and form state live on the prototype until a node has them; a text node
  is five fields. About 0.7 MB less JavaScript heap for a 3,000-cell grid, in React and Svelte
  alike.
- **Measured** (3,000 cells, one session, Node 26 / Bun 1.4 / QuickJS): an update costs 17 / 19 /
  36 µs of JavaScript in Svelte with signals (was 87 / 86 / 793; React with signals 23 / 17 / 40),
  65 / 76 / 790 µs with runes (was 85 / 78 / 790); a Svelte app's first frame is 135 ms on Node.js
  and 121 ms on Bun (was 393 / 203; React 125 / 107). Svelte still keeps 10–17 MB more than React
  with signals at 3,000 cells: its own effects and each-block items. Details in
  docs/javascript.md.

### Changed
- `BUI_raster_image` takes a `BuiPixmap` (premultiplied pixels with a key), a source
  rectangle and flags; it filters bilinearly (exact copies at 1:1) on the CPU and on both
  GPU renderers, and the GPU atlas finds images by key instead of hashing their pixels
  every frame.
- `blenderui::Image` holds the kit's decoded image instead of a `Vec<u8>` (`width` and
  `height` stay public; `from_png` is deprecated in favour of `open`; `image_rgba` takes any
  `AsRef<[u8]>`). The automation `App::draw` waits for image decodes it started.
- tkinter `PhotoImage` decodes through the kit (the Python PNG/PPM decoders and the
  round trip through the real Tk for GIF are gone).
- Images whose source rectangle is outside the canvas clip are neither decoded nor played.
- **Builds**: every C file compiles with function and data sections (`-ffunction-sections
  -fdata-sections`, MSVC `/Gy /Gw`) so linkers drop unused code, and MSVC Release builds
  get `/O2` explicitly: under cmake-rs (`blenderui-sys`) the kit was compiled unoptimized.
  The Node addon and the QuickJS runtime build with the new `dist` profile (fat LTO, one
  codegen unit): `bui-runtime.exe` went from 8,693,760 to 7,097,856 bytes, and an app
  made with `bui build` is about 7 MB (the docs said about 5 MB; that figure predated the
  image decoders). The Node test now checks that `bui build` adds only the bundle and
  holds the runtime to its measured size plus 5 %.
- **`@blender-ui/native`:** siblings are a linked list (insert, remove and `nextSibling` are
  O(1); `childNodes` returns a new array), and listener maps are made on the first listener.
  Re-rendering 3,000 cells per frame from React costs a little less CPU.
- **`@blender-ui/native`:** reading `el.style` returns the inline style object (its `cssText`
  is the old string); setting it still takes a string, an object or a signal.
  `addEventListener` accepts any event type (those BUI doesn't report only fire through
  `dispatchEvent`) instead of throwing.
- **`@blender-ui/react`** uses `@blender-ui/native/host` for its props, events, widgets and
  window options; its API and behaviour are unchanged.
- **`bui build`** bundles with `Bun.build` (and the framework plugins it finds) instead of the
  `bun build` command line.
- **`bench/startup.js`** counts launches that fail at exit (after their first frame, a
  sporadic crash on Bun at quit) instead of aborting.

### Removed
- The `png` crate as a dependency of `blenderui` (the website-screenshot examples still use
  it to write PNGs, as a dev-dependency).

## [0.3.0] - 2026-11-06

### Added
- **shadcn Data Table and virtual list for Rust** (`blenderui::shadcn`): the API of
  shadcn/ui's Data Table (TanStack `ColumnDef`, sorting, column and global filters,
  pagination, row selection, column visibility, controlled and uncontrolled state) as
  `<DataTable columns={..} data={..} />` / `DataTable::new`, with `DataTableColumnHeader`,
  `DataTablePagination`, `DataTableViewOptions` and `DataTableToolbar`, on the painted table;
  cells are typed (text with a number format, checkbox, badge, progress, row actions), so a
  million rows stay O(visible). `VirtualList` and `ChatList` with TanStack Virtual's names
  (`estimate_size`, `overscan`, `get_item_key`, `scroll_to_index`, `scroll_to_offset`,
  `measure_element`, `on_range_change`) over the variable-height list. The logic is in
  `blenderui_table::tanstack` and `blenderui_vlist::rows`.

### Changed
- **macOS:** the docs and the website now say the Cocoa host has been tried by hand on an Apple
  Silicon Mac, by [Krish Kalaria](https://github.com/krishkalaria12) (issue #3, pull request #4).
- **Website:** a video of the variable-height list (downloaded only when played), shadcn pages,
  and a crates.io link in the footer.

## [0.2.0] - 2026-11-05

### Added (latest: summary)
The newest work. Details for some items follow in the sections below.

- **Data table and variable-height list for Rust** (new crates `blenderui-table`,
  `blenderui-vlist` and `blenderui-paint`, used by `blenderui`): a virtualized data table
  (a million rows by twenty columns, painted from typed columns, sorting, selection,
  resizable columns) and a chat-grade list with items of different heights (a two-level height
  index, scrolling anchored to an item, opens at the newest message, a file-backed source for
  ten million messages), both on Blender's own virtualization ideas. See the benchmarks in the
  docs.
- **Release pipeline:** one tag publishes the Rust crates (crates.io), the npm packages (trusted
  publishing) and the Python wheels (PyPI, trusted publishing), with a version check first.
- **Text:** glyphs sit on the same baseline in every size, so labels are centered in pills and
  buttons.
- **Dear ImGui on BUI** (`bindings/imgui/`): the real Dear ImGui 1.93.1 WIP
  (vendored, MIT) on a BUI platform + renderer backend (`imgui_impl_bui`),
  hosted in a kit `custom` node: BUI's windows and input, the software raster,
  Direct3D 11 or OpenGL 3.3, damage-driven frames (idle costs nothing),
  Blender's theme colors and metrics and the Inter font
  (`ImGui_ImplBUI_StyleBlender`).
  - **Bindings generated from `imgui.h`:** C (`cimgui.h`, all 399 functions,
    CMake target `bui_cimgui`), Python (`import blenderui.imgui`, the
    `_buiimgui` extension, 366 of 399 functions) and Rust (the
    `blenderui-imgui` crate: FFI for 385 of 399, a safe layer for 366, and a
    runner). C++ uses `imgui.h` unchanged (`bui::imgui`).
  - **Blender widgets:** with `-DBUI_IMGUI_BLENDER_WIDGETS=ON` (Rust feature
    `blender-widgets`), an edited `imgui_widgets.cpp` makes ImGui's widgets
    Blender's: `DragFloat` is the drag-to-scrub number field, `SliderFloat`
    the number slider, checkboxes drag-toggle, menus and combos get Blender's
    menus. Window title bars, tooltips, plain popups, tables and the color
    picker keep ImGui's drawing.
  - Examples: `examples/imgui_demo.cpp`, `imgui_demo_c.c`,
    `imgui_blender_compare.cpp`, `bindings/rust/blenderui-imgui/examples/demo.rs`.
- **Linux GPU renderer on OpenGL 3.3 core** (`gpu/intern/gpu_gl.c`): the same
  instances, atlases, Slug text and uber-shader as Direct3D 11, translated to
  GLSL; GLX on the X11 window's connection, EGL (then a GLX pbuffer) offscreen;
  `libGL`, `libEGL` and `libX11` are loaded at run time, so no GL headers are
  needed and BUI falls back to the CPU raster where OpenGL is missing. The GPU
  parity test passes on Mesa's software OpenGL and on an NVIDIA GPU.
  `BUI_GPU_EGL` picks the EGL platform.
- **macOS: a native Cocoa window host** (`kit/intern/kit_window_cocoa.m`),
  ported from Blender's GHOST Cocoa backend, with Retina scaling. Experimental:
  checked by CI and tried by hand on an Apple Silicon Mac by [Krish Kalaria](https://github.com/krishkalaria12) (issue #3,
  pull request #4), which found the fixes listed below (see `docs/macos-testing.md`). Python can
  fall back to the Tk window with `BUI_HOST=tk`; JavaScript stays headless on
  macOS.
- **Light theme:** Blender's Dark (default) and Light presets, generated by
  `tools/gen_theme.py` from Blender's `Blender_Dark.xml` / `Blender_Light.xml`
  over `userdef_default_theme.c` (`kit/intern/kit_theme_presets.c`). Switch at
  run time with `BK_set_theme("light")` (C), `bui.set_theme("light")`
  (Python, also forwarded to the ImGui extension), `blenderui::set_theme` /
  `Application::theme` (Rust), `new App({ theme })` / `app.setTheme` and
  React's `render(..., { theme })` (JavaScript), or with `BUI_THEME=light`
  without code. Widgets, panels, the region background, the `styled` HTML
  sheet and ImGui's Blender style all follow. `BK_theme_name` /
  `BK_theme_color` read the active theme.
- **Three looks in Rust and JavaScript:** plain HTML now looks like a browser's
  (black text on white, Chrome-style form controls, in Inter); `styled` gives
  any subtree Blender's look and Blender's widgets; and ten **Blender
  components** (`Button`, `Checkbox`, `Radio`, `NumberField`, `NumberSlider`,
  `TextField`, `TextArea`, `ColorSwatch`, `Dropdown`, `ProgressBar`) are
  Blender's widgets anywhere (`<NumberSlider>` in `rsx!` and JSX,
  `NumberSlider()` in builders, `win.createElement("NumberSlider")`).
- **CSS effects, animations and transitions** (Rust and JavaScript):
  `@keyframes` animations and transitions (every longhand, easing functions,
  interruptible transitions), `filter` and `backdrop-filter`, blend modes,
  `clip-path`, masks, 2D transforms and `border-image`. Frames render only
  while something moves; headless windows step a virtual clock.
- **Blender's string search** (`kit/intern/blender/interface_string_search.cc`,
  `core/intern/string_search.cc`): menu search ranks by word initials and
  forgives typos ("ad cu" finds "Add Cube"), with Blender's recent searches
  ranked first for short queries (`BK_recent_searches_*`).
- **Blender's expression evaluator** (`core/intern/expr_pylike_eval.cc`): type
  math into number fields (`2*pi`, `min(4, 3)`, `x if c else y`);
  `BK_eval_number` from C.
- **Text-edit undo** (`kit/intern/blender/interface_undo.cc`): Ctrl+Z /
  Ctrl+Shift+Z inside a text field while you type.
- **Blender's float display precision** (`kit/intern/blender/interface_utils.cc`,
  `UI_calc_float_precision`): small values show the decimals they need.
- **Panel animation:** panels collapse and open with Blender's animation.
- **Documentation website:** <https://bui.preetham.top>, with tutorials per
  language, concepts, guides, references and benchmarks, and new screenshots
  in dark and light (`website/public/images/shots/`, regenerated by
  `python tools/gen_doc_images.py --site`).
- **`blenderui` on crates.io** (`cargo add blenderui`); `blenderui-imgui` is
  used from git for now.

### Changed (closer to Blender 5.x)
- **Text is rendered like Blender's BLF:** BUI now vendors FreeType 2.13.3 (`gpu/extern/freetype`, CMake `BUI_TEXT_FREETYPE`, on by default) and renders as `blenfont/intern/blf_glyph.cc` does:
  - light hinting;
  - Blender's gamma-1.43 coverage table;
  - the variable Inter at the text's optical size, clamped to the axis as Blender does, so UI text gets the 14 pt design instead of the static 18 pt cut;
  - bold as the font's weight-700 instance.

  Kerning stays off, matching Blender, whose FreeType is built without `GPOS` kerning.
- **Text shadows:** widget text gets Blender's 1 px drop shadow, and panel titles its soft 3×3 one (`uiFontStyle.shadow`).
- **Icons are Blender's own:** the 781 SVGs from `release/datafiles/icons_svg` (`tools/gen_svg_icons.py` → `kit/intern/kit_icons_svg.c`) are rasterized with Blender's nanosvg, the way `blf_glyph_cache_add_svg` does. Mono icons use the text color or their theme color (object orange, modifier blue …), and color icons keep their colors.
- **The theme follows Blender 5.x** (`userdef_default_theme.c`): every widget color set, the navigation-bar background, panel outline and menu shadow.
- **Panels** are ported from `interface_panel.cc`:
  - chevron icons and the grip icon;
  - 1.25-unit headers for sub-panels too;
  - sub-panels indented 0.7 units and inset 0.1 units, with no separator line;
  - no hover tint.
- **Properties navigation bar:** 1.4-unit tabs in aligned groups, using `wcol_tab` colors. `SideTabs` takes `None` between pages to start a group.
- **Widgets:**
  - unit values drop trailing zeros ("0 m", "90°");
  - unembossed buttons draw no hover backdrop;
  - toggles show icons at alpha 0.75 when off;
  - checked checkbox labels use `text_sel`;
  - menus are at least 9 units wide;
  - tree views indent 0.7 units, with disclosure-triangle icons;
  - scrollbars are `V2D_SCROLL_WIDTH` wide.
- **Number fields and sliders drag as in Blender** (`interface_handlers.cc`):
  - **Number fields** (`numedit_but_NUM`): a float moves one click step per pixel (Shift: a tenth of that). An integer moves 1, ½ or 1/16 per pixel, depending on its range.
  - **Sliders** (`numedit_but_SLI`) follow the pointer across their width from where the drag began (Shift: 1/20 the speed). When the drag ends, the pointer is put back at the value's position.
  - **Ctrl snapping uses Blender's rules** (Ctrl+Shift is finer):
    - unbounded floats snap to whole units, degrees to 10°;
    - sliders snap to 0.1, 1 or 10 depending on their range;
    - integers snap to multiples of 10.
  - **Limits:** past a limit the drag's starting point moves with the pointer, so dragging back responds at once.
  - **Threshold:** the movement inside the drag threshold is ignored, so values don't jump when a drag starts.
  - **Clicks:** Ctrl+click types a value. A drag that changed nothing counts as a click.
  - **Escape** cancels a drag and restores the values.
- **Dropdown chevrons** are drawn as thick as the shader's menu triangle bars.
- **Checkboxes:** the checkmark is the one Blender's widget shader draws (two 0.14-unit bars, `ROUNDBOX_TRIA_CHECK`), so it fits inside the box. Label text starts right after the box.
- **Labels without icons** are inset one pixel instead of a text margin (`BUT_NO_TEXT_PADDING`), so right-aligned property labels line up as in Blender.
- **`Split`** is its own `split` layout, with its columns `columnspace` (0.4 units) apart, as `Layout::split` spaces them.
- **Panel bodies** are laid out as `ED_region_panels_layout_ex` lays them out:
  - the panel's own content is inset by `panelspace` on every side;
  - sub-panels are full width, with no gaps between them;
  - header widgets start at `panel_label_offset`, and the title follows them.

### Added (components)
- **`NodeEditor` / `Node`** (`kit/intern/kit_nodes.c`): Blender's node editor canvas, ported from `space_node` (`node_draw.cc`, `drawnode.cc`, `node_select.cc`, `node_relationships.cc`) and `view2d_ops.cc`.
  - **Drawing:**
    - nodes with headers in the theme's node-class colors and outlines for selected and active nodes;
    - sockets colored by type;
    - number fields on unlinked inputs;
    - bezier links (`noodle_curving` 4), colored by socket type;
    - Blender's dot grid.
  - **Editing:** select (Shift toggles), move (Ctrl snaps), box select, drag sockets to link, drag a linked input to pick its link up, Ctrl+RMB to cut links, drag input fields to change values.
  - **View and keys:** MMB pans and Ctrl+MMB zooms; the wheel zooms about the cursor (Ctrl/Shift+wheel pans). X / Delete deletes, A / Alt+A selects or deselects all, H collapses, Home frames all.
- **`Area` / `AreaHeader`**: an editor area. A 1.3-unit header (`HEADERY`) with the editor-type menu, items laid out from `UI_HEADER_OFFSET`, and `Spacer()`s pushing the rest right; the editor fills the space below.
- **Middle and right mouse buttons for editors:** classes flagged `CLS_BUTTONS` get middle and right presses as press, drag and release, with `BK_BUTTON2` / `BK_BUTTON3` in the event's modifiers.
- **`Sidebar`**: an editor's N-panel. Panels with a `category` show under vertical tabs with rotated labels (`panel_category_tabs_draw_all`); Ctrl+Wheel cycles them.
- **`fill=True`**: in a column, the component takes the spare height, as a region fills its area.
- **`tools/blender_compare.py`**: renders BUI's version of a piece of Blender's UI next to a capture from a real Blender. **`tools/png_pixels.py`** reads pixels from PNGs.

### Added (file browser)
- **Blender's File Browser** (`kit/intern/kit_filebrowser.c` and the `kit_file*` / `kit_fsmenu.c` files), ported from `editors/space_file`. The Blender sources are in `ui/space_file` for reference.
  - **Node:** `BK_node_new("filebrowser")`, with properties for the folder, file name, mode (open, save, folder), multiple selection, filters, sorting and search. It is the whole browser:
    - bookmark panels: Volumes, System, Bookmarks (saved to `bookmarks.txt`) and Recent;
    - the folder path bar;
    - the file list: Name, Date Modified and Size columns; click a header to sort;
    - the execute bar.
  - **Keys:** Blender's file browser keymap. Return, Backspace, Alt+arrows for history, Ctrl+H for hidden files, Ctrl+B to bookmark, I for a new folder, F2 to rename, R to refresh, A / Alt+A to (de)select all.
  - **Dialog:** `BK_file_dialog` shows the browser in its own window and returns the chosen paths.
  - **Speed:** dates, sizes and icons are computed when a row is first drawn, and hover redraws only the changed rows.
  - **Platforms:** Linux, BSD and macOS (`kit_filebrowser_posix.c`), and Windows (`kit_filebrowser_win32.c`).
- **Python:** `bui.filebrowser.ask("open" | "save" | "directory", ...)`. `tkinter.filedialog` (through `bui.tksyntax`) and `QFileDialog` (through `bui.qtsyntax`) now show this browser. Set `BUI_FILEDIALOG=native` to get the operating system's dialogs instead.
- **Theme:** the `space_file` colors (`file_back`, `file_text`, `file_header`, `file_row_alternate`).

### Added (platforms)
- **Linux: native windows on X11** (`kit/intern/kit_window_x11.c`, the same `BK_window_*` API as Win32). Wayland sessions run it through XWayland.
  - **Input:** button and key mapping after Blender's `GHOST_SystemX11`; key repeat filtered.
  - **Window:** `Xft.dpi` scale, `CLIPBOARD` copy and paste, cursors (hidden while scrubbing), pointer warp, size hints.
  - **Loop:** timers, frame pacing and a pipe for cross-thread wakes, in one `select()` loop.
  - **Drawing:** damaged rectangles are put with `XPutImage`.
- The window host is now split by platform: `kit_window_win32.c`, `kit_window_x11.c` and `kit_window_null.c` (others).
- **The C libraries and the Python module build on Linux:** missing POSIX headers fixed, `libm` linked, position-independent code. All C and Python suites pass on Linux (Kali under WSLg), including a new native-window smoke test (`tests/window_smoke.c`).

### Added (JavaScript: `@blender-ui/native` 0.2.0, `@blender-ui/react` 0.1.0)
- **`@blender-ui/native`** (`bindings/node`, napi-rs crate `blenderui-node`): BUI from JavaScript in native windows, GPUIX style, on **Node.js and Bun**.
  - A DOM-like API: `createElement`, `setAttribute`, `appendChild`, `insertBefore`, `addEventListener` (events bubble; `stopPropagation` works), `requestAnimationFrame`, `getBoundingClientRect`, `screenshot`.
  - BUI runs on its own UI thread, so JavaScript is never blocked and an idle UI uses no CPU.
  - Each tick sends only the changes: one `Int32Array` of ops and a string table per window. Events return through a thread-safe function.
  - Animation frames are vsync-paced with one rebuild per frame.
  - Headless mode for tests.
  - **Signals** (the Rust hooks' `Signal` / `Memo` / `Effect`): `signal`, `memo`, `effect`, `batch`, `untrack`, `startTransition`, `ref`. A signal bound to an attribute, `style` or text updates that node alone. Also usable without the addon (`@blender-ui/native/signals`).
    - Push-pull and glitch-free.
    - Unobserved memos hold no subscriptions.
    - Transitions run their effects after urgent ones, in 5 ms slices.
- **`@blender-ui/react`** (`bindings/react`): a React 19.3 renderer (react-reconciler 0.34).
  - **Hooks by React's names, backed by signals:** `useState`, `useReducer`, `useRef`, `useMemo`, `useCallback`, `useEffectEvent`, `useEffect` / `useLayoutEffect` / `useInsertionEffect`, `useSyncExternalStore`, `useTransition`, `useDeferredValue`, `useActionState` and `useOptimistic` take React's arguments and run at React's moments.
    - Passed as a prop or child, their state updates that node without a re-render.
    - Read while rendering, it re-renders the component, as with React.
    - At 3,000 cells, React with signals costs about what the plain API does: about a quarter less CPU per frame and memory than re-rendering (production builds).
  - **Conformance suite:** runs each hook beside React's original (development and production builds, StrictMode). It fails when React adds a hook that isn't covered, which caught React 19.2's `useEffectEvent`.
  - **JSX runtime** (`"jsxImportSource": "@blender-ui/react"`): render tracking for components, and types that let host props take signals.
  - **Host components:** HTML host components, `className` / `style` objects / events, and one native batch per commit. `<Suspense>`, `<Activity>`, actions and `<ViewTransition>` (without animation) work.
- **Standalone executables** (`bui build`, in `@blender-ui/native`):
  - **Default:** `bui-runtime` (new crate `blenderui-qjs`), BUI with an embedded QuickJS engine (4.9 MB). It runs both packages unchanged, with JavaScript on the UI thread. An app is the runtime with its bundle appended: about 5 MB, first frame in about 70 ms at 19 MB of RAM, and no console window on Windows.
  - **`--bun`:** compiles a Bun executable with the addon embedded.
  - **`bui run`:** runs an app on the QuickJS runtime without building.
- **`blenderui-jsview`** (new crate): the op decoder, mirrored tree, event listeners and window operations, shared by the napi addon and the QuickJS runtime.
- **Style objects holding signals** (`style={{ color: colorSignal }}`) are bound: only that node's style updates.
- **Startup benchmark** (`bench/startup.js`): first frame, launch to exit, RAM and size, for Node, Bun, the Bun executable and the QuickJS executable.
- **Benchmarks** for JavaScript (`bindings/node/bench/cells.js`, Node or Bun) measure CPU with the process cycle counter, as the Rust benchmark does.
- **Rust:**
  - `UiSender` / `App::ui_sender()`: run closures on the UI thread from any thread.
  - `Application::keep_alive`, `App::run_pending`, `App::on_window_closed`, `App::close_window`, `Div::key`, `blenderui::native_windows()`.
  - `css::Value::Shared`, and `StyleBlock` for `&[Decl]`, for pre-parsed styles.
- **C:** `BK_window_wake_init` / `BK_window_wake` (a cross-thread wake through a message-only window) and `BK_window_set_keep_alive`.

### Fixed
- **Browser-look text fields** take the CSS `color` and `font-size` the field itself is given (one that differs from its parent's); without them they keep Chrome's black 13.33px, as before.
- **Browser-look form controls** drew their text with Blender's UI drop shadow, which made it look heavy next to the page's text. They draw none now, as in a browser.
- **GPU text:** `BUI_gpu_slug()` read the environment on every text run, which pushed the GPU raster from 1.6 to 9.4 ms per frame at 3,000 cells. It now reads it once.
- **`WindowHandle::update`:** `cx.notify()` inside the closure didn't re-render that window.
- **Python, hidden Tk root:** BUI's hidden Tk root (started before the first window on macOS, and by the Tk host) became `tkinter._default_root`, so a real tkinter program's `StringVar()` bound to the hidden interpreter and its widgets never saw the value.
- **tkinter on HiDPI:** a window fitting its content (and `simpledialog` windows) was scaled twice, so it came out twice too large on Retina displays and other scaled screens.
- **tkinter on macOS:** `Menu` defaults to `tearoff=0`, like Tk on Aqua.
- **`geometry()` round trip:** `root.geometry(root.geometry())` doubled the window on Retina displays and other scaled screens, and on macOS moved it down by the title bar. The getter now reports logical pixels, and on macOS `wm("pos")` sets the content's position, the one `wm_get("pos")` reports.
- **macOS, Python:** Quit (Cmd+Q, the Dock) did nothing while Tk owned `NSApp`, the default when tkinter is installed. It now asks every BUI window to close, as without Tk.

### Changed
- **Text looks like Blender's:** Inter, Blender's UI font, is embedded and is the default face on every platform. The portable stb_truetype engine is now the default on Windows too. `-DBUI_TEXT_GDI=ON` (Rust: the `gdi-text` feature) restores GDI and system fonts. `BUI_TEXT_STB` and `portable-text` are now no-ops.

### Added
- **Slug as a flag:** GPU text is Slug or the per-glyph atlas, chosen at build time (CMake `BUI_SLUG`, Rust feature `slug`, both on by default) or at run time (`BUI_gpu_set_slug`, `bui.set_slug`, `Application::slug` / `blenderui::set_slug`, `BUI_SLUG=1/0`).
- **Optional props and keys** (Rust): `Option<T>` props and `children` may be left out in `rsx!`, and a missing required prop is a compile error that names it. `key={..}` ties a component's hook state to the key instead of its position. Struct components opt in with `#[derive(Props)]`.
- **CSS** (Rust):
  - **Applied at-rules:** `@container` size queries (`container-type`, `container-name`, `container`), `@font-face` (loads local font files) and `@property` initial values.
  - **Images:** `background-image: url()` with `background-size`, `-position` (including `-x` / `-y`) and `-repeat`, plus the `background` shorthand; `object-fit` and `object-position` on `<img>`.
  - **Font families:** `font-family` now selects the face (registered, installed, or generic `monospace` / `serif`).
  - **Longhands and aliases:** logical border longhands, `text-wrap-mode`, `white-space-collapse`, `scale` and `all`.
  - **Parsed (no effect yet):** about 100 more properties, including scroll margins and padding, overscroll, OpenType font features, masks and `contain-intrinsic-*`.
  - **Coverage:** 207 of 745 W3C properties now render (was 176), 177 more parse (was 75), and CSS 2.1 is at 82 of 90.
- **Slug GPU text:** with the GPU renderer, glyphs are drawn from their outlines with Eric Lengyel's Slug algorithm: one instance per glyph, exact coverage in the pixel shader, cached curve and band textures, no CPU rasterization. `BUI_SLUG=0` falls back to per-glyph bitmaps in the GPU atlas (Blender's approach).
- **Components and hooks** (Rust, compatible with zopra, React and Leptos):
  - `#[component]` turns a function into a component, with lowercase or uppercase names and `&str` props.
  - `use_state` returns `count()` / `set_count(..)` closures that need no `cx`.
  - Signals: `use_signal`, `Signal`/`RwSignal`, and `signal`/`create_signal` with read and write halves.
  - Auto-tracked `Memo` and `Effect`; `use_effect` / `use_effect!` and `use_memo` with explicit dependencies.
  - Context: `provide_context` / `use_context`.
  - State is tied to the call site, like React, and freed when its component stops rendering. Setters re-render their window. No `Rc` or `RefCell`.
- **`rsx!` / `view!` markup** (Rust): JSX syntax lowered to builder calls at compile time, in about 470 lines with no dependencies.
  - **Syntax:** any tag or custom element; text, `{expr}` and `{...spread}` children; `for`, `if` and `match` in markup; fragments; and struct components with children.
  - **Uniform lowering:** `{expr}` attributes call the builder method of the same name, so the whole API is reachable without per-attribute code.
  - **Events:** listener closures may omit the `(event, window, cx)` parameters.
  - **Attributify:** bare Tailwind utilities are attributes too: `<div p-4 bg-[#4772b3] hover:bg-sky-500/50>`. They compile to classes, while HTML boolean attributes stay attributes.
  - **Did-you-mean errors:** a misspelled utility, variant, root or value is a compile error with suggestions, in `rsx!` and `tw!` (`blenderui_tailwind::suggest`).
  - **Variant attributes:** every Tailwind variant works as an attribute prefix: `hover:class="..."`, `md:dark:hover:style="..."`, `group-hover:color="red"`, `active:bg={red()}`.
- **Modern CSS in the Rust crate**:
  - **Layout:** [taffy](https://github.com/DioxusLabs/taffy) 0.6 → 0.15 behind a layout tree of our own. taffy's built-in tree resolves `calc()` to 0; ours evaluates it. That brings mixed-unit `calc()` everywhere (`calc(100% - 2rem)`, grid tracks, `fit-content(calc())`), floats and `clear`, `direction: rtl`, `grid-template-areas` with named lines and areas, the sizing keywords (`min-content`, `max-content`, `fit-content`, `stretch`), `display: flow-root`, real `position: static` / `fixed` with containing blocks, `contain`, `flex-wrap: balance`, and `safe` / `unsafe` alignment.
  - **Math:** `calc()`, `min()`, `max()`, `clamp()`, `round()` (all four strategies), `mod()`, `rem()`, `abs()`, `sign()`, trigonometry, `pow()`, `sqrt()`, `hypot()`, `log()`, `exp()`, the constants `e`/`pi`/`infinity`, and every length unit (`vmin`/`vmax`, `dvh`/`svh`/`lvh`, `ch`, `ex`, `lh`, `rlh`, `cap`, `cq*` ...) plus angles. Expressions are interned once.
  - **Custom properties:** `var()` with fallbacks, nesting inside functions, inheritance and cycle detection. `env()` is supported too. Variable maps live in a shared arena, not in reference-counted values.
  - **Colors (CSS Color 4/5):** modern `rgb()`/`hsl()` syntax with `none`; `hwb()`, `lab()`, `lch()`, `oklab()` and `oklch()`; `color()` in every predefined space; `color-mix()` with every interpolation space and hue method; relative colors (`oklch(from var(--c) calc(l + .1) c h)`); `light-dark()`; system colors; CSS gamut mapping into sRGB.
  - **Selectors Level 4:** full selector lists in `:is()`, `:where()` and `:not()`; relative `:has()` (evaluated on the element's declarative subtree before it is built); `:nth-child(An+B of S)`; the `*-of-type` family; `:lang()`; `:dir()`; attribute `i`/`s` flags; CSS escapes; nesting with `&`; and pseudo-elements, with `::before` / `::after` generating boxes (the `content` property with strings, `attr()` and quotes).
  - **At-rules:**
    - Media Queries 4: ranges, `not`/`or`, every desktop feature.
    - `@supports`, including `selector()`.
    - `@layer`: cascade layers, both the statement and the block form.
    - `@scope`.
    - Parsed but not applied yet: `@container`, `@font-face`, `@keyframes` and `@property`.
- **Tailwind CSS v4** (`blenderui-tailwind` crate): class names compile to CSS on first use, like Tailwind's JIT, using the v4 default theme.
  - **Variants:** state and structural ones, pseudo-elements, `group-*` and `peer-*` (including named), `has-*`, `not-*`, `in-*`, `data-*`, `aria-*`, `nth-*`, `*` and `**`, the breakpoints with their `max-*` and `min-[…]` forms, container queries, `dark`, `motion-*`, `contrast-*`, `print`, orientation, `supports-*`, `rtl`/`ltr`, `open`, `inert`, and arbitrary `[&…]`.
  - **Values:** arbitrary values and properties, `(--var)`, negatives, `/opacity` and `!important`.
  - **Order:** utilities sort the way Tailwind sorts them.
  - **Usage:** `.class("md:hover:bg-sky-500/50")` just works; `tw!("…")` checks classes at compile time; `blenderui::set_tailwind(false)` opts out.
- **GPU renderer** (Direct3D 11, opt-in): Rust `Application::new().gpu(true)`
  or `WindowOptions { gpu: Some(true), .. }`, tkinter `Tk(gpu=True)` or
  `bui.set_gpu()`, C `BUI_gpu_set_default` / `BK_window_set_gpu`, or
  `BUI_GPU=1` for any app. Modeled on Blender's instanced widget-base
  batches (`interface_widgets.cc`): every primitive (rects, Blender widget
  bases, circles, lines, shadows, gradients, HSV wheels, images, text runs)
  is one 128-byte instance of a single uber-shader, so a frame of thousands
  of widgets is a few `DrawInstanced` calls. Text runs and images live in
  atlases. Frames render into a persistent target, so the kit's damage
  rectangles still bound the work, and they present through a flip-model
  swap chain with dirty rects. The device is created on a worker thread
  (the first frame never waits for the driver), and a lost device falls
  back to the software raster. The pixel shader evaluates the software
  raster's coverage formulas, so both renderers draw the same pixels
  (`gpu_parity` test: 10 of 172,800 pixels differ by more than 3/255, all on
  hard triangle edges). Shaders live in `gpu/shaders/bui_ui.hlsl`, with
  precompiled bytecode checked in, so builds need no shader compiler.
- **Portable text engine**: stb_truetype behind the same glyph-run cache as
  GDI, so text renders on Linux, macOS and wasm. It is also available on
  Windows with `-DBUI_TEXT_STB=ON` or the `portable-text` Rust feature.
  Fonts come from the platform's font folders (Segoe UI, DejaVu, Liberation,
  Noto, Helvetica and others, with generic `sans`/`serif`/`mono`), from
  `BUI_FONT` / `BUI_FONT_DIR`, or from `BUI_text_add_font` (Rust
  `blenderui::add_font`), which wasm needs. Missing bold and italic faces
  are synthesized. A per-glyph bitmap cache keeps changing strings cheap.
  Layout matches GDI, and the 3000-cell benchmark costs the same CPU.
- `BUI_text_run_mask`, `BUI_raster_gpu_attach`/`_poll`/`is_gpu`.
- **Rust crates** (`bindings/rust/`): `blenderui-sys` (FFI over `BUI_kit.h`,
  builds the kit with CMake) and `blenderui`: gpui syntax (`Application`,
  `Render`, `Context`, `Entity`, `cx.listener`, ~1,300 `Styled` methods), all
  113 HTML elements, CSS (stylesheets, selectors, cascade, 173 rendered
  properties), taffy layout (block, inline line boxes, flexbox, grid, tables),
  form controls as Blender widgets, headless rendering for tests. See
  [docs/rust.md](docs/rust.md).
- Kit canvas: per-item clip rectangles and text font flags, and
  `BK_canvas_add_item` (append without an id lookup) for immediate-mode hosts.
- **Parallel canvas rasterisation**: large display lists draw in horizontal
  bands on the Win32 thread pool, with pixels identical to serial drawing
  (`BUI_RASTER_THREADS` sets the thread count). New raster APIs back it:
  `BUI_raster_view`, `BUI_text_prepare`, `BUI_raster_text_run` and
  `BUI_text_generation`.
- `BK_window_request_frame` and the `on_frame` window callback: animation
  frames that rebuild right before the render. They are vsync-paced, and a
  frame that is already late doesn't wait for another vblank.
- The `opaque` node flag: the kit skips its region clear under an opaque root.
- The Rust crate gains `Window::request_animation_frame`, `set_vsync` and
  `presented_frames`, and `BUI_PROFILE=1` per-phase timings.
- `bindings/rust/bench`: blenderui vs gpui vs gpui-fast benchmark (FPS, CPU, GPU, RAM).

- Rust: `css!` (crate `blenderui-macros`) checks CSS blocks at compile time;
  `.style()` takes its output or run-time text.

### Changed
- Rust: no `Rc` / `RefCell`. Frames are index-linked arenas reused across
  frames, styles live in a per-window store, listeners are owned `Box`es.
  `Entity<T>` is a `Copy` handle into an app-owned slot map: `read`
  returns `&T`, `WeakEntity::upgrade` became `upgrade_in(cx)`, and
  `cx.release(entity)` drops a value. Elements are no longer `Clone`.
- Rust: style methods resolve property names at compile time (a `const`
  property table) and build typed values without formatting or parsing.

### Performance
- Kit canvas (tkinter, Qt, Rust): every item type rasterizes in parallel
  (lines, arcs and outlines included); item edits redraw only the item's old
  and new boxes; items are found by id through a hash index; replacing an
  item reuses its buffers. tkinter: 2000 items, one moving: 9.4 → 0.08 ms
  render per frame; all moving: 11.1 → 3.6 ms.
- tkinter facade: colors parsed once; lines delete only arrowheads they made.
- Rust: frame-to-frame reuse: selector matches memoized by element
  fingerprint, a persistent taffy tree reconciled by key (unchanged subtrees
  keep their cached layout). 3000 elements of which one changes: 42 % less
  CPU per frame than when all change.
- Rust: fewer allocations: 32-byte tokens, smaller elements with inline
  children, reused painter / text buffer / layout scratch, stack-backed
  small lists.
- Fill-only rounded canvas rects use the span-filling rounded-rect routine
  (about 2.5× faster).
- Left-anchored canvas text is no longer measured before drawing.
- Rust crate: style sharing between identical elements, interned and typed
  CSS values, an indexed stylesheet, allocation-free text measuring.
  Animating 3000 elements went from 12 to about 50 fps, at 29 ms CPU per
  frame (from 40).
- Lone text runs fold into their box as one layout leaf. Canvas raster
  threads adapt to the frame deadline, items are bucketed by band, and
  `BK_canvas_put_item` / `BK_canvas_truncate` update a canvas in place
  (the latter invalidates once).

### Changed
- The C sources build with MSVC (`/utf-8`, no `typeof` / `[[nodiscard]]`
  outside GCC and Clang).

## [0.1.0] - first release

### Added
- **C kit** (`kit/`): Blender's UI as a C runtime. It has the node tree,
  Tk's packer and gridder in C, input and interaction (hover, drag grabs,
  continuous cursor, menus, tooltips), widget drawing ported from Blender's
  `interface_widgets.cc`, and damage-driven raster rendering. Also: undo and
  redo, animation, the text area, canvas, scroll views, scrollbars and
  multi-select.
- **Native window host** for Windows (Win32): DPI-aware, vsync'd
  animation, clipboard, cursors, window-manager features. Other platforms use
  a stdlib-Tk-hosted window.
- **`bui.tksyntax`**: the complete tkinter API (7846/7846 public names of
  the tkinter and ttk classes), plus `ttk`, `messagebox`, `filedialog`,
  `simpledialog`, `colorchooser`, `font` and `scrolledtext`. Run existing apps
  unchanged with `python -m bui.tksyntax app.py`, `blenderui-tk app.py` or
  `install()`.
- **`bui.qtsyntax`**: a Qt-style API subset (widgets, layouts, signals,
  `QPainter`, menus, timers).
- **`bui.components`**: 45 Blender components (layouts, values, views,
  menus, pie menus, the color picker, editors, templates).
- Packaging as `blenderui` (scikit-build-core), with `import blenderui` as
  an alias of `bui`.
