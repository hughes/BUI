# frozen_string_literal: true
# SPDX-License-Identifier: GPL-2.0-or-later
require "test_helper"

class TestGpu < Minitest::Test
  def test_selection_and_render_readback
    raster = BUI::Raster.new(64, 48)
    assert_equal 4, BUI::GPU_API_VULKAN
    assert_equal BUI::GPU_API_DEFAULT, raster.gpu_api
    assert_raises(ArgumentError) { BUI.gpu_api = -1 }
    expected = ENV["BUI_TEST_GPU_API"]&.to_i
    if expected
      BUI.gpu_api = expected
      assert_equal expected, BUI.gpu_api
      assert raster.gpu_attach, "GPU attachment failed"
      assert_equal expected, raster.gpu_api, "unexpected GPU fallback"
    end
    root = BUI::Node.new("column")
    root << BUI::Node.new("button").set(text: "GPU")
    context = BUI::Context.new(root)
    context.render(raster, full: true)
    pixels = raster.rgba
    assert_equal 64 * 48 * 4, pixels.bytesize
    assert pixels.bytes.each_slice(4).any? { |pixel| pixel != pixels.byteslice(0, 4).bytes },
           "widget readback must contain distinct pixels"
    assert_equal expected || BUI::GPU_API_DEFAULT, raster.gpu_api
    raster.gpu_release
    assert_equal BUI::GPU_API_DEFAULT, raster.gpu_api
  ensure
    context&.free
    root&.free
    raster&.free
    BUI.gpu_api = BUI::GPU_API_DEFAULT
  end
end
