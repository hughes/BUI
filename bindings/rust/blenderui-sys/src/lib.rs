//! Raw bindings to the BUI C kit (`kit/include/BUI_kit.h`, `gpu/include/GPU_raster.h`).
//!
//! Everything here is `unsafe` and mirrors the C header one to one; the safe,
//! gpui-style API is the `blenderui` crate.

#![allow(non_camel_case_types, non_snake_case)]

use std::os::raw::{c_char, c_double, c_float, c_int, c_uchar, c_void};

mod anim;
pub use anim::*;
mod shell;
pub use shell::*;
/// Typed raw Vulkan hosting calls, built only with the Windows `vulkan` feature.
#[cfg(all(windows, feature = "vulkan"))]
pub mod vulkan;

// Accessibility: the kit's C calls into bui-a11y (its adapters) resolve against this crate, and its
// node types are the ABI of `BK_a11y_*` (`BKA11yNode` is `bui_a11y::Node`, ...).
#[cfg(feature = "a11y")]
pub use bui_a11y as a11y;
#[cfg(feature = "a11y")]
pub use bui_a11y::{Node as BKA11yNode, Request as BKA11yRequest};

/// A kit node (widget, frame, canvas ...).
#[repr(C)]
pub struct BKNode {
    _private: [u8; 0],
}
/// Input state, popups, focus, undo for one node tree.
#[repr(C)]
pub struct BKContext {
    _private: [u8; 0],
}
/// A native window (Win32) showing a context.
#[repr(C)]
pub struct BKWindow {
    _private: [u8; 0],
}
/// A CPU frame buffer (0x00RRGGBB pixels) with damage tracking.
#[repr(C)]
pub struct BuiRaster {
    _private: [u8; 0],
}

/// Raster mesh vertex (`GPU_raster.h`); `col` is straight-alpha `0xAABBGGRR`.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct BuiMeshVertex {
    pub x: c_float,
    pub y: c_float,
    pub u: c_float,
    pub v: c_float,
    pub col: u32,
}

pub const BUI_MESH_INDEX32: c_int = 1 << 0;
pub const BUI_MESH_NEAREST: c_int = 1 << 1;

// Event kinds (BK_EV_*).
pub const BK_EV_CHANGE: c_int = 1;
pub const BK_EV_CLICK: c_int = 2;
pub const BK_EV_CALL: c_int = 3;
pub const BK_EV_RENAME: c_int = 4;
pub const BK_EV_ACTIVATE: c_int = 5;
pub const BK_EV_TOGGLE: c_int = 6;
pub const BK_EV_BROWSE: c_int = 7;
pub const BK_EV_PRESS: c_int = 8;
pub const BK_EV_RELEASE: c_int = 9;
pub const BK_EV_DOUBLE: c_int = 10;
pub const BK_EV_MOTION: c_int = 11;
pub const BK_EV_ENTER: c_int = 12;
pub const BK_EV_LEAVE: c_int = 13;
pub const BK_EV_KEY: c_int = 14;
pub const BK_EV_WHEEL: c_int = 15;
/// How a scroll came (`BK_scroll_phase`): the third number of a wheel event's text.
pub const BK_SCROLL_WHEEL: c_int = 1;
pub const BK_SCROLL_DRAG: c_int = 2;
pub const BK_SCROLL_FLING: c_int = 3;
pub const BK_SCROLL_END: c_int = 4;
pub const BK_EV_SUBMIT: c_int = 16;
pub const BK_EV_VIEW: c_int = 17;
pub const BK_EV_SCROLL: c_int = 18;
pub const BK_EV_CONFIGURE: c_int = 19;
pub const BK_EV_KEYRELEASE: c_int = 20;
/// A screen's areas: a = the area's child index, b = `BK_AREA_*`.
pub const BK_EV_AREA: c_int = 21;
/// A panel dragged to a new place: a = old index, b = new index.
pub const BK_EV_MOVE: c_int = 22;
/// An area's region resized, hidden or shown: a = size, b = hidden.
pub const BK_EV_RESIZE: c_int = 23;
/// A screen reader reads the window now (on the root): set the accessibility subtrees.
pub const BK_EV_A11Y_TREE: c_int = 24;
/// A screen reader asks for an action on a subtree node: ref = `*const BKA11yRequest`.
pub const BK_EV_A11Y_ACTION: c_int = 25;
/// A pinch or a turn over an "events" node (two fingers, or a trackpad): text = "mods kind x y"
/// (x, y its centre relative to the node), a = the amount (see `BK_GESTURE_*`).
pub const BK_EV_GESTURE: c_int = 26;
/// `BK_EV_GESTURE` kinds: a = the scale change (0.1 = 10% larger) ...
pub const BK_GESTURE_MAGNIFY: c_int = 1;
/// ... or degrees, positive counter-clockwise.
pub const BK_GESTURE_ROTATE: c_int = 2;
/// `BK_EV_AREA`'s b: a new area (on the screen), one leaving or opened in a window (on the area).
pub const BK_AREA_NEW: c_int = 1;
pub const BK_AREA_CLOSE: c_int = 2;
pub const BK_AREA_WINDOW: c_int = 3;

