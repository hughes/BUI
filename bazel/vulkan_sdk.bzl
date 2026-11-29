# SPDX-License-Identifier: GPL-2.0-or-later
"""Optional SDK repository; only Vulkan targets request it."""

_BUILD = """\
load("@rules_cc//cc:defs.bzl", "cc_import", "cc_library")
package(default_visibility = ["//visibility:public"])
cc_library(
    name = "vulkan_headers",
    hdrs = glob(["Include/vulkan/**/*.h", "Include/vk_video/**/*.h"]),
    includes = ["Include"],
)
cc_library(
    name = "shaderc_headers",
    hdrs = glob(["Include/shaderc/**/*.h"]),
    includes = ["Include"],
)
cc_import(name = "vulkan_loader", interface_library = "Lib/vulkan-1.lib", system_provided = True)
cc_library(name = "vulkan_lib", deps = [":vulkan_headers", ":vulkan_loader"])
filegroup(name = "glslc", srcs = ["Bin/glslc.exe"])
filegroup(name = "glslc_runtime", srcs = glob(["Bin/*.dll"]))
filegroup(name = "shaderc_runtime", srcs = ["Bin/shaderc_shared.dll"])
"""

def _sdk_impl(ctx):
    sdk = ctx.os.environ.get("VULKAN_SDK")
    if not sdk:
        # Bazel may revisit cached SDK file nodes while switching back to the
        # default configuration. Keep repository resolution valid; reject only
        # targets that actually request the missing SDK at analysis time.
        ctx.file("WORKSPACE.bazel", 'workspace(name = "vulkan_sdk")\n')
        ctx.file("missing.bzl", "def _missing(ctx):\n    fail(\"Vulkan targets need VULKAN_SDK; set --repo_env=VULKAN_SDK=C:/VulkanSDK/<version>\")\nmissing_sdk = rule(implementation = _missing)\n")
        ctx.file("BUILD.bazel", 'load(":missing.bzl", "missing_sdk")\npackage(default_visibility = ["//visibility:public"])\n' + "\n".join([
            'missing_sdk(name = "' + name + '")'
            for name in ["vulkan_headers", "shaderc_headers", "vulkan_lib", "glslc", "glslc_runtime", "shaderc_runtime"]
        ]) + "\n")
        return
    if not ctx.os.name.lower().startswith("windows"):
        fail("The native BUI Vulkan targets currently support Windows.")
    path = ctx.path(sdk)
    for part in ["Include", "Bin", "Lib"]:
        if not path.get_child(part).exists:
            fail("Missing Vulkan SDK directory: " + str(path.get_child(part)))
        ctx.symlink(path.get_child(part), part)
    ctx.file("WORKSPACE.bazel", 'workspace(name = "vulkan_sdk")\n')
    ctx.file("BUILD.bazel", _BUILD)

_vulkan_sdk = repository_rule(implementation = _sdk_impl, environ = ["VULKAN_SDK"], local = True)

def _tools_impl(ctx):
    _vulkan_sdk(name = "vulkan_sdk")

bui_tools = module_extension(implementation = _tools_impl)
