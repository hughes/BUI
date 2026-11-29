"""Native shader actions for BUI's Windows Vulkan backend.

SPDX-License-Identifier: GPL-2.0-or-later
"""

_ENTRIES = [
    ("vs_quad", "vertex"),
    ("ps_quad", "fragment"),
    ("vs_tri", "vertex"),
    ("ps_tri", "fragment"),
    ("vs_mesh", "vertex"),
    ("ps_mesh", "fragment"),
]

def _bui_vulkan_shaders_impl(ctx):
    compiler = ctx.file.glslc
    outputs = []
    sections = [
        "/* Generated from gpu/shaders/bui_ui.hlsl. Do not edit. */",
        "/* SPDX-License-Identifier: GPL-2.0-or-later */",
        "#include <stdint.h>",
    ]
    for entry, stage in _ENTRIES:
        output = ctx.actions.declare_file(ctx.label.name + "/" + entry + ".inc")
        arguments = ctx.actions.args()
        arguments.add_all([
            "-x", "hlsl",
            "--target-env=vulkan1.1",
            "-O",
            "-fauto-map-locations",
            "-ftexture-binding-base", "2",
            "-fsampler-binding-base", "18",
            "-fshader-stage=" + stage,
            "-fentry-point=" + entry,
            "-mfmt=c",
        ])
        arguments.add(ctx.file.src)
        arguments.add("-o")
        arguments.add(output)
        ctx.actions.run(
            executable = compiler,
            arguments = [arguments],
            inputs = [ctx.file.src],
            tools = [compiler] + ctx.files.runtime,
            outputs = [output],
            mnemonic = "BuiVulkanShader",
            progress_message = "Compiling BUI Vulkan shader " + entry,
        )
        outputs.append(output)
        sections.extend([
            "static const uint32_t bui_vk_" + entry + "[] =",
            "#include \"" + output.basename + "\"",
            ";",
        ])
    header = ctx.actions.declare_file(ctx.label.name + "/gpu_vulkan_shaders.h")
    ctx.actions.write(header, "\n".join(sections) + "\n")
    headers = depset([header] + outputs)
    return [
        DefaultInfo(files = headers),
        CcInfo(compilation_context = cc_common.create_compilation_context(
            headers = headers,
            quote_includes = depset([header.dirname]),
        )),
    ]

bui_vulkan_shaders = rule(
    implementation = _bui_vulkan_shaders_impl,
    attrs = {
        "src": attr.label(allow_single_file = [".hlsl"], mandatory = True),
        # The SDK repository exports glslc as a single-file filegroup. The File is
        # executable directly; no shell or separate code-generation tool is used.
        "glslc": attr.label(allow_single_file = True, cfg = "exec", mandatory = True),
        "runtime": attr.label(allow_files = True, cfg = "exec", mandatory = True),
    },
    provides = [CcInfo],
)
