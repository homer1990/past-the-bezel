#version 450
// SPDX-License-Identifier: MPL-2.0

layout(location = 0) in vec3 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec3 tint;
layout(location = 0) out vec2 texcoord;
layout(location = 1) out vec3 color;

layout(push_constant) uniform View {
    vec4 orientation;
    vec4 eyeInverse;
    vec4 offsetScale;
    vec4 projection;
} view;

vec3 rotate(vec4 q, vec3 point) {
    return point + 2.0 * cross(q.xyz, cross(q.xyz, point) + q.w * point);
}

void main() {
    vec3 local = rotate(view.orientation, position * view.offsetScale.w);
    vec3 center = rotate(view.eyeInverse, view.offsetScale.xyz);
    vec3 eye = rotate(view.eyeInverse, local) + center;
    // Right-handed eyes look down -Z. Positive viewport Y points down in Vulkan.
    // Every surface, including hands in LOCAL metres, needs the same
    // projection for depths to remain comparable across draw calls.
    const float nearPlane = 0.06;
    float w = -eye.z;
    vec2 clip = eye.xy * view.projection.xy + w * view.projection.zw;
    gl_Position = vec4(clip, w - nearPlane, w);
    texcoord = uv;
    color = tint;
}
