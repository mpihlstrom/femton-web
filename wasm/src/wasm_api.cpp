#include <emscripten/emscripten.h>
#include <vector>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <cstring>

#include "globals.h"
#include "complex/thesis.h"

// Compact 24-byte vertex struct for barycentric linear interpolation (Gouraud shading)
// + wireframe via gl_VertexID % 3 + per-vertex feature measure visualization
struct MeshVertex {
    float x;        // offset 0
    float y;        // offset 4
    float r;        // offset 8
    float g;        // offset 12
    float b;        // offset 16
    float measure;  // offset 20
}; // 24 bytes

static_assert(sizeof(MeshVertex) == 24, "MeshVertex must be 24 bytes");

static std::vector<MeshVertex> g_mesh_buf;
static std::vector<uint8_t> g_orig_rgba;
static int g_img_w = 0;
static int g_img_h = 0;
static bool g_grayscale = false;
static int g_initial_nodes = 0;
static int g_iteration = 0;
static double g_last_cost_before = 0.0;
static double g_last_cost_after = 0.0;
static int g_last_flips = 0;
static int g_last_collapsed = 0;
static double g_max_measure = 1.0;

static void rebuild_from_stored_image() {
    if (g_orig_rgba.empty() || g_img_w < 2 || g_img_h < 2) return;
    Complex::Move prev_mode = com ? com->move_mode : Complex::Consec;
    Complex* next = thesis::build_khalimsky_mesh(g_orig_rgba.data(), g_img_w, g_img_h, g_grayscale);
    if (!next) return;
    delete com;
    com = next;
    com->move_mode = prev_mode;

    g_initial_nodes = 0;
    for (auto n : com->ns) { (void)n; ++g_initial_nodes; }
    g_iteration = 0;
    g_last_cost_before = 0.0;
    g_last_cost_after = 0.0;
    g_last_flips = 0;
    g_last_collapsed = 0;
    g_max_measure = thesis::compute_measures(*com, thesis::Measure_REM, 1.0);
    request_redraw();
}

