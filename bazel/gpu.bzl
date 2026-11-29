"""Native Windows GPU/text targets for the BUI engine profile.

SPDX-License-Identifier: GPL-2.0-or-later
"""

load("@rules_cc//cc:defs.bzl", "cc_library")
load("//bazel:shaders.bzl", "bui_vulkan_shaders")

_FT_ROOT = "gpu/extern/freetype"
_FT_SOURCES = [
    _FT_ROOT + "/src/base/ftsystem.c",
    _FT_ROOT + "/src/base/ftinit.c",
    _FT_ROOT + "/src/base/ftdebug.c",
    _FT_ROOT + "/src/base/ftbase.c",
    _FT_ROOT + "/src/base/ftmm.c",
    _FT_ROOT + "/src/base/ftbitmap.c",
    _FT_ROOT + "/src/base/ftbbox.c",
    _FT_ROOT + "/src/truetype/truetype.c",
    _FT_ROOT + "/src/sfnt/sfnt.c",
    _FT_ROOT + "/src/autofit/autofit.c",
    _FT_ROOT + "/src/smooth/smooth.c",
    _FT_ROOT + "/src/psnames/psnames.c",
    _FT_ROOT + "/src/cff/cff.c",
    _FT_ROOT + "/src/psaux/psaux.c",
    _FT_ROOT + "/src/pshinter/pshinter.c",
]
_FT_CONFIG = [
    "FT_CONFIG_OPTIONS_H=<bui_ftoption.h>",
    "FT_CONFIG_MODULES_H=<bui_ftmodule.h>",
]
_C_DEFINES = ["_USE_MATH_DEFINES", "_CRT_SECURE_NO_WARNINGS"]
_COPTS = ["/W3", "/utf-8", "/Gy", "/Gw", "/std:c11"]
_WINDOWS = ["@platforms//os:windows"]

def define_bui_gpu():
    """Declare bui_gpu and its private FreeType/shader dependencies at the root package.

    GPU, FreeType and Slug are enabled. --define=bui_vulkan=true additionally
    compiles Vulkan from the same HLSL as the shared Direct3D backend. The
    default Direct3D build neither requests the Vulkan SDK nor runs a compiler
    for its checked-in shader-model-4 bytecode.
    """
    cc_library(
        name = "bui_freetype",
        srcs = _FT_SOURCES,
        hdrs = native.glob([
            _FT_ROOT + "/include/**/*.h",
            _FT_ROOT + "/bui/*.h",
        ]),
        # These are unity units: ftbase.c, truetype.c and peers include other
        # .c files. Declare those inputs without compiling each one twice.
        textual_hdrs = native.glob([
            _FT_ROOT + "/src/**/*.c",
            _FT_ROOT + "/src/**/*.h",
        ], exclude = _FT_SOURCES),
        includes = [_FT_ROOT + "/bui", _FT_ROOT + "/include"],
        defines = _FT_CONFIG,
        local_defines = _C_DEFINES + ["FT2_BUILD_LIBRARY"],
        copts = _COPTS + ["/w"],
        target_compatible_with = _WINDOWS,
        visibility = ["//visibility:private"],
    )

    bui_vulkan_shaders(
        name = "bui_vulkan_shaders",
        src = "gpu/shaders/bui_ui.hlsl",
        glslc = "@vulkan_sdk//:glslc",
        runtime = "@vulkan_sdk//:glslc_runtime",
        target_compatible_with = select({
            "//:vulkan_enabled": _WINDOWS,
            "//conditions:default": ["@platforms//:incompatible"],
        }),
        tags = ["manual"],
        visibility = ["//visibility:private"],
    )

    cc_library(
        name = "bui_gpu",
        srcs = [
            "gpu/intern/gpu_null.c",
            "gpu/intern/gpu_raster.c",
            "gpu/intern/gpu_fonts.c",
            "gpu/intern/gpu_effect.c",
            "gpu/intern/gpu_device.c",
            "gpu/intern/gpu_dx.c",
            "gpu/intern/gpu_d3d11.c",
            "gpu/intern/gpu_d3d12.c",
        ] + select({
            "//:vulkan_enabled": ["gpu/intern/gpu_vulkan.c"],
            "//conditions:default": [],
        }),
        hdrs = native.glob(["gpu/include/**/*.h", "gpu/include/**/*.hh"]),
        textual_hdrs = native.glob(["gpu/intern/*.h", "gpu/extern/*.h"]),
        includes = ["gpu/include"],
        local_defines = _C_DEFINES + [
            "BUI_GPU=1",
            "BUI_TEXT_FREETYPE=1",
            "BUI_TEXT_FT=1",
            "BUI_SLUG_DEFAULT=1",
        ] + select({
            "//:vulkan_enabled": ["BUI_GPU_VULKAN=1"],
            "//conditions:default": [],
        }),
        copts = _COPTS,
        deps = ["//:bui_core", ":bui_freetype"] + select({
            "//:vulkan_enabled": [
                ":bui_vulkan_shaders",
                "@vulkan_sdk//:vulkan_headers",
                "@vulkan_sdk//:shaderc_headers",
            ],
            "//conditions:default": [],
        }),
        # DXGI, Direct3D, the Vulkan loader and effect compilers are loaded at
        # runtime. Ordinary consumers do not import vulkan-1.dll.
        linkopts = ["user32.lib", "gdi32.lib"],
        target_compatible_with = _WINDOWS,
        visibility = ["//visibility:public"],
    )
