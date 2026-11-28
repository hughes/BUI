# Embedding Vulkan drawing

`GPU_vulkan.h` lets a Windows application draw the native kit into its existing Vulkan 1.1
frame. Build with `BUI_GPU_VULKAN=ON`. The host retains its instance, device, command buffers,
submission, fences and presentation. BUI owns its pipelines, atlases and persistent UI target.

1. Create a raster and call `BUI_raster_vulkan_attach` with the device and number of host frame
   slots. Attachment creates the drawing objects synchronously; uploads wait for the first frame.
2. Wait for a slot's previous submission, begin its command buffer, then call
   `BUI_raster_vulkan_begin`. Use a recording primary command buffer outside a render pass, on
   the supplied graphics queue family.
3. Forward input to a `BKContext` and render it into the raster with `BK_render`, or use the
   raster drawing API. BUI records its uploads and render passes into that command buffer.
4. Call `BUI_raster_vulkan_end`. It flushes the UI and returns a sampled image, view and sampler
   in `SHADER_READ_ONLY_OPTIMAL`, at the raster's exact dimensions. Composite it, end the command
   buffer and submit it exactly once to the same graphics queue as the raster's earlier frames.
   Submit frames in recording order. BUI never submits that buffer.

The slot wait protects per-slot uploads and descriptor sets. The output image, atlases and
resource retirement also depend on ordered execution across frames; selecting different slots
does not permit independent queues. All use of this raster's output, including host composition,
must finish before that slot can be reused. The raster records and tracks image layouts during
drawing, so a completed BUI frame must be submitted even if the host later skips presentation.
There is no abort or rollback operation. If the host abandons a buffer containing BUI commands,
discard all unsubmitted buffers referencing this raster, finish its submitted work, release its
GPU resources, and reattach before drawing again. This also applies to the first frame's uploads.

The target persists between frames. A frame with no drawing preserves it, and partial drawing
preserves pixels outside the damaged region. Resize creates a cleared target. Draw a background
or call `BUI_raster_clear` when a frame should replace earlier pixels.

Use `BUI_texture_vulkan_import` to sample an existing image view with `BUI_raster_mesh`. Imports
have no CPU backing and belong to their attached raster. The host must prepare the view for
shader reads in its declared `SHADER_READ_ONLY_OPTIMAL` or `GENERAL` layout; BUI leaves it in
that layout. An import is read-only. `BUI_texture_vulkan_update` replaces its view/size in paint
order, and `BUI_texture_free` releases its registry ID. Keep old views alive until their GPU
uses complete, including when replacing an imported view during resize.
Keep each old view in its declared readable layout for its recorded uses as well: queued raster
draws may only be flushed when a later draw or `end` is called. BUI cannot insert ownership or
layout transitions for imported images.

An imported view must come from the attached device and be a single-sample `VK_IMAGE_VIEW_TYPE_2D`
color view of an image created with `VK_IMAGE_USAGE_SAMPLED_BIT`. Its format must be compatible
with floating-point shader sampling (normalized, floating-point or sRGB color), and support
sampled-image access. Linear filtering must also be supported unless every mesh uses
`BUI_MESH_NEAREST`; effects always use linear filtering. Width and height describe the view's
base mip. Integer, depth/stencil, array and multisampled views are unsupported. These Vulkan
properties remain the host's responsibility because BUI cannot query them from an opaque view.

An import cannot sample the raster's active output view. The host must also prevent other
views of the same image from aliasing that output; sampling an attachment while writing it
is not supported. Effects reject imported inputs belonging to a different raster.

The persistent BGRA8 UNORM output holds premultiplied, display-encoded UI colors. Set an import's
`linear` field to encode linear RGB into this target when it is drawn with `BUI_raster_mesh`;
this uses the built-in shader and needs no runtime shader compiler. When composing the final UI
onto an sRGB attachment, decode its RGB before writing it, so the attachment's conversion does
not encode the colors twice. For translucent output, unpremultiply RGB, decode it, then multiply
by alpha again before premultiplied blending; keep RGB zero when alpha is zero. Effects sample
imported values directly.

Implicit presentation and `BUI_raster_pixels` readback are unavailable in borrowed mode. A host
can record its own copy after `end`; restore the returned layout before the next BUI frame.
The host must finish all work using BUI resources before `BUI_raster_gpu_release` or
`BUI_raster_free`. Release invalidates this raster's imported IDs and frees only BUI-owned
objects; it leaves the borrowed instance and device alive.

## Run the example

Build with `BUI_BUILD_EXAMPLES=ON` and `BUI_GPU_VULKAN=ON`, then run the
`bui_vulkan_host` executable with an optional output prefix. It renders kit controls and an
imported linear image, resizes the target, and composites on the GPU into both UNORM and sRGB
attachments. It writes matching `<prefix>-unorm.ppm` and `<prefix>-srgb.ppm` images. Readback is
only for saving these example images; embedding does not need a CPU copy.

With tests enabled, run the same example with validation through CTest:

```sh
ctest --test-dir build-vulkan -C Release -R vulkan_host_example --output-on-failure
```

See `examples/vulkan_host.c` for the frame loop and `examples/vulkan_present.frag` for
premultiplied composition. The example uses build-time shaders and needs no runtime shaderc DLL.