// Modifier bits for input calls.
pub const BK_SHIFT: c_int = 1;
pub const BK_CTRL: c_int = 2;
pub const BK_ALT: c_int = 4;
pub const BK_BUTTON1: c_int = 8;
/// The kit made the event from a touch screen contact (`BK_touch`); hosts never pass it.
pub const BK_FROM_TOUCH: c_int = 64;

// Touch contact phases (`BK_touch`).
pub const BK_TOUCH_DOWN: c_int = 0;
pub const BK_TOUCH_MOVE: c_int = 1;
pub const BK_TOUCH_UP: c_int = 2;
pub const BK_TOUCH_CANCEL: c_int = 3;

// Geometry managers and anchors.
pub const BK_GEOM_NONE: c_int = 0;
pub const BK_GEOM_PACK: c_int = 1;
pub const BK_GEOM_GRID: c_int = 2;
pub const BK_GEOM_PLACE: c_int = 3;
pub const BK_ANCHOR_N: c_int = 1;
pub const BK_ANCHOR_S: c_int = 2;
pub const BK_ANCHOR_W: c_int = 4;
pub const BK_ANCHOR_E: c_int = 8;

// Canvas item types.
pub const BK_ITEM_RECT: c_int = 0;
pub const BK_ITEM_OVAL: c_int = 1;
pub const BK_ITEM_LINE: c_int = 2;
pub const BK_ITEM_POLYGON: c_int = 3;
pub const BK_ITEM_TEXT: c_int = 4;
pub const BK_ITEM_ARC: c_int = 5;
pub const BK_ITEM_IMAGE: c_int = 6;
pub const BK_ITEM_ROUNDRECT: c_int = 7;
/// A GPU shader over the item's box (`BUI_effect_create`); the item's image is the fallback.
pub const BK_ITEM_EFFECT: c_int = 8;
/// A GPU pass into a render target (`BUI_target_create`): see `effect_target`.
pub const BK_ITEM_PASS: c_int = 9;
/// CSS `box-shadow`: 8 coords (the shadow's box, then the box casting it), `radius` the shadow's corner,
/// `size` the caster's, `width` the blur's sigma (see `BUI_kit.h`).
pub const BK_ITEM_SHADOW: c_int = 10;

/// The most textures an effect samples, the most floats it reads, the longest source (bytes).
pub const BK_EFFECT_MAX_INPUTS: usize = 8;
/// Render target formats (`BUI_target_create`).
pub const BUI_TARGET_RGBA8: c_int = 0;
pub const BUI_TARGET_RGBA16F: c_int = 1;
pub const BUI_TARGET_RGBA32F: c_int = 2;
/// GPU renderer graphics APIs (`BuiGpuApi`, `BUI_gpu_set_api`).
pub const BUI_GPU_API_DEFAULT: c_int = 0;
pub const BUI_GPU_API_D3D11: c_int = 1;
pub const BUI_GPU_API_D3D12: c_int = 2;
pub const BUI_GPU_API_OPENGL: c_int = 3;
pub const BUI_GPU_API_VULKAN: c_int = 4;
/// Which GPU renders on a machine with two (`BuiGpuAdapter`, `BUI_gpu_set_adapter`; Windows).
pub const BUI_GPU_ADAPTER_DEFAULT: c_int = 0;
pub const BUI_GPU_ADAPTER_HIGH_PERFORMANCE: c_int = 1;
pub const BK_EFFECT_MAX_FLOATS: usize = 256;
pub const BK_EFFECT_MAX_SOURCE: usize = 65536;

// Font flags (GPU_raster.h).
pub const BUI_FONT_BOLD: c_int = 1;
pub const BUI_FONT_ITALIC: c_int = 2;
pub const BUI_FONT_UNDERLINE: c_int = 4;
/// Han characters draw as Japanese (their paragraph's language), not by what the drawn run holds.
pub const BUI_FONT_HAN_JA: c_int = 1 << 4;
/// Han characters draw as Korean.
pub const BUI_FONT_HAN_KO: c_int = 1 << 5;

/// One item of a canvas display list (`BKCanvasItem`).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct BKCanvasItem {
    pub id: c_int,
    pub type_: c_int,
    pub coords: *const c_float,
    pub ncoords: c_int,
    pub fill: [c_float; 4],
    pub outline: [c_float; 4],
    pub width: c_float,
    pub radius: c_float,
    pub size: c_float,
    pub start: c_float,
    pub extent: c_float,
    pub text: *const c_char,
    pub anchor: c_int,
    pub rgba: *const c_uchar,
    pub iw: c_int,
    pub ih: c_int,
    pub hidden: c_int,
    pub text_flags: c_int,
    pub clip_on: c_int,
    pub clip: [c_float; 4],
    pub family: *const c_char,
    /// Images: exactly one of `rgba` (copied), `imbuf` (borrowed: must outlive
    /// the item) or `src` (a file decoded through the kit's cache at the box
    /// size). With 4 coords the image is fitted into the box by `fit`.
    pub imbuf: *const BKImBuf,
    pub src: *const c_char,
    pub fit: c_int,
    /// Animated `src`: 0 plays; n > 0 shows frame n - 1 (paused).
    pub frame: c_int,
    /// Images: a video's current frame (borrowed, as `imbuf`).
    pub video: *mut BKVideo,
    /// A canvas with `hititems` lets the pointer through this item.
    pub no_hit: c_int,
    /// `BK_ITEM_EFFECT`: the effect, the BUI textures it samples (unused: 0) and its floats (copied).
    pub effect: c_int,
    pub effect_inputs: [c_int; BK_EFFECT_MAX_INPUTS],
    pub effect_floats: *const c_float,
    pub n_effect_floats: c_int,
    /// `BK_ITEM_IMAGE`: how far the image is faded out, 0 (opaque, the default) to 1.
    pub fade: c_float,
    /// `BK_ITEM_PASS`: the render target the effect draws into (`effect` 0: a clear to the floats).
    pub effect_target: c_int,
}

