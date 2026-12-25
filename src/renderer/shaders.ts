// WebGL 2 (GLSL ES 3.00) ports of femton's 7 active OpenGL 4.1 shader pairs.

export const FULLSCREEN_VERT = `#version 300 es
precision highp float;

layout(location = 0) in vec2 position;
out vec2 v_position;

void main() {
    gl_Position = vec4(position, 0.0, 1.0);
    v_position = position;
}
`;

export const SURFACE_VERT = `#version 300 es
precision highp float;
precision highp int;

uniform mat4 modelview;
uniform mat4 projection;

layout(location = 0) in uint id;
layout(location = 1) in vec3 position;
layout(location = 2) in vec4 nc;
layout(location = 3) in float weight;
layout(location = 4) in float contrast;
layout(location = 5) in uint l;
layout(location = 6) in vec4 tc;
layout(location = 7) in vec2 g;

flat out uint v_id;
out vec3 v_v;
out vec4 v_tc;
out float v_w;
out float v_ctrst;
out vec2 v_g;

void main() {
    v_id = id;
    gl_Position = projection * modelview * vec4(position, 1.0);
    v_v = (l == 0u) ? vec3(1.0, 0.0, 0.0) : (l == 1u ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0));
    v_tc = tc;
    v_w = weight;
    v_g = g;
    v_ctrst = contrast;
}
`;

export const SURFACE_FRAG = `#version 300 es
precision highp float;
precision highp int;

layout(location = 0) out vec4 f_color;
layout(location = 1) out uint f_id;
layout(location = 2) out uvec2 f_coordinate;
layout(location = 3) out vec4 f_color2;

flat in uint v_id;
in vec3 v_v;
in vec4 v_tc;
in float v_w;
in float v_ctrst;
in vec2 v_g;

void main() {
    f_id = v_id;
    f_color = v_tc;
    f_coordinate = uvec2(clamp(v_v.xy, 0.0, 1.0) * 65535.0);
    f_color2 = vec4(v_w, v_ctrst, v_g.x, v_g.y);
}
`;

export const NODES_VERT = `#version 300 es
precision highp float;
precision highp int;

uniform mat4 modelview;
uniform mat4 projection;
uniform float point_size;

layout(location = 0) in uint id;
layout(location = 1) in vec3 position;
layout(location = 2) in vec4 nc;
layout(location = 3) in float weight;
layout(location = 4) in float contrast;
layout(location = 5) in vec2 g;

flat out uint v_id;
flat out float v_w;
flat out vec4 v_c;
flat out vec2 v_g;

void main() {
    gl_Position = projection * modelview * vec4(position, 1.0);
    gl_PointSize = point_size;
    v_id = id;
    v_w = weight;
    v_c = nc;
    v_g = g;
}
`;

export const NODES_FRAG = `#version 300 es
precision highp float;
precision highp int;

layout(location = 0) out vec4 f_color;
layout(location = 1) out uint f_id;

flat in uint v_id;
flat in float v_w;
flat in vec4 v_c;
flat in vec2 v_g;

void main() {
    f_id = v_id;
    if (length(gl_PointCoord.xy - vec2(0.5)) > 0.5)
        discard;
    f_color = vec4(v_c.rgb, 1.0);
}
`;

