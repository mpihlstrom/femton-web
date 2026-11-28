#include <iostream>
#include <fstream>
#include <vector>
#include <map>
#include <set>
#include <tuple>
#include <cmath>
#include <chrono>
#include <algorithm>
#include <cstdlib>

#include "globals.h"
#include "state.h"

struct MeshReport {
    int nodes = 0;
    int tris = 0;
    int bad_area = 0;
    int noncontour_del_viol = 0;
    int all_del_viol = 0;
    int contour_edges = 0;
    double contour_length = 0.0;
    int unique_colors = 0;
    int64_t total_area = 0;
    std::map<uint32_t, int64_t> area_by_color;
    // Canonical set of triangles: sorted ((x1,y1),(x2,y2),(x3,y3)) + color32
    std::set<std::tuple<int64_t,int64_t,int64_t,int64_t,int64_t,int64_t,uint32_t>> tri_set;
    std::set<std::tuple<int64_t,int64_t,int64_t,int64_t,int64_t,int64_t>> geom_tri_set;
};

static MeshReport analyze(Complex* c) {
    MeshReport r;
    c->waste();
    c->color_to_line();
    for (auto n : c->ns) { (void)n; ++r.nodes; }
    for (auto t : c->ts) {
        ++r.tris;
        int64_t ar = t->area();
        if (ar <= 0) ++r.bad_area;
        r.total_area += ar;
        uint32_t col32 = t->color.to32();
        r.area_by_color[col32] += ar;

        std::pair<int64_t,int64_t> pts[3] = {
            {t->a.n->cp.x, t->a.n->cp.y},
            {t->b.n->cp.x, t->b.n->cp.y},
            {t->c.n->cp.x, t->c.n->cp.y}
        };
        std::sort(pts, pts + 3);
        r.tri_set.insert({pts[0].first, pts[0].second, pts[1].first, pts[1].second, pts[2].first, pts[2].second, col32});
        r.geom_tri_set.insert({pts[0].first, pts[0].second, pts[1].first, pts[1].second, pts[2].first, pts[2].second});

        for (auto e : *t) {
            if (!e->j || epadding(e) || jpadding(e)) continue;
            if (e >= e->j) continue;
            if (e->line()) {
                ++r.contour_edges;
                r.contour_length += e->v().l2();
            }
            Vec2i a(e->t->a.n->cp), b(e->t->b.n->cp), cc(e->t->c.n->cp), d(e->j->prv->n->cp);
            Vec2i u = a - d, v = b - d, w = cc - d;
            __int128 uu = (__int128)u.x * u.x + (__int128)u.y * u.y;
            __int128 vv = (__int128)v.x * v.x + (__int128)v.y * v.y;
            __int128 ww = (__int128)w.x * w.x + (__int128)w.y * w.y;
            __int128 vw = (__int128)v.x * w.y - (__int128)v.y * w.x;
            __int128 uw = (__int128)u.x * w.y - (__int128)u.y * w.x;
            __int128 uv = (__int128)u.x * v.y - (__int128)u.y * v.x;
            if (uu * vw - vv * uw + ww * uv > 0) {
                ++r.all_del_viol;
                if (!e->line()) ++r.noncontour_del_viol;
            }
        }
    }
    r.unique_colors = (int)r.area_by_color.size();
    return r;
}

static void save_qua(Complex* c, const std::string& path) {
    std::vector<uint8_t> buf;
    State::export_to_memory(*c, buf);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(buf.data()), buf.size());
    std::cout << "Saved " << path << " (" << buf.size() << " bytes)\n";
}