/// A `<video>` (`BKVideo`): the kit's player (OS decoders; frames in one GPU
/// texture). UI-thread object.
#[repr(C)]
pub struct BKVideo {
    _private: [u8; 0],
}

/// `BK_VIDEO_*` states.
pub const BK_VIDEO_LOADING: c_int = 0;
pub const BK_VIDEO_PLAYING: c_int = 1;
pub const BK_VIDEO_PAUSED: c_int = 2;
pub const BK_VIDEO_ENDED: c_int = 3;
pub const BK_VIDEO_ERROR: c_int = 4;

/// A sound (`BKSound`): an audio file or url on the default output, decoded by
/// the video backend's audio reader on the output's thread. UI-thread object.
#[repr(C)]
pub struct BKSound {
    _private: [u8; 0],
}

/// `BK_SOUND_*` states (the same values as `BK_VIDEO_*`).
pub const BK_SOUND_LOADING: c_int = 0;
pub const BK_SOUND_PLAYING: c_int = 1;
pub const BK_SOUND_PAUSED: c_int = 2;
pub const BK_SOUND_ENDED: c_int = 3;
pub const BK_SOUND_ERROR: c_int = 4;
pub const BK_SOUND_NO_OUTPUT: c_int = 5;

/// An animation stepped by the caller (`BKAnim`): GIF, animated WebP.
#[repr(C)]
pub struct BKAnim {
    _private: [u8; 0],
}

/// A decoded image (`BKImBuf`): premultiplied 0xAARRGGBB frames, owned by C.
#[repr(C)]
pub struct BKImBuf {
    _private: [u8; 0],
}

/// `BKImageInfo`: format and intrinsic size from a header.
#[repr(C)]
#[derive(Clone, Copy, Default, Debug, PartialEq, Eq)]
pub struct BKImageInfo {
    pub format: c_int,
    pub width: c_int,
    pub height: c_int,
    pub frames: c_int,
    /// `BK_IMAGE_INFO_*`.
    pub flags: c_int,
}

/// `BKImageInfo::flags`: a vector image (SVG), drawn sharp at any size.
pub const BK_IMAGE_INFO_VECTOR: c_int = 1;
/// No natural width: `width` only gives the ratio (or stands in, with `BK_IMAGE_INFO_NO_RATIO`).
pub const BK_IMAGE_INFO_NO_WIDTH: c_int = 2;
/// No natural height (as `BK_IMAGE_INFO_NO_WIDTH`).
pub const BK_IMAGE_INFO_NO_HEIGHT: c_int = 4;
/// No natural ratio either: 300 x 150 stands in.
pub const BK_IMAGE_INFO_NO_RATIO: c_int = 8;

/// `BKImageStats`: the shared image cache.
#[repr(C)]
#[derive(Clone, Copy, Default, Debug)]
pub struct BKImageStats {
    pub bytes: usize,
    pub budget: usize,
    pub entries: c_int,
    pub pending: c_int,
    pub decoded: c_int,
    pub failed: c_int,
    pub cancelled: c_int,
    pub evicted: c_int,
    /// Time the workers spent decoding (ms).
    pub decode_ms: f64,
}

/// CSS object-fit (`BK_FIT_*`).
pub const BK_FIT_FILL: c_int = 0;
pub const BK_FIT_CONTAIN: c_int = 1;
pub const BK_FIT_COVER: c_int = 2;
pub const BK_FIT_NONE: c_int = 3;
pub const BK_FIT_SCALE_DOWN: c_int = 4;

impl Default for BKCanvasItem {
    fn default() -> Self {
        // SAFETY: all-zero is a valid "empty" item in C (null pointers, no colors).
        unsafe { std::mem::zeroed() }
    }
}

/// Host callbacks of a context (`BKHost`).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct BKHost {
    pub data: *mut c_void,
    pub request: Option<unsafe extern "C" fn(data: *mut c_void)>,
    pub set_cursor: Option<unsafe extern "C" fn(data: *mut c_void, cursor: c_int)>,
    pub warp: Option<unsafe extern "C" fn(data: *mut c_void, x: c_int, y: c_int)>,
    pub clipboard_get: Option<unsafe extern "C" fn(data: *mut c_void) -> *mut c_char>,
    pub clipboard_set: Option<unsafe extern "C" fn(data: *mut c_void, text: *const c_char)>,
    pub schedule: Option<unsafe extern "C" fn(data: *mut c_void, ms: c_int, timer: c_int)>,
    pub emit: Option<
        unsafe extern "C" fn(
            data: *mut c_void,
            node: *mut BKNode,
            kind: c_int,
            ref_: *mut c_void,
            a: c_double,
            b: c_double,
        ),
    >,
}