export const EDGES_VERT = `#version 300 es
precision highp float;
precision highp int;

uniform mat4 modelview;
uniform mat4 projection;
uniform int W;
uniform int H;
uniform float line_width;

// Per-vertex quad corner: x = side_u (0 or 1), y = ext_u (-1 or +1), z = side_v (-1 or +1)
layout(location = 0) in vec3 quad_corner;
// Per-instance ContourSegment (stride 36 bytes)
layout(location = 1) in vec2 p0;
layout(location = 2) in vec2 p1;
layout(location = 3) in vec2 alphas;
layout(location = 4) in uvec2 colors;
layout(location = 5) in uint id;

out vec2 v_sp;
flat out vec2 v_s0;
flat out vec2 v_s1;
flat out vec2 v_alphas;
flat out uvec2 v_colors;
flat out uint v_id;

void main() {
    vec4 clip0 = projection * modelview * vec4(p0, 0.0, 1.0);
    vec4 clip1 = projection * modelview * vec4(p1, 0.0, 1.0);

    vec2 halfRes = vec2(float(W), float(H)) * 0.5;
    vec2 s0 = (clip0.xy / clip0.w) * halfRes;
    vec2 s1 = (clip1.xy / clip1.w) * halfRes;

    vec2 dir = s1 - s0;
    float len = length(dir);
    vec2 t = (len > 1e-5) ? (dir / len) : vec2(1.0, 0.0);
    vec2 n = vec2(-t.y, t.x);

    // Pad slightly beyond line_width + AA fringe so the rounded capsule is never clipped
    float pad = line_width + 1.5;
    vec2 sp = mix(s0, s1, quad_corner.x)
            + t * (quad_corner.y * pad)
            + n * (quad_corner.z * pad);

    gl_Position = vec4(sp / halfRes, 0.0, 1.0);
    v_sp = sp;
    v_s0 = s0;
    v_s1 = s1;
    v_alphas = alphas;
    v_colors = colors;
    v_id = id;
}
`;

export const EDGES_FRAG = `#version 300 es
precision highp float;
precision highp int;

layout(location = 0) out vec4 f_color;
layout(location = 1) out uint f_id;

uniform float line_width;

in vec2 v_sp;
flat in vec2 v_s0;
flat in vec2 v_s1;
flat in vec2 v_alphas;
flat in uvec2 v_colors;
flat in uint v_id;

vec3 unpackRgb(uint packed) {
    return vec3(
        float(packed & 255u),
        float((packed >> 8u) & 255u),
        float((packed >> 16u) & 255u)
    ) / 255.0;
}

void main() {
    // Exact analytical capsule SDF (Minkowski sum of segment [v_s0, v_s1] with disk of radius line_width):
    // produces seamless round joins and round caps at every vertex regardless of mesh triangulation.
    vec2 ab = v_s1 - v_s0;
    float ab2 = dot(ab, ab);
    float u = (ab2 > 1e-8) ? clamp(dot(v_sp - v_s0, ab) / ab2, 0.0, 1.0) : 0.0;
    float d = length(v_sp - (v_s0 + ab * u));

    float aa = 0.5;
    float cov = 1.0 - smoothstep(line_width - aa, line_width + aa, d);
    if (cov <= 0.001) discard;

    // Preserve individual half-edge alpha fade: full-line = 1.0 everywhere, half-line fades 1 -> 0 along edge
    float edgeAlpha = mix(v_alphas.x, v_alphas.y, u);
    float alpha = edgeAlpha * cov;
    if (alpha <= 0.001) discard;

    vec3 baseCol = mix(unpackRgb(v_colors.x), unpackRgb(v_colors.y), u);
    vec3 edgeCol = baseCol.brg; // Col::h120(): (r, g, b) -> (b, r, g)

    f_color = vec4(edgeCol * alpha, alpha);
    f_id = v_id;

    // Lexicographic depth ordering for overlapping capsules at vertices:
    // higher alpha always wins (core beats AA fringe and fading tails);
    // for equal alpha, the closest segment (smallest d) wins -> exact Voronoi bisector join.
    float dNorm = clamp(d / max(line_width + aa, 1e-4), 0.0, 1.0);
    gl_FragDepth = 0.99 * (1.0 - alpha) + 0.01 * dNorm;
}
`;

