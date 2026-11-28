// Present BUI's complete, opaque, display-encoded canvas.
// For a transparent overlay, unpremultiply before decoding and blending in linear light.
// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(set = 0, binding = 0) uniform sampler2D canvas;
layout(push_constant) uniform Presentation {
  uint srgb;
} options;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main()
{
  color = texture(canvas, uv);
  if (options.srgb != 0) {
    color.rgb = mix(color.rgb / 12.92, pow((color.rgb + 0.055) / 1.055, vec3(2.4)),
                    greaterThan(color.rgb, vec3(0.04045)));
  }
}
