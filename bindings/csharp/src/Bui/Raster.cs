// A raster the kit renders into, optionally on a GPU without a window.
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using Bui.Interop;
using static Bui.Interop.Native;

namespace Bui;

/// <summary>A BuiRaster: <see cref="Context.Render"/> draws into it headless (tests, benchmarks, other hosts).</summary>
public sealed unsafe class Raster : IDisposable
{
    private BuiRaster* handle;

    public Raster(int width, int height)
    {
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(width);
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(height);
        handle = BUI_raster_create(width, height);
        if (handle is null)
        {
            throw new InvalidOperationException("the kit could not create a raster");
        }
        Width = width;
        Height = height;
    }

    public int Width { get; }

    public int Height { get; }

    /// <summary>The actual backend after attachment/fallback; Default means CPU rendering.</summary>
    public GpuApi ActualGpuApi => (GpuApi)BUI_raster_gpu_api(Handle);

    /// <summary>Attach the selected GPU, offscreen when windowHandle is zero. Inspect ActualGpuApi for fallback.</summary>
    public bool AttachGpu(nint windowHandle = 0) =>
        BUI_raster_gpu_attach(Handle, (void*)windowHandle, 1) != 0;

    /// <summary>Release the raster's GPU and return to CPU rendering.</summary>
    public void ReleaseGpu() => BUI_raster_gpu_release(Handle);

    /// <summary>The pixels, row by row, opaque 0x00RRGGBB (the top byte is unused, not alpha); valid until the next render or dispose.</summary>
    public ReadOnlySpan<uint> Pixels => new(BUI_raster_pixels(Handle), Width * Height);

    internal BuiRaster* Handle => handle is not null ? handle : throw new ObjectDisposedException(nameof(Raster));

    public void Dispose()
    {
        if (handle is null)
        {
            return;
        }
        BUI_raster_free(handle);
        handle = null;
    }
}