int main(int argc, char** argv) {
    bool use_palette4 = (argc > 1 && std::string(argv[1]) == "4");
    std::string prefix = use_palette4 ? "public/presets/stress4_" : "public/presets/stress_";

    srand(42);
    Root::init_mpzs();
    view = new Camera();
    com = new Complex(true);

    // 1. Build initial ~100-vertex random triangulation using the exact window.cpp snippet
    std::vector<Tri*> tris;
    for (auto t : com->ts) tris.push_back(t);

    for (int k = 0; k < 100; ++k) {
        int i = rand() % tris.size();
        Vec3 ru3(rand_uni(), rand_uni(), rand_uni());
        (void)ru3;
        Vec2 ru = Vec2(Vec3(1.0) / 3.0);
        auto n = com->split(*tris[i], ru);
        if (n == nullptr) continue;
        Vec2 p = Vec2(rand_uni() * 2 - 1, rand_uni() * 2 - 1) * com->canvas().x;
        com->move_consec(*n, p);
        for (auto e : *n) {
            if (e->t != tris[i] && !e->t->invalid())
                tris.push_back(e->t);
        }
        com->delaunay(*n);
    }

    if (use_palette4) {
        const Col palette[4] = {
            Col(0.90, 0.25, 0.30), // crimson
            Col(0.18, 0.72, 0.78), // teal
            Col(0.95, 0.78, 0.22), // amber
            Col(0.14, 0.16, 0.22)  // charcoal
        };
        for (auto t : com->ts) {
            t->color = palette[rand() % 4];
        }
    } else {
        com->randomize();
    }
    com->waste();
    com->color_to_line();

    // Export initial triangulation into memory + file
    std::vector<uint8_t> init_buf;
    State::export_to_memory(*com, init_buf);
    save_qua(com, prefix + "init.qua");

    MeshReport r_init = analyze(com);
    std::cout << "\n=== INITIAL TRIANGULATION ===\n"
              << "Nodes: " << r_init.nodes << " | Tris: " << r_init.tris
              << " | Colors: " << r_init.unique_colors
              << " | Contour edges: " << r_init.contour_edges
              << " | BadArea: " << r_init.bad_area
              << " | NonContourDelViol: " << r_init.noncontour_del_viol
              << " | AllDelViol: " << r_init.all_del_viol << "\n";

    // 2. Plan one identical giant random displacement for every live node (in list order)
    std::vector<Vec2i> planned_targets;
    for (auto n : com->nodes) {
        if (n->status == Node::Dead) continue;
        Vec2 p = Vec2(rand_uni() * 2 - 1, rand_uni() * 2 - 1) * com->canvas().x;
        planned_targets.push_back(p.round());
    }

    auto apply_planned_moves = [&](Complex* c) {
        size_t idx = 0;
        int moved = 0;
        for (auto n : c->nodes) {
            if (n->status == Node::Dead) continue;
            if (idx < planned_targets.size()) {
                if (c->move(*n, planned_targets[idx])) ++moved;
            }
            ++idx;
        }
        return moved;
    };

    // 3. Run A: Concur + delaunify()
    delete com;
    com = State::load_from_memory(init_buf.data(), init_buf.size());
    com->move_mode = Complex::Concur;
    com->color_to_line();
    int moved_a = apply_planned_moves(com);
    auto t0 = std::chrono::steady_clock::now();
    com->move_nodes();
    com->color_to_line();
    com->delaunify(true);
    com->color_to_line();
    com->waste();
    auto t1 = std::chrono::steady_clock::now();
    double ms_concur = std::chrono::duration<double, std::milli>(t1 - t0).count();

    save_qua(com, prefix + "concur.qua");
    MeshReport r_concur = analyze(com);
    int concur_col_flips = com->total_collinear_flips;
    std::cout << "\n=== RUN A: CONCUR + DELAUNIFY() ===\n"
              << "Moved: " << moved_a << " | Time: " << ms_concur << " ms"
              << " | Collinear flips: " << concur_col_flips << "\n"
              << "Nodes: " << r_concur.nodes << " | Tris: " << r_concur.tris
              << " | Colors: " << r_concur.unique_colors
              << " | Contour edges: " << r_concur.contour_edges
              << " | Contour len: " << r_concur.contour_length
              << " | BadArea: " << r_concur.bad_area
              << " | NonContourDelViol: " << r_concur.noncontour_del_viol
              << " | AllDelViol: " << r_concur.all_del_viol << "\n";

    // 4. Run B: Hybrid (Constrained Kinetic Delaunay + Edge-Semantic)
    delete com;
    com = State::load_from_memory(init_buf.data(), init_buf.size());
    com->move_mode = Complex::Hybrid;
    com->color_to_line();
    int moved_b = apply_planned_moves(com);
    auto t2 = std::chrono::steady_clock::now();
    com->move_nodes();
    com->waste();
    auto t3 = std::chrono::steady_clock::now();
    double ms_hybrid = std::chrono::duration<double, std::milli>(t3 - t2).count();

    save_qua(com, prefix + "hybrid.qua");
    MeshReport r_hybrid = analyze(com);
    int hybrid_del_flips = com->total_delaunay_flips;
    int hybrid_col_flips = com->total_collinear_flips;
    std::cout << "\n=== RUN B: HYBRID (KINETIC DELAUNAY + EDGE-SEMANTIC) ===\n"
              << "Moved: " << moved_b << " | Time: " << ms_hybrid << " ms"
              << " | Delaunay flips: " << hybrid_del_flips
              << " | Collinear flips: " << hybrid_col_flips << "\n"
              << "Nodes: " << r_hybrid.nodes << " | Tris: " << r_hybrid.tris
              << " | Colors: " << r_hybrid.unique_colors
              << " | Contour edges: " << r_hybrid.contour_edges
              << " | Contour len: " << r_hybrid.contour_length
              << " | BadArea: " << r_hybrid.bad_area
              << " | NonContourDelViol: " << r_hybrid.noncontour_del_viol
              << " | AllDelViol: " << r_hybrid.all_del_viol << "\n";

    // 5. Direct comparison between Run A (Concur + delaunify) and Run B (Hybrid)
    int exact_tri_matches = 0;
    for (const auto& t : r_concur.tri_set) {
        if (r_hybrid.tri_set.count(t)) ++exact_tri_matches;
    }
    int geom_tri_matches = 0;
    for (const auto& t : r_concur.geom_tri_set) {
        if (r_hybrid.geom_tri_set.count(t)) ++geom_tri_matches;
    }

    // L1 area difference across colors
    std::set<uint32_t> all_cols;
    for (const auto& kv : r_concur.area_by_color) all_cols.insert(kv.first);
    for (const auto& kv : r_hybrid.area_by_color) all_cols.insert(kv.first);
    int64_t l1_area_diff = 0;
    int colors_only_concur = 0, colors_only_hybrid = 0;
    for (uint32_t c32 : all_cols) {
        int64_t a1 = r_concur.area_by_color.count(c32) ? r_concur.area_by_color[c32] : 0;
        int64_t a2 = r_hybrid.area_by_color.count(c32) ? r_hybrid.area_by_color[c32] : 0;
        if (a1 > 0 && a2 == 0) ++colors_only_concur;
        if (a2 > 0 && a1 == 0) ++colors_only_hybrid;
        l1_area_diff += std::llabs(a1 - a2);
    }

    double pct_area_diff = (r_concur.total_area > 0) ? (50.0 * (double)l1_area_diff / (double)r_concur.total_area) : 0.0;
    std::cout << "\n=== DIFF: CONCUR+DELAUNIFY vs HYBRID ===\n"
              << "Identical triangles (geometry + color): " << exact_tri_matches
              << " / " << r_concur.tris << " (Concur) and " << r_hybrid.tris << " (Hybrid)\n"
              << "Identical triangles (geometry only):    " << geom_tri_matches << "\n"
              << "Colors only in Concur: " << colors_only_concur << " | only in Hybrid: " << colors_only_hybrid << "\n"
              << "Color area discrepancy (L1/2): " << pct_area_diff << "% of canvas area\n"
              << "Total area Concur: " << r_concur.total_area << " | Hybrid: " << r_hybrid.total_area << "\n";

    delete com;
    delete view;
    Root::clear_mpzs();
    return 0;
}
