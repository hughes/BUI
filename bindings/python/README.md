# Python native GPU source builds

The Python binding uses the same native renderers as the C kit. Vulkan is an
experimental Windows source-build option. Install the Vulkan SDK, set `VULKAN_SDK`,
and build with the Python interpreter that will import the extension:

```powershell
cmake -S . -B build-vulkan -DBUI_GPU=ON -DBUI_GPU_VULKAN=ON -DBUI_BUILD_PYTHON_BINDINGS=ON
cmake --build build-vulkan --config Release --target buipy
$env:PYTHONPATH = "$(Resolve-Path build-vulkan/bindings/python);$(Resolve-Path bindings/python)"
$env:BUI_GPU_API = "vulkan"
python bindings/python/tests/test_gpu.py 4
```

Run these commands from the repository root. If CMake selects a different Python,
pass `-DPython3_EXECUTABLE=C:/path/to/python.exe`. The smoke test attaches an
offscreen device, requires actual backend `4`, draws a known color and reads it
back. Running the script without its `4` argument exercises the CPU path.

```python
import bui
import buipy

bui.set_gpu_api(bui.GPU_API_VULKAN)  # selects new devices; does not enable them
raster = buipy.Raster(320, 200)
assert raster.gpu_attach()         # synchronous, offscreen by default
assert raster.gpu_api == bui.GPU_API_VULKAN  # actual device, including fallback
```

`bui.gpu_api()` reports the effective selection for new devices; the
`BUI_GPU_API` environment variable takes precedence over `set_gpu_api`.
`buipy.Raster.gpu_release()` returns a raster to CPU rendering. Native windows
still enable acceleration with `bui.set_gpu(True)` or their existing `gpu=True`
option. Selecting an API alone does not enable it.

`BUI_GPU_API=vulkan` cannot add the backend to an already built wheel or extension.
Build-time shaders cover normal widgets, text and images; custom GPU effects
also need `shaderc_shared.dll` available to the Windows DLL loader at runtime.