/// Native window callbacks (`BKWindowCallbacks`).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct BKWindowCallbacks {
    pub data: *mut c_void,
    pub on_timer: Option<unsafe extern "C" fn(data: *mut c_void, win: *mut BKWindow, id: c_int)>,
    pub on_close: Option<unsafe extern "C" fn(data: *mut c_void, win: *mut BKWindow) -> c_int>,
    pub on_frame: Option<unsafe extern "C" fn(data: *mut c_void, win: *mut BKWindow)>,
    pub on_focus: Option<unsafe extern "C" fn(data: *mut c_void, win: *mut BKWindow, active: c_int)>,
    /// What the app draws at (x, y) (physical pixels) in a window whose title bar it draws: a
    /// `BK_WINDOW_AREA_*`.
    pub hit_test: Option<unsafe extern "C" fn(data: *mut c_void, win: *mut BKWindow, x: c_int, y: c_int) -> c_int>,
}

// Window areas (BK_WINDOW_AREA_*), for `hit_test`.
pub const BK_WINDOW_AREA_CLIENT: c_int = 0;
pub const BK_WINDOW_AREA_DRAG: c_int = 1;
pub const BK_WINDOW_AREA_MIN: c_int = 2;
pub const BK_WINDOW_AREA_MAX: c_int = 3;
pub const BK_WINDOW_AREA_CLOSE: c_int = 4;

