"""Manual, strict Vulkan tests over BUI's existing native C test drivers.

SPDX-License-Identifier: GPL-2.0-or-later
"""

load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")

_TEST_COPTS = ["/W3", "/utf-8", "/std:c11"]
_TEST_DEFINES = ["_USE_MATH_DEFINES", "_CRT_SECURE_NO_WARNINGS"]
_TEST_ENV = {"BUI_GPU": "1", "BUI_GPU_API": "vulkan", "BUI_GPU_DEBUG": "2"}
_WINDOWS = ["@platforms//os:windows"]


def _vulkan_compatible():
    return select({
        "//:vulkan_enabled": _WINDOWS,
        "//conditions:default": ["@platforms//:incompatible"],
    })


def _validation_settings_impl(ctx):
    output = ctx.actions.declare_file("vulkan_validation/vk_layer_settings.txt")
    ctx.actions.write(output, "\n".join([
        "khronos_validation.validate_core = true",
        "khronos_validation.thread_safety = true",
        "khronos_validation.validate_sync = true",
        "khronos_validation.enable_message_limit = false",
        "",
    ]))
    return [DefaultInfo(files = depset([output]))]

_validation_settings = rule(implementation = _validation_settings_impl)


def _shaderc_runtime_impl(ctx):
    # The backend searches APPLICATION_DIR, not the current directory or PATH.
    # Keeping this declared output in the test's package puts it beside its exe.
    output = ctx.actions.declare_file("shaderc_shared.dll")
    ctx.actions.symlink(output = output, target_file = ctx.file.src)
    return [DefaultInfo(files = depset([output]))]

_shaderc_runtime = rule(
    implementation = _shaderc_runtime_impl,
    attrs = {"src": attr.label(allow_single_file = True, mandatory = True)},
)


def _vulkan_test(name, source, deps = [], data = []):
    driver = name + "_driver"
    cc_library(
        name = driver,
        srcs = [source],
        textual_hdrs = [
            "gpu/tests/test_gpu_api.h",
            "examples/vulkan_host_support.h",
        ],
        copts = _TEST_COPTS,
        local_defines = _TEST_DEFINES + ["main=bui_vulkan_test_main"],
        deps = [":bui_gpu"] + deps,
        tags = ["manual"],
        target_compatible_with = _vulkan_compatible(),
        visibility = ["//visibility:private"],
    )
    cc_test(
        name = name,
        srcs = ["//bazel:vulkan_test_runner.cpp"],
        copts = ["/W3", "/utf-8", "/std:c++20"],
        local_defines = _TEST_DEFINES,
        deps = [":" + driver, "@bazel_tools//tools/cpp/runfiles"],
        args = ["$(rlocationpath :bui_vulkan_validation)"],
        data = [":bui_vulkan_validation"] + data,
        env = _TEST_ENV,
        # exclusive applies even if a caller forgets --test_concurrency=1.
        tags = ["manual", "exclusive", "requires-gpu", "vulkan"],
        size = "small",
        timeout = "moderate",
        target_compatible_with = _vulkan_compatible(),
        visibility = ["//visibility:public"],
    )


def define_bui_gpu_tests():
    """Declare //:vulkan_tests; run with --define=bui_vulkan=true explicitly.

    Parity, alpha, effects and borrowed hosting are window-free. Lifecycle also
    exercises a hidden WS_POPUP with no ShowWindow or activation, then destroys
    it. Native window smoke/start tests that create visible windows are omitted.
    """
    # SDK/device/runfiles-free regression for the real capture/replay pipeline.
    cc_test(
        name = "vulkan_validation_runner_test",
        srcs = ["//bazel:vulkan_test_runner.cpp"],
        copts = ["/W3", "/utf-8", "/std:c++20"],
        local_defines = _TEST_DEFINES + ["BUI_VULKAN_RUNNER_SELF_TEST=1"],
        env = {"BUI_GPU": "0"},
        size = "small",
        target_compatible_with = _WINDOWS,
        visibility = ["//visibility:public"],
    )
    _validation_settings(
        name = "bui_vulkan_validation",
        tags = ["manual"],
        target_compatible_with = _vulkan_compatible(),
        visibility = ["//visibility:private"],
    )
    _shaderc_runtime(
        name = "bui_shaderc_runtime",
        src = "@vulkan_sdk//:shaderc_runtime",
        tags = ["manual"],
        target_compatible_with = _vulkan_compatible(),
        visibility = ["//visibility:private"],
    )
    _vulkan_test("vulkan_parity_test", "gpu/tests/test_gpu_parity.c")
    _vulkan_test("vulkan_alpha_test", "gpu/tests/test_raster_alpha.c")
    _vulkan_test("vulkan_host_test", "gpu/tests/test_vulkan_host.c", deps = ["@vulkan_sdk//:vulkan_lib"])
    _vulkan_test("vulkan_lifecycle_test", "gpu/tests/test_vulkan_lifecycle.c")
    _vulkan_test("vulkan_effect_test", "gpu/tests/test_gpu_effect.c", data = [":bui_shaderc_runtime"])
    # Header/export/link check: null attach, no device and no Vulkan loader import.
    cc_test(
        name = "vulkan_header_test",
        srcs = ["gpu/tests/test_vulkan_header.c"],
        copts = _TEST_COPTS,
        local_defines = _TEST_DEFINES,
        deps = [":bui_gpu"],
        tags = ["manual", "vulkan"],
        size = "small",
        target_compatible_with = _vulkan_compatible(),
        visibility = ["//visibility:public"],
    )
    native.test_suite(
        name = "vulkan_tests",
        tests = [
            ":vulkan_parity_test", ":vulkan_alpha_test", ":vulkan_host_test",
            ":vulkan_lifecycle_test", ":vulkan_header_test", ":vulkan_effect_test",
        ],
        tags = ["manual"],
        visibility = ["//visibility:public"],
    )
