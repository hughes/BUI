// SPDX-License-Identifier: GPL-2.0-or-later
namespace Bui;

/// <summary>Native GPU API identifiers. Default also identifies a raster rendering on the CPU.</summary>
public enum GpuApi
{
    Default = 0,
    Direct3D11 = 1,
    Direct3D12 = 2,
    OpenGL = 3,
    Vulkan = 4,
}
