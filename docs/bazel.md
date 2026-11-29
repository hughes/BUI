# Native Bazel build on Windows

Build BUI's C kit directly with Bazel for a Windows/MSVC engine. This profile
does not invoke CMake, Ninja or MSYS. The existing CMake and language-specific
builds remain available for other platforms, bindings and feature selections.

## Requirements

- Bazelisk, which reads the pinned Bazel 7.4.1 in `.bazelversion`.
- MSVC with C11 and C++20 support, plus the Windows SDK and C++ build tools.
- For Vulkan only, a Windows Vulkan SDK containing `glslc`, Vulkan and shaderc
  headers. Set `VULKAN_SDK` to its root.

Run these commands from the BUI repository root. Bazel downloads its declared
rule dependencies on the first build. The default build does not request a
Vulkan SDK:

```sh
bazelisk build //:bui --config=dbg
bazelisk test //:cpu_tests --config=dbg
```

`--config=dbg` uses Bazel's debug compilation mode. Use `--config=opt` for an
optimized build; the library rules do not force optimization in debug mode.

## Enable Vulkan

With `VULKAN_SDK` set in the calling environment:

```sh
bazelisk build //:bui --config=dbg --config=vulkan
```

You can pass the SDK location explicitly instead:

```sh
bazelisk build //:bui --config=dbg --config=vulkan "--repo_env=VULKAN_SDK=C:/VulkanSDK/<version>"
```

Replace `<version>` with your installed SDK version. The Vulkan configuration
enables `--define=bui_vulkan=true`. Native Bazel actions compile the shared HLSL
into SPIR-V and a C header using the SDK's `glslc`; no shell or Python shader
generator is involved.

The Vulkan loader is loaded dynamically; these targets do not link its import
library. Compiling Vulkan support does not select it at run time. Use `BUI_GPU=1` and
`BUI_GPU_API=vulkan`, or select the API before creating a raster. An unavailable
device can still fall back to software. GPU effects additionally need
`shaderc_shared.dll` beside the application. See [Vulkan hosting](vulkan-host.md)
for borrowed devices, imported images, queue ordering and resource lifetimes.

## Included features

This is a fixed engine profile, separate from the broader CMake defaults.
`features.json` and CMake options do not configure these Bazel targets.

| Part | Native Bazel profile |
| --- | --- |
| C core, DNA types and retained widget kit | Included |
| Software raster and Windows Direct3D renderer | Included |
| Windows Vulkan 1.1 renderer | Opt in with `--config=vulkan` |
| FreeType text, embedded Inter and GPU Slug text | Included |
| Kit animation | Included |
| Blender SVG icons | Included through NanoSVG |
| Optional image decoders, including SVG image loading | Off |
| Video and audio playback | Off |
| Shell integration, accessibility and file browser | Off; stub APIs remain |
| Language bindings, Dear ImGui and examples | Not built by these targets |
| Staged `ui/` C++ implementation | Headers only |

Raw textures and imported Vulkan image views remain available; disabling image
file decoders does not disable rendering an image supplied by the host.

## Targets and dependencies

| Target | Purpose |
| --- | --- |
| `//:bui` | Link the native kit; alias of `//:bui_kit` |
| `//:bui_core` | C foundation and its C++ wrappers |
| `//:bui_types` | Shared DNA types and the core dependency |
| `//:bui_gpu` | Software/GPU raster and private FreeType dependency |
| `//:bui_kit` | Retained controls, layout, input and native host |
| `//:bui_api` | Small stable C render-sink facade |
| `//:bui_compat` | Compatibility seams for the staged UI headers |
| `//:bui_ui` | Staged UI headers without their WIP implementation |
| `//:cpu_tests` | Headless software regression tests |

Core and kit translation units are listed explicitly in `bazel/libraries.bzl`.
The C compatibility shim applies only to the core's C files; its C++ wrappers
compile separately. Textually included implementation files are declared as
headers rather than compiled twice. FreeType uses its checked-in unity files
and configuration. Theme tables, icons and fonts are also checked in.

For a Bazel host, add this checkout as a module dependency and link its `:bui`
target. Pass `--define=bui_vulkan=true` and forward `--repo_env=VULKAN_SDK`
when Vulkan is required; the dependency's `.bazelrc` is not read by the host.
Build-system requirements elsewhere in the host application are independent
of these native BUI targets.

## What the tests establish

`//:cpu_tests` sets `BUI_GPU=0` and checks software drawing and input behavior.
Passing this suite does not validate a Vulkan device, native presentation,
borrowed command buffers or GPU performance. Those need separate device tests.

## Vulkan device tests

The manual suite requires the SDK, a Vulkan driver and validation layers:

```sh
bazelisk test //:vulkan_tests --config=dbg --config=vulkan --local_test_jobs=1
```

It checks actual Vulkan parity, alpha, effects, header linkage, borrowed-device
hosting and resource lifetimes. Explicit Vulkan runs reject software fallback.
The shared native runner also rejects validation warnings/errors; its failure
paths have a separate SDK-free CPU test in `//:cpu_tests`.

These device tests do not open visible windows. The lifecycle case creates and
destroys one hidden, nonactivating Win32 window to exercise swapchain lifetime.
GPU tests are tagged `manual` and `exclusive`; they do not run through wildcard
CPU test selection. Bazel declares the effect compiler DLL beside its test
executable, replacing the former CMake post-build copy.
