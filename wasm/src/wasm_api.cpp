#include <emscripten/emscripten.h>
#include <vector>
#include <cstdint>
#include <cstdlib>
#include <cmath>

#include "globals.h"
#include "state.h"
#include "complex/image_mesh.h"

// 4-byte aligned vertex structures matching WebGL2 attribute layouts
struct SurfaceVertex {
    uint32_t tri_id;      // offset 0
    uint32_t node_id;     // offset 4
    float pos[3];         // offset 8
    float nc[4];          // offset 20
    float weight;         // offset 36
    float contrast;       // offset 40
    uint32_t label;       // offset 44
    float tc[4];          // offset 48
    float g[2];           // offset 64
}; // 72 bytes

struct EdgeVertex {
    uint32_t tri_id;      // offset 0
    float pos[3];         // offset 4
    float color[4];       // offset 16
    uint32_t label;       // offset 32
    float v0[3];          // offset 36
    float v1[3];          // offset 48
    float v2[3];          // offset 60
    float ew[3];          // offset 72
    float nw[3];          // offset 84
}; // 96 bytes

struct ContourSegment {
    float p0[2];          // offset 0  (start node world pos)
    float p1[2];          // offset 8  (end node world pos)
    float a0;             // offset 16 (alpha at p0: 1.0 if e->w > 0 else 0.0)
    float a1;             // offset 20 (alpha at p1: 1.0 if e->j->w > 0 else 0.0)
    uint32_t c0;          // offset 24 (packed RGB8 shared color at p0)
    uint32_t c1;          // offset 28 (packed RGB8 shared color at p1)
    uint32_t id;          // offset 32 (tri_id for FBO id attachment)
}; // 36 bytes

static_assert(sizeof(SurfaceVertex) == 72, "SurfaceVertex must be 72 bytes");
static_assert(sizeof(EdgeVertex) == 96, "EdgeVertex must be 96 bytes");
static_assert(sizeof(ContourSegment) == 36, "ContourSegment must be 36 bytes");

static std::vector<SurfaceVertex> g_surface_buf;
static std::vector<EdgeVertex> g_edges_buf;
static std::vector<ContourSegment> g_contour_buf;
static std::vector<uint8_t> g_export_buf;
static int g_tool_id = 0; // 0=brush, 1=pincers, 2=camera, 3=colorpicker
static double g_merge_cos_thresh = 0.996;
static double g_merge_color_dist_th = 3.0;
static double g_color_dist_th = 3.0;
static double g_ev_quant_scale = 1.0;
static double g_color_z_q = 5.0; // multiples of ev_quant for 3-channel normal zscale
static double g_refract_q = 10.0; // multiples of ev_quant (C:\femton default: 10 * ev_quant)
static bool g_line_normal = false;
static bool g_norm_split = false;
static double g_refract_cos_thresh = 0.90;
static double g_min_edge_q = 0.5; // multiples of ev_quant
static double g_mix_q = 30.0;     // multiples of ev_quant for mix_guard length split (bit 0)
static int g_mix_guard = 1;       // bitmask: 1=length split, 2=merge_delta_E clamp (0=none, 3=both)
static int g_automata_ngh = 4;
static int g_automata_ngh2 = 40;
static bool g_automata_bfs_exact_m = false;
static double g_automata_v3_1 = 2.2;
static double g_automata_v3_2 = 2.2;
static double g_automata_v3_3 = 2.2;
static double g_automata_v0_scale = 1.0;
static double g_automata_damp = 0.6;
static double g_automata_radial_push = 0.0;
static int g_automata_radial_field = 0;
static int g_automata_radial_mode = 0;
static double g_automata_radial_falloff = 0.0;
static double g_automata_drift_x = 0.0;
static double g_automata_drift_y = 0.0;
static double g_rule_scale = 0.90;
static double g_diffuse_rate = 0.35;
static bool g_norm_smooth = false;
static bool g_reverse_flow = false;
static int g_color_render_mode = 1; // 0=Node::color, 1=Edge::c, 2=Tri::color
static bool g_do_refracture = true;
static bool g_do_decimate = true;
static bool g_fast_automata = false;
static int g_delaunay_mode = 1; // 0=unconstrained, 1=constrained, 2=none
static bool g_do_sederberg = false;
static bool g_do_color_mix = true;
static bool g_do_harmonic_color = true;
static int g_tip_mode = 0;      // 0=Free, 1=Pin, 2=Grow, 3=Retract
static int g_automata_line_pred = 0; // 0=Directed(line), 1=Quasi, 2=Full
static bool g_boids_mode = false;
static int g_boids_m = 7;
static double g_boids_speed = 4.0;
static double g_boids_align = 1.0;
static double g_boids_cohesion = 0.8;
static double g_boids_separation = 1.5;
static double g_boids_sep_r = 0.7;
static int g_boids_nbr_mode = 2; // 0=all, 1=directed e->line(), 2=directed !e->line()
static int g_boids_tie_mode = 0; // 0=velocity (n->v), 1=consensus (avg e->v), 2=shortest Euclidean
static bool g_boids_bfs = false;
static double g_boids_bfs_weight = 1.0;
static bool g_boids_bfs_vel = false;
static double g_boids_vel_balance = 0.0;
static int g_boids_vel_bal_mode = 0; // 0=Active(m>0), 1=Moving(|v|>0)
static bool g_boids_zero_mean = false;
static double g_line_blend_1 = -0.10;
static double g_line_blend_2 = 0.10;
static double g_line_blend_3 = 0.10;
static double g_nonline_blend_1 = 0.0;
static double g_nonline_blend_2 = 0.0;
static double g_nonline_blend_3 = 0.0;
static int g_line_blend_split = 2;
static int g_line_blend_split_2 = 3;
static double g_harmonic_contrast = -0.05;
static double g_harmonic_contrast_len = 0.0;
static int g_harmonic_contrast_len_mode = 0; // 0=Linear(sector), 1=Linear(sym), 2=Power(sector), 3=Power(sym)
static double g_harmonic_star_weld = 0.20;
static double g_harmonic_laplace = 0.15;
static double g_harmonic_laplace_inner = 0.0;
static int g_harmonic_laplace_mask = 5; // bitmask: 1=along contour, 4=free nodes, 8=contrast sectors
static int g_harmonic_laplace_weight = 0; // 0=Mean Value, 1=Cotangent, 2=Beltrami 5D, 3=Area
static int g_harmonic_weight_mode = 0; // 0=Angle, 1=Area
static int g_harmonic_contrast_mode = 0; // 0=Sector, 1=cos(Δφ), 2=cos(Δφ/2)
static Col::ColorSpace g_color_space = Col::OklabSphere;
static double g_sphere_walk = 1.0;
static uint32_t g_sphere_seed = 0;
static bool g_torus_color_uniform = true;
static double g_torus_color_std = 0.2;
static bool g_torus_refract = false;

