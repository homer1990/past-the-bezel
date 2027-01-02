#version 450
// SPDX-License-Identifier: MPL-2.0

layout(binding = 0) uniform sampler2D atlas;
layout(location = 0) in vec2 texcoord;
layout(location = 1) in vec3 color;
layout(location = 0) out vec4 pixel;

vec3 linear(vec3 s) {
    return mix(pow((s + 0.055) / 1.055, vec3(2.4)), s / 12.92, lessThanEqual(s, vec3(0.04045)));
}

void main() {
    vec4 texel = texcoord.x < 0.0 ? vec4(1.0) : textureLod(atlas, texcoord, 0.0);
    if (texel.a < 0.3) discard;
    // Android premultiplies the sRGB bytes. OpenXR wants premultiplied
    // linear light, which this sRGB framebuffer will encode on write.
    vec3 rgb = clamp(texel.rgb * color / texel.a, 0.0, 1.0);
    pixel = vec4(linear(rgb) * texel.a, texel.a);
}
