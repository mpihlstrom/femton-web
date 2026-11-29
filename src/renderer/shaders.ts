// WebGL 2 (GLSL ES 3.00) shaders for barycentric piecewise-linear triangulation rendering,
// analytical anti-aliased wireframe overlay, difference view, and EM/RM/REM feature heatmap.

export const MESH_VERT = `#version 300 es
precision highp float;
precision highp int;

uniform mat4 modelview;
uniform mat4 projection;
uniform vec2 canvas_half;
uniform vec2 img_size;

layout(location = 0) in vec2 position;
layout(location = 1) in vec3 color;
layout(location = 2) in float measure;

out vec3 v_color;
out vec3 v_bary;
out float v_measure;
out vec2 v_uv;

void main() {
    gl_Position = projection * modelview * vec4(position, 0.0, 1.0);
    v_color = color;
    v_measure = measure;
    int vid = gl_VertexID % 3;
    v_bary = (vid == 0) ? vec3(1.0, 0.0, 0.0) : (vid == 1 ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0));
    // Map vertex grid [-canvas_half, canvas_half] to exact texel centers [0.5/W, (W-0.5)/W]
    vec2 norm = position / max(canvas_half, vec2(1.0));
    vec2 uv_raw = vec2(norm.x * 0.5 + 0.5, 0.5 - norm.y * 0.5);
    v_uv = (uv_raw * max(img_size - vec2(1.0), vec2(1.0)) + vec2(0.5)) / max(img_size, vec2(1.0));
}
`;

export const MESH_FRAG = `#version 300 es
precision highp float;

layout(location = 0) out vec4 f_color;

uniform sampler2D orig_tex;
uniform int view_mode;       // 0=interpolated, 1=original, 2=difference, 3=feature map
uniform int show_wireframe;
uniform vec3 wire_color;
uniform float wire_opacity;
uniform float wire_thickness;
uniform float diff_gain;
uniform float measure_gain;

in vec3 v_color;
in vec3 v_bary;
in float v_measure;
in vec2 v_uv;

vec3 heatmap(float t) {
    float x = clamp(t, 0.0, 1.0);
    // Crisp thesis-friendly inferno/magma-like ramp from black -> indigo -> amber -> white
    vec3 c0 = vec3(0.04, 0.04, 0.08);
    vec3 c1 = vec3(0.45, 0.10, 0.52);
    vec3 c2 = vec3(0.92, 0.42, 0.14);
    vec3 c3 = vec3(1.00, 0.96, 0.80);
    if (x < 0.33) return mix(c0, c1, x / 0.33);
    if (x < 0.66) return mix(c1, c2, (x - 0.33) / 0.33);
    return mix(c2, c3, (x - 0.66) / 0.34);
}

void main() {
    vec3 col = v_color;

    if (view_mode == 1) {
        col = texture(orig_tex, v_uv).rgb;
    } else if (view_mode == 2) {
        vec3 orig = texture(orig_tex, v_uv).rgb;
        vec3 diff = abs(v_color - orig) * diff_gain;
        // Pure contrast-boosted difference (like Fig. 15 & 17)
        col = clamp(diff, 0.0, 1.0);
    } else if (view_mode == 3) {
        col = heatmap(sqrt(max(0.0, v_measure) * measure_gain));
    }

    if (show_wireframe == 1) {
        vec3 d = fwidth(v_bary);
        vec3 a3 = smoothstep(vec3(0.0), max(d * wire_thickness, vec3(1e-6)), v_bary);
        float edge = 1.0 - min(min(a3.x, a3.y), a3.z);
        col = mix(col, wire_color, edge * wire_opacity);
    }

    f_color = vec4(col, 1.0);
}
`;