export const CONTROLNET_VERT = `#version 300 es
precision highp float;
precision highp int;

uniform mat4 modelview;
uniform mat4 projection;

layout(location = 1) in vec3 position;
layout(location = 2) in vec4 color;
layout(location = 3) in uint l;
layout(location = 4) in vec3 v0;
layout(location = 5) in vec3 v1;
layout(location = 6) in vec3 v2;

out vec4 v_c;
out vec3 v_v;
flat out vec3 v_v0;
flat out vec3 v_v1;
flat out vec3 v_v2;
out vec3 v_pos;

void main() {
    vec4 clip = projection * modelview * vec4(position, 1.0);
    gl_Position = clip;
    v_c = color;
    vec4 c0 = projection * modelview * vec4(v0, 1.0);
    vec4 c1 = projection * modelview * vec4(v1, 1.0);
    vec4 c2 = projection * modelview * vec4(v2, 1.0);
    v_v0 = c0.xyz / c0.w;
    v_v1 = c1.xyz / c1.w;
    v_v2 = c2.xyz / c2.w;
    v_pos = clip.xyz / clip.w;
    v_v = (l == 0u) ? vec3(1.0, 0.0, 0.0) : (l == 1u ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0));
}
`;

export const CONTROLNET_FRAG = `#version 300 es
precision highp float;
precision highp int;

layout(location = 0) out vec4 f_color;

uniform float line_width;
uniform float screen_scale_x;
uniform float screen_scale_y;
uniform float zoom;
uniform int W;
uniform int H;

in vec4 v_c;
in vec3 v_v;
flat in vec3 v_v0;
flat in vec3 v_v1;
flat in vec3 v_v2;
in vec3 v_pos;

float psin(vec2 p, vec2 v1, vec2 v2) {
    vec2 v1v2 = v2 - v1;
    float len = length(v1v2);
    if (len < 1e-6) return 1e6;
    vec2 v1p = p - v1;
    return (v1v2.x * v1p.y - v1v2.y * v1p.x) / len;
}

void main() {
    f_color = vec4(v_c.rgb, 1.0);

    // Screen-pixel coordinates so line_width = 1.0 renders an exact 2px line across both sides (1.0px per side)
    vec2 halfRes = vec2(float(W), float(H)) * 0.5;
    vec2 p  = v_pos.xy * halfRes;
    vec2 p0 = v_v0.xy  * halfRes;
    vec2 p1 = v_v1.xy  * halfRes;
    vec2 p2 = v_v2.xy  * halfRes;

    float sinab = psin(p, p0, p1);
    float sinbc = psin(p, p1, p2);
    float sinca = psin(p, p2, p0);

    float halfLw = line_width + 0.01;

    if (!((sinab < halfLw) || (sinbc < halfLw) || (sinca < halfLw)))
        discard;
}
`;

export const GAUSSIAN_FRAG = `#version 300 es
precision highp float;
precision highp int;
precision highp usampler2D;

layout(location = 0) out vec4 f_color;
layout(location = 1) out vec4 f_color2;

uniform sampler2D in_buffer;
uniform sampler2D in_color2_buffer;
uniform sampler2D surface_color2_buffer;
uniform usampler2D surface_id_buffer;

uniform int H;
uniform int W;
uniform int dir;

uniform float zoom;
uniform float screen_scale_x;
uniform float screen_scale_y;

uniform float gaussian_size;
uniform float min_gaussian_q;

in vec2 v_position;

void main() {
    vec2 viewport_coord = (v_position + vec2(1.0, 1.0)) * 0.5;

    uint id = texture(surface_id_buffer, viewport_coord).r;
    if (id == 0u)
        discard;

    vec4 params = texture(surface_color2_buffer, viewport_coord);
    vec4 c = texture(in_buffer, viewport_coord);

    float scr_scaling = screen_scale_x;
    float blur_weight = (dir == 0) ? params.r * params.b : params.r * params.a;
    float blur_scaling = zoom * scr_scaling;

    f_color2 = texture(in_color2_buffer, viewport_coord);

    float al = blur_weight;
    float interpolated_size = gaussian_size * al + gaussian_size * min_gaussian_q * (1.0 - al);
    int gaussianBlurRadius = min(int(ceil(blur_scaling * interpolated_size)), 48);
    float stdToRadiusFactor = 3.0;
    float gaussianKernelStd = max(float(gaussianBlurRadius) * stdToRadiusFactor, 1.0);

    float WH = float(W + H) * 0.5;
    float neigh = 1.0 / WH;
    vec2 stepdir = (dir == 0) ? vec2(neigh, 0.0) : vec2(0.0, neigh);

    vec3 c_sum = c.rgb * c.a;
    float cw_sum = c.a;
    float a_sum = c.a;
    float aw_sum = 1.0;

    if (gaussianBlurRadius > 0) {
        for (int i = 0; i < gaussianBlurRadius; ++i) {
            float fi = float(i);
            float exponent = -(fi * fi / (2.0 * gaussianKernelStd * gaussianKernelStd));
            float w = exp(exponent);
            vec2 step_v = stepdir * fi;

            vec2 sample1_p = viewport_coord + step_v;
            vec4 c1 = texture(in_buffer, sample1_p);
            uint id1 = texture(surface_id_buffer, sample1_p).r;
            if (id1 > 0u) {
                float c1w = w * c1.a;
                c_sum += c1.rgb * c1w;
                cw_sum += c1w;
                a_sum += c1.a;
                aw_sum += w;
            }

            vec2 sample2_p = viewport_coord - step_v;
            vec4 c2 = texture(in_buffer, sample2_p);
            uint id2 = texture(surface_id_buffer, sample2_p).r;
            if (id2 > 0u) {
                float c2w = w * c2.a;
                c_sum += c2.rgb * c2w;
                cw_sum += c2w;
                a_sum += c2.a;
                aw_sum += w;
            }
        }
    }

    f_color.rgb = (cw_sum > 1e-6) ? (c_sum / cw_sum) : c.rgb;
    f_color.a = a_sum / aw_sum;
}
`;

