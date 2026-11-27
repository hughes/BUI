# Embedding Vulkan drawing

`GPU_vulkan.h` lets a Windows application draw the native kit into its existing Vulkan 1.1
frame. Build with `BUI_GPU_VULKAN=ON`. The host retains its instance, device, command buffers,
submission, fences and presentation. BUI owns its pipelines, atlases and persistent UI target.

1. Create a raster and call `BUI_raster_vulkan_attach` with the device and number of host frame
   slots. Attachment creates the drawing objects synchronously; uploads wait for the first frame.
2. Wait for a slot's previous submission, begin its command buffer, then call
   `BUI_raster_vulkan_begin`. Call outside a render pass, on the supplied graphics queue family.
3. Forward input to a `BKContext` and render it into the raster with `BK_render`, or use the
   raster drawing API. BUI records its uploads and render passes into that command buffer.
4. Call `BUI_raster_vulkan_end`. It flushes the UI and returns a sampled image, view and sampler
   in `SHADER_READ_ONLY_OPTIMAL`, at the raster's exact dimensions. Composite it, end the command
   buffer and submit it using the host's normal synchronization. BUI never submits that buffer.

Use `BUI_texture_vulkan_import` to sample an existing image view with `BUI_raster_mesh`. Imports
have no CPU backing and belong to their attached raster. The host must prepare the view for
shader reads in its declared `SHADER_READ_ONLY_OPTIMAL` or `GENERAL` layout; BUI leaves it in
that layout. An import is read-only. `BUI_texture_vulkan_update` replaces its view/size in paint
order, and `BUI_texture_free` releases its registry ID. Keep old views alive until their GPU
uses complete, including when replacing an imported view during resize.
An import cannot sample the raster's active output view. The host must also prevent other
views of the same image from aliasing that output; sampling an attachment while writing it
is not supported. Effects reject imported inputs belonging to a different raster.

The persistent BGRA8 UNORM output holds premultiplied, display-encoded UI colors. Set an import's
`linear` field to encode linear RGB into this target when it is drawn with `BUI_raster_mesh`;
this uses the built-in shader and needs no runtime shader compiler. When composing the final UI
onto an sRGB attachment, decode its RGB before writing it, so the attachment's conversion does
not encode the colors twice. Applications compositing translucent output should account for
premultiplication when decoding. Effects sample imported values directly.

Implicit presentation and `BUI_raster_pixels` readback are unavailable in borrowed mode. A host
can record its own copy after `end`; restore the returned layout before the next BUI frame.
The host must finish all work using BUI resources before `BUI_raster_gpu_release` or
`BUI_raster_free`. Release invalidates this raster's imported IDs and frees only BUI-owned
objects; it leaves the borrowed instance and device alive.