static void apply_complex_params(Complex* c) {
    if (!c) return;
    c->color_dist_th = g_color_dist_th;
    c->merge_cos_thresh = g_merge_cos_thresh;
    c->merge_color_dist_th = g_merge_color_dist_th;
    c->ev_quant_scale = g_ev_quant_scale;
    c->color_z_q = g_color_z_q;
    c->refract_q = g_refract_q;
    c->line_normal = g_line_normal;
    c->norm_split = g_norm_split;
    c->refract_cos_thresh = g_refract_cos_thresh;
    c->min_edge_q = g_min_edge_q;
    c->mix_q = g_mix_q;
    c->mix_guard = g_mix_guard;
    c->automata_ngh = g_automata_ngh;
    c->automata_ngh2 = g_automata_ngh2;
    c->automata_bfs_exact_m = g_automata_bfs_exact_m;
    c->automata_v3_1 = g_automata_v3_1;
    c->automata_v3_2 = g_automata_v3_2;
    c->automata_v3_3 = g_automata_v3_3;
    c->automata_v0_scale = g_automata_v0_scale;
    c->automata_damp = g_automata_damp;
    c->automata_radial_push = g_automata_radial_push;
    c->automata_radial_field = g_automata_radial_field;
    c->automata_radial_mode = g_automata_radial_mode;
    c->automata_radial_falloff = g_automata_radial_falloff;
    c->automata_drift_x = g_automata_drift_x;
    c->automata_drift_y = g_automata_drift_y;
    c->recompute_resolution();
    c->automata_scale = g_rule_scale;
    c->diffuse_rate = g_diffuse_rate;
    c->norm_smooth = g_norm_smooth;
    c->reverse_flow = g_reverse_flow;
    c->do_refracture = g_do_refracture;
    c->do_decimate = g_do_decimate;
    c->fast_automata = g_fast_automata;
    c->delaunay_mode = g_delaunay_mode;
    c->do_sederberg = g_do_sederberg;
    c->do_color_mix = g_do_color_mix;
    c->do_harmonic_color = g_do_harmonic_color;
    c->mix_intensity = brush.mix_intensity;
    c->mix_contour = brush.mix_contour;
    c->smooth_scale = brush.smooth_scale;
    c->line_blend_1 = g_line_blend_1;
    c->line_blend_2 = g_line_blend_2;
    c->line_blend_3 = g_line_blend_3;
    c->nonline_blend_1 = g_nonline_blend_1;
    c->nonline_blend_2 = g_nonline_blend_2;
    c->nonline_blend_3 = g_nonline_blend_3;
    c->line_blend_split = g_line_blend_split;
    c->line_blend_split_2 = g_line_blend_split_2;
    c->harmonic_contrast = g_harmonic_contrast;
    c->harmonic_contrast_len = g_harmonic_contrast_len;
    c->harmonic_contrast_len_mode = g_harmonic_contrast_len_mode;
    c->harmonic_star_weld = g_harmonic_star_weld;
    c->harmonic_laplace = g_harmonic_laplace;
    c->harmonic_laplace_inner = g_harmonic_laplace_inner;
    c->harmonic_laplace_mask = g_harmonic_laplace_mask;
    c->harmonic_laplace_weight = g_harmonic_laplace_weight;
    c->harmonic_weight_mode = g_harmonic_weight_mode;
    c->harmonic_contrast_mode = g_harmonic_contrast_mode;
    c->sphere_walk = {g_sphere_walk, g_sphere_seed};
    Col::active_space = g_color_space;
    c->tip_mode = (Complex::TipMode)g_tip_mode;
    c->automata_line_pred = g_automata_line_pred;
    c->boids_mode = g_boids_mode;
    c->boids_m = g_boids_m;
    c->boids_speed = g_boids_speed;
    c->boids_align = g_boids_align;
    c->boids_cohesion = g_boids_cohesion;
    c->boids_separation = g_boids_separation;
    c->boids_sep_r = g_boids_sep_r;
    c->boids_nbr_mode = g_boids_nbr_mode;
    c->boids_tie_mode = g_boids_tie_mode;
    c->boids_bfs = g_boids_bfs;
    c->boids_bfs_weight = g_boids_bfs_weight;
    c->boids_bfs_vel = g_boids_bfs_vel;
    c->boids_vel_balance = g_boids_vel_balance;
    c->boids_vel_bal_mode = g_boids_vel_bal_mode;
    c->boids_zero_mean = g_boids_zero_mean;
}

static void init_minimal_canvas() {
    if (com) delete com;
    com = new Complex(true);
    apply_complex_params(com);
    selecttool.reset();
    com->color_to_line();
    request_redraw();
}

static void init_default_canvas() {
    if (com) delete com;
    com = new Complex(true);
    apply_complex_params(com);
    selecttool.reset();

    std::vector<Tri*> tris;
    for (auto t : com->ts) tris.push_back(t);

    if (!tris.empty()) {
        com->split_edge(&tris[0]->b, 0.5);
        std::vector<Tri*> ts;
        for (auto t : com->ts) ts.push_back(t);
        if (ts.size() >= 4) {
            ts[0]->set_color(Col(0.01, 0.01, 0.01));
            ts[3]->set_color(Col(0.01, 0.01, 0.01));
            ts[2]->set_color(Col(0.99, 0.99, 0.99));
            ts[1]->set_color(Col(0.99, 0.99, 0.99));
            com->cola = ts[0]->color;
            com->colb = ts[1]->color;
        }
        com->color_to_line();
        com->refract_to_saturation();
        com->delaunify();
        com->color_to_line();
    }
    com->purge();
    com->color_to_line();
    request_redraw();
}

static void rebuild_selectables() {
    selectable.clear();
    selectable[void_selection.id] = &void_selection;
    for (auto t0 : com->ts) {
        Tri const& t = *t0;
        selectable[t.id] = &t;
        selectable[t.na().id] = &t.na();
        selectable[t.nb().id] = &t.nb();
        selectable[t.nc().id] = &t.nc();
    }
}