unsafe extern "C" {
    // look
    pub fn BK_set_scale(scale: c_float);
    pub fn BK_scale() -> c_float;
    pub fn BK_unit() -> c_int;
    pub fn BK_set_font(family: *const c_char);
    pub fn BK_set_theme(name: *const c_char) -> c_int;
    pub fn BK_theme_name() -> *const c_char;
    pub fn BK_version() -> c_int;
    pub fn BK_version_string() -> *const c_char;
    pub fn BK_theme_color(key: *const c_char, r_rgba: *mut c_float) -> c_int;
    pub fn BK_theme_load_json(json: *const c_char) -> c_int;
    pub fn BK_theme_load_file(path: *const c_char) -> c_int;
    pub fn BK_theme_error() -> *const c_char;
    pub fn BK_theme_ignored() -> c_int;
    pub fn BK_theme_count() -> c_int;
    pub fn BK_theme_at(index: c_int) -> *const c_char;
    pub fn BK_theme_set_color(key: *const c_char, rgba: *const c_float) -> c_int;
    pub fn BK_theme_set_num(key: *const c_char, value: f64) -> c_int;
    pub fn BK_theme_num(key: *const c_char, r_value: *mut f64) -> c_int;
    pub fn BK_theme_generation() -> c_int;
    pub fn BK_theme_mode() -> *const c_char;
    pub fn BK_set_font_size(points: c_float);
    pub fn BK_font_size_points() -> c_float;

    // nodes
    pub fn BK_node_new(type_: *const c_char) -> *mut BKNode;
    /// Size or structure changed: lay out and redraw everything on the next render.
    pub fn BK_node_relayout(node: *mut BKNode);
    pub fn BK_node_free(node: *mut BKNode);
    pub fn BK_node_add(parent: *mut BKNode, child: *mut BKNode, index: c_int) -> c_int;
    pub fn BK_node_child(node: *const BKNode, i: c_int) -> *mut BKNode;
    pub fn BK_node_remove(parent: *mut BKNode, child: *mut BKNode);
    pub fn BK_node_rect(node: *const BKNode, r_rect: *mut c_int);
    pub fn BK_node_child_count(node: *const BKNode) -> c_int;
    pub fn BK_node_parent(node: *const BKNode) -> *mut BKNode;

    // screens, areas and regions (Blender's editors/screen); axis: b'h' or b'v', where: BKDock
    pub fn BK_area_split(area: *mut BKNode, axis: c_int, factor: c_float) -> *mut BKNode;
    pub fn BK_area_join(keep: *mut BKNode, gone: *mut BKNode) -> c_int;
    pub fn BK_area_dock(area: *mut BKNode, target: *mut BKNode, where_: c_int, factor: c_float) -> c_int;
    pub fn BK_area_swap(a: *mut BKNode, b: *mut BKNode) -> c_int;
    pub fn BK_area_close(area: *mut BKNode) -> c_int;
    pub fn BK_node_natural(node: *mut BKNode, r_size: *mut c_int);
    pub fn BK_node_set_image(node: *mut BKNode, rgba: *const c_uchar, w: c_int, h: c_int);
    pub fn BK_node_set_imbuf(node: *mut BKNode, ib: *const BKImBuf);
    pub fn BK_node_set_image_source(node: *mut BKNode, src: *const c_char, fit: c_int);

    // images (kit/intern/image: one decoder per format for every binding)
    pub fn BK_image_probe(data: *const c_void, len: usize, r_info: *mut BKImageInfo) -> c_int;
    pub fn BK_imbuf_decode(data: *const c_void, len: usize, max_w: c_int, max_h: c_int) -> *mut BKImBuf;
    pub fn BK_imbuf_load(path: *const c_char, max_w: c_int, max_h: c_int) -> *mut BKImBuf;
    pub fn BK_imbuf_from_rgba(rgba: *const c_uchar, w: c_int, h: c_int, stride: c_int) -> *mut BKImBuf;
    /// An image of premultiplied ARGB words (copied as they are).
    pub fn BK_imbuf_from_argb(argb: *const u32, w: c_int, h: c_int) -> *mut BKImBuf;
    pub fn BK_imbuf_free(ib: *mut BKImBuf);
    pub fn BK_imbuf_size(ib: *const BKImBuf, r_w: *mut c_int, r_h: *mut c_int) -> c_int;
    pub fn BK_imbuf_pixels(ib: *const BKImBuf, frame: c_int) -> *const u32;
    pub fn BK_imbuf_delay(ib: *const BKImBuf, frame: c_int) -> c_int;
    pub fn BK_imbuf_rgba(ib: *const BKImBuf, frame: c_int, dst: *mut c_uchar) -> c_int;
    pub fn BK_imbuf_texture(ib: *const BKImBuf, frame: c_int) -> c_int;
    pub fn BK_imbuf_texture_update(ib: *const BKImBuf, frame: c_int, tex: c_int) -> c_int;
    /// A BUI texture of `w` x `h` RGBA bytes (`pitch` 0: `w * 4`; null: transparent); 0 on failure.
    pub fn BUI_texture_create(w: c_int, h: c_int, rgba: *const c_void, pitch: c_int) -> c_int;
    /// Frees a BUI texture (`BK_imbuf_texture`, Dear ImGui user textures).
    pub fn BUI_texture_free(tex: c_int);

    // GPU effects (application shaders; `BK_effect_*` in BUI_kit.h are macros for these)
    /// An id > 0, or 0 for bad arguments (see `BK_EFFECT_MAX_*`). Nothing compiles until a GPU frame draws it.
    pub fn BUI_effect_create(name: *const c_char, source: *const c_char, n_inputs: c_int, n_floats: c_int) -> c_int;
    pub fn BUI_effect_free(id: c_int);
    /// The compile/link log of the last GPU attempt ("" when fine or not tried yet); null for an unknown id.
    pub fn BUI_effect_error(id: c_int) -> *const c_char;
    pub fn BK_imbuf_decode_frame(data: *const c_void, len: usize, frame: c_int, max_w: c_int, max_h: c_int)
                                 -> *mut BKImBuf;
    pub fn BK_anim_open(data: *const c_void, len: usize, max_w: c_int, max_h: c_int) -> *mut BKAnim;
    pub fn BK_anim_next(anim: *mut BKAnim, r_delay_ms: *mut c_int) -> *mut BKImBuf;
    pub fn BK_anim_info(anim: *const BKAnim, r_w: *mut c_int, r_h: *mut c_int, r_loops: *mut c_int) -> c_int;
    pub fn BK_anim_free(anim: *mut BKAnim);
    pub fn BK_set_animations(enabled: c_int);
    pub fn BK_node_set_image_frame(node: *mut BKNode, frame: c_int);
    pub fn BK_image_info(src: *const c_char, r_info: *mut BKImageInfo) -> c_int;
    pub fn BK_image_prefetch(src: *const c_char, w: c_int, h: c_int, fit: c_int);
    pub fn BK_image_set_budget(bytes: usize);
    pub fn BK_image_set_threads(n: c_int);
    pub fn BK_image_stats(r_stats: *mut BKImageStats);
    pub fn BK_image_poll() -> c_int;
    pub fn BK_image_clear_cache();
    pub fn BK_image_exit();

    // video (kit/intern/image/video.c: one player for every binding)
    pub fn BK_video_new(src: *const c_char) -> *mut BKVideo;
    pub fn BK_video_free(v: *mut BKVideo);
    pub fn BK_video_play(v: *mut BKVideo);
    pub fn BK_video_pause(v: *mut BKVideo);
    pub fn BK_video_seek(v: *mut BKVideo, seconds: c_double);
    pub fn BK_video_set_rate(v: *mut BKVideo, rate: c_double);
    pub fn BK_video_set_loop(v: *mut BKVideo, on: c_int);
    pub fn BK_video_set_muted(v: *mut BKVideo, muted: c_int);
    pub fn BK_video_muted(v: *const BKVideo) -> c_int;
    pub fn BK_video_set_volume(v: *mut BKVideo, volume: c_double);
    pub fn BK_video_volume(v: *const BKVideo) -> c_double;
    pub fn BK_video_has_audio(v: *const BKVideo) -> c_int;
    pub fn BK_video_set_audio_effects(v: *mut BKVideo, on: c_int);
    pub fn BK_video_audio_effects(v: *const BKVideo) -> c_int;
    pub fn BK_video_set_poster(v: *mut BKVideo, src: *const c_char);
    pub fn BK_video_set_controls(v: *mut BKVideo, on: c_int);
    pub fn BK_video_state(v: *const BKVideo) -> c_int;
    pub fn BK_video_time(v: *const BKVideo) -> c_double;
    pub fn BK_video_duration(v: *const BKVideo) -> c_double;
    pub fn BK_video_size(v: *const BKVideo, r_w: *mut c_int, r_h: *mut c_int) -> c_int;
    pub fn BK_video_set_listener(
        v: *mut BKVideo,
        f: Option<unsafe extern "C" fn(v: *mut BKVideo, state: c_int, data: *mut c_void)>,
        data: *mut c_void,
    );
    pub fn BK_video_texture(v: *mut BKVideo, tex: c_int, max_w: c_int, max_h: c_int) -> c_int;
    pub fn BK_node_set_video(node: *mut BKNode, v: *mut BKVideo, fit: c_int);
    pub fn BK_video_backends() -> *const c_char;
    pub fn BK_sound_new(src: *const c_char) -> *mut BKSound;
    pub fn BK_sound_free(s: *mut BKSound);
    pub fn BK_sound_play(s: *mut BKSound);
    pub fn BK_sound_pause(s: *mut BKSound);
    pub fn BK_sound_seek(s: *mut BKSound, seconds: c_double);
    pub fn BK_sound_set_volume(s: *mut BKSound, volume: c_double);
    pub fn BK_sound_volume(s: *const BKSound) -> c_double;
    pub fn BK_sound_state(s: *const BKSound) -> c_int;
    pub fn BK_sound_time(s: *const BKSound) -> c_double;
    pub fn BK_sound_duration(s: *const BKSound) -> c_double;
    /// Allocations made through MEM_* so far (allocations per frame, in benchmarks).
    pub fn MEM_get_allocations_total() -> usize;
    /// Blender's allocator counters (bui_core): bytes and blocks held through MEM_*.
    pub fn MEM_get_memory_in_use() -> usize;
    pub fn MEM_get_memory_blocks_in_use() -> u32;

    // properties
    pub fn BK_set_num(node: *mut BKNode, key: *const c_char, value: c_double) -> c_int;
    pub fn BK_set_str(node: *mut BKNode, key: *const c_char, value: *const c_char) -> c_int;
    pub fn BK_set_color(node: *mut BKNode, key: *const c_char, rgba: *const c_float) -> c_int;
    pub fn BK_set_strs(
        node: *mut BKNode,
        key: *const c_char,
        values: *const *const c_char,
        n: c_int,
    ) -> c_int;
    pub fn BK_get_num(node: *mut BKNode, key: *const c_char) -> c_double;
    pub fn BK_get_str(node: *mut BKNode, key: *const c_char) -> *const c_char;
    pub fn BK_get_color(node: *mut BKNode, key: *const c_char, r_rgba: *mut c_float) -> c_int;

    // geometry managers
    pub fn BK_geom_set_manager(child: *mut BKNode, manager: c_int);
    pub fn BK_geom_set(child: *mut BKNode, key: *const c_char, value: c_double);

    // canvas display list
    pub fn BK_canvas_set_item(canvas: *mut BKNode, item: *const BKCanvasItem);
    pub fn BK_canvas_add_item(canvas: *mut BKNode, item: *const BKCanvasItem);
    pub fn BK_canvas_put_item(canvas: *mut BKNode, index: c_int, item: *const BKCanvasItem);
    /// Offscreen: `items` (device pixels) drawn into a `w` x `h` buffer of
    /// premultiplied ARGB words whose top left is at (`x0`, `y0`). 1 on success.
    pub fn BK_canvas_rasterize(items: *const BKCanvasItem, n: c_int, x0: f32, y0: f32, w: c_int, h: c_int,
                               argb: *mut u32) -> c_int;
    pub fn BK_canvas_truncate(canvas: *mut BKNode, count: c_int);
    pub fn BK_canvas_delete(canvas: *mut BKNode, id: c_int);
    pub fn BK_canvas_count(canvas: *mut BKNode) -> c_int;

    // contexts
    pub fn BK_context_new(root: *mut BKNode) -> *mut BKContext;
    pub fn BK_context_free(ctx: *mut BKContext);
    pub fn BK_context_set_host(ctx: *mut BKContext, host: *const BKHost);
    pub fn BK_render(ctx: *mut BKContext, r: *mut BuiRaster, w: c_int, h: c_int, full: c_int)
        -> c_int;
    pub fn BK_needs_render(ctx: *mut BKContext) -> c_int;
    pub fn BK_animating(ctx: *mut BKContext) -> c_int;
    pub fn BK_press(ctx: *mut BKContext, x: c_int, y: c_int, mods: c_int) -> c_int;
    pub fn BK_release(ctx: *mut BKContext, x: c_int, y: c_int, mods: c_int) -> c_int;
    pub fn BK_motion(ctx: *mut BKContext, x: c_int, y: c_int, mods: c_int) -> c_int;
    pub fn BK_cancel(ctx: *mut BKContext, mods: c_int) -> c_int;
    pub fn BK_wheel(ctx: *mut BKContext, x: c_int, y: c_int, delta: c_int, mods: c_int) -> c_int;
    pub fn BK_scroll_px(ctx: *mut BKContext, x: c_int, y: c_int, dx: f32, dy: f32, mods: c_int)
        -> c_int;
    pub fn BK_touch(ctx: *mut BKContext, id: c_int, phase: c_int, x: f32, y: f32, time_ms: f64, mods: c_int)
        -> c_int;
    pub fn BK_magnify(ctx: *mut BKContext, x: c_int, y: c_int, delta: f32, mods: c_int) -> c_int;
    pub fn BK_rotate(ctx: *mut BKContext, x: c_int, y: c_int, degrees: f32, mods: c_int) -> c_int;
    pub fn BK_key(ctx: *mut BKContext, text: *const c_char, keysym: *const c_char, mods: c_int)
        -> c_int;
    pub fn BK_key_taken(ctx: *mut BKContext);

    // accessibility (BUI_kit.h; the `a11y` feature)
    pub fn BK_a11y_supported() -> c_int;
    pub fn BK_a11y_wanted(node: *const BKNode) -> c_int;
    #[cfg(feature = "a11y")]
    pub fn BK_a11y_set_subtree(node: *mut BKNode, nodes: *const BKA11yNode, n: c_int) -> c_int;
    #[cfg(feature = "a11y")]
    pub fn BK_a11y_tree(ctx: *mut BKContext, title: *const c_char, r_nodes: *mut *const BKA11yNode,
                        r_focus: *mut u64) -> c_int;
    #[cfg(feature = "a11y")]
    pub fn BK_a11y_action(ctx: *mut BKContext, req: *const BKA11yRequest) -> c_int;
    pub fn BK_key_release(ctx: *mut BKContext, keysym: *const c_char, mods: c_int) -> c_int;
    pub fn BK_button(ctx: *mut BKContext, x: c_int, y: c_int, button: c_int, release: c_int,
                     mods: c_int) -> c_int;
    pub fn BK_context_menu(ctx: *mut BKContext, x: c_int, y: c_int, mods: c_int) -> c_int;
    pub fn BK_timer(ctx: *mut BKContext, timer: c_int);
    pub fn BK_cursor(ctx: *mut BKContext) -> c_int;
    pub fn BK_focus(ctx: *mut BKContext) -> *mut BKNode;
    pub fn BK_focus_node(ctx: *mut BKContext, n: *mut BKNode);
    pub fn BK_clipboard_get(ctx: *mut BKContext) -> *mut c_char;
    pub fn BK_clipboard_set(ctx: *mut BKContext, text: *const c_char);

    // native windows
    pub fn BK_window_supported() -> c_int;
    pub fn BK_window_new(ctx: *mut BKContext, title: *const c_char, width: c_int, height: c_int)
        -> *mut BKWindow;
    pub fn BK_window_free(win: *mut BKWindow);
    pub fn BK_window_set_callbacks(win: *mut BKWindow, cb: *const BKWindowCallbacks);
    pub fn BK_window_show(win: *mut BKWindow);
    pub fn BK_window_close(win: *mut BKWindow);
    pub fn BK_window_is_open(win: *mut BKWindow) -> c_int;
    pub fn BK_window_set_title(win: *mut BKWindow, title: *const c_char);
    pub fn BK_window_set_size(win: *mut BKWindow, width: c_int, height: c_int);
    pub fn BK_window_get_size(win: *mut BKWindow, r_width: *mut c_int, r_height: *mut c_int);
    pub fn BK_window_raster(win: *mut BKWindow) -> *mut BuiRaster;
    pub fn BK_window_frames(win: *mut BKWindow) -> c_int;
    pub fn BK_window_render_now(win: *mut BKWindow);
    pub fn BK_window_timer(win: *mut BKWindow, ms: c_int) -> c_int;
    pub fn BK_window_cancel_timer(win: *mut BKWindow, id: c_int);
    pub fn BK_window_request_frame(win: *mut BKWindow, vsync: c_int);
    pub fn BK_window_wm(win: *mut BKWindow, key: *const c_char, a: c_double, b: c_double);
    pub fn BK_window_wm_get(win: *mut BKWindow, key: *const c_char, r_a: *mut c_double,
                            r_b: *mut c_double) -> c_int;
    pub fn BK_window_run();
    pub fn BK_window_wake_init(cb: Option<unsafe extern "C" fn()>) -> c_int;
    pub fn BK_window_wake();
    pub fn BK_window_set_keep_alive(on: c_int);
    pub fn BK_window_pump() -> c_int;
    pub fn BK_window_quit();
    /// Android: the running `ANativeActivity *`, null while none runs.
    #[cfg(target_os = "android")]
    pub fn BK_android_activity() -> *mut c_void;

    // raster + text (gpu/)
    pub fn BUI_raster_create(width: c_int, height: c_int) -> *mut BuiRaster;
    pub fn BUI_raster_free(r: *mut BuiRaster);
    /// The rectangles (x, y, w, h) the last frame changed: what a present copies.
    pub fn BUI_raster_damage(r: *const BuiRaster, r_rects: *mut *const [c_int; 4]) -> c_int;
    pub fn BUI_raster_width(r: *const BuiRaster) -> c_int;
    pub fn BUI_raster_height(r: *const BuiRaster) -> c_int;
    pub fn BUI_raster_pixels(r: *const BuiRaster) -> *const u32;
    pub fn BUI_raster_begin_frame(r: *mut BuiRaster, width: c_int, height: c_int);
    pub fn BUI_raster_end_frame(r: *mut BuiRaster);
    pub fn BUI_raster_set_alpha(r: *mut BuiRaster, on: c_int);
    pub fn BUI_raster_fill_rect(r: *mut BuiRaster, x: c_float, y: c_float, width: c_float, height: c_float,
                                rgba: *const c_float);
    /// Indexed triangles sampling a BUI texture ID (including imported Vulkan views).
    /// `idx` holds u16 indices, or u32 with BUI_MESH_INDEX32; `clip` may be null.
    pub fn BUI_raster_mesh(r: *mut BuiRaster, vtx: *const BuiMeshVertex, n_vtx: c_int, idx: *const c_void,
                           n_idx: c_int, flags: c_int, tex: c_int, clip: *const c_float, ox: c_float, oy: c_float);
    /// Offscreen GPU rendering with a null window (waits for the device); 0 when there is none.
    pub fn BUI_raster_gpu_attach(r: *mut BuiRaster, window_handle: *mut c_void, wait: c_int) -> c_int;
    pub fn BUI_raster_is_gpu(r: *const BuiRaster) -> c_int;
    pub fn BUI_raster_gpu_release(r: *mut BuiRaster);
    /// An application shader over a box, on the GPU: 1 when drawn, 0 when it cannot run (the caller draws its fallback).
    pub fn BUI_raster_effect(r: *mut BuiRaster, x: c_float, y: c_float, w: c_float, h: c_float, effect: c_int,
                             inputs: *const c_int, floats: *const c_float, n_floats: c_int) -> c_int;
    /// A render target (BUI texture id): effects draw into it with `BUI_raster_effect_to`; `format` is `BUI_TARGET_*`.
    pub fn BUI_target_create(w: c_int, h: c_int, format: c_int) -> c_int;
    /// An effect over all of a render target: 1 when drawn, 0 when it cannot run here.
    pub fn BUI_raster_effect_to(r: *mut BuiRaster, target: c_int, effect: c_int, inputs: *const c_int,
                                floats: *const c_float, n_floats: c_int) -> c_int;
    /// Fill a whole render target with rgba (4 floats, as given).
    pub fn BUI_raster_target_clear(r: *mut BuiRaster, target: c_int, rgba: *const c_float) -> c_int;
    pub fn BUI_text_measure(family: *const c_char, flags: c_int, size: c_float,
                            utf8: *const c_char, len: c_int, r_width: *mut c_float) -> c_int;
    /// Registers a TrueType/OpenType font (copied) for `family` + style flags.
    /// GPU rendering: default for new windows (BUI_GPU overrides).
    pub fn BUI_gpu_set_default(on: c_int);
    pub fn BUI_gpu_default() -> c_int;
    pub fn BUI_gpu_set_slug(on: c_int);
    pub fn BUI_gpu_slug() -> c_int;
    /// The graphics API new GPU devices start on (`BUI_GPU_API_*`; the `BUI_GPU_API` variable overrides).
    pub fn BUI_gpu_set_api(api: c_int);
    /// What new devices start on: `BUI_GPU_API`, else `BUI_gpu_set_api`, else the baked default, else Direct3D 11.
    pub fn BUI_gpu_api() -> c_int;
    /// The API a raster's device runs on (after any fall back); `BUI_GPU_API_DEFAULT` on the CPU.
    pub fn BUI_raster_gpu_api(r: *const BuiRaster) -> c_int;
    /// The app's GPU choice for devices created from now on (`BUI_GPU_ADAPTER_*`).
    pub fn BUI_gpu_set_adapter(adapter: c_int);
    /// What new devices use: `BUI_GPU_ADAPTER`, else `BUI_gpu_set_adapter`, else the display's GPU.
    pub fn BUI_gpu_adapter() -> c_int;
    pub fn BK_window_set_gpu(win: *mut BKWindow, on: c_int);
    pub fn BK_window_gpu(win: *mut BKWindow) -> c_int;
    pub fn BUI_text_add_font(family: *const c_char, flags: c_int, data: *const c_void,
                             len: c_int) -> c_int;
    /// The ascent, descent and line gap (em) of the face `family` draws with; 0 without one.
    pub fn BUI_text_vmetrics(family: *const c_char, flags: c_int, r_ascent: *mut c_float,
                             r_descent: *mut c_float, r_gap: *mut c_float) -> c_int;
    /// Font folder `i` the text engine reads font files from (BUI_FONT_DIR, then the
    /// platform's), written to `r_dir` (`cap` bytes); its length, 0 past the last.
    pub fn BUI_text_font_dir(i: c_int, r_dir: *mut c_char, cap: c_int) -> c_int;
}
