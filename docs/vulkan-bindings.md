# Vulkan language bindings on Windows

The experimental backend is shared C code. A binding must link a native kit
built with `BUI_GPU_VULKAN=ON`; setting a runtime variable cannot add the backend
to an existing binary. Builds need the Vulkan SDK (`VULKAN_SDK`), `glslc` and
shaderc headers. Execution needs a Vulkan 1.1 Windows driver. Linux Vulkan and
macOS Vulkan are not implemented; other platform backends remain available.

Select `BUI_GPU=1` and `BUI_GPU_API=vulkan` before creating windows. For explicit
tests, also set `BUI_GPU_DEBUG=2` and install `VK_LAYER_KHRONOS_validation`.
The normal application may fall back to software; the hardware tests below fail
if Vulkan does not attach. Run GPU tests serially. CMake's Vulkan test variants
also enable synchronization validation and fail on validation warnings/errors.

## Rust

From `bindings/rust`:

```sh
cargo run -p blenderui --features vulkan --example vulkan
cargo test -p blenderui-sys --no-default-features --features vulkan --lib
cargo test -p blenderui --features vulkan --test vulkan -- --ignored --test-threads=1
cargo test -p blenderui-sys --no-default-features --features vulkan --test vulkan_host -- --ignored --test-threads=1
```

Use `Application::new().gpu(true).gpu_api(GpuApi::Vulkan)`.
`Window::gpu_api()` and `GpuTarget::gpu_api()` report the actual backend;
`None` means software or device startup. The sys library tests compare the
hosting struct and mesh-vertex layouts with C and require no device. The ignored
tests render and read pixels, check native presentation, and exercise a borrowed
`ash` device. The feature is off by default and only enables Vulkan on Windows;
enabling all features on another platform preserves its existing renderer.

`blenderui::sys::vulkan` exposes the raw hosting API using `ash::vk` handles.
These calls are unsafe: the application owns all borrowed handles, submission,
fences and imported-view lifetimes. Read the [hosting contract](vulkan-host.md)
before using them. The binding does not add automatic synchronization.

## C, C++, Python, Lua and C#

From the repository root, configure the bindings you want:

```sh
cmake -S . -B build-vulkan -A x64 -DBUI_GPU_VULKAN=ON -DBUI_BUILD_EXAMPLES=ON -DBUI_BUILD_PYTHON_BINDINGS=ON -DBUI_BUILD_LUA_BINDINGS=ON -DBUI_BUILD_CSHARP_BINDINGS=ON
cmake --build build-vulkan --config Release --parallel 4
ctest --test-dir build-vulkan -C Release -R vulkan --parallel 1 --output-on-failure
```

Python development headers must match the interpreter chosen by CMake. Lua 5.4
is fetched when unavailable. The CTest variants include Python/Lua selection,
draw/readback/release checks and C/C++ ImGui replay through Vulkan, in addition
to the renderer and hosting tests. Each optional binding must have been built
for its tests to be registered.

For C# (.NET 8), build against the generated shared kit, then run the suite with
`BUI_TEST_GPU_API=4` and the Vulkan environment above:

```powershell
dotnet build bindings/csharp/tests/Bui.Tests -p:BuiNativeDir="$PWD/build-vulkan/bindings/csharp"
dotnet bindings/csharp/tests/Bui.Tests/bin/Debug/net8.0/Bui.Tests.dll
```

The [Python](../bindings/python/README.md), [Lua](../bindings/lua/README.md)
and [C#](../bindings/csharp/README.md) READMEs describe their selectors and
actual-raster queries. The generated ImGui Python/Rust APIs share the same C
renderer; this change does not add separate Vulkan ownership wrappers to them.

## Go, Ruby and D

Their source builders accept `BUI_GPU_VULKAN=ON`; unset it or set `OFF` to
return to the normal build. Windows Go/Ruby builds use MinGW-w64. D uses its
MSVC-compatible Windows toolchain. Set the variable before building, then set
`BUI_TEST_GPU_API=4` and the Vulkan runtime environment before the smoke:

| Binding | Build from its directory | Strict test |
| --- | --- | --- |
| [Go](../bindings/go/README.md) | `go generate ./bui` | `go test ./bui -run '^TestGPUSelectionAndReadback$' -count=1` |
| [Ruby](../bindings/ruby/README.md) | `rake compile` | `ruby -Ilib -Itest test/test_gpu.rb` |
| [D](../bindings/d/README.md) | `dub build --config=test` | `dub run --config=test` |

These test the attached backend, drawing/readback and release. They do not
expose the borrowed-device Vulkan hosting structs; use C/C++ or Rust for that.

## JavaScript, React, Svelte, Vue and QuickJS

Install the JavaScript workspace dependencies with `npm ci --ignore-scripts` in
`bindings`. From `bindings/node`, build the addon and standalone runtime:

```sh
node scripts/build.js --vulkan
```

The build requires Rust and a C/C++ toolchain in addition to the SDK. The
`vulkan` runtime is source-only, is excluded from published runtime packages,
and refuses to substitute a regular prebuilt runtime if missing. Use
`node cli.js run --features vulkan app.js` from `bindings/node`; CLI bundling
requires Bun. Use the checkout's CLI so it finds the locally built runtime.
`bui build --gpu` continues to describe Direct3D executable stamping.

Set `BUI_TEST_VULKAN=1` and the Vulkan runtime environment, then from the root:

```sh
node --test --test-concurrency=1 bindings/node/test/vulkan.test.js bindings/react/test/vulkan.test.js
```

From `bindings/svelte` and `bindings/vue`, run respectively:

```sh
node --import ./register.js --test test/vulkan.test.js
```

The shared smoke opens a native window, checks `await window.gpuApi()` is
`"vulkan"`, sends a click, checks the framework state and rechecks the backend.
Its screenshots check retained content through the separate software automation
raster, so they are not Vulkan pixel readbacks. Do not set `BUI_HEADLESS=1`.

The built `bui-runtime-vulkan.win32-x64.exe` can also execute
`bindings/node/test/fixtures/vulkan-native.qjs` directly. That smoke verifies
the standalone QuickJS runtime's actual native backend without a bundler.

Effects require `shaderc_shared.dll` beside the application. Built-in widgets
and these binding smokes do not. See [build limits](getting-started.md#experimental-vulkan-windows)
and the [C hosting example](vulkan-host.md) for transparency, imported images,
color encoding and synchronization requirements.