extern "C" {

EMSCRIPTEN_KEEPALIVE
void femton_init() {
    srand(0);
    Root::init_mpzs();
    if (!view) view = new Camera();
    view->reset();
    view->zrotzoom = Vec2(1.0, 0.0);

    brush_color = Col::White;
    brush.set_actions(Brush::Mix | Brush::Smooth | Brush::Timer);
    brush.blend_dist_th = 0.0;
    g_tool_id = 0;
    mousetool = &brush;

    init_minimal_canvas();
    com->move_mode = Complex::Consec;
}

EMSCRIPTEN_KEEPALIVE
void femton_new_canvas() {
    Complex::Move prev_mode = com ? com->move_mode : Complex::Consec;
    init_default_canvas();
    com->move_mode = prev_mode;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_screen_size(int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    scr_sz = Size(w, h);
    init_scr_sz = Size(w, h);
}

EMSCRIPTEN_KEEPALIVE
void femton_reset_view() {
    if (view) {
        view->reset();
        view->zrotzoom = Vec2(1.0, 0.0);
    }
    request_redraw();
}

EMSCRIPTEN_KEEPALIVE
void femton_get_camera(float* out6) {
    out6[0] = (float)view->pos.x;
    out6[1] = (float)view->pos.y;
    out6[2] = (float)view->rotz();
    out6[3] = (float)view->zoom();
    out6[4] = (float)com->canvas().x;
    out6[5] = (float)com->canvas().y;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_move_mode(int mode) {
    if (!com) return;
    switch (mode) {
        case 0: com->move_mode = Complex::Concur; break;
        case 2: com->move_mode = Complex::Consec; break;
        default: com->move_mode = Complex::Concur; break;
    }
    com->total_delaunay_flips = 0;
    com->total_collinear_flips = 0;
    com->last_delaunay_flips = 0;
    com->last_collinear_flips = 0;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_move_mode() {
    return com ? (int)com->move_mode : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_get_flip_stats(int* out4) {
    if (!com) {
        out4[0] = out4[1] = out4[2] = out4[3] = 0;
        return;
    }
    out4[0] = com->last_delaunay_flips;
    out4[1] = com->last_collinear_flips;
    out4[2] = com->total_delaunay_flips;
    out4[3] = com->total_collinear_flips;
}

EMSCRIPTEN_KEEPALIVE
void femton_verify_mesh(int* out3) {
    int bad_area = 0;
    int noncontour_del_viol = 0;
    int all_del_viol = 0;
    if (com) {
        com->color_to_line();
        for (auto t : com->ts) {
            if (t->area() <= 0) ++bad_area;
            if (com->torus_mode) {
                if ((int)t->a.sx + (int)t->b.sx + (int)t->c.sx != 0 ||
                    (int)t->a.sy + (int)t->b.sy + (int)t->c.sy != 0) {
                    ++bad_area;
                }
            }
            for (auto e : *t) {
                if (!e->j || epadding(e) || jpadding(e)) continue;
                if (com->torus_mode) {
                    if (e->j->sx != -e->sx || e->j->sy != -e->sy || e->n == e->nxt->n) {
                        ++bad_area;
                    }
                }
                if (!e->first_half()) continue;
                // Test InCircle using exact integer predicate in lifted local sheet
                Vec2i a(e->n->cp), b(com->lifted_nxt_cp(e)), c(com->lifted_prv_cp(e)), d(com->lifted_nxt_cp(e->j->nxt));
                Vec2i u = a - d, v = b - d, w = c - d;
                __int128 uu = (__int128)u.x * u.x + (__int128)u.y * u.y;
                __int128 vv = (__int128)v.x * v.x + (__int128)v.y * v.y;
                __int128 ww = (__int128)w.x * w.x + (__int128)w.y * w.y;
                __int128 vw = (__int128)v.x * w.y - (__int128)v.y * w.x;
                __int128 uw = (__int128)u.x * w.y - (__int128)u.y * w.x;
                __int128 uv = (__int128)u.x * v.y - (__int128)u.y * v.x;
                __int128 det = uu * vw - vv * uw + ww * uv;
                if (det > 0) {
                    ++all_del_viol;
                    if (!e->quasi_line()) ++noncontour_del_viol;
                }
            }
        }
        if (com->torus_mode) {
            for (auto n : com->ns) {
                if (n->cp.x < -com->canvas().x || n->cp.x >= com->canvas().x ||
                    n->cp.y < -com->canvas().y || n->cp.y >= com->canvas().y) {
                    ++bad_area;
                }
            }
        }
    }
    out3[0] = bad_area;
    out3[1] = noncontour_del_viol;
    out3[2] = all_del_viol;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_tool(int tool_id) {
    g_tool_id = tool_id;
    switch (tool_id) {
        case 0: set_tool(&brush); break;
        case 1: set_tool(&selecttool); break;
        case 2: set_tool(&cameratool); break;
        case 3: set_tool(&colorpicker); break;
        default: set_tool(&brush); g_tool_id = 0; break;
    }
}

EMSCRIPTEN_KEEPALIVE
int femton_get_tool() {
    return g_tool_id;
}

EMSCRIPTEN_KEEPALIVE
void femton_toggle_brush_action(int bit) {
    brush.toggle((Brush::Actions)bit);
}

EMSCRIPTEN_KEEPALIVE
int femton_get_brush_actions() {
    return (int)brush.get_actions();
}

EMSCRIPTEN_KEEPALIVE
void femton_set_blend_dist_th(double v) {
    brush.blend_dist_th = v;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_mix_intensity(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    brush.mix_intensity = v;
    if (com) com->mix_intensity = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_mix_intensity() {
    return brush.mix_intensity;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_mix_contour(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    brush.mix_contour = v;
    if (com) com->mix_contour = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_mix_contour() {
    return brush.mix_contour;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_smooth_scale(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 1.0) v = 1.0;
    brush.smooth_scale = v;
    if (com) com->smooth_scale = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_smooth_scale() {
    return brush.smooth_scale;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_rule_scale(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 2.0) v = 2.0;
    g_rule_scale = v;
    brush.rule_scale = v;
    if (com) com->automata_scale = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_rule_scale() {
    return brush.rule_scale;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_diffuse_rate(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 1.0) v = 1.0;
    g_diffuse_rate = v;
    if (com) com->diffuse_rate = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_diffuse_rate() {
    return com ? com->diffuse_rate : g_diffuse_rate;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_norm_smooth(int enabled) {
    g_norm_smooth = (enabled != 0);
    if (com) com->norm_smooth = g_norm_smooth;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_norm_smooth() {
    return (com ? com->norm_smooth : g_norm_smooth) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_reverse_flow(int enabled) {
    g_reverse_flow = (enabled != 0);
    if (com) com->reverse_flow = g_reverse_flow;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_reverse_flow() {
    return (com ? com->reverse_flow : g_reverse_flow) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_cursor_radius() {
    return mousetool ? mousetool->radius : 0.15;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_cursor_radius(double r) {
    if (r < 0.005) r = 0.005;
    if (r > 1.0) r = 1.0;
    brush.radius = r;
    if (mousetool == &brush) mousetool->radius = r;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_brush_radius() {
    return brush.radius;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_brush_radius_q() {
    if (!com || !view || com->ev_quant <= 1e-12) return 0.0;
    return view->brush_can_r(brush.radius) / com->ev_quant;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_brush_strength(double gamma) {
    if (gamma < 0.0) gamma = 0.0;
    if (gamma > 10.0) gamma = 10.0;
    brush.strength_gamma = gamma;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_brush_strength() {
    return brush.strength_gamma;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_brush_color(float r, float g, float b, float a) {
    brush_color = Col(r, g, b, a);
}

EMSCRIPTEN_KEEPALIVE
void femton_random_brush_color() {
    brush_color = Col::random();
}

EMSCRIPTEN_KEEPALIVE
void femton_get_brush_color(float* out4) {
    out4[0] = (float)brush_color.r;
    out4[1] = (float)brush_color.g;
    out4[2] = (float)brush_color.b;
    out4[3] = (float)brush_color.a;
}

EMSCRIPTEN_KEEPALIVE
int femton_needs_blend_buffer() {
    if (mousetool != &brush) return 0;
    if (!Tool::left && !Tool::right) return 0;
    return (brush.get_actions() & Brush::Blend) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
uint8_t* femton_alloc_blend_buffer(int w, int h) {
    g_blend_w = w;
    g_blend_h = h;
    size_t sz = (size_t)w * (size_t)h * 4;
    if (g_blend_rgba.size() != sz) {
        g_blend_rgba.resize(sz);
    }
    return g_blend_rgba.data();
}

EMSCRIPTEN_KEEPALIVE
void femton_set_pick_color(float r, float g, float b, float a) {
    g_pick_color = Col(r, g, b, a);
}

EMSCRIPTEN_KEEPALIVE
void femton_pointer_move(double x, double y, double dx, double dy) {
    cursor = Vec2(x, y);
    if (mousetool) {
        mousetool->motion(Vec2(dx, dy));
    }
}

EMSCRIPTEN_KEEPALIVE
void femton_pointer_down(int button, double x, double y, uint32_t picked_id, double coord_u, double coord_v) {
    cursor = Vec2(x, y);
    g_pick_id = picked_id;
    g_pick_coord = Vec2(coord_u, coord_v);
    if (!mousetool) return;
    if (button == 0) {
        Tool::left = true;
        mousetool->left_down(cursor);
    } else if (button == 2) {
        Tool::right = true;
        mousetool->right_down(cursor);
    }
}

EMSCRIPTEN_KEEPALIVE
void femton_pointer_up(int button, double x, double y) {
    cursor = Vec2(x, y);
    if (!mousetool) return;
    if (button == 0) {
        Tool::left = false;
        mousetool->left_up(cursor);
    } else if (button == 2) {
        Tool::right = false;
        mousetool->right_up(cursor);
    }
}

EMSCRIPTEN_KEEPALIVE
void femton_wheel(double delta) {
    if (mousetool) {
        mousetool->wheel_rot(delta);
    }
}

EMSCRIPTEN_KEEPALIVE
void femton_timer_tick() {
    if (mousetool) {
        mousetool->timer_update();
    }
}

EMSCRIPTEN_KEEPALIVE
void femton_set_view_tiling(int tile_torus, int tile_n, int tile_rhombus) {
    if (!view) return;
    view->tile_torus = (tile_torus != 0);
    view->tile_n = (tile_n < 1) ? 1 : (tile_n > 16 ? 16 : tile_n);
    view->tile_rhombus = (tile_rhombus != 0);
}

EMSCRIPTEN_KEEPALIVE
void femton_get_cursor_uni(float* out2) {
    Vec2 u = view->scr_uni_p(cursor);
    out2[0] = (float)u.x;
    out2[1] = (float)u.y;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_mouse_buttons() {
    return (Tool::left ? 1 : 0) | (Tool::right ? 2 : 0);
}

EMSCRIPTEN_KEEPALIVE
int femton_get_selected_id() {
    return selecttool.id();
}

EMSCRIPTEN_KEEPALIVE
void femton_delaunify(int constrained) {
    if (!com) return;
    com->color_to_line();
    com->delaunify(constrained != 0);
    com->color_to_line();
    request_redraw();
}

EMSCRIPTEN_KEEPALIVE
void femton_randomize() {
    if (!com) return;
    com->randomize();
    com->color_to_line();
    request_redraw();
}

EMSCRIPTEN_KEEPALIVE
void femton_automata() {
    if (!com) return;
    com->automata();
    request_redraw();
}

// Same step as femton_automata, with nine doubles in AutomataProfile::Phase order.
EMSCRIPTEN_KEEPALIVE
void femton_profile_automata(double* out9) {
    if (!com) return;
    com->automata(out9);
    request_redraw();
}

EMSCRIPTEN_KEEPALIVE
void femton_process() {
    if (!com) return;
    com->color_to_line();
    if (com->do_color_mix) {
        if (!com->boids_mode) {
            com->apply_line_color_rule();
            com->color_to_line();
        }
        if (com->do_harmonic_color) {
            com->apply_harmonic_star_color_rule();
            com->color_to_line();
        }
    }
    com->process();
    if (com->do_sederberg) {
        com->lawson_simple(false);
    }
    com->waste();
    com->color_to_line();
    request_redraw();
}

EMSCRIPTEN_KEEPALIVE
int femton_sederberg(int converged) {
    if (!com) return 0;
    com->color_to_line();
    com->last_delaunay_flips = 0;
    int flips = converged ? com->lawson(false) : com->lawson_simple(false);
    com->color_to_line();
    request_redraw();
    return flips;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_process_flags(int refracture, int decimate, int sederberg, int color_mix) {
    g_do_refracture = (refracture != 0);
    g_do_decimate = (decimate != 0);
    g_do_sederberg = (sederberg != 0);
    g_do_color_mix = (color_mix != 0);
    if (com) {
        com->do_refracture = g_do_refracture;
        com->do_decimate = g_do_decimate;
        com->do_sederberg = g_do_sederberg;
        com->do_color_mix = g_do_color_mix;
    }
}

EMSCRIPTEN_KEEPALIVE
void femton_set_fast_automata(int enabled) {
    g_fast_automata = enabled != 0;
    if (com) com->fast_automata = g_fast_automata;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_delaunay_mode(int mode) {
    if (mode < 0 || mode > 2) mode = 1;
    g_delaunay_mode = mode;
    if (com) com->delaunay_mode = g_delaunay_mode;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_delaunay_mode() {
    return com ? com->delaunay_mode : g_delaunay_mode;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_iteration_count() {
    return com ? com->iteration_count : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_line_blend_2(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    g_line_blend_2 = v;
    if (com) com->line_blend_2 = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_line_blend_2() {
    return com ? com->line_blend_2 : g_line_blend_2;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_line_blend_1(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    g_line_blend_1 = v;
    if (com) com->line_blend_1 = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_line_blend_1() {
    return com ? com->line_blend_1 : g_line_blend_1;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_line_blend_split(int n) {
    if (n < 1) n = 1;
    if (n > 64) n = 64;
    g_line_blend_split = n;
    if (com) com->line_blend_split = n;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_line_blend_split() {
    return com ? com->line_blend_split : g_line_blend_split;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_line_blend_3(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    g_line_blend_3 = v;
    if (com) com->line_blend_3 = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_line_blend_3() {
    return com ? com->line_blend_3 : g_line_blend_3;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_nonline_blend_1(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    g_nonline_blend_1 = v;
    if (com) com->nonline_blend_1 = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_nonline_blend_1() {
    return com ? com->nonline_blend_1 : g_nonline_blend_1;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_nonline_blend_2(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    g_nonline_blend_2 = v;
    if (com) com->nonline_blend_2 = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_nonline_blend_2() {
    return com ? com->nonline_blend_2 : g_nonline_blend_2;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_nonline_blend_3(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    g_nonline_blend_3 = v;
    if (com) com->nonline_blend_3 = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_nonline_blend_3() {
    return com ? com->nonline_blend_3 : g_nonline_blend_3;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_contrast(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    g_harmonic_contrast = v;
    if (com) com->harmonic_contrast = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_harmonic_contrast() {
    return com ? com->harmonic_contrast : g_harmonic_contrast;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_star_weld(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 1.0) v = 1.0;
    g_harmonic_star_weld = v;
    if (com) com->harmonic_star_weld = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_harmonic_star_weld() {
    return com ? com->harmonic_star_weld : g_harmonic_star_weld;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_laplace(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 1.0) v = 1.0;
    g_harmonic_laplace = v;
    if (com) com->harmonic_laplace = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_harmonic_laplace() {
    return com ? com->harmonic_laplace : g_harmonic_laplace;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_laplace_inner(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 1.0) v = 1.0;
    g_harmonic_laplace_inner = v;
    if (com) com->harmonic_laplace_inner = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_harmonic_laplace_inner() {
    return com ? com->harmonic_laplace_inner : g_harmonic_laplace_inner;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_laplace_mask(int mask) {
    int m = mask & 15;
    g_harmonic_laplace_mask = m;
    if (com) com->harmonic_laplace_mask = m;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_harmonic_laplace_mask() {
    return com ? (com->harmonic_laplace_mask & 15) : g_harmonic_laplace_mask;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_laplace_weight(int mode) {
    int m = (mode < 0) ? 0 : (mode > 3 ? 3 : mode);
    g_harmonic_laplace_weight = m;
    if (com) com->harmonic_laplace_weight = m;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_harmonic_laplace_weight() {
    return com ? com->harmonic_laplace_weight : g_harmonic_laplace_weight;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_weight_mode(int mode) {
    int m = (mode == 1) ? 1 : 0;
    g_harmonic_weight_mode = m;
    if (com) com->harmonic_weight_mode = m;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_harmonic_weight_mode() {
    return com ? com->harmonic_weight_mode : g_harmonic_weight_mode;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_contrast_mode(int mode) {
    int m = (mode < 0) ? 0 : (mode > 2 ? 2 : mode);
    g_harmonic_contrast_mode = m;
    if (com) com->harmonic_contrast_mode = m;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_harmonic_contrast_mode() {
    return com ? com->harmonic_contrast_mode : g_harmonic_contrast_mode;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_contrast_len(double v) {
    if (v < -10.0) v = -10.0;
    if (v > 10.0) v = 10.0;
    g_harmonic_contrast_len = v;
    if (com) com->harmonic_contrast_len = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_harmonic_contrast_len() {
    return com ? com->harmonic_contrast_len : g_harmonic_contrast_len;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_contrast_len_mode(int mode) {
    int m = (mode < 0) ? 0 : (mode > 3 ? 3 : mode);
    g_harmonic_contrast_len_mode = m;
    if (com) com->harmonic_contrast_len_mode = m;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_harmonic_contrast_len_mode() {
    return com ? com->harmonic_contrast_len_mode : g_harmonic_contrast_len_mode;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_harmonic_color(int enabled) {
    g_do_harmonic_color = (enabled != 0);
    if (com) com->do_harmonic_color = g_do_harmonic_color;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_harmonic_color() {
    return (com ? com->do_harmonic_color : g_do_harmonic_color) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_line_blend_split_2(int n) {
    if (n < 1) n = 1;
    if (n > 64) n = 64;
    g_line_blend_split_2 = n;
    if (com) com->line_blend_split_2 = n;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_line_blend_split_2() {
    return com ? com->line_blend_split_2 : g_line_blend_split_2;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_color_space(int space) {
    g_color_space = (space >= Col::CieLab && space <= Col::CieLabSphereRel)
        ? static_cast<Col::ColorSpace>(space) : Col::CieLab;
    Col::active_space = g_color_space;
    if (com) {
        com->color_to_line();
        request_redraw();
    }
}

EMSCRIPTEN_KEEPALIVE
int femton_get_color_space() {
    return Col::active_space;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_sphere_seed(uint32_t seed) {
    if (seed == g_sphere_seed) return;
    g_sphere_seed = seed;
    if (com) com->sphere_walk.state = seed;
}

EMSCRIPTEN_KEEPALIVE
uint32_t femton_get_sphere_seed() {
    return g_sphere_seed;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_color_metric(int metric) {
    Col::color_metric = (metric >= Col::FollowMix && metric <= Col::LabSphereMetric)
        ? static_cast<Col::ColorMetric>(metric) : Col::FollowMix;
    if (com) {
        com->color_to_line();
        request_redraw();
    }
}

EMSCRIPTEN_KEEPALIVE
int femton_get_color_metric() {
    return Col::color_metric;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_sphere_walk(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 10.0) v = 10.0;
    g_sphere_walk = v;
    if (com) com->sphere_walk.sigma = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_sphere_walk() {
    return com ? com->sphere_walk.sigma : g_sphere_walk;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_contour_count() {
    return com ? (int)com->cntrs.size() : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_tip_mode(int mode) {
    if (mode < 0 || mode > 3) mode = 0;
    g_tip_mode = mode;
    if (com) com->tip_mode = (Complex::TipMode)mode;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_tip_mode() {
    return com ? (int)com->tip_mode : g_tip_mode;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_line_pred(int pred) {
    if (pred < 0 || pred > 2) pred = 0;
    g_automata_line_pred = pred;
    if (com) com->automata_line_pred = pred;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_automata_line_pred() {
    return com ? com->automata_line_pred : g_automata_line_pred;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_mode(int enabled) {
    g_boids_mode = (enabled != 0);
    if (com) com->boids_mode = g_boids_mode;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_boids_mode() {
    return (com ? com->boids_mode : g_boids_mode) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_m(int m) {
    if (m < 1) m = 1;
    if (m > 64) m = 64;
    g_boids_m = m;
    if (com) com->boids_m = m;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_boids_m() {
    return com ? com->boids_m : g_boids_m;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_speed(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 30.0) v = 30.0;
    g_boids_speed = v;
    if (com) com->boids_speed = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_boids_speed() {
    return com ? com->boids_speed : g_boids_speed;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_align(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 5.0) v = 5.0;
    g_boids_align = v;
    if (com) com->boids_align = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_boids_align() {
    return com ? com->boids_align : g_boids_align;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_cohesion(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 5.0) v = 5.0;
    g_boids_cohesion = v;
    if (com) com->boids_cohesion = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_boids_cohesion() {
    return com ? com->boids_cohesion : g_boids_cohesion;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_separation(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 5.0) v = 5.0;
    g_boids_separation = v;
    if (com) com->boids_separation = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_boids_separation() {
    return com ? com->boids_separation : g_boids_separation;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_sep_r(double v) {
    if (v < 0.05) v = 0.05;
    if (v > 3.0) v = 3.0;
    g_boids_sep_r = v;
    if (com) com->boids_sep_r = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_boids_sep_r() {
    return com ? com->boids_sep_r : g_boids_sep_r;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_nbr_mode(int mode) {
    if (mode < 0 || mode > 2) mode = 0;
    g_boids_nbr_mode = mode;
    if (com) com->boids_nbr_mode = g_boids_nbr_mode;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_boids_nbr_mode() {
    return com ? com->boids_nbr_mode : g_boids_nbr_mode;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_tie_mode(int mode) {
    if (mode < 0 || mode > 2) mode = 0;
    g_boids_tie_mode = mode;
    if (com) com->boids_tie_mode = g_boids_tie_mode;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_boids_tie_mode() {
    return com ? com->boids_tie_mode : g_boids_tie_mode;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_bfs(int enabled) {
    g_boids_bfs = (enabled != 0);
    if (com) com->boids_bfs = g_boids_bfs;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_boids_bfs() {
    return (com ? com->boids_bfs : g_boids_bfs) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_bfs_weight(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 10.0) v = 10.0;
    g_boids_bfs_weight = v;
    if (com) com->boids_bfs_weight = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_boids_bfs_weight() {
    return com ? com->boids_bfs_weight : g_boids_bfs_weight;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_bfs_vel(int enabled) {
    g_boids_bfs_vel = (enabled != 0);
    if (com) com->boids_bfs_vel = g_boids_bfs_vel;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_boids_bfs_vel() {
    return (com ? com->boids_bfs_vel : g_boids_bfs_vel) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_vel_balance(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 1.0) v = 1.0;
    g_boids_vel_balance = v;
    if (com) com->boids_vel_balance = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_boids_vel_balance() {
    return com ? com->boids_vel_balance : g_boids_vel_balance;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_vel_bal_mode(int mode) {
    int m = (mode == 1) ? 1 : 0;
    g_boids_vel_bal_mode = m;
    if (com) com->boids_vel_bal_mode = m;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_boids_vel_bal_mode() {
    return com ? com->boids_vel_bal_mode : g_boids_vel_bal_mode;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_boids_zero_mean(int enabled) {
    g_boids_zero_mean = (enabled != 0);
    if (com) com->boids_zero_mean = g_boids_zero_mean;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_boids_zero_mean() {
    return (com ? com->boids_zero_mean : g_boids_zero_mean) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_purge() {
    if (!com) return;
    com->color_to_line();
    com->purge();
    com->waste();
    com->color_to_line();
    request_redraw();
}

EMSCRIPTEN_KEEPALIVE
void femton_set_merge_cos_thresh(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    g_merge_cos_thresh = v;
    if (com) com->merge_cos_thresh = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_merge_cos_thresh() {
    return com ? com->merge_cos_thresh : g_merge_cos_thresh;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_merge_color_dist_th(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 260.0) v = 260.0;
    g_merge_color_dist_th = v;
    if (com) com->merge_color_dist_th = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_merge_color_dist_th() {
    return com ? com->merge_color_dist_th : g_merge_color_dist_th;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_color_dist_th(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 260.0) v = 260.0;
    g_color_dist_th = v;
    if (com) {
        com->color_dist_th = v;
        com->color_to_line();
        request_redraw();
    }
}

EMSCRIPTEN_KEEPALIVE
double femton_get_color_dist_th() {
    return com ? com->color_dist_th : g_color_dist_th;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_ev_quant_scale(double v) {
    if (v < 0.05) v = 0.05;
    if (v > 20.0) v = 20.0;
    g_ev_quant_scale = v;
    if (com) {
        com->ev_quant_scale = v;
        com->recompute_resolution();
    }
}

EMSCRIPTEN_KEEPALIVE
double femton_get_ev_quant_scale() {
    return com ? com->ev_quant_scale : g_ev_quant_scale;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_color_z_scale(double v) {
    if (v < 0.01) v = 0.01;
    if (v > 500.0) v = 500.0;
    g_color_z_q = v;
    if (com) {
        com->color_z_q = v;
        if (com->line_normal) {
            com->color_to_line();
            request_redraw();
        }
    }
}

EMSCRIPTEN_KEEPALIVE
double femton_get_color_z_scale() {
    return com ? com->color_z_q : g_color_z_q;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_refract_len(double v) {
    if (v < 0.2) v = 0.2;
    if (v > 200.0) v = 200.0;
    g_refract_q = v;
    if (com) {
        com->refract_q = v;
        com->recompute_resolution();
    }
}

EMSCRIPTEN_KEEPALIVE
double femton_get_refract_len() {
    return com ? com->refract_q : g_refract_q;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_line_normal(int enabled) {
    g_line_normal = (enabled != 0);
    if (com) {
        com->line_normal = g_line_normal;
        com->color_to_line();
        request_redraw();
    }
}

EMSCRIPTEN_KEEPALIVE
int femton_get_line_normal() {
    return (com ? com->line_normal : g_line_normal) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_norm_split(int enabled) {
    g_norm_split = (enabled != 0);
    if (com) {
        com->norm_split = g_norm_split;
    }
}

EMSCRIPTEN_KEEPALIVE
int femton_get_norm_split() {
    return (com ? com->norm_split : g_norm_split) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_refract_cos_thresh(double v) {
    if (v < -1.0) v = -1.0;
    if (v > 1.0) v = 1.0;
    g_refract_cos_thresh = v;
    if (com) {
        com->refract_cos_thresh = v;
        if (com->line_normal) {
            com->color_to_line();
            request_redraw();
        }
    }
}

EMSCRIPTEN_KEEPALIVE
double femton_get_refract_cos_thresh() {
    return com ? com->refract_cos_thresh : g_refract_cos_thresh;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_min_edge_len(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 100.0) v = 100.0;
    g_min_edge_q = v;
    if (com) {
        com->min_edge_q = v;
        com->recompute_resolution();
    }
}

EMSCRIPTEN_KEEPALIVE
double femton_get_min_edge_len() {
    return com ? com->min_edge_q : g_min_edge_q;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_blend_len(double v) {
    if (v < 0.5) v = 0.5;
    if (v > 300.0) v = 300.0;
    brush.blend_q = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_blend_len() {
    return brush.blend_q;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_mix_len(double v) {
    if (v < 0.5) v = 0.5;
    if (v > 300.0) v = 300.0;
    g_mix_q = v;
    if (com) com->mix_q = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_mix_len() {
    return com ? com->mix_q : g_mix_q;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_mix_guard(int mask) {
    g_mix_guard = mask & 3;
    if (com) com->mix_guard = g_mix_guard;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_mix_guard() {
    return com ? com->mix_guard : g_mix_guard;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_ngh(int v) {
    if (v < 1) v = 1;
    if (v > 64) v = 64;
    g_automata_ngh = v;
    if (com) com->automata_ngh = v;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_automata_ngh() {
    return com ? com->automata_ngh : g_automata_ngh;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_ngh2(int v) {
    if (v < 1) v = 1;
    if (v > 256) v = 256;
    g_automata_ngh2 = v;
    if (com) com->automata_ngh2 = v;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_automata_ngh2() {
    return com ? com->automata_ngh2 : g_automata_ngh2;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_bfs_exact_m(int enabled) {
    bool b = (enabled != 0);
    g_automata_bfs_exact_m = b;
    if (com) com->automata_bfs_exact_m = b;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_automata_bfs_exact_m() {
    return (com ? com->automata_bfs_exact_m : g_automata_bfs_exact_m) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_v3_1(double v) {
    if (v < -20.0) v = -20.0;
    if (v > 20.0) v = 20.0;
    g_automata_v3_1 = v;
    if (com) com->automata_v3_1 = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_automata_v3_1() {
    return com ? com->automata_v3_1 : g_automata_v3_1;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_v3_2(double v) {
    if (v < -20.0) v = -20.0;
    if (v > 20.0) v = 20.0;
    g_automata_v3_2 = v;
    if (com) com->automata_v3_2 = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_automata_v3_2() {
    return com ? com->automata_v3_2 : g_automata_v3_2;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_v3_3(double v) {
    if (v < -20.0) v = -20.0;
    if (v > 20.0) v = 20.0;
    g_automata_v3_3 = v;
    if (com) com->automata_v3_3 = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_automata_v3_3() {
    return com ? com->automata_v3_3 : g_automata_v3_3;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_v0_scale(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 10.0) v = 10.0;
    g_automata_v0_scale = v;
    if (com) com->automata_v0_scale = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_automata_v0_scale() {
    return com ? com->automata_v0_scale : g_automata_v0_scale;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_damp(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 5.0) v = 5.0;
    g_automata_damp = v;
    if (com) com->automata_damp = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_automata_damp() {
    return com ? com->automata_damp : g_automata_damp;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_radial_push(double v) {
    if (v < -10.0) v = -10.0;
    if (v > 10.0) v = 10.0;
    g_automata_radial_push = v;
    if (com) com->automata_radial_push = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_automata_radial_push() {
    return com ? com->automata_radial_push : g_automata_radial_push;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_radial_field(int field) {
    if (field < 0 || field > 2) field = 0;
    g_automata_radial_field = field;
    if (com) com->automata_radial_field = field;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_automata_radial_field() {
    return com ? com->automata_radial_field : g_automata_radial_field;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_radial_mode(int mode) {
    if (mode < 0 || mode > 1) mode = 0;
    g_automata_radial_mode = mode;
    if (com) com->automata_radial_mode = mode;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_automata_radial_mode() {
    return com ? com->automata_radial_mode : g_automata_radial_mode;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_radial_falloff(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 40.0) v = 40.0;
    g_automata_radial_falloff = v;
    if (com) com->automata_radial_falloff = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_automata_radial_falloff() {
    return com ? com->automata_radial_falloff : g_automata_radial_falloff;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_drift_x(double v) {
    if (v < -10.0) v = -10.0;
    if (v > 10.0) v = 10.0;
    g_automata_drift_x = v;
    if (com) com->automata_drift_x = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_automata_drift_x() {
    return com ? com->automata_drift_x : g_automata_drift_x;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_automata_drift_y(double v) {
    if (v < -10.0) v = -10.0;
    if (v > 10.0) v = 10.0;
    g_automata_drift_y = v;
    if (com) com->automata_drift_y = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_automata_drift_y() {
    return com ? com->automata_drift_y : g_automata_drift_y;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_color_render_mode(int mode) {
    if (mode < 0 || mode > 2) mode = 0;
    g_color_render_mode = mode;
    request_redraw();
}

EMSCRIPTEN_KEEPALIVE
int femton_get_color_render_mode() {
    return g_color_render_mode;
}

EMSCRIPTEN_KEEPALIVE
void femton_prepare_frame() {
    if (!com) return;
    com->waste();
    com->color_to_line();
    rebuild_selectables();

    g_surface_buf.clear();
    g_edges_buf.clear();
    g_contour_buf.clear();

    double curt = interpolate_move ? com->curt : manual_curt;

    for (auto t0 : com->ts) {
        Tri const& t = *t0;
        Node const& na = t.na();
        Node const& nb = t.nb();
        Node const& nc = t.nc();

        Vec2 pa0 = na.ppcp(curt);
        Vec2 pb0 = nb.ppcp(curt);
        Vec2 pc0 = nc.ppcp(curt);
        if (com->torus_mode) {
            pb0.x += (double)t.a.sx * (double)com->period_x;
            pb0.y += (double)t.a.sy * (double)com->period_y;
            pc0.x -= (double)t.c.sx * (double)com->period_x;
            pc0.y -= (double)t.c.sy * (double)com->period_y;
        }

        Col tca, tcb, tcc, nca, ncb, ncc;
        if (g_color_render_mode == 1) {
            // Half-edge color rendering (Edge::c)
            tca = t.ea().c;
            tcb = t.eb().c;
            tcc = t.ec().c;
            nca = na.entry() ? na.entry()->c : tca;
            ncb = nb.entry() ? nb.entry()->c : tcb;
            ncc = nc.entry() ? nc.entry()->c : tcc;
        } else if (g_color_render_mode == 2) {
            // Flat trigon color rendering (Tri::color)
            tca = tcb = tcc = t.color;
            nca = ncb = ncc = t.color;
        } else {
            // Linearly interpolated node color rendering (Node::color)
            tca = na.color;
            tcb = nb.color;
            tcc = nc.color;
            nca = na.color;
            ncb = nb.color;
            ncc = nc.color;
        }

        Vec2 ga = na.g();
        Vec2 gb = nb.g();
        Vec2 gc = nc.g();

        float ew[3] = { (float)t.ea().w, (float)t.eb().w, (float)t.ec().w };
        float jw[3] = {
            t.ea().j ? (float)t.ea().j->w : 0.0f,
            t.eb().j ? (float)t.eb().j->w : 0.0f,
            t.ec().j ? (float)t.ec().j->w : 0.0f
        };

        auto pack_rgb = [](Col const& c) -> uint32_t {
            uint32_t r = (uint32_t)std::max(0, std::min(255, (int)std::lround(c.r * 255.0)));
            uint32_t g = (uint32_t)std::max(0, std::min(255, (int)std::lround(c.g * 255.0)));
            uint32_t b = (uint32_t)std::max(0, std::min(255, (int)std::lround(c.b * 255.0)));
            return r | (g << 8) | (b << 16);
        };
        auto shared_edge_cols = [&](Edge const* e, uint32_t& out0, uint32_t& out1) {
            Col c0, c1;
            bool has_twin = (e->j && e->j->t && e->j->t->type != Tri::Padding);
            if (g_color_render_mode == 1) {
                if (has_twin) {
                    c0 = (e->c + e->j->nxt->c) * 0.5;
                    c1 = (e->nxt->c + e->j->c) * 0.5;
                } else {
                    c0 = e->c;
                    c1 = e->nxt->c;
                }
            } else if (g_color_render_mode == 2) {
                Col avg = has_twin ? (e->t->color + e->j->t->color) * 0.5 : e->t->color;
                c0 = c1 = avg;
            } else {
                c0 = e->n->color;
                c1 = e->nxt->n->color;
            }
            out0 = pack_rgb(c0);
            out1 = pack_rgb(c1);
        };
        Edge const* tri_edges[3] = { &t.ea(), &t.eb(), &t.ec() };
        for (int ei = 0; ei < 3; ++ei) {
            Edge const* e = tri_edges[ei];
            bool has_twin = (e->j && e->j->t && e->j->t->type != Tri::Padding);
            // Emit each undirected active contour edge exactly once
            if (has_twin && reinterpret_cast<uintptr_t>(e) > reinterpret_cast<uintptr_t>(e->j)) {
                continue;
            }
            float w0 = (float)e->w;
            float w1 = has_twin ? (float)e->j->w : 0.0f;
            if (w0 <= 0.0f && w1 <= 0.0f) continue;

            uint32_t c0 = 0, c1 = 0;
            shared_edge_cols(e, c0, c1);

            Vec2 ep0 = e->n->ppcp(curt);
            Vec2 ep1 = e->nxt->n->ppcp(curt);
            if (com->torus_mode) {
                ep1.x += (double)e->sx * (double)com->period_x;
                ep1.y += (double)e->sy * (double)com->period_y;
            }

            float a0 = (w0 > 0.0f) ? 1.0f : 0.0f;
            float a1 = (w1 > 0.0f) ? 1.0f : 0.0f;
            auto emit_seg = [&](Vec2 const& a, Vec2 const& b) {
                ContourSegment cs;
                cs.p0[0] = (float)a.x; cs.p0[1] = (float)a.y;
                cs.p1[0] = (float)b.x; cs.p1[1] = (float)b.y;
                cs.a0 = a0;
                cs.a1 = a1;
                cs.c0 = c0;
                cs.c1 = c1;
                cs.id = t.id;
                g_contour_buf.push_back(cs);
            };

            if (!com->torus_mode) {
                emit_seg(ep0, ep1);
            } else {
                double cx = (double)com->canvas().x;
                double cy = (double)com->canvas().y;
                double W = (double)com->period_x;
                double H = (double)com->period_y;
                // Include a seam margin so thick round capsules near the torus border wrap seamlessly
                double margin = 0.06 * std::max(W, H);
                double minX = std::min(ep0.x, ep1.x);
                double maxX = std::max(ep0.x, ep1.x);
                double minY = std::min(ep0.y, ep1.y);
                double maxY = std::max(ep0.y, ep1.y);
                for (int ox = -1; ox <= 1; ++ox) {
                    double sx = ox * W;
                    if (maxX + sx < -cx - margin || minX + sx > cx + margin) continue;
                    for (int oy = -1; oy <= 1; ++oy) {
                        double sy = oy * H;
                        if (maxY + sy < -cy - margin || minY + sy > cy + margin) continue;
                        Vec2 off(sx, sy);
                        emit_seg(ep0 + off, ep1 + off);
                    }
                }
            }
        }

        auto emit_tri = [&](Vec2 const& pa, Vec2 const& pb, Vec2 const& pc) {
            auto push_sv = [&](uint32_t nid, Vec2 const& p, Col const& nccol, Col const& edgecol, double w, double ctrst, uint32_t lbl, Vec2 const& g) {
                SurfaceVertex sv;
                sv.tri_id = t.id;
                sv.node_id = nid;
                sv.pos[0] = (float)p.x; sv.pos[1] = (float)p.y; sv.pos[2] = 0.0f;
                sv.nc[0] = (float)nccol.r; sv.nc[1] = (float)nccol.g; sv.nc[2] = (float)nccol.b; sv.nc[3] = (float)nccol.a;
                sv.weight = (float)w;
                sv.contrast = (float)ctrst;
                sv.label = lbl;
                sv.tc[0] = (float)edgecol.r; sv.tc[1] = (float)edgecol.g; sv.tc[2] = (float)edgecol.b; sv.tc[3] = (float)edgecol.a;
                sv.g[0] = (float)g.x; sv.g[1] = (float)g.y;
                g_surface_buf.push_back(sv);
            };

            push_sv(na.id, pa, nca, tca, na.w(), na.c(), 0, ga);
            push_sv(nb.id, pb, ncb, tcb, nb.w(), nb.c(), 1, gb);
            push_sv(nc.id, pc, ncc, tcc, nc.w(), nc.c(), 2, gc);

            auto push_ev = [&](Vec2 const& p, Col const& col, uint32_t lbl) {
                EdgeVertex ev;
                ev.tri_id = t.id;
                ev.pos[0] = (float)p.x; ev.pos[1] = (float)p.y; ev.pos[2] = 0.0f;
                ev.color[0] = (float)col.r; ev.color[1] = (float)col.g; ev.color[2] = (float)col.b; ev.color[3] = (float)col.a;
                ev.label = lbl;
                ev.v0[0] = (float)pa.x; ev.v0[1] = (float)pa.y; ev.v0[2] = 0.0f;
                ev.v1[0] = (float)pb.x; ev.v1[1] = (float)pb.y; ev.v1[2] = 0.0f;
                ev.v2[0] = (float)pc.x; ev.v2[1] = (float)pc.y; ev.v2[2] = 0.0f;
                ev.ew[0] = ew[0]; ev.ew[1] = ew[1]; ev.ew[2] = ew[2];
                ev.nw[0] = jw[0]; ev.nw[1] = jw[1]; ev.nw[2] = jw[2];
                g_edges_buf.push_back(ev);
            };

            push_ev(pa, Col::Red, 0);
            push_ev(pb, Col::Green, 1);
            push_ev(pc, Col::Blue, 2);
        };

        if (!com->torus_mode ||
            (t.a.sx == 0 && t.a.sy == 0 && t.b.sx == 0 && t.b.sy == 0 && t.c.sx == 0 && t.c.sy == 0)) {
            emit_tri(pa0, pb0, pc0);
        } else {
            // Wrapping torus triangle: emit one shifted copy for every periodic tile overlapping [-cx, +cx] x [-cy, +cy]
            double cx = (double)com->canvas().x;
            double cy = (double)com->canvas().y;
            double W = (double)com->period_x;
            double H = (double)com->period_y;
            double minX = std::min(pa0.x, std::min(pb0.x, pc0.x));
            double maxX = std::max(pa0.x, std::max(pb0.x, pc0.x));
            double minY = std::min(pa0.y, std::min(pb0.y, pc0.y));
            double maxY = std::max(pa0.y, std::max(pb0.y, pc0.y));
            for (int ox = -1; ox <= 1; ++ox) {
                double sx = ox * W;
                if (maxX + sx < -cx || minX + sx > cx) continue;
                for (int oy = -1; oy <= 1; ++oy) {
                    double sy = oy * H;
                    if (maxY + sy < -cy || minY + sy > cy) continue;
                    Vec2 off(sx, sy);
                    emit_tri(pa0 + off, pb0 + off, pc0 + off);
                }
            }
        }
    }
    mesh_dirty = false;
}

EMSCRIPTEN_KEEPALIVE
const void* femton_get_surface_ptr() {
    return g_surface_buf.empty() ? nullptr : g_surface_buf.data();
}

EMSCRIPTEN_KEEPALIVE
int femton_get_surface_vertex_count() {
    return (int)g_surface_buf.size();
}

EMSCRIPTEN_KEEPALIVE
const void* femton_get_edges_ptr() {
    return g_edges_buf.empty() ? nullptr : g_edges_buf.data();
}

EMSCRIPTEN_KEEPALIVE
int femton_get_edges_vertex_count() {
    return (int)g_edges_buf.size();
}

EMSCRIPTEN_KEEPALIVE
const void* femton_get_contour_seg_ptr() {
    return g_contour_buf.empty() ? nullptr : g_contour_buf.data();
}

EMSCRIPTEN_KEEPALIVE
int femton_get_contour_seg_count() {
    return (int)g_contour_buf.size();
}

EMSCRIPTEN_KEEPALIVE
void femton_get_stats(int* out2) {
    int n_cnt = 0, t_cnt = 0;
    if (com) {
        for (auto n : com->ns) { (void)n; ++n_cnt; }
        for (auto t : com->ts) { (void)t; ++t_cnt; }
    }
    out2[0] = n_cnt;
    out2[1] = t_cnt;
}

EMSCRIPTEN_KEEPALIVE
int femton_is_torus() {
    return (com && com->torus_mode) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
int femton_stitch_to_torus() {
    if (!com) return 0;
    bool ok = com->stitch_to_torus();
    if (ok) {
        selecttool.reset();
        request_redraw();
    }
    return ok ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_torus_color_uniform(int uniform) {
    g_torus_color_uniform = (uniform != 0);
}

EMSCRIPTEN_KEEPALIVE
int femton_get_torus_color_uniform() {
    return g_torus_color_uniform ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_torus_color_std(double v) {
    if (v < 0.0) v = 0.0;
    if (v > 4.0) v = 4.0;
    g_torus_color_std = v;
}

EMSCRIPTEN_KEEPALIVE
double femton_get_torus_color_std() {
    return g_torus_color_std;
}

EMSCRIPTEN_KEEPALIVE
void femton_set_torus_refract(int enabled) {
    g_torus_refract = (enabled != 0);
}

EMSCRIPTEN_KEEPALIVE
int femton_get_torus_refract() {
    return g_torus_refract ? 1 : 0;
}

static void run_idempotent_refract(Complex* c) {
    if (!c) return;
    c->color_to_line();
    for (int round = 0; round < 16; ++round) {
        size_t before_n = c->nodes.size();
        c->refract_to_saturation();
        c->delaunify(true);
        c->color_to_line();
        if (!c->line_normal) break;
        if (round > 0 && c->nodes.size() == before_n) break;
    }
    for (auto t : c->ts) t->sync_color();
    c->color_to_line();
    c->init_boids_velocities();
}

EMSCRIPTEN_KEEPALIVE
int femton_refract_to_saturation() {
    if (!com) return 0;
    run_idempotent_refract(com);
    request_redraw();
    return 1;
}

EMSCRIPTEN_KEEPALIVE
int femton_new_octave_torus(double octaves, int cols) {
    Complex::Move prev_mode = com ? com->move_mode : Complex::Consec;
    const double cstd = g_torus_color_uniform ? -1.0 : g_torus_color_std;
    Complex* new_com = Complex::create_octave_torus(octaves, cols, g_sphere_seed, cstd);
    if (!new_com) return 0;
    delete com;
    com = new_com;
    com->move_mode = prev_mode;
    apply_complex_params(com);
    com->color_to_line();
    selecttool.reset();
    femton_reset_view();
    request_redraw();
    return 1;
}

EMSCRIPTEN_KEEPALIVE
int femton_new_bw_torus(int hourglass) {
    Complex::Move prev_mode = com ? com->move_mode : Complex::Consec;
    Complex* new_com = (hourglass != 0)
        ? Complex::create_bw_hourglass_torus()
        : Complex::create_bw_quad_torus();
    if (!new_com) return 0;
    delete com;
    com = new_com;
    com->move_mode = prev_mode;
    apply_complex_params(com);
    com->color_to_line();
    com->refract_to_saturation();
    com->delaunify();
    com->color_to_line();
    com->purge();
    com->color_to_line();
    selecttool.reset();
    femton_reset_view();
    request_redraw();
    return 1;
}

EMSCRIPTEN_KEEPALIVE
int femton_new_boids_torus(int count) {
    Complex::Move prev_mode = com ? com->move_mode : Complex::Consec;
    Complex* new_com = Complex::create_black_grid_torus(count < 16 ? 1 : 4);
    if (!new_com) return 0;
    delete com;
    com = new_com;
    com->move_mode = prev_mode;
    apply_complex_params(com);
    const double cstd = g_torus_color_uniform ? -1.0 : g_torus_color_std;
    com->populate_boids_random(count, g_sphere_seed, cstd);
    if (g_torus_refract) {
        run_idempotent_refract(com);
    }
    selecttool.reset();
    femton_reset_view();
    request_redraw();
    return 1;
}

EMSCRIPTEN_KEEPALIVE
int femton_new_khalimsky_torus(int count) {
    Complex::Move prev_mode = com ? com->move_mode : Complex::Consec;
    const double cstd = g_torus_color_uniform ? -1.0 : g_torus_color_std;
    Complex* new_com = Complex::create_khalimsky_torus(count, g_sphere_seed, cstd);
    if (!new_com) return 0;
    delete com;
    com = new_com;
    com->move_mode = prev_mode;
    apply_complex_params(com);
    if (g_torus_refract) {
        run_idempotent_refract(com);
    } else {
        com->init_boids_velocities();
    }
    selecttool.reset();
    femton_reset_view();
    request_redraw();
    return 1;
}

EMSCRIPTEN_KEEPALIVE
int femton_load_image(const uint8_t* rgba, int w, int h, int mode) {
    if (!rgba || w < 1 || h < 1) return 0;
    Complex::Move prev_mode = com ? com->move_mode : Complex::Consec;
    Complex* new_com = image_mesh::build_khalimsky_pixel_mesh(rgba, w, h, mode);
    if (!new_com) return 0;
    delete com;
    com = new_com;
    com->move_mode = prev_mode;
    apply_complex_params(com);
    com->color_to_line();
    selecttool.reset();
    femton_reset_view();
    request_redraw();
    return 1;
}

EMSCRIPTEN_KEEPALIVE
int femton_load_qua(const uint8_t* data, int len) {
    if (!data || len <= 0) return 0;
    Complex::Move prev_mode = com ? com->move_mode : Complex::Consec;
    Complex* new_com = State::load_from_memory(data, (size_t)len);
    if (!new_com) return 0;
    delete com;
    com = new_com;
    com->move_mode = prev_mode;
    apply_complex_params(com);
    com->color_to_line();
    selecttool.reset();
    request_redraw();
    return 1;
}

EMSCRIPTEN_KEEPALIVE
int femton_export_qua() {
    if (!com) return 0;
    g_export_buf.clear();
    if (!State::export_to_memory(*com, g_export_buf)) return 0;
    return (int)g_export_buf.size();
}

EMSCRIPTEN_KEEPALIVE
const uint8_t* femton_get_export_ptr() {
    return g_export_buf.empty() ? nullptr : g_export_buf.data();
}

} // extern "C"
