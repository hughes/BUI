"""Native Windows/MSVC libraries for the engine's BUI feature profile.

Source lists mirror core/CMakeLists.txt and kit/CMakeLists.txt. Animation,
FreeType and the GPU backend are enabled; optional image codecs, media,
accessibility, shell integration and the file browser retain their stub APIs.
No CMake configure step, generated version file or optional-codec download is
needed. Shader generation and FreeType are owned by the bui_gpu target.
"""

# SPDX-License-Identifier: GPL-2.0-or-later

load("@rules_cc//cc:defs.bzl", "cc_library")

_REPOSITORY_ROOT = Label("//:BUILD.bazel").workspace_root
_WINDOWS = ["@platforms//os:windows"]
_PUBLIC = ["//visibility:public"]
_PRIVATE = ["//visibility:private"]
_DEFINES = ["_CRT_SECURE_NO_WARNINGS", "_USE_MATH_DEFINES"]
_COPTS = ["/W3", "/utf-8", "/Gy", "/Gw"]
_C_COPTS = _COPTS + ["/std:c11"]
_CXX_COPTS = _COPTS + ["/std:c++20", "/permissive-"]

_CORE_C_SOURCES = [
    "core/intern/listbase.c",
    "core/intern/BLI_dynstr.c",
    "core/intern/BLI_memarena.c",
    "core/intern/BLI_mempool.c",
    "core/intern/BLI_ghash.c",
    "core/intern/BLI_ghash_utils.c",
    "core/intern/BLI_linklist.c",
    "core/intern/rct.c",
    "core/intern/math_base.c",
    "core/intern/math_vector.c",
    "core/intern/math_matrix_c.c",
    "core/intern/math_rotation_c.c",
    "core/intern/math_color.c",
    "core/intern/math_geom.c",
    "core/intern/matrix_invert.c",
    "core/intern/string.c",
    "core/intern/string_utf8.c",
    "core/intern/string_cursor_utf8.c",
    "core/intern/endian_switch.c",
    "core/intern/array_utils_c.c",
    "core/intern/sort_utils.c",
    "core/intern/hash_mm3.c",
    "core/intern/hash_mm2.c",
    "core/intern/svd_m3.c",
    "core/intern/fnmatch.c",
    "core/intern/gsqueue.c",
    "core/intern/stack.c",
    "core/intern/BLI_assert.c",
    "core/intern/guardedalloc.c",
    "core/intern/bui_threads.c",
    "core/intern/bui_system_stubs.c",
    "core/intern/wcwidth/wcwidth.c",
]

_CORE_CXX_SOURCES = [
    "core/intern/expr_pylike_eval.cc",
    "core/intern/string_search.cc",
    "core/intern/bui_blender_c.cc",
]

# These are #included by public BLI headers, rather than compiled as TUs.
_CORE_INLINE_SOURCES = [
    "core/intern/math_base_inline.c",
    "core/intern/math_base_safe_inline.c",
    "core/intern/math_bits_inline.c",
    "core/intern/math_color_inline.c",
    "core/intern/math_color_blend_inline.c",
    "core/intern/math_geom_inline.c",
    "core/intern/math_vector_inline.c",
]

_KIT_C_SOURCES = [
    "kit/intern/kit_core.c",
    "kit/intern/kit_draw.c",
    "kit/intern/kit_theme_presets.c",
    "kit/intern/kit_theme.c",
    "kit/intern/kit_json.c",
    "kit/intern/kit_icons_data.c",
    "kit/intern/kit_widgets.c",
    "kit/intern/kit_views.c",
    "kit/intern/kit_menus.c",
    "kit/intern/kit_color.c",
    "kit/intern/kit_frame.c",
    "kit/intern/kit_fling.c",
    "kit/intern/kit_textarea.c",
    "kit/intern/kit_ime.c",
    "kit/intern/kit_ime_win32.c",
    "kit/intern/kit_window_win32.c",
    "kit/intern/kit_window_x11.c",
    "kit/intern/kit_window_null.c",
    "kit/intern/kit_icons_svg.c",
    "kit/intern/kit_regions.c",
    "kit/intern/screen/area.c",
    "kit/intern/screen/screen_draw.c",
    "kit/intern/screen/screen_edit.c",
    "kit/intern/screen/screen_geometry.c",
    "kit/intern/screen/screen_layout.c",
    "kit/intern/screen/screen_node.c",
    "kit/intern/screen/screen_ops.c",
    "kit/intern/kit_nodes.c",
    "kit/intern/kit_custom.c",
    "kit/intern/kit_touch.c",
    "kit/intern/kit_filebrowser.c",
    "kit/intern/image/imbuf.c",
    "kit/intern/image/filetype.c",
    "kit/intern/image/anim.c",
    "kit/intern/image/play.c",
    "kit/intern/image/format_svg.c",
    "kit/intern/image/cache.c",
    "kit/intern/image/loader.c",
    "kit/intern/image/draw.c",
    "kit/intern/image/video.c",
    "kit/intern/image/movie.c",
    "kit/intern/audio/audio.c",
    "kit/intern/audio/sound.c",
    "kit/intern/anim/ease.c",
    "kit/intern/anim/spring.c",
    "kit/intern/anim/value.c",
    "kit/intern/anim/motion.c",
    "kit/intern/anim/node.c",
    "kit/intern/a11y/a11y_off.c",
    "kit/intern/shell/shell_off.c",
]

_KIT_CXX_SOURCES = [
    "kit/intern/blender/interface_string_search.cc",
    "kit/intern/blender/interface_utils.cc",
    "kit/intern/blender/interface_undo.cc",
]

