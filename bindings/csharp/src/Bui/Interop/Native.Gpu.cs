// GPU selection supplements Native.g.cs; generate.rsp excludes these declarations.
// SPDX-License-Identifier: GPL-2.0-or-later
using System.Runtime.InteropServices;

namespace Bui.Interop;

// Preserve the public raw C ABI, as in the generated partial of this type.
#pragma warning disable CA1401, CA1707
public static unsafe partial class Native
{
    [DllImport("bui_kit", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    public static extern void BUI_gpu_set_api(int api);

    [DllImport("bui_kit", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    public static extern int BUI_gpu_api();

    [DllImport("bui_kit", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    public static extern int BUI_raster_gpu_api(BuiRaster* raster);
}
#pragma warning restore CA1401, CA1707