export const PAINTING_FRAG = `#version 300 es
precision highp float;
precision highp int;
precision highp usampler2D;

layout(location = 0) out vec4 f_color;

uniform sampler2D surface_buffer;
uniform sampler2D surface_color2_buffer;
uniform usampler2D surface_id_buffer;
uniform sampler2D gaussian_v_buffer;
uniform sampler2D gaussian_v_color2_buffer;

uniform int draw_gaussian_v;
uniform int H;
uniform int W;
uniform int dir;

uniform float zoom;
uniform float screen_scale_x;
uniform float screen_scale_y;

uniform float gaussian_size;
uniform float min_gaussian_q;
uniform float contrast_scale;

in vec2 v_position;

float c_dist(vec4 f, vec4 s) {
    vec3 d = s.rgb * s.a - f.rgb * f.a;
    return sqrt(dot(d, d) / 3.0);
}

void main() {
    vec2 viewport_coord = (v_position + vec2(1.0, 1.0)) * 0.5;

    uint id = texture(surface_id_buffer, viewport_coord).r;
    if (id == 0u)
        discard;

    vec4 surface_c = texture(surface_buffer, viewport_coord);
    vec4 col = surface_c;

    if (draw_gaussian_v == 1) {
        vec4 gaussian_c = texture(gaussian_v_buffer, viewport_coord);
        vec4 params = texture(gaussian_v_color2_buffer, viewport_coord);
        col = gaussian_c;

        float scr_scaling = screen_scale_x;
        float blur_weight = (dir == 0) ? params.r * params.b : params.r * params.a;
        float blur_scaling = zoom * scr_scaling;

        float al = blur_weight;
        float interpolated_size = gaussian_size * al + gaussian_size * min_gaussian_q * (1.0 - al);
        int gaussianBlurRadius = min(int(ceil(blur_scaling * interpolated_size)), 24);
        float stdToRadiusFactor = 3.0;
        float gaussianKernelStd = max(float(gaussianBlurRadius) * stdToRadiusFactor, 1.0);

        float contrast_weight = params.g;
        float contrast = contrast_scale;

        if (gaussianBlurRadius > 0) {
            vec4 closest_c = surface_c;
            float min_dist = 1.0;
            vec4 goal = gaussian_c;

            float WH = float(W + H) * 0.5;
            float neigh = 1.0 / WH;
            vec2 stepdirh = vec2(neigh, 0.0);
            vec2 stepdirv = vec2(0.0, neigh);

            int stepsz = max(1, int(max(1.0, sqrt(zoom))));
            float cw = contrast_weight;

            vec3 c_sum = vec3(0.0);
            float cw_sum = 0.0;
            float a_sum = 0.0;
            float aw_sum = 0.0;
            float max_dist = 0.0;

            for (int i = -gaussianBlurRadius; i < gaussianBlurRadius; i += stepsz) {
                for (int j = -gaussianBlurRadius; j < gaussianBlurRadius; j += stepsz) {
                    vec2 step_v = stepdirh * float(i) + stepdirv * float(j);
                    vec2 sample1_p = viewport_coord + step_v;
                    uint id1 = texture(surface_id_buffer, sample1_p).r;
                    if (id1 > 0u) {
                        vec4 c1 = texture(surface_buffer, sample1_p);
                        float dist = c_dist(goal, c1);
                        if (dist > max_dist) max_dist = dist;
                        if (dist < min_dist) {
                            closest_c = c1;
                            min_dist = dist;
                        }
                    }
                }
            }

            if (max_dist < 1e-6) {
                col = closest_c;
            } else {
                for (int i = -gaussianBlurRadius; i < gaussianBlurRadius; i += stepsz) {
                    for (int j = -gaussianBlurRadius; j < gaussianBlurRadius; j += stepsz) {
                        vec2 step_v = stepdirh * float(i) + stepdirv * float(j);
                        float ij = float(i * j);
                        float exp_w = -((ij * ij) / (2.0 * gaussianKernelStd * gaussianKernelStd));
                        vec2 sample1_p = viewport_coord + step_v;
                        uint id1 = texture(surface_id_buffer, sample1_p).r;
                        if (id1 > 0u) {
                            vec4 c1 = texture(surface_buffer, sample1_p);
                            float dist = c_dist(goal, c1) / max_dist;
                            float exp_d = -dist * contrast;
                            float exp_gd = exp_d * cw + exp_w * (1.0 - cw);
                            float w = exp(clamp(exp_gd, -40.0, 40.0));

                            float c1w = w * c1.a;
                            c_sum += c1.rgb * c1w;
                            cw_sum += c1w;
                            a_sum += c1.a;
                            aw_sum += w;
                        }
                    }
                }

                const float epsilon = 1e-8;
                if (cw_sum > epsilon && aw_sum > epsilon) {
                    col.rgb = c_sum / cw_sum;
                    col.a = a_sum / aw_sum;
                } else {
                    col = closest_c;
                }
            }
        }
    }
    f_color = col;
}
`;