def _private_includes(paths):
    """Resolve private include paths in both main and external repositories."""
    prefix = _REPOSITORY_ROOT + "/" if _REPOSITORY_ROOT else ""
    return ["/I" + prefix + path for path in paths]

def define_bui_libraries():
    """Declare the native Windows engine libraries in the repository root."""
    core_includes = _private_includes([
        "core/intern",
        "core/intern/atomic",
        "core/intern/wcwidth",
    ])
    kit_includes = _private_includes([
        "kit/intern",
        "kit/extern/nanosvg",
    ])
    kit_defines = _DEFINES + [
        "BUI_GPU=1",
        "BUI_TEXT_FREETYPE=1",
        "BUI_ANIM=1",
    ] + select({
        "//:vulkan_enabled": ["BUI_GPU_VULKAN=1"],
        "//conditions:default": [],
    })

    cc_library(
        name = "_bui_core_headers",
        hdrs = native.glob([
            "core/include/**/*.h",
            "core/include/**/*.hh",
            "core/intern/**/*.h",
            "types/dna/include/**/*.h",
        ]),
        textual_hdrs = _CORE_INLINE_SOURCES,
        # Public BLI headers include intern/*_inline.c relative to core/.
        includes = ["core/include", "core", "types/dna/include"],
        target_compatible_with = _WINDOWS,
        visibility = _PRIVATE,
    )

    cc_library(
        name = "_bui_core_cxx",
        srcs = _CORE_CXX_SOURCES,
        copts = _CXX_COPTS + ["/J"] + core_includes,
        local_defines = _DEFINES,
        deps = [":_bui_core_headers"],
        target_compatible_with = _WINDOWS,
        visibility = _PRIVATE,
    )

    cc_library(
        name = "bui_core",
        srcs = _CORE_C_SOURCES,
        # The compatibility shim is C-only. Blender UTF-8 needs unsigned char.
        copts = _C_COPTS + ["/J", "/FIbui_c_compat.h"] + core_includes,
        local_defines = _DEFINES,
        deps = [":_bui_core_headers", ":_bui_core_cxx"],
        target_compatible_with = _WINDOWS,
        visibility = _PUBLIC,
    )

    cc_library(
        name = "bui_types",
        # Core also needs DNA headers; their ownership lives in core_headers
        # to avoid a dependency cycle while preserving the public types target.
        deps = [":bui_core"],
        target_compatible_with = _WINDOWS,
        visibility = _PUBLIC,
    )

    cc_library(
        name = "_bui_kit_headers",
        hdrs = native.glob([
            "kit/include/**/*.h",
            "kit/intern/**/*.h",
        ]),
        textual_hdrs = native.glob(["kit/intern/**/*.inc"]),
        includes = ["kit/include"],
        deps = [":bui_core", ":bui_gpu"],
        target_compatible_with = _WINDOWS,
        visibility = _PRIVATE,
    )

    # NanoSVG always supplies icon rasterization, even with BUI_IMAGE_SVG off.
    cc_library(
        name = "_bui_nanosvg",
        srcs = [
            "kit/extern/nanosvg/blender_nanosvg.c",
            "kit/extern/nanosvg/blender_raster.c",
        ],
        hdrs = native.glob(["kit/extern/nanosvg/*.h"]),
        copts = _C_COPTS + ["/w"],
        local_defines = _DEFINES,
        target_compatible_with = _WINDOWS,
        visibility = _PRIVATE,
    )

    cc_library(
        name = "_bui_kit_cxx",
        srcs = _KIT_CXX_SOURCES,
        copts = _CXX_COPTS + kit_includes,
        local_defines = kit_defines,
        deps = [":_bui_kit_headers"],
        target_compatible_with = _WINDOWS,
        visibility = _PRIVATE,
    )

    cc_library(
        name = "bui_kit",
        srcs = _KIT_C_SOURCES,
        copts = _C_COPTS + kit_includes,
        local_defines = kit_defines,
        linkopts = ["user32.lib", "gdi32.lib", "imm32.lib"],
        deps = [":_bui_kit_headers", ":_bui_kit_cxx", ":_bui_nanosvg"],
        target_compatible_with = _WINDOWS,
        visibility = _PUBLIC,
    )

    cc_library(
        name = "bui_compat",
        srcs = ["compat/intern/bui_stubs.cc"],
        hdrs = native.glob(["compat/include/**/*.h", "compat/include/**/*.hh"]),
        includes = ["compat/include"],
        copts = _CXX_COPTS,
        local_defines = _DEFINES,
        deps = [":bui_core", ":bui_types", ":bui_gpu"],
        target_compatible_with = _WINDOWS,
        visibility = _PUBLIC,
    )

    cc_library(
        name = "bui_api",
        srcs = ["api/bui_c_api.c", "kit/include/BUI_kit.h"],
        hdrs = ["api/bui_c_api.h"],
        includes = ["api"],
        copts = _C_COPTS + _private_includes(["kit/include"]),
        local_defines = _DEFINES,
        deps = [":bui_gpu"],
        target_compatible_with = _WINDOWS,
        visibility = _PUBLIC,
    )

    # The staged ui/ C++ implementation remains WIP, as in its default CMake
    # configuration. This target exposes headers without compiling those TUs.
    cc_library(
        name = "bui_ui",
        hdrs = native.glob([
            "ui/include/**/*.h",
            "ui/include/**/*.hh",
            "ui/intern/**/*.h",
            "ui/intern/**/*.hh",
        ]),
        includes = ["ui/include", "ui/intern"],
        deps = [":bui_compat"],
        target_compatible_with = _WINDOWS,
        visibility = _PUBLIC,
    )
