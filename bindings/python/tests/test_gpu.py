"""GPU selection and headless readback. An explicit backend argument forbids fallback."""
import sys

import buipy


def main():
    raster = buipy.Raster(32, 24)
    assert raster.gpu_api == buipy.GPU_API_DEFAULT
    assert buipy.GPU_API_VULKAN == 4
    try:
        buipy.set_gpu_api(-1)
    except ValueError:
        pass
    else:
        raise AssertionError("invalid GPU API accepted")
    expected = int(sys.argv[1]) if len(sys.argv) > 1 else None
    try:
        if expected is not None:
            buipy.set_gpu_api(expected)
            assert buipy.gpu_api() == expected
            assert raster.gpu_attach(), "GPU attachment failed"
            assert raster.gpu_api == expected, ("GPU fallback", raster.gpu_api, expected)
        buipy.set_backend(raster)
        buipy.begin_frame(32, 24)
        buipy.draw_rect(0, 0, 32, 24, (0.25, 0.5, 0.75, 1.0))
        buipy.end_frame()
        assert all(abs(a - b) <= 2 for a, b in zip(raster.pixel(16, 12), (64, 128, 191)))
        assert len(raster.rgb32()) == 32 * 24 * 4
        if expected is not None:
            assert raster.gpu_api == expected, "readback changed the active backend"
    finally:
        buipy.set_backend(None)
        raster.gpu_release()
        buipy.set_gpu_api(buipy.GPU_API_DEFAULT)
    assert raster.gpu_api == buipy.GPU_API_DEFAULT
    print("Python GPU selection/render/readback passed", expected or "CPU")


if __name__ == "__main__":
    main()