export const COMPOSITION_FRAG = `#version 300 es
precision highp float;
precision highp int;
precision highp usampler2D;

layout(location = 0) out vec4 f_color;

uniform sampler2D surface_buffer;
uniform usampler2D surface_id_buffer;
uniform sampler2D control_net_buffer;
uniform sampler2D edges_buffer;
uniform sampler2D nodes_buffer;
uniform sampler2D gaussian_v_buffer;
uniform sampler2D painting_buffer;

uniform int draw_surface;
uniform int draw_control_net;
uniform int draw_edges;
uniform int draw_nodes;
uniform int draw_painting;
uniform int draw_gaussian_v;
uniform int draw_cursor;

uniform vec2 cursor;
uniform vec3 bg_color;
uniform int render_counter;
uniform float cursor_radius;

uniform int H;
uniform int W;

uniform int mousetool;
uniform int mouse_left;
uniform int mouse_right;

uniform int projection_mode;
uniform float frame_aspect;
uniform vec2 crop_scale;
uniform int log_polar_sectors;
uniform float log_polar_rings;
uniform int log_polar_twist;
uniform int log_polar_fit;
uniform float log_polar_fit_pow;
uniform float log_polar_zoom;
uniform float log_polar_rot;
uniform float torus_aspect;
uniform int tile_n;
uniform int tile_rhombus;
uniform vec2 tile_cam_pos;
uniform float tile_cam_zoom;
uniform float tile_cam_rot;

in vec2 v_position;

const float PHI = 1.61803398874989484820459 * 0.1;
const float PI  = 3.14159265358979323846264 * 0.1;
const float TWO_PI = 6.28318530717958647692;
const float SQ2 = 1.41421356237309504880169 * 10000.0;

float gold_noise(in vec2 coordinate, in float seed) {
    return fract(sin(dot(coordinate * (seed + PHI), vec2(PHI, PI))) * SQ2);
}

float vsin(vec2 v1, vec2 v2) {
    return v1.x * v2.y - v1.y * v2.x;
}

void main() {
    vec2 viewport_coord = (v_position + vec2(1.0, 1.0)) * 0.5;
    f_color = vec4(bg_color, 1.0);

    vec2 sample_uv = viewport_coord;
    vec2 dUVdx = vec2(0.0);
    vec2 dUVdy = vec2(0.0);
    bool use_grad = false;

    if (projection_mode == 1) {
        vec2 frame_pos = v_position * crop_scale;
        float fa = max(frame_aspect, 0.01);
        vec2 raw_scale = (fa >= 1.0) ? vec2(fa, 1.0) : vec2(1.0, 1.0 / fa);
        float max_s = max(raw_scale.x, raw_scale.y);
        vec2 aspect_p;
        if (log_polar_fit == 2) {
            aspect_p = frame_pos * max_s;
        } else if (log_polar_fit == 1 && max_s > 1.0001) {
            float u2 = clamp(0.5 * dot(frame_pos, frame_pos), 0.0, 1.0);
            float w = pow(u2, max(0.05, log_polar_fit_pow));
            aspect_p = frame_pos * mix(raw_scale, vec2(max_s), w);
        } else {
            vec2 crop_fit = (fa >= 1.0) ? vec2(1.0, 1.0 / fa) : vec2(fa, 1.0);
            aspect_p = frame_pos * crop_fit;
        }
        float r2 = max(dot(aspect_p, aspect_p), 1e-12);
        float log_r = 0.5 * log(r2);
        float theta = atan(aspect_p.y, aspect_p.x);

        float m = float(max(1, log_polar_sectors));
        float f = max(0.1, log_polar_rings);
        float tw = float(log_polar_twist);
        float aspect = max(0.01, torus_aspect);
        float k_theta = m / TWO_PI;
        float k_logr  = (m * f) / (TWO_PI * aspect);

        sample_uv = vec2(
            k_theta * theta + tw * k_logr * log_r + log_polar_rot,
            k_logr * log_r + log_polar_zoom
        );

        vec2 dpdx = dFdx(aspect_p);
        vec2 dpdy = dFdy(aspect_p);
        vec2 g_theta = vec2(-aspect_p.y, aspect_p.x) / r2;
        vec2 g_logr  = aspect_p / r2;
        vec2 gU = k_theta * g_theta + (tw * k_logr) * g_logr;
        vec2 gV = k_logr * g_logr;
        dUVdx = vec2(dot(gU, dpdx), dot(gV, dpdx));
        dUVdy = vec2(dot(gU, dpdy), dot(gV, dpdy));
        use_grad = true;
    } else if (projection_mode == 2) {
        vec2 frame_pos = v_position * crop_scale;
        float fa = max(frame_aspect, 0.01);
        vec2 crop_fit = (fa >= 1.0) ? vec2(1.0, 1.0 / fa) : vec2(fa, 1.0);
        vec2 aspect_p = frame_pos * crop_fit;
        vec2 sp = aspect_p / max(tile_cam_zoom, 0.001);
        float cr = cos(tile_cam_rot);
        float sr = sin(tile_cam_rot);
        vec2 q = vec2(cr * sp.x + sr * sp.y, -sr * sp.x + cr * sp.y) - tile_cam_pos;

        float n = float(max(1, tile_n));
        if (tile_rhombus == 1) {
            float off = 0.5 * mod(n, 2.0);
            sample_uv = vec2(
                0.5 * n * (q.x + q.y) + off,
                0.5 * n * (-q.x + q.y) + off
            );
        } else {
            sample_uv = 0.5 * n * (q + vec2(1.0));
        }
        dUVdx = dFdx(sample_uv);
        dUVdy = dFdy(sample_uv);
        use_grad = true;
    }

    if (draw_surface == 1) {
        bool has_surface = true;
        if (!use_grad) {
            uint sid = texture(surface_id_buffer, viewport_coord).r;
            has_surface = (sid != 0u);
        }
        if (has_surface) {
            vec4 col;
            if (draw_gaussian_v == 0) col = use_grad ? textureGrad(surface_buffer, sample_uv, dUVdx, dUVdy) : texture(surface_buffer, sample_uv);
            else if (draw_painting == 1) col = use_grad ? textureGrad(painting_buffer, sample_uv, dUVdx, dUVdy) : texture(painting_buffer, sample_uv);
            else col = use_grad ? textureGrad(gaussian_v_buffer, sample_uv, dUVdx, dUVdy) : texture(gaussian_v_buffer, sample_uv);
            f_color = col * col.a + f_color * (1.0 - col.a);
        }
    }

    if (draw_control_net == 1) {
        vec4 c0 = use_grad ? textureGrad(control_net_buffer, sample_uv, dUVdx, dUVdy) : texture(control_net_buffer, sample_uv);
        vec4 c = vec4(vec3(0.3), 1.0);
        float al = c0.a;
        f_color = c * al + f_color * (1.0 - al);
    }

    if (draw_edges == 1) {
        vec4 c = use_grad ? textureGrad(edges_buffer, sample_uv, dUVdx, dUVdy) : texture(edges_buffer, sample_uv);
        f_color = vec4(c.rgb + f_color.rgb * (1.0 - c.a), 1.0);
    }

    if (draw_nodes == 1) {
        vec4 c0 = use_grad ? textureGrad(nodes_buffer, sample_uv, dUVdx, dUVdy) : texture(nodes_buffer, sample_uv);
        vec4 col = vec4(1.0, 1.0, 1.0, c0.a);
        float al = col.a;
        f_color = col * al + f_color * (1.0 - al);
    }

    if (draw_cursor == 1) {
        vec2 p = (viewport_coord - vec2(0.5, 0.5)) * 2.0;
        vec2 cur = cursor;
        float min_dim = float(min(W, H));
        vec2 aspect_scale = vec2(float(W), float(H)) / min_dim;
        float len = length((p - cur) * aspect_scale);
        float r = cursor_radius;
        float r2 = 0.002;
        float w = 2.0 / min_dim;
        int draw = 0;
        draw |= int(len < r + w && len > r - w);
        draw |= int(len < r2 + w && len > r2 - w);

        if (mousetool == 1 && length(cur) > 1e-5) {
            if (mouse_left == 1 && mouse_right == 1) {
                draw |= int(abs(length(p) - length(cur)) < w);
            } else if (mouse_right == 1 && length(p) > 1e-5) {
                draw |= int(abs(vsin(normalize(cur), p)) < w && dot(normalize(cur), normalize(p)) >= 0.0 && length(p) <= length(cur));
            }
        }

        if (draw == 1) {
            float seed = float(render_counter % 1000);
            float rn = gold_noise(p, seed);
            float gn = gold_noise(p, rn);
            float bn = gold_noise(p, gn);
            f_color = vec4(rn, gn, bn, 1.0);
        }
    }
}
`;

export const ACCUM_FRAG = `#version 300 es
precision highp float;

uniform sampler2D prev_accum;
uniform sampler2D curr_frame;
uniform int is_first;
uniform float scale;

in vec2 v_position;
layout(location = 0) out vec4 f_color;

void main() {
    vec2 uv = (v_position + vec2(1.0, 1.0)) * 0.5;
    vec4 cur = texture(curr_frame, uv);
    vec4 sum = (is_first == 1) ? cur : (texture(prev_accum, uv) + cur);
    f_color = vec4(sum.rgb * scale, 1.0);
}
`;