extern "C" {

EMSCRIPTEN_KEEPALIVE
void femton_init() {
    srand(0);
    Root::init_mpzs();
    if (!view) view = new Camera();
    view->reset();
    view->zrotzoom = Vec2(1.0, 0.0);
    if (!com) {
        com = new Complex(true);
        com->move_mode = Complex::Consec;
    }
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
void femton_pan(double dx_norm, double dy_norm) {
    if (!view || !com) return;
    // dx_norm, dy_norm are in [-2, 2] NDC delta
    double z = std::max(view->zoom(), 0.01);
    view->pos.x += (dx_norm * com->canvas().x) / z;
    view->pos.y += (dy_norm * com->canvas().y) / z;
    request_redraw();
}

EMSCRIPTEN_KEEPALIVE
void femton_zoom_at(double factor, double ndc_x, double ndc_y) {
    if (!view || !com) return;
    double old_z = std::max(view->zoom(), 0.01);
    double new_z = std::max(0.25, std::min(64.0, old_z * factor));
    // Keep world point under cursor stationary
    double wx = (ndc_x * com->canvas().x) / old_z - view->pos.x;
    double wy = (ndc_y * com->canvas().y) / old_z - view->pos.y;
    view->zrotzoom = Vec2(new_z, 0.0);
    view->pos.x = (ndc_x * com->canvas().x) / new_z - wx;
    view->pos.y = (ndc_y * com->canvas().y) / new_z - wy;
    request_redraw();
}

EMSCRIPTEN_KEEPALIVE
void femton_set_move_mode(int mode) {
    if (!com) return;
    com->move_mode = (mode == 0) ? Complex::Concur : Complex::Consec;
}

EMSCRIPTEN_KEEPALIVE
int femton_get_move_mode() {
    return com ? (int)com->move_mode : 2;
}

EMSCRIPTEN_KEEPALIVE
int femton_load_image(const uint8_t* rgba, int w, int h, int grayscale) {
    if (!rgba || w < 2 || h < 2) return 0;
    g_img_w = w;
    g_img_h = h;
    g_grayscale = (grayscale != 0);
    g_orig_rgba.assign(rgba, rgba + (size_t)w * (size_t)h * 4);
    rebuild_from_stored_image();
    femton_reset_view();
    return 1;
}

EMSCRIPTEN_KEEPALIVE
void femton_reset_mesh(int grayscale) {
    g_grayscale = (grayscale != 0);
    rebuild_from_stored_image();
}

EMSCRIPTEN_KEEPALIVE
void femton_compute_measures(int measure_type, double z_scale) {
    if (!com) return;
    g_max_measure = thesis::compute_measures(*com, (thesis::MeasureType)measure_type, z_scale);
    request_redraw();
}

EMSCRIPTEN_KEEPALIVE
int femton_run_ddt(int cost_type, int opt_proc, double z_scale, int max_passes) {
    if (!com) return 0;
    auto st = thesis::run_ddt(*com, (thesis::CostType)cost_type, (thesis::OptProc)opt_proc, z_scale, max_passes);
    g_last_flips = st.flips;
    g_last_cost_before = st.cost_before;
    g_last_cost_after = st.cost_after;
    g_iteration += 1;
    request_redraw();
    return st.flips;
}

EMSCRIPTEN_KEEPALIVE
int femton_step_flow(
    int flow_type,
    int ddt_cost,
    int ddt_opt,
    int measure_type,
    double step_size,
    double color_scale,
    double z_scale,
    double threshold,
    double sharpen_w,
    double gamma
) {
    if (!com) return 0;
    thesis::FlowParams p;
    p.flow_type = (thesis::FlowType)flow_type;
    p.ddt_cost = (thesis::CostType)ddt_cost;
    p.ddt_opt = (thesis::OptProc)ddt_opt;
    p.measure = (thesis::MeasureType)measure_type;
    p.step_size = step_size;
    p.color_scale = color_scale;
    p.z_scale = z_scale;
    p.threshold = threshold;
    p.sharpen_w = sharpen_w;
    p.gamma = gamma;

    int moved = thesis::step_flow(*com, p);
    g_iteration += 1;
    request_redraw();
    return moved;
}

EMSCRIPTEN_KEEPALIVE
int femton_step_decimate(int measure_type, double threshold, double min_edge_px, double z_scale) {
    if (!com) return 0;
    int removed = thesis::step_decimate(*com, (thesis::MeasureType)measure_type, threshold, min_edge_px, z_scale);
    g_last_collapsed = removed;
    g_iteration += 1;
    request_redraw();
    return removed;
}

EMSCRIPTEN_KEEPALIVE
void femton_prepare_frame() {
    if (!com) return;
    com->waste();
    g_mesh_buf.clear();

    // Reserve roughly 3 * trigons
    g_mesh_buf.reserve(com->trigons.size() * 3);

    for (auto t0 : com->ts) {
        const Tri& t = *t0;
        const Node* ns[3] = { &t.na(), &t.nb(), &t.nc() };
        for (int i = 0; i < 3; ++i) {
            const Node* n = ns[i];
            MeshVertex mv;
            mv.x = (float)n->cp.x;
            mv.y = (float)n->cp.y;
            mv.r = (float)n->color.r;
            mv.g = (float)n->color.g;
            mv.b = (float)n->color.b;
            mv.measure = (float)n->w_;
            g_mesh_buf.push_back(mv);
        }
    }
    mesh_dirty = false;
}

EMSCRIPTEN_KEEPALIVE
const void* femton_get_mesh_ptr() {
    return g_mesh_buf.empty() ? nullptr : g_mesh_buf.data();
}

EMSCRIPTEN_KEEPALIVE
int femton_get_mesh_vertex_count() {
    return (int)g_mesh_buf.size();
}

EMSCRIPTEN_KEEPALIVE
void femton_get_stats(int* out_i, float* out_f) {
    int n_cnt = 0, t_cnt = 0;
    if (com) {
        for (auto n : com->ns) { (void)n; ++n_cnt; }
        for (auto t : com->ts) { (void)t; ++t_cnt; }
    }
    out_i[0] = n_cnt;
    out_i[1] = t_cnt;
    out_i[2] = g_initial_nodes;
    out_i[3] = g_iteration;
    out_i[4] = g_last_flips;
    out_i[5] = g_last_collapsed;

    out_f[0] = (float)g_last_cost_before;
    out_f[1] = (float)g_last_cost_after;
    out_f[2] = (float)g_max_measure;
}

} // extern "C"
