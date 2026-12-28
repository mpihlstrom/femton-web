#include "globals.h"
#include "complex/complex.h"
#include "contour.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstring>
#include <unordered_set>

void Complex::color_to_line(bool dirty_only) {
    // On a torus without normal creases, a directed weight depends only on
    // colors and adjacency within its origin star. Padding and normal-based
    // weights can also depend on neighboring stars, so always rebuild those.
    dirty_only = dirty_only && torus_mode && !line_normal;
    const double space_scale = Col::metric_scale();
    const double th_scaled = color_dist_th / space_scale;
    const double th_sq = th_scaled * th_scaled;

    const Col::ColorMetric cur_metric = Col::metric();
    static Col::ColorMetric s_cached_sphere_metric = Col::FollowMix;
    const bool metric_changed = (cur_metric != s_cached_sphere_metric);
    if (metric_changed) {
        s_cached_sphere_metric = cur_metric;
        dirty_only = false;
    }
    const bool reuse = fast_automata && !metric_changed &&
                       (cur_metric == Col::OklabSphereMetric || cur_metric == Col::LabSphereMetric);

    // Visit per node so each half-edge's color-space conversion runs AT MOST ONCE
    // (instead of twice), and flat-colored adjacent half-edges skip conversion completely.
    for (auto n : ns) {
        if (n->invalid() || (dirty_only && !n->contours_dirty)) continue;
        n->contours_dirty = false;

        // The contour itself still needs both neighbors. Only reuse the
        // point conversion, including across redraws, when its full input
        // matches. Flips and tools can reassign colors between passes.
        Edge* previous = nullptr;
        for (auto e : *n) {
            e->contour_space_valid = reuse && e->oklab_valid &&
                e->c.r * e->c.a == e->oklab_rgb[0] &&
                e->c.g * e->c.a == e->oklab_rgb[1] &&
                e->c.b * e->c.a == e->oklab_rgb[2];
            e->oklab_valid = e->contour_space_valid;
            previous = e;
        }
        for (auto e : *n) {
            Edge* sp = previous;
            previous = e;
            if (epadding(e) || jpadding(e)) {
                e->w = 1.0;
                if (epadding(e)) {
                    e->nxt->w = 1.0;
                    e->prv->w = 1.0;
                }
                continue;
            }
            if (sp != e->sprv()) {
                // Defensive fallback if topology ever breaks cyclic order.
                double d = half_edge_color_dist(e);
                e->w = d > color_dist_th ? d : 0.0;
                continue;
            }
            Col const& c1 = e->c;
            Col const& c2 = sp->c;
            if (c1.r * c1.a == c2.r * c2.a &&
                c1.g * c1.a == c2.g * c2.a &&
                c1.b * c1.a == c2.b * c2.a) {
                // Both transforms depend only on premultiplied RGB.
                if (!e->contour_space_valid && sp->contour_space_valid) {
                    std::copy_n(sp->o, 3, e->o);
                    e->contour_space_valid = true;
                }
                e->w = 0.0;
                continue;
            }
            auto convert = [reuse](Edge* h) {
                if (!h->contour_space_valid) {
                    h->c.to_metric(h->o[0], h->o[1], h->o[2], reuse);
                    h->contour_space_valid = true;
                    if (reuse) {
                        h->oklab_valid = true;
                        h->oklab_rgb[0] = h->c.r * h->c.a;
                        h->oklab_rgb[1] = h->c.g * h->c.a;
                        h->oklab_rgb[2] = h->c.b * h->c.a;
                    }
                }
            };
            convert(e);
            convert(sp);
            double d0 = e->o[0] - sp->o[0];
            double d1 = e->o[1] - sp->o[1];
            double d2 = e->o[2] - sp->o[2];
            double d_sq = d0 * d0 + d1 * d1 + d2 * d2;
            e->w = (d_sq > th_sq) ? (std::sqrt(d_sq) * space_scale) : 0.0;
        }
    }

    if (line_normal) {
        for (auto t : ts) {
            for (auto e : *t) {
                if (!e->j || !e->first_half() || epadding(e) || jpadding(e)) continue;
                if (e->w > 0.0 && e->j->w > 0.0) continue;
                if (edge_normal_crease(e)) {
                    if (e->w <= 0.0) e->w = 1.0;
                    if (e->j->w <= 0.0) e->j->w = 1.0;
                }
            }
        }
    }
}

bool Complex::can_merge_star(Node* n, bool check_contours) const
{
    if (!n || n->invalid() || n->type == Node::Corner || n->type == Node::Padding)
        return false;

    Edge* stack_star[32];
    std::vector<Edge*> heap_star;
    Edge** star = stack_star;
    int deg = 0;
    for (auto e : *n) {
        if (!e->t || e->t->invalid()) continue;
        // A common mean within Merge ΔE of both corners is impossible
        // across a larger jump. Only use fresh color-based weights.
        if (check_contours && e->w > 2.0 * merge_color_dist_th) return false;
        if (deg < 32) {
            stack_star[deg++] = e;
        } else {
            if (heap_star.empty()) {
                heap_star.assign(stack_star, stack_star + 32);
            }
            heap_star.push_back(e);
            ++deg;
        }
    }
    if (deg < 2)
        return false;
    if (!heap_star.empty())
        star = heap_star.data();

    // Pass 1 (cheap): accumulate area weights and check Criterion (1) color distance FIRST.
    // This rejects almost all contour/non-flat nodes without computing any 3D normals or sqrts.
    double stack_w[32];
    std::vector<double> heap_w;
    double* weights = stack_w;
    if (deg > 32) {
        heap_w.resize(deg);
        weights = heap_w.data();
    }

    double w_sum = 0.0;
    double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.0;
    for (int i = 0; i < deg; ++i) {
        Edge* e = star[i];
        double a_next = (double)e->t->area();
        if (a_next <= 0.0) return false;
        Edge* sp = e->sprv();
        double a_prev = 0.0;
        if (sp && sp->t && !sp->t->invalid()) {
            a_prev = (double)sp->t->area();
            if (a_prev <= 0.0) return false;
        }
        double w_e = a_next + a_prev;
        if (w_e <= 0.0) return false;
        weights[i] = w_e;
        w_sum += w_e;
        sr += e->c.r * w_e;
        sg += e->c.g * w_e;
        sb += e->c.b * w_e;
        sa += e->c.a * w_e;
    }

    if (w_sum <= 1e-12)
        return false;

    double inv_w = 1.0 / w_sum;
    Col avg_col(sr * inv_w, sg * inv_w, sb * inv_w, sa * inv_w);
    double ar = avg_col.r * avg_col.a, ag = avg_col.g * avg_col.a, ab = avg_col.b * avg_col.a;
    bool avg_space_ready = false;
    double avg0 = 0.0, avg1 = 0.0, avg2 = 0.0;
    const double space_scale = Col::metric_scale();
    const double th_scaled = merge_color_dist_th / space_scale;
    const double th_sq = th_scaled * th_scaled;

    for (int i = 0; i < deg; ++i) {
        Col const& ec = star[i]->c;
        double er = ec.r * ec.a, eg = ec.g * ec.a, eb = ec.b * ec.a;
        if (er == ar && eg == ag && eb == ab) continue;
        if (!avg_space_ready) {
            avg_col.to_metric(avg0, avg1, avg2);
            avg_space_ready = true;
        }
        double c0, c1, c2;
        ec.to_metric(c0, c1, c2);
        double d0 = c0 - avg0, d1 = c1 - avg1, d2 = c2 - avg2;
        if (d0 * d0 + d1 * d1 + d2 * d2 > th_sq)
            return false;
    }

    // Pass 2: Criterion (2) — 3D surface normal cosine similarity across ALL 3 active color-space
    // dimensions (e.g. OklabSphere x,y,z scaled by 0.5, or CIELAB L*,a*,b* scaled by 0.01),
    // using unified zscale = color_z_q * ev_quant (same height scale as quad_is_planar & Sederberg).
    // Collapse is only permitted when every channel's normals stay within merge_cos_thresh.
    const double zscale = std::max(0.01, color_z_q) * ev_quant;
    if (zscale < 1e-12)
        return false;
    const double inv_z = 1.0 / zscale;
    const double ch_scale = Col::metric_scale() * 0.01;

    auto tri_cross_3 = [this, inv_z, ch_scale](Edge* e, Vec3 out_cp[3]) -> bool {
        if (!e || !e->t || e->t->invalid()) return false;
        Edge* f = e->nxt;
        Edge* g = e->prv;
        Vec2 ef = Vec2(edge_vec_i(e)) * inv_z;
        Vec2 ge = Vec2(edge_vec_i(g)) * inv_z;
        if (ef.dot() < 1e-24 || ge.dot() < 1e-24) return false;

        double ce[3], cf[3], cg[3];
        e->c.to_metric(ce[0], ce[1], ce[2]);
        f->c.to_metric(cf[0], cf[1], cf[2]);
        g->c.to_metric(cg[0], cg[1], cg[2]);

        for (int k = 0; k < 3; ++k) {
            double ie = ce[k] * ch_scale;
            Vec3 v1(ef, cf[k] * ch_scale - ie);
            Vec3 v2(ge, ie - cg[k] * ch_scale);
            Vec3 cp = v1 ^ v2;
            double cpl = cp.length();
            if (cpl < 1e-12) return false;
            out_cp[k] = cp / cpl;
        }
        return true;
    };

    struct TriNormals3 { Vec3 n[3]; };
    TriNormals3 stack_tri_cp[32];
    TriNormals3 stack_cp[32];
    std::vector<TriNormals3> heap_tri_cp;
    std::vector<TriNormals3> heap_cp;
    TriNormals3* tri_cps = stack_tri_cp;
    TriNormals3* cps = stack_cp;
    if (deg > 32) {
        heap_tri_cp.resize(deg);
        heap_cp.resize(deg);
        tri_cps = heap_tri_cp.data();
        cps = heap_cp.data();
    }

    // Compute each triangle's 3-channel normals ONCE instead of twice.
    for (int i = 0; i < deg; ++i) {
        if (!tri_cross_3(star[i], tri_cps[i].n)) return false;
    }

    Vec3 sum_cp[3] = { Vec3(0.0, 0.0, 0.0), Vec3(0.0, 0.0, 0.0), Vec3(0.0, 0.0, 0.0) };
    for (int i = 0; i < deg; ++i) {
        Edge* e = star[i];
        Edge* sp = e->sprv();
        TriNormals3 cp_e = tri_cps[i];

        if (sp && sp->t && !sp->t->invalid()) {
            TriNormals3 cp_prev;
            int prev_i = (i == 0) ? (deg - 1) : (i - 1);
            if (star[prev_i] == sp) {
                cp_prev = tri_cps[prev_i];
            } else if (!tri_cross_3(sp, cp_prev.n)) {
                return false;
            }
            for (int k = 0; k < 3; ++k) {
                Vec3 m = (cp_e.n[k] + cp_prev.n[k]) * 0.5;
                double l = m.length();
                if (l < 1e-12) return false;
                cp_e.n[k] = m / l;
            }
        }
        cps[i] = cp_e;
        for (int k = 0; k < 3; ++k) {
            sum_cp[k] += cp_e.n[k] * weights[i];
        }
    }

    for (int k = 0; k < 3; ++k) {
        double sum_len = sum_cp[k].length();
        if (sum_len < 1e-12)
            return false;
        Vec3 avg_cp = sum_cp[k] / sum_len;
        for (int i = 0; i < deg; ++i) {
            if (cps[i].n[k].dot(avg_cp) < merge_cos_thresh)
                return false;
        }
    }

    return true;
}

void Complex::purge_nonlines()
{
    static int s_lock_stamp = 1;
    int stamp = ++s_lock_stamp;
    for(auto n : ns) {
        if (n->purge_lock_stamp == stamp) continue;
        if (!can_merge_star(n)) continue;

        Edge* merge_e = nullptr;
        if (n->type == Node::Border) {
            merge_e = n->border();
            if (!merge_e || !merge_e->nxt || merge_e->nxt->n->type == Node::Padding)
                continue;
        } else {
            double best_len2 = 1e30;
            for (auto e : *n) {
                if (!e->t || e->t->invalid()) continue;
                if (e->nxt->n->type == Node::Padding) continue;
                double d2 = Vec2(edge_vec_i(e)).dot();
                if (d2 < best_len2) {
                    best_len2 = d2;
                    merge_e = e;
                }
            }
        }
        if (!merge_e) continue;
        if (merge_e->nxt->n->purge_lock_stamp == stamp) continue;

        if (merge(merge_e)) {
            n->purge_lock_stamp = stamp;
            for (auto e : *n) {
                e->nxt->n->purge_lock_stamp = stamp;
            }
        }
    }
    move_nodes();
}

void Complex::purge_small_trigons()
{
    for(auto n : ns) {
        for(auto e : *n) {
            if(e->t->area() < ar_quant && e->v().l2() < ev_quant) {
                merge(e);
                break;
            }
        }
    }
    move_nodes();
}

void Complex::purge_stars()
{
    // Unused in interactive painting loop (requires full-screen FBO readback).
}

void Complex::purge() {
    //purge_spikes();
    //purge_straight_lines();

    purge_nonlines();
    //purge_small_trigons();
    //purge_stars();
}



void Complex::purge_straight_lines()
{
    for(auto n : ns) {
        Edge *pri = nullptr, *sec = nullptr, *ter = nullptr;
        for(auto e : *n) {
            if(!e->line())
                continue;
            if(pri == nullptr) pri = e;
            else if(pri != nullptr) sec = e;
            else {
                ter = e;
                break;
            }
        }
        if(sec != nullptr && ter == nullptr && (pri->v().unit() & sec->v().unit()) * (ev_quant/pri->v().l2()) < purge_cos_thresh) {
            merge(pri);
        }
    }
    move_nodes();
}

void Complex::purge_spikes()
{
    double sin60 = sqrt(3.)/2.;
    Nodes mv_ns;
    for(auto n : ns) {
        Edge* purge = nullptr;
        for(auto e : *n) {
            if(e->line() && e->sin() < sin60*0.01)
                purge = e;
        }
        if(purge != nullptr)
            merge(purge);
    }
    move_nodes();
}

void Complex::refract(int iters)
{
    const double max_len = std::max(0.1, refract_q) * ev_quant;
    for(auto i = 0; i < iters; ++i)
        for(auto t : ts)
            for(auto e : *t)
                if(e->line())
                    if(e->v().l2() > max_len)
                        split_edge(e, 0.5);

}

void color_to_line(Node* n);

void Complex::refract_to_saturation() {
    // 1. On a coarse torus (1-2 initial nodes), subdivide edges spanning >= W/3 or H/3
    //    so the mesh becomes a valid 1-sheeted simplicial complex (no self-loops / parallel edges).
    if (torus_mode && period_x > 0 && period_y > 0) {
        const int64_t max_dx = period_x / 3;
        const int64_t max_dy = period_y / 3;
        for (int pass = 0; pass < 8; ++pass) {
            std::vector<Edge*> to_split;
            for (auto t : ts) {
                for (auto e : *t) {
                    if (!e->j || !e->first_half()) continue;
                    Vec2i dv = edge_vec_i(e);
                    if (std::abs(dv.x) >= max_dx || std::abs(dv.y) >= max_dy) {
                        to_split.push_back(e);
                    }
                }
            }
            if (to_split.empty()) break;
            for (Edge* e : to_split) {
                if (!e->t || e->t->invalid() || !e->j || e->j->t->invalid()) continue;
                Vec2i dv = edge_vec_i(e);
                if (std::abs(dv.x) >= max_dx || std::abs(dv.y) >= max_dy) {
                    split_edge(e, 0.5, refract_split_area_min);
                }
            }
        }
        color_to_line();
    }

    // 2. Repeatedly subdivide contour (and planar border) edges exceeding refract_q * ev_quant until saturation.
    const double max_len = std::max(0.1, refract_q) * ev_quant;
    const double max_len_sq = max_len * max_len;
    for (int pass = 0; pass < 16; ++pass) {
        std::vector<Edge*> to_split;
        for (auto t : ts) {
            for (auto e : *t) {
                if (!e->j || epadding(e) || e->nxt->n->type == Node::Padding) continue;
                if (!jpadding(e) && !e->first_half()) continue;
                Vec2i dv = edge_vec_i(e);
                double d2 = (double)dv.x * (double)dv.x + (double)dv.y * (double)dv.y;
                if (d2 <= max_len_sq) continue;
                if (e->quasi_line()) {
                    to_split.push_back(e);
                }
            }
        }
        if (to_split.empty()) break;
        int did_split = 0;
        for (Edge* e : to_split) {
            if (!e->t || e->t->invalid() || !e->j || e->j->t->invalid()) continue;
            Vec2i dv = edge_vec_i(e);
            double d2 = (double)dv.x * (double)dv.x + (double)dv.y * (double)dv.y;
            if (d2 <= max_len_sq) continue;
            if (Node* nn = split_edge(e, 0.5, refract_split_area_min)) {
                ::color_to_line(nn);
                ++did_split;
            }
        }
        if (did_split == 0) break;
    }
    color_to_line();
}


void color_to_line(Node* n) {
    // This local update writes both directions and compares after sqrt.
    // Revisit both endpoints with the full pass's squared threshold.
    n->contours_dirty = true;
    for (auto e : *n) {
        e->j->n->contours_dirty = true;
        if (jpadding(e) || epadding(e)) {
            e->w = e->j->w = 1.0;
            continue;
        }
        double d_ae = half_edge_color_dist(e);
        double d_bd = half_edge_color_dist(e->j);
        double w_e = (d_ae > com->color_dist_th) ? d_ae : 0.0;
        double w_j = (d_bd > com->color_dist_th) ? d_bd : 0.0;
        if (com->line_normal && (w_e <= 0.0 || w_j <= 0.0) && com->edge_normal_crease(e)) {
            if (w_e <= 0.0) w_e = 1.0;
            if (w_j <= 0.0) w_j = 1.0;
        }
        e->w = w_e;
        e->j->w = w_j;
    }
}

Node* checkremove_nonline(Node* n) {
    color_to_line(n);
    if (!com->can_merge_star(n)) return nullptr;
    Edge* merge_e = (n->type == Node::Border)? n->border() : n->entry();
    if (!merge_e || merge_e->nxt->n->type == Node::Padding) return nullptr;
    com->move_consec(*n, com->lifted_nxt_cp(merge_e));
    return checkremove_nonline(n);
}

void purge_nonlines_recursive() {
    for(auto n : com->ns) {
        checkremove_nonline(n);
    }
}



Edge* idx(std::vector<Edge*> *cnt, int i) {
    return (*cnt)[(i + cnt->size() - 1) % cnt->size()];
}


int automata_counter = 0;

bool Complex::half_edge_line(Edge const* e) const {
    if (!e || !e->j || epadding(e) || jpadding(e)) return false;
    if (half_edge_color_dist(e) > color_dist_th) return true;
    return line_normal && edge_normal_crease(e);
}

bool Complex::half_line(Edge const* e) const {
    if (!e || !e->j || epadding(e) || jpadding(e)) return false;
    return half_edge_line(e) != half_edge_line(e->j);
}

bool Complex::quasi_line(Edge const* e) const {
    if (!e || !e->j || epadding(e) || jpadding(e)) return false;
    return half_edge_line(e) || half_edge_line(e->j);
}

bool Complex::full_line(Edge const* e) const {
    if (!e || !e->j || epadding(e) || jpadding(e)) return false;
    return half_edge_line(e) && half_edge_line(e->j);
}

bool Complex::contour_edge(Edge const* e) const {
    return quasi_line(e);
}

bool Complex::merge_edge(Edge* e) {
    if (!e || !e->n || !e->nxt || !e->nxt->n) return false;
    Node& n = *e->n;
    Node* dst = e->nxt->n;
    if (n.invalid() || n.type == Node::Corner) return false;
    if (dst->type == Node::Padding) return false;
    if (n.type == Node::Border && e != n.border()) return false;
    if (torus_mode && !can_collapse_torus(e)) return false;
    move_consec(n, lifted_nxt_cp(e));
    if (!n.invalid()) ::color_to_line(&n);
    if (!dst->invalid()) ::color_to_line(dst);
    return true;
}

void Complex::randomize_entries() {
    uint32_t rng = 0x9E3779B9u;
    for (auto n : ns) {
        if (n->invalid() || n->type != Node::Floating) continue;
        int cnt = 0;
        for (auto e : *n) { (void)e; ++cnt; }
        if (cnt <= 1) continue;
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        int target = (int)(rng % (uint32_t)cnt);
        int k = 0;
        for (auto e : *n) {
            if (k == target) {
                n->setentry(e);
                break;
            }
            ++k;
        }
    }
}

void Complex::recompute_resolution() {
    double s = std::max(0.05, std::min(20.0, ev_quant_scale));
    double half_span = (double)std::max(_canvas.x, _canvas.y);
    if (half_span < 1.0) half_span = (double)Units;
    ev_quant = 0.0025 * half_span * s;
    ar_quant = ev_quant * ev_quant;
    double min_units = std::max(0.0, min_edge_q) * ev_quant;
    min_edge_length_sq = min_units * min_units;
}

void Complex::blend(Node& n, double blend_q) {
    if (n.invalid()) return;
    const double blendlen = std::max(0.1, blend_q) * ev_quant;
    Edge* stack_star[32];
    std::vector<Edge*> heap_star;
    Edge** star = stack_star;
    int deg = 0;
    for (auto e : n) {
        if (deg < 32) stack_star[deg++] = e;
        else {
            if (heap_star.empty()) heap_star.assign(stack_star, stack_star + 32);
            heap_star.push_back(e);
            ++deg;
        }
    }
    if (!heap_star.empty()) star = heap_star.data();

    for (int i = 0; i < deg; ++i) {
        Edge* e = star[i];
        if (n.invalid()) return;
        if (e->t->invalid() || e->n != &n) continue;
        if (epadding(e) || jpadding(e)) continue;
        if (!e->nxt || !e->nxt->j || jpadding(e->nxt)) continue;

        if (e->nxt->quasi_line()) {
            double len = Vec2(edge_vec_i(e->nxt->j->nxt)).l2();
            if (len > blendlen) {
                // 2018 split(e, dr) -> femton-web split_edge(e, 1.0 - dr, ma)
                split_edge(e->nxt->j->nxt, 1.0 - (blendlen / len), refract_split_area_min);
            } else {
                e->c += (e->sprv()->c - e->c) * 0.5;
                e->nxt->c += (e->j->c - e->nxt->c) * 0.5;
                ::color_to_line(&n);
                ::color_to_line(e->nxt->n);
            }
        }
    }
}

void Complex::mix_global() {
    double s = std::max(-1.0, std::min(1.0, mix_intensity));
    double c_mix = std::max(-1.0, std::min(1.0, mix_contour));

    if (s != 0.0) {
        struct StarSample { Edge* e; double c0, c1, c2, alpha; };
        std::vector<StarSample> star_edges;
        for (auto n : ns) {
            star_edges.clear();
            double w_sum = 0.0;
            double s0 = 0.0, s1 = 0.0, s2 = 0.0, sa = 0.0;

            bool have_ref = false;
            double ref0 = 0.0, ref1 = 0.0, ref2 = 0.0;
            for (auto e : *n) {
                if (!e->t || e->t->invalid()) continue;

                double a_next = (double)e->t->area();
                if (a_next <= 0.0) continue;

                Edge* sp = e->sprv();
                double a_prev = (sp && sp->t && !sp->t->invalid()) ? (double)sp->t->area() : 0.0;
                if (a_prev < 0.0) a_prev = 0.0;

                double w_e = a_next + a_prev;
                if (w_e <= 0.0) continue;

                double c0, c1, c2;
                e->c.to_space(c0, c1, c2);
                star_edges.push_back({ e, c0, c1, c2, e->c.a });
                w_sum += w_e;
                if (Col::periodic()) {
                    if (!have_ref) {
                        ref0 = c0; ref1 = c1; ref2 = c2;
                        have_ref = true;
                    } else {
                        double df0, df1, df2;
                        Col::space_diff(ref0, ref1, ref2, c0, c1, c2, df0, df1, df2);
                        s0 += df0 * w_e;
                        s1 += df1 * w_e;
                        s2 += df2 * w_e;
                    }
                } else {
                    s0 += c0 * w_e;
                    s1 += c1 * w_e;
                    s2 += c2 * w_e;
                }
                sa += e->c.a * w_e;
            }

            if (star_edges.empty() || w_sum <= 1e-12) continue;

            double inv_w = 1.0 / w_sum;
            double m0 = (Col::periodic() ? ref0 : 0.0) + s0 * inv_w;
            double m1 = (Col::periodic() ? ref1 : 0.0) + s1 * inv_w;
            double m2 = (Col::periodic() ? ref2 : 0.0) + s2 * inv_w;
            double ma = sa * inv_w;
            if (Col::periodic()) Col::space_wrap(m0, m1, m2);
            double q = 1.0 - s;

            for (auto const& st : star_edges) {
                if (Col::periodic()) {
                    double df0, df1, df2;
                    Col::space_diff(st.c0, st.c1, st.c2, m0, m1, m2, df0, df1, df2);
                    st.e->c = Col::from_space(
                        st.c0 + df0 * s,
                        st.c1 + df1 * s,
                        st.c2 + df2 * s,
                        st.alpha * q + ma * s,
                        &sphere_walk
                    );
                } else {
                    st.e->c = Col::from_space(
                        st.c0 * q + m0 * s,
                        st.c1 * q + m1 * s,
                        st.c2 * q + m2 * s,
                        st.alpha * q + ma * s,
                        &sphere_walk
                    );
                }
            }
        }
    }

    // Contour-tangential mixing in active color space: if e is a contour edge, blend/extrapolate e->c toward/away from e->nxt->c
    if (c_mix != 0.0) {
        std::vector<std::pair<Edge*, Col>> updates;
        for (auto n : ns) {
            for (auto e : *n) {
                if (!e->t || e->t->invalid()) continue;
                if (!e->line()) continue;
                if (!e->nxt || e->nxt->n->type == Node::Padding) continue;
                updates.emplace_back(e, Col::lerp_space(e->c, e->nxt->c, c_mix, &sphere_walk));
            }
        }
        for (auto& u : updates) {
            u.first->c = u.second;
        }
    }
}

void Complex::refracture(Node& n) {
    if (n.invalid()) return;
    const double max_len = std::max(0.1, refract_q) * ev_quant;
    const double max_len_sq = max_len * max_len;
    Edge* stack_star[32];
    std::vector<Edge*> heap_star;
    Edge** star = stack_star;
    int deg = 0;
    for (auto e : n) {
        if (deg < 32) stack_star[deg++] = e;
        else {
            if (heap_star.empty()) heap_star.assign(stack_star, stack_star + 32);
            heap_star.push_back(e);
            ++deg;
        }
    }
    if (!heap_star.empty()) star = heap_star.data();

    for (int i = 0; i < deg; ++i) {
        Edge* e = star[i];
        if (n.invalid()) return;
        if (e->t->invalid() || e->n != &n) continue;
        if (epadding(e) || e->nxt->n->type == Node::Padding) continue;

        Vec2i dv = edge_vec_i(e);
        double d2 = (double)dv.x * (double)dv.x + (double)dv.y * (double)dv.y;
        if (d2 <= max_len_sq) continue;

        bool is_contour = jpadding(e)
            ? (e->c.dist(e->nxt->c) > color_dist_th)
            : e->quasi_line();
        if (is_contour) {
            if (Node* nn = split_edge(e, 0.5, refract_split_area_min)) {
                ::color_to_line(nn);
            }
        }
    }
}

void Complex::split_normal_creases() {
    const double mixlen = std::max(0.1, mix_q) * ev_quant;
    const double mixlen_sq = mixlen * mixlen;
    const double PI = 3.14159265358979323846;

    // Snapshot existing nodes so each creased support edge splits at most once per endpoint per step.
    static std::vector<Node*> orig_nodes;
    orig_nodes.clear();
    orig_nodes.reserve(nodes.size());
    for (auto n : ns) {
        if (!n->invalid()) orig_nodes.push_back(n);
    }

    static std::vector<Edge*>   heap_star;
    static std::vector<uint8_t> heap_valid;
    static std::vector<uint8_t> heap_isline;
    static std::vector<double>  heap_area;
    static std::vector<double>  heap_theta;
    static std::vector<int>     heap_sec;
    static std::vector<int>     heap_run;
    static std::vector<int>     cands;
    static std::vector<double>  sec_w, sec_c0, sec_c1, sec_c2, sec_ca;
    static std::vector<Col>     sec_col;

    for (Node* n : orig_nodes) {
        if (n->invalid()) continue;
        if (automata_scope.active && !automata_scope.contains(*this, n)) continue;

        Edge* stack_star[32];
        heap_star.clear();
        int deg = 0;
        for (auto e : *n) {
            if (deg < 32) {
                stack_star[deg++] = e;
            } else {
                if (heap_star.empty()) heap_star.assign(stack_star, stack_star + 32);
                heap_star.push_back(e);
                ++deg;
            }
        }
        if (deg == 0) continue;
        Edge** star = heap_star.empty() ? stack_star : heap_star.data();

        cands.clear();
        for (int i = 0; i < deg; ++i) {
            Edge* e = star[i];
            if (!e || !e->t || e->t->invalid() || !e->j || epadding(e) || jpadding(e)) continue;
            if (e->nxt->n->type == Node::Padding) continue;
            if (e->quasi_line()) continue;
            Vec2i dv = edge_vec_i(e);
            double d2 = (double)dv.x * (double)dv.x + (double)dv.y * (double)dv.y;
            if (d2 <= mixlen_sq) continue;
            if (edge_normal_crease(e)) {
                cands.push_back(i);
            }
        }
        if (cands.empty()) continue;

        uint8_t stack_valid[32], stack_isline[32];
        double stack_area[32], stack_theta[32];
        int stack_sec[32];
        uint8_t* valid   = stack_valid;
        uint8_t* is_line = stack_isline;
        double* area     = stack_area;
        double* theta    = stack_theta;
        int* sec         = stack_sec;
        if (deg > 32) {
            heap_valid.resize(deg);
            heap_isline.resize(deg);
            heap_area.resize(deg);
            heap_theta.resize(deg);
            heap_sec.resize(deg);
            valid   = heap_valid.data();
            is_line = heap_isline.data();
            area    = heap_area.data();
            theta   = heap_theta.data();
            sec     = heap_sec.data();
        }

        for (int i = 0; i < deg; ++i) {
            Edge* e = star[i];
            if (!e || !e->t || e->t->invalid() || epadding(e)) {
                valid[i] = 0;
                is_line[i] = 0;
                area[i] = 0.0;
                theta[i] = 0.0;
                continue;
            }
            valid[i] = 1;
            is_line[i] = (e->j && !jpadding(e) && e->line()) ? 1 : 0;
            Vec2 ab = Vec2(edge_vec_i(e));
            Vec2 ca = Vec2(edge_vec_i(e->prv));
            Vec2 ac(-ca.x, -ca.y);
            double area2 = ab.x * ac.y - ab.y * ac.x;
            area[i] = std::max(1e-6, 0.5 * std::fabs(area2));
            double lab = ab.l2();
            double lac = ac.l2();
            if (lab > 1e-12 && lac > 1e-12) {
                double inv = 1.0 / (lab * lac);
                double sin_t = std::max(0.0, area2 * inv);
                double cos_t = (ab.x * ac.x + ab.y * ac.y) * inv;
                theta[i] = std::atan2(sin_t, cos_t);
            } else {
                theta[i] = 0.0;
            }
        }

        int first_break = -1;
        int break_count = 0;
        for (int i = 0; i < deg; ++i) {
            sec[i] = -1;
            int pm = (i - 1 + deg) % deg;
            bool brk = !valid[i] || !valid[pm] || is_line[i];
            if (brk) {
                ++break_count;
                if (first_break < 0 && valid[i]) first_break = i;
            }
        }

        int num_sec = 0;
        if (break_count == 0) {
            for (int i = 0; i < deg; ++i) sec[i] = 0;
            num_sec = 1;
        } else if (first_break >= 0) {
            int pos = 0;
            while (pos < deg) {
                int idx0 = (first_break + pos) % deg;
                if (!valid[idx0]) { ++pos; continue; }
                heap_run.clear();
                heap_run.push_back(idx0);
                ++pos;
                while (pos < deg) {
                    int idx = (first_break + pos) % deg;
                    if (!valid[idx] || is_line[idx]) break;
                    heap_run.push_back(idx);
                    ++pos;
                }
                int L = (int)heap_run.size();
                if (break_count == 1 && L == deg && L >= 2) {
                    double acc = 0.0;
                    int split_at = 0;
                    while (split_at < L && (acc + 0.5 * theta[heap_run[split_at]]) < PI) {
                        acc += theta[heap_run[split_at]];
                        ++split_at;
                    }
                    if (split_at > 0 && split_at < L) {
                        int sa = num_sec++;
                        int sb = num_sec++;
                        for (int m = 0; m < split_at; ++m) sec[heap_run[m]] = sa;
                        for (int m = split_at; m < L; ++m) sec[heap_run[m]] = sb;
                    } else {
                        int s = num_sec++;
                        for (int m = 0; m < L; ++m) sec[heap_run[m]] = s;
                    }
                } else {
                    int s = num_sec++;
                    for (int m = 0; m < L; ++m) sec[heap_run[m]] = s;
                }
            }
        }
        if (num_sec == 0) continue;

        sec_w.assign(num_sec, 0.0);
        sec_c0.assign(num_sec, 0.0);
        sec_c1.assign(num_sec, 0.0);
        sec_c2.assign(num_sec, 0.0);
        sec_ca.assign(num_sec, 0.0);
        std::vector<double> sec_r0(num_sec, 0.0), sec_r1(num_sec, 0.0), sec_r2(num_sec, 0.0);
        std::vector<uint8_t> sec_has_ref(num_sec, 0);
        const bool per_crease = Col::periodic();
        for (int i = 0; i < deg; ++i) {
            int s = sec[i];
            if (s < 0 || !valid[i]) continue;
            double c0, c1, c2;
            star[i]->c.to_space(c0, c1, c2);
            double w = area[i];
            sec_w[s]  += w;
            if (per_crease) {
                if (!sec_has_ref[s]) {
                    sec_r0[s] = c0; sec_r1[s] = c1; sec_r2[s] = c2;
                    sec_has_ref[s] = 1;
                } else {
                    double df0, df1, df2;
                    Col::space_diff(sec_r0[s], sec_r1[s], sec_r2[s], c0, c1, c2, df0, df1, df2);
                    sec_c0[s] += w * df0;
                    sec_c1[s] += w * df1;
                    sec_c2[s] += w * df2;
                }
            } else {
                sec_c0[s] += w * c0;
                sec_c1[s] += w * c1;
                sec_c2[s] += w * c2;
            }
            sec_ca[s] += w * star[i]->c.a;
        }
        sec_col.resize(num_sec);
        for (int s = 0; s < num_sec; ++s) {
            if (sec_w[s] > 1e-12) {
                double inv = 1.0 / sec_w[s];
                sec_col[s] = Col::from_space(
                    (per_crease ? sec_r0[s] : 0.0) + sec_c0[s] * inv,
                    (per_crease ? sec_r1[s] : 0.0) + sec_c1[s] * inv,
                    (per_crease ? sec_r2[s] : 0.0) + sec_c2[s] * inv,
                    sec_ca[s] * inv,
                    nullptr
                );
            }
        }

        for (int ci : cands) {
            if (n->invalid()) break;
            int s = sec[ci];
            if (s < 0 || sec_w[s] <= 1e-12) continue;
            Edge* e = star[ci];
            if (!e || !e->t || e->t->invalid() || e->n != n) continue;
            if (!e->j || epadding(e) || jpadding(e) || e->nxt->n->type == Node::Padding) continue;
            if (e->quasi_line()) continue;
            Vec2i dv = edge_vec_i(e);
            double d2 = (double)dv.x * (double)dv.x + (double)dv.y * (double)dv.y;
            if (d2 <= mixlen_sq) continue;
            if (!edge_normal_crease(e)) continue;

            double len = std::sqrt(d2);
            double ratio = (len < 1.5 * mixlen) ? 0.5 : (1.0 - (mixlen / len));
            if (Node* nn = split_edge(e, ratio, refract_split_area_min)) {
                Col const& col = sec_col[s];
                nn->color = col;
                for (auto h : *nn) {
                    h->c = col;
                }
                ::color_to_line(nn);
            }
        }
    }
}

void Complex::minlengthmerge(Node& n) {
    if (n.invalid() || n.type == Node::Corner) return;
    for (int guard = 0; guard < 64 && !n.invalid() && n.type != Node::Corner; ++guard) {
        Edge* short_e = nullptr;
        for (auto e : n) {
            if (e->nxt->n->type == Node::Padding) continue;
            if (n.type == Node::Border && e != n.border()) continue;
            Vec2i dv = edge_vec_i(e);
            double d2 = (double)dv.x * (double)dv.x + (double)dv.y * (double)dv.y;
            if (d2 < min_edge_length_sq) {
                if (torus_mode && !can_collapse_torus(e)) continue;
                short_e = e;
                break;
            }
        }
        if (!short_e) break;
        if (!merge_edge(short_e)) break;
    }
}

void Complex::decimate(Node& n, bool check_contours) {
    if (n.invalid() || n.type == Node::Corner) return;
    if (!can_merge_star(&n, check_contours)) return;

    Edge* mergee = nullptr;
    if (n.type == Node::Border) {
        mergee = n.border();
    } else {
        double min_d2 = 1e300;
        for (auto e : n) {
            if (epadding(e) || e->nxt->n->type == Node::Padding) continue;
            if (torus_mode && !can_collapse_torus(e)) continue;
            Vec2i dv = edge_vec_i(e);
            double d2 = (double)dv.x * (double)dv.x + (double)dv.y * (double)dv.y;
            if (d2 < min_d2) {
                min_d2 = d2;
                mergee = e;
            }
        }
    }
    if (mergee) {
        merge_edge(mergee);
    }
}

static inline void col_to_norm_space(Col const& col, double out[3]) {
    double c0, c1, c2;
    col.to_metric(c0, c1, c2);
    const double s = Col::metric_scale() * 0.01;
    out[0] = c0 * s;
    out[1] = c1 * s;
    out[2] = c2 * s;
}

static inline Vec3 tri_poly_edge(Vec2i pa, double ia, Vec2i pb, double ib, Vec2i pc, double ic, double zscale) {
    Vec3 u(Vec2(pb - pa), (ib - ia) * zscale);
    Vec3 v(Vec2(pc - pa), (ic - ia) * zscale);
    return u ^ v;
}

static inline void tri_poly_edge_3(
    Vec2i pa, double const ca[3],
    Vec2i pb, double const cb[3],
    Vec2i pc, double const cc[3],
    double zscale,
    Vec3 out[3]
) {
    Vec2 u_xy = Vec2(pb - pa);
    Vec2 v_xy = Vec2(pc - pa);
    for (int k = 0; k < 3; ++k) {
        Vec3 u(u_xy, (cb[k] - ca[k]) * zscale);
        Vec3 v(v_xy, (cc[k] - ca[k]) * zscale);
        out[k] = u ^ v;
    }
}

bool Complex::quad_is_planar(Edge const* e) const {
    if (!e || !e->j || epadding(e) || jpadding(e)) return false;
    Edge const* j = e->j;

    // Fast path: flat-colored quad has identical horizontal normals in all 3 channels (dot == 1.0 >= merge_cos_thresh)
    Col const& c0 = e->c;
    auto same_rgba = [](Col const& a, Col const& b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    };
    if (same_rgba(c0, e->nxt->c) && same_rgba(c0, e->prv->c) &&
        same_rgba(c0, j->c) && same_rgba(c0, j->nxt->c) && same_rgba(c0, j->prv->c)) {
        return true;
    }

    Vec2i pA = e->n->cp;
    Vec2i pB = lifted_nxt_cp(e);
    Vec2i pC = lifted_prv_cp(e);
    Vec2i pD = lifted_nxt_cp(j->nxt);

    // Unified color height scale tied to ev_quant (matching can_merge_star and Sederberg)
    const double zscale = std::max(0.01, color_z_q) * ev_quant;
    if (zscale < 1e-12) return false;

    double cA1[3], cB1[3], cC[3], cB2[3], cA2[3], cD[3];
    col_to_norm_space(e->c, cA1);
    col_to_norm_space(j->nxt->c, cA2);

    // Continuity check across the shared edge e using Merge ΔE (merge_color_dist_th),
    // matching decimate's threshold instead of Contour ΔE (color_dist_th).
    // In col_to_norm_space, both spheres (*0.5) and CIELAB (*0.01) map ΔE distance by *0.01.
    const double merge_th_norm = merge_color_dist_th * 0.01;
    const double merge_th_sq = merge_th_norm * merge_th_norm;
    double dA0 = cA1[0] - cA2[0], dA1 = cA1[1] - cA2[1], dA2 = cA1[2] - cA2[2];
    if (dA0 * dA0 + dA1 * dA1 + dA2 * dA2 > merge_th_sq) return false;
    col_to_norm_space(e->nxt->c, cB1);
    col_to_norm_space(j->c, cB2);
    double dB0 = cB1[0] - cB2[0], dB1 = cB1[1] - cB2[1], dB2 = cB1[2] - cB2[2];
    if (dB0 * dB0 + dB1 * dB1 + dB2 * dB2 > merge_th_sq) return false;

    col_to_norm_space(e->prv->c, cC);
    col_to_norm_space(j->prv->c, cD);
    Vec3 n1[3], n2[3];
    tri_poly_edge_3(pA, cA1, pB, cB1, pC, cC, zscale, n1);
    tri_poly_edge_3(pB, cB2, pA, cA2, pD, cD, zscale, n2);

    for (int k = 0; k < 3; ++k) {
        double l1 = n1[k].length();
        double l2 = n2[k].length();
        if (l1 < 1e-12 || l2 < 1e-12) return false;
        if ((n1[k].dot(n2[k]) / (l1 * l2)) < merge_cos_thresh) return false;
    }
    return true;
}

bool Complex::edge_normal_crease(Edge const* e) const {
    if (!e || !e->j || epadding(e) || jpadding(e)) return false;
    Edge const* j = e->j;

    // Fast path: flat-colored quad has identical normals in all 3 channels (cos == 1.0)
    Col const& c0 = e->c;
    auto same_rgba = [](Col const& a, Col const& b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    };
    if (same_rgba(c0, e->nxt->c) && same_rgba(c0, e->prv->c) &&
        same_rgba(c0, j->c) && same_rgba(c0, j->nxt->c) && same_rgba(c0, j->prv->c)) {
        return false;
    }

    const double zscale = std::max(0.01, color_z_q) * ev_quant;
    if (zscale < 1e-12) return false;

    Vec2i pA = e->n->cp;
    Vec2i pB = lifted_nxt_cp(e);
    Vec2i pC = lifted_prv_cp(e);
    Vec2i pD = lifted_nxt_cp(j->nxt);

    double cA1[3], cB1[3], cC[3], cB2[3], cA2[3], cD[3];
    col_to_norm_space(e->c, cA1);
    col_to_norm_space(e->nxt->c, cB1);
    col_to_norm_space(e->prv->c, cC);
    col_to_norm_space(j->c, cB2);
    col_to_norm_space(j->nxt->c, cA2);
    col_to_norm_space(j->prv->c, cD);

    Vec3 n1[3], n2[3];
    tri_poly_edge_3(pA, cA1, pB, cB1, pC, cC, zscale, n1);
    tri_poly_edge_3(pB, cB2, pA, cA2, pD, cD, zscale, n2);

    for (int k = 0; k < 3; ++k) {
        double l1 = n1[k].length();
        double l2 = n2[k].length();
        if (l1 < 1e-12 || l2 < 1e-12) continue;
        if ((n1[k].dot(n2[k]) / (l1 * l2)) < refract_cos_thresh) return true;
    }
    return false;
}

bool Complex::redelaunay_tri(Edge* e, int depth) {
    if (depth > 32 || !e || !e->j || epadding(e) || jpadding(e)) return false;
    if (!jt_inside_circumcircle(e)) return false;

    Vec2i p = e->n->cp, r = lifted_nxt_cp(e), s = lifted_prv_cp(e), q = lifted_nxt_cp(e->j->nxt);
    if (Vec2i::area(p, q, s) <= 0 || Vec2i::area(r, s, q) <= 0)
        return false;

    if (torus_mode && !can_flip_torus(e)) return false;
    if (delaunay_mode == 1 && constrained(e)) return false;

    Core::dflip(e, true, 1.0);
    ++last_delaunay_flips;
    ++total_delaunay_flips;
    redelaunay_tri(e, depth + 1);
    redelaunay_tri(e->prv, depth + 1);
    redelaunay_tri(e->nxt->j->prv, depth + 1);
    redelaunay_tri(e->nxt->j->nxt, depth + 1);
    return true;
}

void Complex::delaunay_tri(Node& n) {
    if (n.invalid()) return;
    int flips = 0;
    Node::iterator j = n.begin();
    while (j != n.end() && flips < 64) {
        if (redelaunay_tri(*j, 0)) {
            ++flips;
            if (n.invalid()) return;
            j = n.begin();
        } else {
            ++j;
        }
    }
}

// --- Data-Dependent Triangulation (2015 sederberg.cpp / Yu-Morse-Sederberg 2001) on 3-channel Edge::c ---

static inline void tri_poly_edge_cached_3(Tri const* t, double zscale, Vec3 out[3]) {
    Vec2i pa = t->a.n->cp;
    Vec2i pb = com ? com->lifted_nxt_cp(&t->a) : t->b.n->cp;
    Vec2i pc = com ? com->lifted_prv_cp(&t->a) : t->c.n->cp;
    tri_poly_edge_3(pa, t->a.o, pb, t->b.o, pc, t->c.o, zscale, out);
}

// Normalized Yu-Morse-Sederberg cost function (2015 sederberg.cpp:27-33):
// Normalizing p = u ^ v cancels out the 2*area factor (area-invariant) and bounds the
// 2D gradient projection in [0, 1], giving cost = |g1|*|g2| - g1.dot(g2) in [0, 2] per channel.
static inline double scf_norm_edge(Vec3 p1, Vec3 p2) {
    double l1 = p1.length();
    double l2 = p2.length();
    if (l1 < 1e-12 || l2 < 1e-12) return 0.0;
    p1 /= l1;
    p2 /= l2;
    Vec2 g1(p1.x, p1.y);
    Vec2 g2(p2.x, p2.y);
    double val = g1.l2() * g2.l2() - g1.dot(g2);
    return val > 0.0 ? val : 0.0;
}

static inline double scf_norm_edge_3(Vec3 const p1[3], Vec3 const p2[3]) {
    return scf_norm_edge(p1[0], p2[0])
         + scf_norm_edge(p1[1], p2[1])
         + scf_norm_edge(p1[2], p2[2]);
}

double Complex::ddt_flip(Edge* e, bool naive) {
    if (!e || !e->j || epadding(e) || jpadding(e)) return 0.0;
    // Applicable strictly when e is not a quasi-line (cached in e->w / e->j->w)
    if (e->quasi_line()) return 0.0;

    Edge* j = e->j;
    Vec2i p1 = e->n->cp;
    Vec2i p2 = lifted_nxt_cp(e);
    Vec2i p3 = lifted_prv_cp(e);
    Vec2i p4 = lifted_nxt_cp(j->nxt);

    // Quad (n1, n4, n2, n3) must be strictly convex for the diagonal swap n1-n2 -> n3-n4
    if (Vec2i::area(p1, p4, p3) <= 0 || Vec2i::area(p2, p3, p4) <= 0)
        return 0.0;
    if (torus_mode && !can_flip_torus(e))
        return 0.0;

    // Read precomputed 3-channel color-space coords from Edge::o[3] (populated by lawson_simple / lawson).
    // Uses discrete keep_larger color inheritance (matching Core::dflip(e, true, 1.0) — no RGB lerp).
    const double zscale = std::max(0.01, color_z_q) * ev_quant;
    double a1 = std::fabs(Vec2(p2 - p1) ^ Vec2(p3 - p1));
    double a2 = std::fabs(Vec2(p1 - p2) ^ Vec2(p4 - p2));
    bool keep_e = (a1 >= a2);
    double c_n1[3], c_n2[3], c_n3[3], c_n4[3];
    for (int k = 0; k < 3; ++k) {
        c_n1[k] = keep_e ? e->o[k]      : j->nxt->o[k];
        c_n2[k] = keep_e ? e->nxt->o[k] : j->o[k];
        c_n3[k] = e->prv->o[k];
        c_n4[k] = j->prv->o[k];
    }

    Vec3 p_old1[3], p_old2[3], p_new1[3], p_new2[3];
    tri_poly_edge_cached_3(e->t, zscale, p_old1);
    tri_poly_edge_cached_3(j->t, zscale, p_old2);
    tri_poly_edge_3(p1, c_n1, p4, c_n4, p3, c_n3, zscale, p_new1);
    tri_poly_edge_3(p2, c_n2, p3, c_n3, p4, c_n4, zscale, p_new2);

    double cost1 = scf_norm_edge_3(p_old1, p_old2);
    double cost2 = scf_norm_edge_3(p_new1, p_new2);

    if (!naive) {
        // 5-edge local neighborhood (2015 sederberg.cpp:80-86), skipping padding & sharp contours
        auto add_outer = [&](Edge* oe, Vec3 const p_before[3], Vec3 const p_after[3]) {
            if (!oe || !oe->j || jpadding(oe) || oe->quasi_line()) return;
            Vec3 pn[3];
            tri_poly_edge_cached_3(oe->j->t, zscale, pn);
            cost1 += scf_norm_edge_3(p_before, pn);
            cost2 += scf_norm_edge_3(p_after, pn);
        };
        add_outer(e->prv, p_old1, p_new1); // n3 -> n1
        add_outer(e->nxt, p_old1, p_new2); // n2 -> n3
        add_outer(j->nxt, p_old2, p_new1); // n1 -> n4
        add_outer(j->prv, p_old2, p_new2); // n4 -> n2
    }

    double costdif = cost2 - cost1;
    if (costdif < -1e-12) {
        Core::dflip(e, true, 1.0);
        // Keep cached 3-channel coords Edge::o in sync on the two swapped triangles:
        // After dflip: e->t = (A, F, C) with (c_n1, c_n4, c_n3), j->t = (B, C, F) with (c_n2, c_n3, c_n4)
        for (int k = 0; k < 3; ++k) {
            e->o[k] = c_n1[k];
            e->nxt->o[k] = c_n4[k];
            e->prv->o[k] = c_n3[k];
            j->o[k] = c_n2[k];
            j->nxt->o[k] = c_n3[k];
            j->prv->o[k] = c_n4[k];
        }
        ++last_delaunay_flips;
        ++total_delaunay_flips;
        return costdif;
    }
    return 0.0;
}

int Complex::lawson_simple(bool naive) {
    for (auto t : ts) {
        t->a.oklab_valid = t->b.oklab_valid = t->c.oklab_valid = false;
        col_to_norm_space(t->a.c, t->a.o);
        col_to_norm_space(t->b.c, t->b.o);
        col_to_norm_space(t->c.c, t->c.o);
    }
    int flips = 0;
    for (auto t : ts) {
        if (t->a.first_half() && ddt_flip(&t->a, naive) < 0.0) ++flips;
        if (t->b.first_half() && ddt_flip(&t->b, naive) < 0.0) ++flips;
        if (t->c.first_half() && ddt_flip(&t->c, naive) < 0.0) ++flips;
    }
    return flips;
}

int Complex::lawson(bool naive, double slack, int max_passes) {
    for (auto t : ts) {
        t->a.oklab_valid = t->b.oklab_valid = t->c.oklab_valid = false;
        col_to_norm_space(t->a.c, t->a.o);
        col_to_norm_space(t->b.c, t->b.o);
        col_to_norm_space(t->c.c, t->c.o);
    }
    const double zscale = std::max(0.01, color_z_q) * ev_quant;
    double pre_cost = 0.0;
    for (auto t : ts) {
        for (auto e : *t) {
            if (e->first_half() && !epadding(e) && !jpadding(e) && !e->quasi_line()) {
                Vec3 pa[3], pb[3];
                tri_poly_edge_cached_3(e->t, zscale, pa);
                tri_poly_edge_cached_3(e->j->t, zscale, pb);
                pre_cost += scf_norm_edge_3(pa, pb);
            }
        }
    }
    if (pre_cost <= 1e-12) return 0;

    int total_flips = 0;
    for (int pass = 0; pass < max_passes; ++pass) {
        double costdif = 0.0;
        int flips = 0;
        for (auto t : ts) {
            double c;
            if ((c = ddt_flip(&t->a, naive)) < 0.0) { costdif -= c; ++flips; }
            if ((c = ddt_flip(&t->b, naive)) < 0.0) { costdif -= c; ++flips; }
            if ((c = ddt_flip(&t->c, naive)) < 0.0) { costdif -= c; ++flips; }
        }
        total_flips += flips;
        if (flips == 0 || (costdif / pre_cost) <= slack) break;
    }
    return total_flips;
}

void Complex::process(Node& n) {
    if (n.invalid()) return;
    if (do_refracture) refracture(n);
    minlengthmerge(n);
    if (do_decimate) decimate(n);
    if (delaunay_mode != 2) delaunay_tri(n);
}

void Complex::process() {
    for (auto it = nodes.begin(); it != nodes.end(); ++it) {
        Node* n = *it;
        if (!n->invalid()) {
            process(*n);
        }
    }
}

static inline bool is_interior_line(Edge const* e) {
    return e && e->j && !epadding(e) && !jpadding(e) && e->line();
}

static int s_canvas_node_stamp = 1;
static int s_canvas_edge_stamp = 1;

// Exclusive wall times for one step. The regular UI path never reads the clock.
struct AutomataProfile {
    using Clock = std::chrono::steady_clock;
    enum Phase { Contours, Steering, Motion, Color, Decimate, Refract, Delaunay, Sederberg, Waste, Count };
    double* ms;
    Clock::time_point last;

    explicit AutomataProfile(double* out) : ms(out) {
        if (ms) {
            std::fill_n(ms, Count, 0.0);
            last = Clock::now();
        }
    }

    void finish(Phase phase) {
        if (!ms) return;
        auto now = Clock::now();
        ms[phase] += std::chrono::duration<double, std::milli>(now - last).count();
        last = now;
    }
};

void Complex::automata_contour_bfs(AutomataProfile& profile) {
    // 1. Collect all nodes incident to interior Edge::c line() edges into reusable flat CSR buffers
    //    using intrusive Node::scratch_stamp / scratch_idx (zero hash-map / per-node vector allocs).
    const int nstamp = ++s_canvas_node_stamp;

    static std::vector<Node*> line_nodes;
    static std::vector<int> adj_head;
    static std::vector<int> adj_nbrs;
    static std::vector<Vec2> adj_vec;
    static std::vector<int> stamp;
    static std::vector<int> q_node;
    static std::vector<int> q_dist;
    static std::vector<Vec2> q_pos;
    static std::vector<std::pair<Node*, Vec2i>> moves;

    line_nodes.clear();
    adj_head.clear();
    adj_nbrs.clear();
    adj_vec.clear();

    // First pass: mark active contour nodes and their line neighbors, then index strictly in ns order
    // so final-layer tie-breaking by node index matches automata_boids() deterministically.
    for (auto n : ns) {
        if (n->invalid()) continue;
        bool has_line = false;
        for (auto e : *n) {
            if (is_contour_edge(e, false) && e->nxt->n->type != Node::Padding) {
                has_line = true;
                break;
            }
        }
        if (!has_line) continue;
        n->scratch_stamp = nstamp;
        for (auto e : *n) {
            if (!is_contour_edge(e, false)) continue;
            Node* nb = e->nxt->n;
            if (!nb || nb->invalid() || nb->type == Node::Padding) continue;
            nb->scratch_stamp = nstamp;
        }
    }
    for (auto n : ns) {
        if (n->invalid() || n->scratch_stamp != nstamp) continue;
        n->scratch_idx = (int)line_nodes.size();
        line_nodes.push_back(n);
    }

    const int N = (int)line_nodes.size();
    if (N == 0) { profile.finish(AutomataProfile::Steering); return; }

    // Second pass: build flat CSR adjacency + lifted edge vectors directly from line_nodes[0..N-1].
    adj_head.reserve(N + 1);
    adj_nbrs.reserve(N * 3);
    adj_vec.reserve(N * 3);
    adj_head.push_back(0);
    for (int u = 0; u < N; ++u) {
        Node* n = line_nodes[u];
        int start = (int)adj_nbrs.size();
        for (auto e : *n) {
            if (!is_contour_edge(e, false)) continue;
            Node* nb = e->nxt->n;
            if (!nb || nb->invalid() || nb->type == Node::Padding) continue;
            if (nb->scratch_stamp != nstamp) continue;
            int v = nb->scratch_idx;
            if (v == u) continue;
            bool dup = false;
            for (int k = start; k < (int)adj_nbrs.size(); ++k) {
                if (adj_nbrs[k] == v) { dup = true; break; }
            }
            if (!dup) {
                adj_nbrs.push_back(v);
                adj_vec.push_back(Vec2(edge_vec_i(e)));
            }
        }
        adj_head.push_back((int)adj_nbrs.size());
    }

    const int ngh = std::max(1, automata_ngh);
    const int ngh2 = std::max(ngh, automata_ngh2);
    const int max_visited = automata_bfs_exact_m ? (std::max(1, automata_ngh2) + 1) : (2 * ngh2 + 1);
    const double step_unit = ev_quant;
    const int n1 = std::max(1, line_blend_split);
    const int n2 = std::max(n1, line_blend_split_2);
    const double v3_1 = automata_v3_1;
    const double v3_2 = automata_v3_2;
    const double v3_3 = automata_v3_3;
    const double v0_gain = automata_v0_scale;
    const double step_damp = automata_damp;

    stamp.assign(N, 0);
    int cur_stamp = 0;
    q_node.reserve(max_visited + 16);
    q_dist.reserve(max_visited + 16);
    q_pos.reserve(max_visited + 16);
    moves.clear();
    moves.reserve(N);

    for (int u = 0; u < N; ++u) {
        Node* n = line_nodes[u];
        if (n->invalid() || n->type != Node::Floating) continue;
        if (automata_scope.active && !automata_scope.contains(*this, n)) continue;
        int a_beg = adj_head[u];
        int a_end = adj_head[u + 1];
        int deg = a_end - a_beg;
        if (deg == 0) continue;

        const bool is_tip = (deg == 1);
        if (is_tip && tip_mode == TipPin) continue;

        Vec2 p = n->p();

        // 1-hop Laplacian smoothing vector along incident line() edges (torus-lifted via adj_vec)
        Vec2 v0(0.0, 0.0);
        for (int k = a_beg; k < a_end; ++k) {
            v0 += adj_vec[k];
        }
        v0 /= (double)deg;

        // 3-tier repulsion gain matching the Line splits breakpoints (N1, N2):
        //   deg < n1 -> v3_1,  n1 <= deg < n2 -> v3_2,  deg >= n2 -> v3_3
        const double v3_gain = (deg < n1) ? v3_1 : (deg < n2 ? v3_2 : v3_3);
        Vec2 v3(0.0, 0.0);
        if (v3_gain != 0.0) {
            // Level-by-level bounded BFS along interior line() graph up to depth ngh2 / max_visited (2*ngh2+1).
            // Accumulating lifted positions q_pos seamlessly handles contours wrapping around the torus.
            // If the final layer has more candidates than remaining slots, pick Euclidean-nearest candidates.
            ++cur_stamp;
            q_node.clear();
            q_dist.clear();
            q_pos.clear();
            stamp[u] = cur_stamp;
            q_node.push_back(u);
            q_dist.push_back(0);
            q_pos.push_back(p);

            struct BfsCand {
                int nb;
                Vec2 pos;
                double dist2;
            };
            static std::vector<BfsCand> layer_cands;

            Vec2 mid = p;
            size_t layer_beg = 0;
            int cur_d = 0;
            while (layer_beg < q_node.size() && (int)q_node.size() < max_visited && (automata_bfs_exact_m || cur_d < ngh2)) {
                size_t layer_end = q_node.size();
                layer_cands.clear();
                for (size_t hi = layer_beg; hi < layer_end; ++hi) {
                    int cur = q_node[hi];
                    Vec2 cur_pos = q_pos[hi];
                    int cb = adj_head[cur];
                    int ce = adj_head[cur + 1];
                    for (int k = cb; k < ce; ++k) {
                        int nb = adj_nbrs[k];
                        if (stamp[nb] == cur_stamp) continue;
                        stamp[nb] = cur_stamp;
                        Vec2 nb_pos = cur_pos + adj_vec[k];
                        Vec2 r = nb_pos - p;
                        layer_cands.push_back({nb, nb_pos, r.dot()});
                    }
                }
                if (layer_cands.empty()) break;

                int remaining = max_visited - (int)q_node.size();
                if ((int)layer_cands.size() > remaining) {
                    std::sort(layer_cands.begin(), layer_cands.end(), [](BfsCand const& a, BfsCand const& b) {
                        double ddiff = a.dist2 - b.dist2;
                        if (ddiff < -1e-6) return true;
                        if (ddiff > 1e-6) return false;
                        return a.nb < b.nb;
                    });
                    layer_cands.resize((size_t)remaining);
                }

                ++cur_d;
                for (auto const& c : layer_cands) {
                    q_node.push_back(c.nb);
                    q_dist.push_back(cur_d);
                    q_pos.push_back(c.pos);
                    mid += c.pos;
                }
                layer_beg = layer_end;
            }
            mid /= (double)q_node.size();

            // Near-neighborhood (depth 1..ngh) weighted repulsion target
            Vec2 pn(0.0, 0.0);
            double pws = 0.0;
            for (size_t qi = 1; qi < q_node.size(); ++qi) {
                if (q_dist[qi] > ngh) break;
                Vec2 q = q_pos[qi];
                double pw = (q - mid).dot() / ((q - p).dot() + 1.0);
                pn += q * pw;
                pws += pw;
            }
            if (pws <= 1e-12) continue;
            pn /= pws;

            v3 = (pn - p).unit0() * (step_unit * v3_gain);
        }

        Vec2 v_raw;
        if (is_tip && tip_mode == TipGrow) {
            v_raw = v3 * -1.0;
        } else if (is_tip && tip_mode == TipRetract) {
            v_raw = v0 * v0_gain;
        } else {
            v_raw = v0 * v0_gain - v3;
        }
        Vec2 v = v_raw * (step_damp * automata_scale);
        if (automata_scope.active) {
            v *= automata_scope.weight(*this, n);
        }
        Vec2i target = (Vec2(n->cp) + v).round();
        if (target != n->cp) {
            moves.emplace_back(n,  target);
        }
    }

    profile.finish(AutomataProfile::Steering);
    for (auto const& mv : moves) {
        if (mv.first->invalid()) continue;
        if (move_mode == Consec) {
            move_consec(*mv.first, mv.second);
        } else {
            move(*mv.first, mv.second);
        }
    }
    if (move_mode != Consec) {
        move_nodes();
    }
}

void Complex::init_boids_velocities() {
    // Initialize each Floating node's velocity using the contour smooth vector
    // (average of outgoing e->v() where e->line() == true, scaled by smooth_scale and capped to v_max).
    color_to_line();
    const double scale = (smooth_scale > 1e-6) ? smooth_scale : 0.12;
    const double v_max = std::max(0.1, boids_speed) * ev_quant;
    const double v_max_sq = v_max * v_max;

    for (auto n : ns) {
        if (n->invalid() || n->type != Node::Floating) {
            n->v = Vec2(0.0, 0.0);
            continue;
        }
        Vec2 sum(0.0, 0.0);
        int cnt = 0;
        for (auto e : *n) {
            if (!e->t || e->t->invalid() || epadding(e)) continue;
            if (!e->line()) continue;
            sum += Vec2(edge_vec_i(e));
            ++cnt;
        }
        if (cnt > 0) {
            Vec2 v = (sum / (double)cnt) * scale;
            double l2 = v.dot();
            if (l2 > v_max_sq && l2 > 1e-12) {
                v *= (v_max / std::sqrt(l2));
            }
            n->v = v;
        } else {
            n->v = Vec2(0.0, 0.0);
        }
    }
    boids_vel_initialized = true;
}

void Complex::automata_boids(AutomataProfile& profile) {
    if (!boids_vel_initialized) {
        init_boids_velocities();
    }
    // Vanilla Craig Reynolds Boids with StarFlag topological neighborhoods:
    // Each boid (Floating node) collects its M nearest topological neighbors via bounded
    // torus-lifted BFS over the full (unconstrained Delaunay) triangulation.
    const int nstamp = ++s_canvas_node_stamp;

    static std::vector<Node*> all_nodes;
    static std::vector<int> adj_head;
    static std::vector<int> adj_nbrs;
    static std::vector<Vec2> adj_vec;
    static std::vector<int> stamp;
    static std::vector<int> q_node;
    static std::vector<int> q_dist;
    static std::vector<Vec2> q_pos;
    static std::vector<Vec2> cur_vel;
    static std::vector<Vec2> new_vel;
    static std::vector<std::pair<Node*, Vec2>> raw_moves;
    static std::vector<std::pair<Node*, Vec2i>> moves;

    all_nodes.clear();
    adj_head.clear();
    adj_nbrs.clear();
    adj_vec.clear();

    for (auto n : ns) {
        if (n->invalid() || n->type == Node::Padding) continue;
        n->scratch_stamp = nstamp;
        n->scratch_idx = (int)all_nodes.size();
        all_nodes.push_back(n);
    }

    const int N = (int)all_nodes.size();
    if (N < 2) { profile.finish(AutomataProfile::Steering); return; }

    adj_head.reserve(N + 1);
    adj_nbrs.reserve(N * 6);
    adj_vec.reserve(N * 6);
    adj_head.push_back(0);

    for (int u = 0; u < N; ++u) {
        Node* n = all_nodes[u];
        int start = (int)adj_nbrs.size();
        for (auto e : *n) {
            if (!e->t || e->t->invalid() || epadding(e)) continue;
            if (boids_nbr_mode == 1 && !e->line()) continue;
            if (boids_nbr_mode == 2 && e->line()) continue;
            Node* nb = e->nxt->n;
            if (!nb || nb->invalid() || nb->type == Node::Padding) continue;
            if (nb->scratch_stamp != nstamp) continue;
            int v = nb->scratch_idx;
            if (v == u) continue;
            bool dup = false;
            for (int k = start; k < (int)adj_nbrs.size(); ++k) {
                if (adj_nbrs[k] == v) { dup = true; break; }
            }
            if (!dup) {
                adj_nbrs.push_back(v);
                adj_vec.push_back(Vec2(edge_vec_i(e)));
            }
        }
        adj_head.push_back((int)adj_nbrs.size());
    }

    const int M = std::max(1, std::min(64, boids_m));
    const int max_visited = M + 1;
    const double v_max = std::max(0.0, boids_speed) * ev_quant;
    const double v_min = 0.4 * v_max;
    const double a_max = 0.12 * v_max;
    const bool do_boids_vel = (v_max > 1e-9);
    const double bfs_w = std::max(0.0, std::min(10.0, boids_bfs_weight));
    const bool do_bfs_mix = boids_bfs && (bfs_w > 1e-9);

    // Inherited BFS kinetic parameters (reusing the Boids BFS tree with M = ngh2)
    const int ngh = std::max(1, automata_ngh);
    const int n1 = std::max(1, line_blend_split);
    const int n2 = std::max(n1, line_blend_split_2);
    const double step_unit = ev_quant;
    const double v0_gain = automata_v0_scale;
    const double step_damp = automata_damp;

    // Characteristic inter-boid spacing d0 = sqrt(Area / N) so separation radius scales naturally with N
    const double span_x = torus_mode ? (double)period_x : (2.0 * (double)_canvas.x);
    const double span_y = torus_mode ? (double)period_y : (2.0 * (double)_canvas.y);
    const double d0 = std::sqrt(std::max(1.0, span_x * span_y) / (double)N);
    const double sep_r = std::max(0.05, boids_sep_r) * d0;
    const double sep_r_sq = sep_r * sep_r;

    // Snapshot velocities synchronously (preserve smooth-initialized / zero velocities without injecting random noise)
    static std::vector<uint8_t> boid_active;
    boid_active.assign(N, 0);
    cur_vel.resize(N);
    new_vel.resize(N);
    for (int u = 0; u < N; ++u) {
        Node* n = all_nodes[u];
        cur_vel[u] = n->v;
        new_vel[u] = n->v;
    }

    stamp.assign(N, 0);
    int cur_stamp = 0;
    q_node.reserve(max_visited + 8);
    if (do_bfs_mix) q_dist.reserve(max_visited + 8);
    q_pos.reserve(max_visited + 8);
    raw_moves.clear();
    raw_moves.reserve(N);
    moves.clear();
    moves.reserve(N);

    auto steer = [&](Vec2 desired, Vec2 const& v_cur) -> Vec2 {
        double dl2 = desired.dot();
        if (dl2 <= 1e-12) return Vec2(0.0, 0.0);
        Vec2 s = desired * (v_max / std::sqrt(dl2)) - v_cur;
        double sl2 = s.dot();
        if (sl2 > a_max * a_max) {
            s *= (a_max / std::sqrt(sl2));
        }
        return s;
    };

    for (int u = 0; u < N; ++u) {
        Node* n = all_nodes[u];
        if (n->invalid() || n->type != Node::Floating) continue;
        if (automata_scope.active && !automata_scope.contains(*this, n)) continue;

        Vec2 p = n->p();
        Vec2 v_cur = cur_vel[u];

        // Collect first M topological neighbors via level-by-level torus-lifted BFS.
        // Whenever a BFS layer has more candidates than remaining slots (e.g. M=3 on a higher-degree node):
        //   boids_tie_mode == 0: prioritize neighbors most aligned with the boid's forward velocity (n->v)
        //   boids_tie_mode == 1: prioritize neighbors with best consensus with the mean direction of candidates
        //   boids_tie_mode == 2: prioritize Euclidean-nearest candidates (shortest distance from p)
        // Falls back to shortest Euclidean distance when reference direction is zero or tied.
        ++cur_stamp;
        q_node.clear();
        if (do_bfs_mix) q_dist.clear();
        q_pos.clear();
        stamp[u] = cur_stamp;
        q_node.push_back(u);
        if (do_bfs_mix) q_dist.push_back(0);
        q_pos.push_back(p);

        const double v_len2 = v_cur.dot();
        const bool has_fwd = (v_len2 > 1e-12);
        const Vec2 fwd = has_fwd ? (v_cur / std::sqrt(v_len2)) : Vec2(0.0, 0.0);

        struct BfsCand {
            int nb;
            Vec2 pos;
            double score; // cos(theta) along reference direction (higher = better alignment)
            double dist2; // squared distance from p (smaller = closer)
        };
        static std::vector<BfsCand> layer_cands;

        Vec2 mid = p;
        size_t layer_beg = 0;
        int cur_d = 0;
        while (layer_beg < q_node.size() && (int)q_node.size() < max_visited) {
            size_t layer_end = q_node.size();
            layer_cands.clear();
            for (size_t hi = layer_beg; hi < layer_end; ++hi) {
                int cur = q_node[hi];
                Vec2 cur_pos = q_pos[hi];
                int cb = adj_head[cur];
                int ce = adj_head[cur + 1];
                for (int k = cb; k < ce; ++k) {
                    int nb = adj_nbrs[k];
                    if (stamp[nb] == cur_stamp) continue;
                    stamp[nb] = cur_stamp;
                    Vec2 nb_pos = cur_pos + adj_vec[k];
                    Vec2 r = nb_pos - p;
                    layer_cands.push_back({nb, nb_pos, 0.0, r.dot()});
                }
            }
            if (layer_cands.empty()) break;

            int remaining = max_visited - (int)q_node.size();
            if ((int)layer_cands.size() > remaining) {
                bool use_ref = false;
                Vec2 ref_dir(0.0, 0.0);
                if (boids_tie_mode == 1) {
                    Vec2 mean_dir(0.0, 0.0);
                    for (auto const& c : layer_cands) {
                        mean_dir += (c.pos - p);
                    }
                    double ml2 = mean_dir.dot();
                    if (ml2 > 1e-12) {
                        ref_dir = mean_dir / std::sqrt(ml2);
                        use_ref = true;
                    } else if (has_fwd) {
                        ref_dir = fwd;
                        use_ref = true;
                    }
                } else if (boids_tie_mode == 0 && has_fwd) {
                    ref_dir = fwd;
                    use_ref = true;
                }

                if (use_ref) {
                    for (auto& c : layer_cands) {
                        if (c.dist2 > 1e-12) {
                            Vec2 r = c.pos - p;
                            c.score = (r.x * ref_dir.x + r.y * ref_dir.y) / std::sqrt(c.dist2);
                        } else {
                            c.score = 0.0;
                        }
                    }
                }

                std::sort(layer_cands.begin(), layer_cands.end(), [&](BfsCand const& a, BfsCand const& b) {
                    if (use_ref) {
                        double diff = a.score - b.score;
                        if (diff > 1e-9) return true;
                        if (diff < -1e-9) return false;
                    }
                    double ddiff = a.dist2 - b.dist2;
                    if (ddiff < -1e-6) return true;
                    if (ddiff > 1e-6) return false;
                    return a.nb < b.nb;
                });
                layer_cands.resize((size_t)remaining);
            }

            ++cur_d;
            for (auto const& c : layer_cands) {
                q_node.push_back(c.nb);
                if (do_bfs_mix) {
                    q_dist.push_back(cur_d);
                    mid += c.pos;
                }
                q_pos.push_back(c.pos);
            }
            layer_beg = layer_end;
        }
        if (do_bfs_mix) {
            mid /= (double)q_node.size();
        }

        int m = (int)q_node.size() - 1;
        if (m > 0) boid_active[u] = 1;
        Vec2 v_boids(0.0, 0.0);
        if (do_boids_vel) {
            Vec2 acc(0.0, 0.0);
            if (m > 0) {
                Vec2 align_sum(0.0, 0.0);
                Vec2 coh_sum(0.0, 0.0);
                Vec2 sep_sum(0.0, 0.0);
                int sep_cnt = 0;

                for (int qi = 1; qi <= m; ++qi) {
                    int nb = q_node[qi];
                    Vec2 r = q_pos[qi] - p;
                    double d2 = r.dot();
                    align_sum += cur_vel[nb];
                    coh_sum += r;
                    if (d2 < sep_r_sq && d2 > 1e-12) {
                        sep_sum -= r / d2;
                        ++sep_cnt;
                    }
                }

                if (boids_align > 0.0) {
                    acc += steer(align_sum / (double)m, v_cur) * boids_align;
                }
                if (boids_cohesion > 0.0) {
                    acc += steer(coh_sum / (double)m, v_cur) * boids_cohesion;
                }
                if (boids_separation > 0.0 && sep_cnt > 0) {
                    acc += steer(sep_sum / (double)sep_cnt, v_cur) * boids_separation;
                }
            }

            Vec2 v_next = v_cur + acc;
            double spd2 = v_next.dot();
            if (spd2 > v_max * v_max) {
                v_next *= (v_max / std::sqrt(spd2));
            } else if (spd2 < v_min * v_min) {
                if (spd2 > 1e-12) v_next *= (v_min / std::sqrt(spd2));
                else v_next = v_cur;
            }
            new_vel[u] = v_next;
            v_boids = v_next;
        }

        Vec2 v_bfs(0.0, 0.0);
        if (do_bfs_mix) {
            int a_beg = adj_head[u];
            int a_end = adj_head[u + 1];
            int deg = a_end - a_beg;
            if (deg > 0) {
                const bool is_tip = (deg == 1);
                if (!(is_tip && tip_mode == TipPin)) {
                    Vec2 v0(0.0, 0.0);
                    for (int k = a_beg; k < a_end; ++k) {
                        v0 += adj_vec[k];
                    }
                    v0 /= (double)deg;

                    int line_deg = 0;
                    if (boids_nbr_mode == 1) {
                        line_deg = deg;
                    } else {
                        for (auto e : *n) {
                            if (e->t && !e->t->invalid() && !epadding(e) && e->line()) ++line_deg;
                        }
                    }
                    const double v3_gain = (line_deg < n1) ? automata_v3_1 : (line_deg < n2 ? automata_v3_2 : automata_v3_3);
                    Vec2 v3(0.0, 0.0);
                    bool ok_bfs = true;
                    if (v3_gain != 0.0) {
                        Vec2 pn(0.0, 0.0);
                        double pws = 0.0;
                        for (int qi = 1; qi <= m; ++qi) {
                            if (q_dist[qi] > ngh) break;
                            Vec2 q = q_pos[qi];
                            double pw = (q - mid).dot() / ((q - p).dot() + 1.0);
                            pn += q * pw;
                            pws += pw;
                        }
                        if (pws <= 1e-12) {
                            ok_bfs = false;
                        } else {
                            pn /= pws;
                            v3 = (pn - p).unit0() * (step_unit * v3_gain);
                        }
                    }
                    if (ok_bfs) {
                        Vec2 v_raw;
                        if (is_tip && tip_mode == TipGrow) {
                            v_raw = v3 * -1.0;
                        } else if (is_tip && tip_mode == TipRetract) {
                            v_raw = v0 * v0_gain;
                        } else {
                            v_raw = v0 * v0_gain - v3;
                        }
                        v_bfs = v_raw * (step_damp * automata_scale * bfs_w);
                    }
                }
            }
        }

        if (boids_bfs_vel && v_bfs.dot() > 1e-12) {
            const double v_ref = std::max(0.1, boids_speed) * ev_quant;
            const double alpha = 0.08;
            Vec2 v_target = v_bfs.unit0() * v_ref;
            if (new_vel[u].dot() > 1e-12) {
                new_vel[u] = new_vel[u] * (1.0 - alpha) + v_target * alpha;
            } else {
                new_vel[u] = v_target;
            }
        }

        raw_moves.emplace_back(n, v_boids + v_bfs);
    }

    // Optional camera stabilization: cancel the flock's mean displacement (Galilean co-moving frame)
    // without modifying internal boid velocities n->v, preserving exact Boids dynamics.
    Vec2 mean_disp(0.0, 0.0);
    if (boids_zero_mean && !raw_moves.empty()) {
        for (auto const& rm : raw_moves) {
            mean_disp += rm.second;
        }
        mean_disp /= (double)raw_moves.size();
    }

    for (auto const& rm : raw_moves) {
        Node* n = rm.first;
        Vec2 disp = rm.second - mean_disp;
        if (automata_scope.active) {
            disp *= automata_scope.weight(*this, n);
        }
        Vec2i target = (Vec2(n->cp) + disp).round();
        if (target != n->cp) {
            moves.emplace_back(n, target);
        }
    }

    // Optional self-regulating global velocity balance (k=0 DC mode damping on n->v):
    //   boids_vel_bal_mode == 0 (Active): nodes with m > 0 in the selected Neighbors graph
    //   boids_vel_bal_mode == 1 (Moving): Floating nodes with |new_vel[u]|^2 > 1e-12
    const double vel_bal = std::max(0.0, std::min(1.0, boids_vel_balance));
    if (vel_bal > 1e-9) {
        const bool by_moving = (boids_vel_bal_mode == 1);
        auto in_vel_bal = [&](int u) -> bool {
            if (all_nodes[u]->invalid()) return false;
            if (by_moving) return (all_nodes[u]->type == Node::Floating) && (new_vel[u].dot() > 1e-12);
            return boid_active[u] != 0;
        };
        Vec2 mean_v(0.0, 0.0);
        int active_cnt = 0;
        for (int u = 0; u < N; ++u) {
            if (in_vel_bal(u)) {
                mean_v += new_vel[u];
                ++active_cnt;
            }
        }
        if (active_cnt > 1) {
            mean_v /= (double)active_cnt;
            Vec2 damp_v = mean_v * vel_bal;
            for (int u = 0; u < N; ++u) {
                if (in_vel_bal(u)) {
                    Vec2 v = new_vel[u] - damp_v;
                    if (do_boids_vel) {
                        double spd2 = v.dot();
                        if (spd2 > v_max * v_max) {
                            v *= (v_max / std::sqrt(spd2));
                        }
                    }
                    new_vel[u] = v;
                }
            }
        }
    }

    for (int u = 0; u < N; ++u) {
        if (!all_nodes[u]->invalid()) {
            all_nodes[u]->v = new_vel[u];
        }
    }

    profile.finish(AutomataProfile::Steering);
    for (auto const& mv : moves) {
        if (mv.first->invalid()) continue;
        if (move_mode == Consec) {
            move_consec(*mv.first, mv.second);
        } else {
            move(*mv.first, mv.second);
        }
    }
    if (move_mode != Consec) {
        move_nodes();
    }
}

// A straight mixing ray is generally curved in a different metric.
// Check the actual proposed color (including the walk) against both
// original neighbors. If needed, back off along the in-gamut RGB segment.
// Defer writes so neither the snapshot nor the random stream is resampled.
namespace {
struct ColorWriteback {
    double threshold;
    std::vector<std::pair<Edge*, Col>> pending;

    explicit ColorWriteback(double limit) : threshold(limit) {}

    template<class Delta>
    void write(Delta const& sd, Col const& proposed) {
        Edge* e = sd.e;
        if (threshold <= 0.0) {
            e->c = proposed;
            return;
        }
        auto protected_neighbor = [&](Edge const* nb) -> Col const* {
            if (!nb || !nb->t || nb->t->invalid() || nb->t->type == Tri::Padding) return nullptr;
            return e->c.dist(nb->c) < threshold ? &nb->c : nullptr;
        };
        auto left = sd.clamp_left && e->prv ? protected_neighbor(e->prv->j) : nullptr;
        auto right = sd.clamp_right ? protected_neighbor(e->sprv()) : nullptr;
        auto within = [&](Col const& col) {
            return (!left || col.dist(*left) <= threshold) && (!right || col.dist(*right) <= threshold);
        };
        if (within(proposed)) {
            pending.emplace_back(e, proposed);
            return;
        }
        double lo = 0.0, hi = 1.0;
        for (int i = 0; i < 12; ++i) {
            double mid = (lo + hi) * 0.5;
            if (within(Col::lerp(e->c, proposed, mid))) lo = mid;
            else hi = mid;
        }
        pending.emplace_back(e, Col::lerp(e->c, proposed, lo));
    }

    void commit() const {
        for (auto const& item : pending) item.first->c = item.second;
    }
};
}

void Complex::apply_line_color_rule() {
    double f1 = std::max(-1.0, std::min(1.0, line_blend_1));
    double f2 = std::max(-1.0, std::min(1.0, line_blend_2));
    double f3 = std::max(-1.0, std::min(1.0, line_blend_3));
    double nf1 = std::max(-1.0, std::min(1.0, nonline_blend_1));
    double nf2 = std::max(-1.0, std::min(1.0, nonline_blend_2));
    double nf3 = std::max(-1.0, std::min(1.0, nonline_blend_3));
    const bool has_line = (f1 != 0.0 || f2 != 0.0 || f3 != 0.0);
    const bool has_nonline = (nf1 != 0.0 || nf2 != 0.0 || nf3 != 0.0);
    if (!has_line && !has_nonline) return;

    int n1 = std::max(1, line_blend_split);
    int n2 = std::max(n1, line_blend_split_2);
    const double mixlen = std::max(0.1, mix_q) * ev_quant;

    // Snapshot existing nodes so newly created split vertices are not traversed mid-pass.
    static std::vector<Node*> orig_nodes;
    orig_nodes.clear();
    orig_nodes.reserve(nodes.size());
    for (auto n : ns) {
        if (!n->invalid()) orig_nodes.push_back(n);
    }

    static std::vector<Edge*> line_edges;
    static std::vector<Edge*> nonline_edges;
    const double mixlen_sq = mixlen * mixlen;
    const int guard = mix_guard; // bitmask: 1 = length split, 2 = merge_delta_E clamp
    const bool do_len_guard = (guard & 1) != 0;
    const bool do_de_clamp  = (guard & 2) != 0;

    // Classify outgoing non-padding half-edges around node `n` using Contour ΔE (cached `e->line()`).
    auto classify_star = [&](Node* n, bool collect_nonline) {
        line_edges.clear();
        if (collect_nonline) nonline_edges.clear();
        for (auto e : *n) {
            if (!e->t || e->t->invalid()) continue;
            if (!e->j || epadding(e) || jpadding(e)) continue;
            if (e->line()) line_edges.push_back(e);
            else if (collect_nonline) nonline_edges.push_back(e);
        }
    };

    // Pass 1 (Length split guard): Bound spatial color bleed by splitting the two transverse
    // edges incident to n on each blended half-edge e (A->B):
    //  - e->prv (C->A): split e->prv->j (A->C) at distance <= mixlen from A
    //  - sp = e->j->nxt (A->D): split sp (A->D) at distance <= mixlen from A
    // Both splits keep Edge* e and Edge* sp anchored at A while preserving interpolated colors.
    if (do_len_guard) {
        auto split_transverse = [&](Node* n, std::vector<Edge*> const& edges_to_split) {
            for (Edge* e : edges_to_split) {
                if (!e || !e->t || e->t->invalid() || e->n != n) continue;
                if (!e->j || epadding(e) || jpadding(e)) continue;

                // 1) len(e - e->prv) = |A - C|
                if (e->prv && e->prv->j) {
                    Vec2i dv1 = edge_vec_i(e->prv);
                    double d1_sq = (double)dv1.x * (double)dv1.x + (double)dv1.y * (double)dv1.y;
                    if (d1_sq > mixlen_sq) {
                        double len1 = std::sqrt(d1_sq);
                        double ratio = (len1 < 1.5 * mixlen) ? 0.5 : (1.0 - (mixlen / len1));
                        split_edge(e->prv->j, ratio, refract_split_area_min);
                    }
                }

                // 2) len(e->j->nxt->nxt - e->j->nxt) = |D - A|
                Edge* sp = e->sprv();
                if (sp && sp->t && !sp->t->invalid() && sp->nxt && sp->j) {
                    Vec2i dv2 = edge_vec_i(sp);
                    double d2_sq = (double)dv2.x * (double)dv2.x + (double)dv2.y * (double)dv2.y;
                    if (d2_sq > mixlen_sq) {
                        double len2 = std::sqrt(d2_sq);
                        double ratio = (len2 < 1.5 * mixlen) ? 0.5 : (1.0 - (mixlen / len2));
                        split_edge(sp, ratio, refract_split_area_min);
                    }
                }
            }
        };

        for (Node* n : orig_nodes) {
            if (n->invalid()) continue;
            if (automata_scope.active && !automata_scope.contains(*this, n)) continue;

            classify_star(n, has_nonline);

            int cnt = (int)line_edges.size();
            double f = (cnt < n1) ? f1 : (cnt < n2 ? f2 : f3);
            double fn = (cnt < n1) ? nf1 : (cnt < n2 ? nf2 : nf3);
            if (f != 0.0 && !line_edges.empty()) {
                split_transverse(n, line_edges);
            }
            if (has_nonline && fn != 0.0 && !nonline_edges.empty()) {
                split_transverse(n, nonline_edges);
            }
        }
    }

    // Pass 2: Topology is now fixed; accumulate symmetric color deltas in reusable flat arrays
    // indexed by Edge::scratch_stamp / scratch_idx (caching base space coords so to_space runs once).
    struct SpaceDelta {
        Edge* e = nullptr;
        double base0 = 0.0, base1 = 0.0, base2 = 0.0;
        double c0 = 0.0, c1 = 0.0, c2 = 0.0, a = 0.0;
        bool clamp_left = false;  // participated as e      -> check transverse neighbor e->prv->j
        bool clamp_right = false; // participated as sprv() -> check transverse neighbor sp->sprv()
    };
    const int dstamp = ++s_canvas_edge_stamp;
    static std::vector<SpaceDelta> delta_list;
    delta_list.clear();

    auto get_delta = [&](Edge* e) -> SpaceDelta& {
        if (e->scratch_stamp == dstamp) return delta_list[e->scratch_idx];
        int id = (int)delta_list.size();
        e->scratch_stamp = dstamp;
        e->scratch_idx = id;
        SpaceDelta sd;
        sd.e = e;
        e->c.to_space(sd.base0, sd.base1, sd.base2);
        delta_list.push_back(sd);
        return delta_list.back();
    };

    const double mixlen_guard_sq = (mixlen * 1.05) * (mixlen * 1.05);

    auto accum_edges = [&](std::vector<Edge*> const& edges_to_mix, double factor) {
        for (Edge* e : edges_to_mix) {
            Edge* sp = e->sprv();
            if (!sp || !sp->t || sp->t->invalid()) continue;
            if (do_len_guard) {
                Vec2i dv1 = edge_vec_i(e->prv);
                Vec2i dv2 = edge_vec_i(sp);
                double d1_sq = (double)dv1.x * (double)dv1.x + (double)dv1.y * (double)dv1.y;
                double d2_sq = (double)dv2.x * (double)dv2.x + (double)dv2.y * (double)dv2.y;
                if (d1_sq > mixlen_guard_sq || d2_sq > mixlen_guard_sq) continue;
            }

            // Ensure both slots exist before taking references (push_back could reallocate delta_list)
            get_delta(e);
            get_delta(sp);
            SpaceDelta& u0 = delta_list[e->scratch_idx];
            SpaceDelta& u1 = delta_list[sp->scratch_idx];
            double df0, df1, df2;
            Col::space_diff(u0.base0, u0.base1, u0.base2, u1.base0, u1.base1, u1.base2, df0, df1, df2);
            double d0 = df0 * factor;
            double d1 = df1 * factor;
            double d2 = df2 * factor;
            double da = (factor > 0.0) ? ((sp->c.a - e->c.a) * factor) : 0.0;
            u0.c0 += d0; u0.c1 += d1; u0.c2 += d2; u0.a += da;
            u1.c0 -= d0; u1.c1 -= d1; u1.c2 -= d2; u1.a -= da;
            u0.clamp_left = true;
            u1.clamp_right = true;
        }
    };

    for (Node* n : orig_nodes) {
        if (n->invalid()) continue;
        if (automata_scope.active && !automata_scope.contains(*this, n)) continue;

        classify_star(n, has_nonline);

        // Color rule in active color space: symmetric lerp between e->c and e->sprv()->c,
        // tiered by the node's outgoing Contour ΔE line count `cnt` against Line splits (n1, n2):
        //  - cnt < n1      -> line_blend_1 (on e->line()), nonline_blend_1 (on !e->line())
        //  - n1 <= cnt < n2 -> line_blend_2 (on e->line()), nonline_blend_2 (on !e->line())
        //  - cnt >= n2     -> line_blend_3 (on e->line()), nonline_blend_3 (on !e->line())
        int cnt = (int)line_edges.size();
        double f = (cnt < n1) ? f1 : (cnt < n2 ? f2 : f3);
        double fn = (cnt < n1) ? nf1 : (cnt < n2 ? nf2 : nf3);
        if (f != 0.0 && !line_edges.empty()) {
            accum_edges(line_edges, f);
        }
        if (has_nonline && fn != 0.0 && !nonline_edges.empty()) {
            accum_edges(nonline_edges, fn);
        }
    }

    // Pass 2b (Merge ΔE clamp guard): if a transverse neighbor satisfied dist < merge_color_dist_th
    // before mixing, clamp the mixing ray (base + t * delta) so dist <= merge_color_dist_th holds.
    // Evaluated against unmodified neighbor colors before any e->c is written.
    const bool clamp_merge = do_de_clamp && merge_color_dist_th > 0.0;
    ColorWriteback output(clamp_merge && !Col::shared_coordinates() ? merge_color_dist_th : 0.0);
    if (clamp_merge && Col::shared_coordinates()) {
        const double space_scale = Col::metric_scale();
        const double R = merge_color_dist_th / space_scale;
        const double R_sq = R * R;

        auto ray_sphere_t = [&](SpaceDelta const& sd, Edge const* nb) -> double {
            if (!nb || !nb->t || nb->t->invalid() || nb->t->type == Tri::Padding) return 1.0;
            double q0, q1, q2;
            nb->c.to_space(q0, q1, q2);
            double w0 = sd.base0 - q0;
            double w1 = sd.base1 - q1;
            double w2 = sd.base2 - q2;
            double w_sq = w0 * w0 + w1 * w1 + w2 * w2;
            // Only constrain if dist(before, neighbor) < merge_delta_E was true
            if (w_sq >= R_sq) return 1.0;

            double v0 = w0 + sd.c0;
            double v1 = w1 + sd.c1;
            double v2 = w2 + sd.c2;
            double v_sq = v0 * v0 + v1 * v1 + v2 * v2;
            if (v_sq <= R_sq) return 1.0;

            double a = sd.c0 * sd.c0 + sd.c1 * sd.c1 + sd.c2 * sd.c2;
            if (a <= 1e-24) return 1.0;
            double b = w0 * sd.c0 + w1 * sd.c1 + w2 * sd.c2;
            double c = w_sq - R_sq; // < 0
            double disc = b * b - a * c;
            if (disc < 0.0) disc = 0.0;
            double t = (-b + std::sqrt(disc)) / a;
            if (t < 0.0) t = 0.0;
            if (t > 1.0) t = 1.0;
            return t;
        };

        for (auto& sd : delta_list) {
            Edge* e = sd.e;
            if (!e || !e->t || e->t->invalid()) continue;
            double t_max = 1.0;
            if (sd.clamp_left && e->prv) {
                t_max = std::min(t_max, ray_sphere_t(sd, e->prv->j));
            }
            if (sd.clamp_right) {
                t_max = std::min(t_max, ray_sphere_t(sd, e->sprv()));
            }
            if (t_max < 1.0) {
                sd.c0 *= t_max;
                sd.c1 *= t_max;
                sd.c2 *= t_max;
                sd.a  *= t_max;
            }
        }
    }

    for (auto const& sd : delta_list) {
        Edge* e = sd.e;
        if (!e || !e->t || e->t->invalid()) continue;
        output.write(sd, Col::from_space(
            sd.base0 + sd.c0,
            sd.base1 + sd.c1,
            sd.base2 + sd.c2,
            e->c.a + sd.a,
            &sphere_walk
        ));
    }
    output.commit();
}

void Complex::apply_harmonic_star_color_rule(bool reuse_contours, bool fast) {
    const double c_contrast     = std::max(-1.0, std::min(1.0, harmonic_contrast));
    const double c_contrast_len = std::max(-10.0, std::min(10.0, harmonic_contrast_len));
    const int contrast_len_mode = (harmonic_contrast_len_mode >= 0 && harmonic_contrast_len_mode <= 3)
                                  ? harmonic_contrast_len_mode : 0;
    const double inv_l_ref      = 1.0 / (std::max(0.1, refract_q) * ev_quant);
    const double c_weld         = std::max(0.0,  std::min(1.0, harmonic_star_weld));
    const double c_lap       = std::max(0.0,  std::min(1.0, harmonic_laplace));
    const double c_lap_inner = std::max(0.0,  std::min(1.0, harmonic_laplace_inner));
    const int lap_mask       = harmonic_laplace_mask & 15;
    const bool lap_along     = (c_lap > 0.0) && ((lap_mask & 1) != 0);
    const bool lap_free      = (c_lap > 0.0) && ((lap_mask & 4) != 0);
    const bool lap_inner     = (c_lap_inner > 0.0);
    const bool lap_inner_contrast = lap_inner && ((lap_mask & 8) != 0);
    const bool any_lap       = lap_along || lap_free || lap_inner;
    if (c_contrast == 0.0 && c_weld == 0.0 && !any_lap) return;

    const double PI = 3.14159265358979323846;
    const double mixlen = std::max(0.1, mix_q) * ev_quant;
    const double mixlen_sq = mixlen * mixlen;
    const double mixlen_guard_sq = (mixlen * 1.05) * (mixlen * 1.05);
    const int guard = mix_guard; // bitmask: 1 = length split, 2 = merge_delta_E clamp
    const bool do_len_guard = (guard & 1) != 0;
    const bool do_de_clamp  = (guard & 2) != 0;

    const double space_scale = Col::metric_scale();

    static std::vector<Node*> orig_nodes;
    orig_nodes.clear();
    orig_nodes.reserve(nodes.size());
    for (auto n : ns) {
        if (!n->invalid()) orig_nodes.push_back(n);
    }

    // Pass 1 (Length split guard): split long transverse edges incident to contour edges
    if (do_len_guard && c_contrast != 0.0) {
        reuse_contours = false; // Splits can reassign corner colors before accumulation.
        static std::vector<Edge*> line_edges;
        for (Node* n : orig_nodes) {
            if (n->invalid()) continue;
            if (automata_scope.active && !automata_scope.contains(*this, n)) continue;
            line_edges.clear();
            for (auto e : *n) {
                if (!e->t || e->t->invalid() || !e->j || epadding(e) || jpadding(e)) continue;
                if (e->line()) line_edges.push_back(e);
            }
            for (Edge* e : line_edges) {
                if (!e || !e->t || e->t->invalid() || e->n != n) continue;
                if (!e->j || epadding(e) || jpadding(e)) continue;
                if (e->prv && e->prv->j) {
                    Vec2i dv1 = edge_vec_i(e->prv);
                    double d1_sq = (double)dv1.x * (double)dv1.x + (double)dv1.y * (double)dv1.y;
                    if (d1_sq > mixlen_sq) {
                        double len1 = std::sqrt(d1_sq);
                        double ratio = (len1 < 1.5 * mixlen) ? 0.5 : (1.0 - (mixlen / len1));
                        split_edge(e->prv->j, ratio, refract_split_area_min);
                    }
                }
                Edge* sp = e->sprv();
                if (sp && sp->t && !sp->t->invalid() && sp->nxt && sp->j) {
                    Vec2i dv2 = edge_vec_i(sp);
                    double d2_sq = (double)dv2.x * (double)dv2.x + (double)dv2.y * (double)dv2.y;
                    if (d2_sq > mixlen_sq) {
                        double len2 = std::sqrt(d2_sq);
                        double ratio = (len2 < 1.5 * mixlen) ? 0.5 : (1.0 - (mixlen / len2));
                        split_edge(sp, ratio, refract_split_area_min);
                    }
                }
            }
        }
    }

    // Pass 2: Synchronous accumulation across all 3 orthogonal terms:
    //  1) Contour contrast across e->line() (Contour ΔE)
    //  2) Star weld on !e->line() (angle- or area-weighted convex combination around node)
    //  3) Interior Laplace (strictly 1-ring Laplacian within each !line sector)
    struct SpaceDelta {
        Edge* e = nullptr;
        int sector_id = -1;
        double c0 = 0.0, c1 = 0.0, c2 = 0.0, a = 0.0;
        uint8_t clamp_left = 0;
        uint8_t clamp_right = 0;
    };
    const int dstamp = ++s_canvas_edge_stamp;
    static std::vector<SpaceDelta> delta_list;
    delta_list.clear();
    delta_list.reserve(trigons.size() * 3);
    int next_sector_id = 0;

    // Edge::o holds metric coordinates before this pass. Reuse them when
    // coordinates match; otherwise cache active_space coordinates directly in
    // Edge::o stamped with dstamp (clearing oklab_valid when overwriting).
    const bool shared = Col::shared_coordinates();
    const bool periodic = Col::periodic();
    reuse_contours = reuse_contours && shared;

    auto ensure_edge_space = [&](Edge* e) {
        if (e->scratch_stamp == dstamp) return;
        e->scratch_stamp = dstamp;
        e->scratch_idx = -1; // opp_idx (-1 = none)
        if (!(reuse_contours && e->contour_space_valid)) {
            e->c.to_space(e->o[0], e->o[1], e->o[2], fast);
            e->oklab_valid = false;
        }
    };

    auto read_base = [&](Edge* e, double& b0, double& b1, double& b2) {
        ensure_edge_space(e);
        b0 = e->o[0]; b1 = e->o[1]; b2 = e->o[2];
    };

    struct OppColor {
        double c0 = 0.0, c1 = 0.0, c2 = 0.0, a = 0.0;
    };
    static std::vector<OppColor> opp_colors;
    opp_colors.clear();

    auto read_opp = [&](Edge const* h, double& o0, double& o1, double& o2, double& oa) -> bool {
        if (!h || h->scratch_stamp != dstamp) return false;
        int oi = h->scratch_idx;
        if (oi < 0) return false;
        OppColor const& oc = opp_colors[oi];
        o0 = oc.c0; o1 = oc.c1; o2 = oc.c2; oa = oc.a;
        return true;
    };

    // Per-star reusable scratch buffers (stack fast path for deg <= 32)
    static std::vector<Edge*>   heap_star;
    static std::vector<uint8_t> heap_valid;
    static std::vector<uint8_t> heap_isline;
    static std::vector<uint8_t> heap_touched;
    static std::vector<uint8_t> heap_clamp_l;
    static std::vector<uint8_t> heap_clamp_r;
    static std::vector<double>  heap_s0, heap_s1, heap_s2;
    static std::vector<double>  heap_d0, heap_d1, heap_d2, heap_da;
    static std::vector<double>  heap_abx, heap_aby, heap_tri_area;
    static std::vector<double>  heap_theta, heap_elen, heap_elen_ac, heap_cot_ab, heap_cot_ca;
    static std::vector<int>     heap_sec;
    static std::vector<int>     heap_topo_sec;
    static std::vector<int>     heap_didx;

    // Compact deferred buffer ONLY for lap_inner_contrast rays on contour nodes.
    // All interior nodes (lap_free), all lap_along rays, and all non-contrast lap_inner
    // rays finish inline during Pass 2a with zero deferred memory traffic.
    struct LapInnerRay {
        Edge* e_nxt;
        Edge* e_j;   // non-null only for interior support rays with valid j
        Edge* ek;
        Edge* ekm;   // non-null only for interior support rays
        double w;
    };
    struct LapInnerSector {
        int ray_start, ray_count;
        int dst_start, dst_count;
    };
    static std::vector<LapInnerRay>    lap_inner_rays;
    static std::vector<LapInnerSector> lap_inner_sectors;
    static std::vector<int>            lap_sector_deltas;
    lap_inner_rays.clear();
    lap_inner_sectors.clear();
    lap_sector_deltas.clear();

    // Contour rays and padding delimit runs. Keep the cyclic traversal order
    // for Laplace so it uses exactly the same tip split as the gamut walk.
    struct StarSectors {
        std::vector<int> order, ends;
        int first_break, breaks, lines;

        void classify(Edge** star, int deg, uint8_t* valid, uint8_t* line) {
            first_break = -1;
            breaks = lines = 0;
            for (int i = 0; i < deg; ++i) {
                Edge* e = star[i];
                valid[i] = e && e->t && !e->t->invalid() && !epadding(e);
                line[i] = valid[i] && e->j && !jpadding(e) && e->line();
                lines += line[i];
            }
            for (int i = 0; i < deg; ++i) {
                if (!valid[i] || !valid[i ? i - 1 : deg - 1] || line[i]) {
                    ++breaks;
                    if (first_break < 0 && valid[i]) first_break = i;
                }
            }
        }

        // Sector IDs for the walk are global across stars. Topological IDs
        // are local and keep the two banks of a one-line tip together.
        int partition(int deg, const uint8_t* valid, const uint8_t* line,
                      const double* theta, int* sector, int offset, int* topo = nullptr) {
            order.clear();
            ends.clear();
            if (!breaks) {
                std::fill_n(sector, deg, offset);
                if (topo) std::fill_n(topo, deg, 0);
                return 1;
            }
            int count = 0;
            int k = first_break < 0 ? 0 : first_break;
            for (int pos = 0; pos < deg; ++pos) {
                if (!valid[k]) {
                    sector[k] = -1;
                    if (topo) topo[k] = -1;
                } else {
                    if (pos == 0 || line[k] || !valid[k ? k - 1 : deg - 1]) {
                        if (count) ends.push_back((int)order.size());
                        ++count;
                    }
                    order.push_back(k);
                    sector[k] = offset + count - 1;
                    if (topo) topo[k] = count - 1;
                }
                if (++k == deg) k = 0;
            }
            if (breaks == 1 && (int)order.size() == deg && deg >= 2) {
                double acc = 0.0;
                int split = 0;
                while (split < deg && acc + 0.5 * theta[order[split]] < M_PI) {
                    acc += theta[order[split++]];
                }
                if (split > 0 && split < deg) {
                    ends.push_back(split);
                    for (int m = split; m < deg; ++m) ++sector[order[m]];
                }
            }
            if (count) ends.push_back((int)order.size());
            return count;
        }
    };
    static StarSectors sectors;
    static std::vector<double>  heap_sec_w, heap_sec_c0, heap_sec_c1, heap_sec_c2, heap_sec_ca;
    static std::vector<double>  heap_sec_d0, heap_sec_d1, heap_sec_d2, heap_sec_da;
    static std::vector<int>     heap_sec_cnt, heap_sec_opp;
    static std::vector<double>  heap_sec_rho;
    static std::vector<int>     heap_sec_ilen_cnt;

    // Pass 2a (Unified star pass):
    // Gather each star ONCE, deduplicate ray vectors/lengths and consecutive identical
    // color conversions, cache SpaceDelta base coords for 100% hit rate in Pass 2b Laplace,
    // compute opp_colors (for lap_inner_contrast) inline without a duplicate star walk,
    // and accumulate Term 1 (Contrast) + Term 2 (Star weld) in stack-local buffers.
    for (Node* n : orig_nodes) {
        if (n->invalid()) continue;
        const bool in_scope = !automata_scope.active || automata_scope.contains(*this, n);
        if (!in_scope && !lap_inner_contrast) continue;

        Edge* stack_star[32];
        heap_star.clear();
        int deg = 0;
        for (auto e : *n) {
            if (deg < 32) {
                stack_star[deg++] = e;
            } else {
                if (heap_star.empty()) heap_star.assign(stack_star, stack_star + 32);
                heap_star.push_back(e);
                ++deg;
            }
        }
        if (deg == 0) continue;
        Edge** star = heap_star.empty() ? stack_star : heap_star.data();

        uint8_t stack_valid[32], stack_isline[32];
        uint8_t stack_touched[32], stack_clamp_l[32], stack_clamp_r[32];
        double stack_s0[32], stack_s1[32], stack_s2[32];
        double stack_d0[32], stack_d1[32], stack_d2[32], stack_da[32];
        double stack_abx[32], stack_aby[32], stack_tri_area[32];
        double stack_theta[32], stack_elen[32], stack_elen_ac[32];
        double stack_cot_ab[32], stack_cot_ca[32];
        int stack_sec[32], stack_topo_sec[32], stack_didx[32];

        uint8_t* valid     = stack_valid;
        uint8_t* is_line   = stack_isline;
        uint8_t* touched_k = stack_touched;
        uint8_t* clamp_l   = stack_clamp_l;
        uint8_t* clamp_r   = stack_clamp_r;
        double* s0         = stack_s0;
        double* s1         = stack_s1;
        double* s2         = stack_s2;
        double* d0         = stack_d0;
        double* d1         = stack_d1;
        double* d2         = stack_d2;
        double* da         = stack_da;
        double* ab_x       = stack_abx;
        double* ab_y       = stack_aby;
        double* tri_area   = stack_tri_area;
        double* theta      = stack_theta;
        double* edge_len   = stack_elen;
        double* edge_len_ac = stack_elen_ac;
        double* cot_ab     = stack_cot_ab;
        double* cot_ca     = stack_cot_ca;
        int* wedge_sec     = stack_sec;
        int* topo_sec      = stack_topo_sec;
        int* didx          = stack_didx;

        if (deg > 32) {
            heap_valid.resize(deg);
            heap_isline.resize(deg);
            heap_touched.resize(deg);
            heap_clamp_l.resize(deg);
            heap_clamp_r.resize(deg);
            heap_s0.resize(deg); heap_s1.resize(deg); heap_s2.resize(deg);
            heap_d0.resize(deg); heap_d1.resize(deg); heap_d2.resize(deg); heap_da.resize(deg);
            heap_abx.resize(deg); heap_aby.resize(deg); heap_tri_area.resize(deg);
            heap_theta.resize(deg);
            heap_elen.resize(deg); heap_elen_ac.resize(deg);
            heap_cot_ab.resize(deg); heap_cot_ca.resize(deg);
            heap_sec.resize(deg);
            heap_topo_sec.resize(deg);
            heap_didx.resize(deg);
            valid       = heap_valid.data();
            is_line     = heap_isline.data();
            touched_k   = heap_touched.data();
            clamp_l     = heap_clamp_l.data();
            clamp_r     = heap_clamp_r.data();
            s0 = heap_s0.data(); s1 = heap_s1.data(); s2 = heap_s2.data();
            d0 = heap_d0.data(); d1 = heap_d1.data(); d2 = heap_d2.data(); da = heap_da.data();
            ab_x = heap_abx.data(); ab_y = heap_aby.data(); tri_area = heap_tri_area.data();
            theta       = heap_theta.data();
            edge_len    = heap_elen.data();
            edge_len_ac = heap_elen_ac.data();
            cot_ab      = heap_cot_ab.data();
            cot_ca      = heap_cot_ca.data();
            wedge_sec   = heap_sec.data();
            topo_sec    = heap_topo_sec.data();
            didx        = heap_didx.data();
        }

        sectors.classify(star, deg, valid, is_line);
        if (!in_scope && !sectors.lines) continue;

        const int break_count = sectors.breaks;
        const int first_break = sectors.first_break;
        const bool need_angles = (break_count == 1);
        const bool need_weights = in_scope && (break_count ? lap_inner : lap_free);
        const bool need_lengths = in_scope || break_count == 1;

        // First micro-pass over star rays: compute outgoing ray vector ab and length ONCE per ray,
        // and deduplicate base color conversions across consecutive identical wedges.
        bool has_prev_col = false;
        double prev_pr = 0.0, prev_pg = 0.0, prev_pb = 0.0;
        double prev_s0 = 0.0, prev_s1 = 0.0, prev_s2 = 0.0;
        for (int i = 0; i < deg; ++i) {
            if (!valid[i]) {
                ab_x[i] = 0.0; ab_y[i] = 0.0;
                edge_len[i] = 0.0;
                continue;
            }
            Edge* e = star[i];
            Vec2 ab = Vec2(edge_vec_i(e));
            ab_x[i] = ab.x;
            ab_y[i] = ab.y;
            edge_len[i] = need_lengths ? std::sqrt(ab.x * ab.x + ab.y * ab.y) : 0.0;

            if (e->scratch_stamp == dstamp) {
                s0[i] = e->o[0]; s1[i] = e->o[1]; s2[i] = e->o[2];
                prev_pr = e->c.r * e->c.a;
                prev_pg = e->c.g * e->c.a;
                prev_pb = e->c.b * e->c.a;
                prev_s0 = s0[i]; prev_s1 = s1[i]; prev_s2 = s2[i];
                has_prev_col = true;
            } else if (reuse_contours && e->contour_space_valid) {
                e->scratch_stamp = dstamp;
                e->scratch_idx = -1;
                s0[i] = e->o[0]; s1[i] = e->o[1]; s2[i] = e->o[2];
                prev_pr = e->c.r * e->c.a;
                prev_pg = e->c.g * e->c.a;
                prev_pb = e->c.b * e->c.a;
                prev_s0 = s0[i]; prev_s1 = s1[i]; prev_s2 = s2[i];
                has_prev_col = true;
            } else {
                double pr = e->c.r * e->c.a;
                double pg = e->c.g * e->c.a;
                double pb = e->c.b * e->c.a;
                e->scratch_stamp = dstamp;
                e->scratch_idx = -1;
                if (!periodic && has_prev_col && pr == prev_pr && pg == prev_pg && pb == prev_pb) {
                    s0[i] = prev_s0; s1[i] = prev_s1; s2[i] = prev_s2;
                    e->o[0] = prev_s0; e->o[1] = prev_s1; e->o[2] = prev_s2;
                } else {
                    e->c.to_space(s0[i], s1[i], s2[i], fast);
                    e->o[0] = s0[i]; e->o[1] = s1[i]; e->o[2] = s2[i];
                    prev_pr = pr; prev_pg = pg; prev_pb = pb;
                    prev_s0 = s0[i]; prev_s1 = s1[i]; prev_s2 = s2[i];
                    has_prev_col = true;
                }
                e->oklab_valid = false;
            }
        }

        // Second micro-pass over star wedges: reuse ab[i+1] as ac[i] on interior rays (bit-identical!),
        // compute triangle area, angles (only on 1-line tips), and Area Laplace half-weights.
        for (int i = 0; i < deg; ++i) {
            if (!valid[i]) {
                tri_area[i] = 0.0;
                theta[i] = 0.0;
                edge_len_ac[i] = 0.0;
                cot_ab[i] = 0.0;
                cot_ca[i] = 0.0;
                continue;
            }
            Edge* e = star[i];
            int ip = (i + 1 == deg) ? 0 : i + 1;
            double abx = ab_x[i], aby = ab_y[i];
            double lab = edge_len[i];
            double acx, acy, lac;
            if (valid[ip] && e->prv->j == star[ip]) {
                acx = ab_x[ip];
                acy = ab_y[ip];
                lac = edge_len[ip];
            } else {
                Vec2 ca = Vec2(edge_vec_i(e->prv));
                acx = -ca.x;
                acy = -ca.y;
                lac = need_lengths ? std::sqrt(acx * acx + acy * acy) : 0.0;
            }
            edge_len_ac[i] = lac;

            double area2 = abx * acy - aby * acx;
            double abs_area2 = std::fabs(area2);
            double ta = 0.5 * abs_area2;
            tri_area[i] = std::max(1e-6, ta);

            if (need_angles && lab > 1e-12 && lac > 1e-12) {
                double inv = 1.0 / (lab * lac);
                double sin_t = std::max(0.0, area2 * inv);
                double cos_t = (abx * acx + aby * acy) * inv;
                theta[i] = std::atan2(sin_t, cos_t);
            } else {
                theta[i] = 0.0;
            }

            // Area-weighted 1-ring diffusion: 0.5 * (Area(T_left) + Area(T_right)).
            // A wedge bounded by two contours contributes no interior half-weights.
            const bool use_weights = need_weights && !(is_line[i] && is_line[ip]);
            if (use_weights) {
                cot_ab[i] = 0.5 * ta;
                cot_ca[i] = 0.5 * ta;
            } else {
                cot_ab[i] = 0.0;
                cot_ca[i] = 0.0;
            }
        }

        const int sec_offset = next_sector_id;
        const int num_topo_sec = sectors.partition(deg, valid, is_line, theta, wedge_sec,
                                                    sec_offset, topo_sec);
        const int num_walk_sec = break_count ? (int)sectors.ends.size() : 1;
        if (in_scope) {
            next_sector_id += num_walk_sec;
        }

        // Stack-backed sector scratch arrays (heap fallback only for > 32 sectors)
        const int max_sec = std::max(num_walk_sec, num_topo_sec);
        double stack_sec_w[32], stack_sec_c0[32], stack_sec_c1[32], stack_sec_c2[32], stack_sec_ca[32];
        double stack_sec_d0[32], stack_sec_d1[32], stack_sec_d2[32], stack_sec_da[32];
        double stack_sec_rho[32];
        int stack_sec_cnt[32], stack_sec_opp[32], stack_sec_ilen_cnt[32];
        double *sec_w = stack_sec_w, *sec_c0 = stack_sec_c0, *sec_c1 = stack_sec_c1,
               *sec_c2 = stack_sec_c2, *sec_ca = stack_sec_ca;
        double *sec_d0 = stack_sec_d0, *sec_d1 = stack_sec_d1, *sec_d2 = stack_sec_d2, *sec_da = stack_sec_da;
        double *sec_rho = stack_sec_rho;
        int *sec_cnt = stack_sec_cnt, *sec_opp_idx = stack_sec_opp, *sec_ilen_cnt = stack_sec_ilen_cnt;
        if (max_sec > 32) {
            heap_sec_w.resize(max_sec); heap_sec_c0.resize(max_sec); heap_sec_c1.resize(max_sec);
            heap_sec_c2.resize(max_sec); heap_sec_ca.resize(max_sec);
            heap_sec_d0.resize(max_sec); heap_sec_d1.resize(max_sec); heap_sec_d2.resize(max_sec); heap_sec_da.resize(max_sec);
            heap_sec_rho.resize(max_sec);
            heap_sec_cnt.resize(max_sec); heap_sec_opp.resize(max_sec); heap_sec_ilen_cnt.resize(max_sec);
            sec_w = heap_sec_w.data(); sec_c0 = heap_sec_c0.data(); sec_c1 = heap_sec_c1.data();
            sec_c2 = heap_sec_c2.data(); sec_ca = heap_sec_ca.data();
            sec_d0 = heap_sec_d0.data(); sec_d1 = heap_sec_d1.data(); sec_d2 = heap_sec_d2.data(); sec_da = heap_sec_da.data();
            sec_rho = heap_sec_rho.data();
            sec_cnt = heap_sec_cnt.data(); sec_opp_idx = heap_sec_opp.data(); sec_ilen_cnt = heap_sec_ilen_cnt.data();
        }

        // Inline contrast-sector opp_colors computation (eliminates the duplicate full-mesh pre-pass).
        // When break_count >= 2 and harmonic_weight_mode == 1 (Area), the unnormalized sector sums
        // match Term 1's sector sums identically and are reused below without re-accumulating.
        bool reused_sec_sums = false;
        if (lap_inner_contrast && sectors.lines > 0 && deg >= 2 && num_walk_sec >= 2) {
            std::fill_n(sec_w, num_walk_sec, 0.0);
            std::fill_n(sec_c0, num_walk_sec, 0.0);
            std::fill_n(sec_c1, num_walk_sec, 0.0);
            std::fill_n(sec_c2, num_walk_sec, 0.0);
            std::fill_n(sec_ca, num_walk_sec, 0.0);
            if (!periodic) {
                double tot_w = 0.0, tot_c0 = 0.0, tot_c1 = 0.0, tot_c2 = 0.0, tot_ca = 0.0;

                for (int i = 0; i < deg; ++i) {
                    if (!valid[i]) continue;
                    int s = wedge_sec[i] - sec_offset;
                    if (s < 0) continue;
                    double w = tri_area[i];
                    double a_i = star[i]->c.a;
                    sec_w[s]  += w;
                    sec_c0[s] += w * s0[i];
                    sec_c1[s] += w * s1[i];
                    sec_c2[s] += w * s2[i];
                    sec_ca[s] += w * a_i;
                    tot_w  += w;
                    tot_c0 += w * s0[i];
                    tot_c1 += w * s1[i];
                    tot_c2 += w * s2[i];
                    tot_ca += w * a_i;
                }

                for (int s = 0; s < num_walk_sec; ++s) {
                    double ow = tot_w - sec_w[s];
                    if (ow > 1e-12) {
                        double inv = 1.0 / ow;
                        sec_opp_idx[s] = (int)opp_colors.size();
                        opp_colors.push_back({
                            (tot_c0 - sec_c0[s]) * inv,
                            (tot_c1 - sec_c1[s]) * inv,
                            (tot_c2 - sec_c2[s]) * inv,
                            (tot_ca - sec_ca[s]) * inv
                        });
                    } else {
                        sec_opp_idx[s] = -1;
                    }
                }

                if (in_scope && break_count >= 2 && num_topo_sec == num_walk_sec) {
                    reused_sec_sums = true;
                }
            } else {
                // Anchored periodic sector means, then anchored periodic mean over all other sectors.
                std::fill_n(sec_cnt, num_walk_sec, 0);
                for (int i = 0; i < deg; ++i) {
                    if (!valid[i]) continue;
                    int s = wedge_sec[i] - sec_offset;
                    if (s < 0) continue;
                    double w = tri_area[i];
                    sec_w[s]  += w;
                    sec_ca[s] += w * star[i]->c.a;
                    if (sec_cnt[s] == 0) {
                        sec_d0[s] = s0[i]; sec_d1[s] = s1[i]; sec_d2[s] = s2[i];
                        sec_cnt[s] = 1;
                    } else {
                        double df0, df1, df2;
                        Col::space_diff(sec_d0[s], sec_d1[s], sec_d2[s], s0[i], s1[i], s2[i], df0, df1, df2);
                        sec_c0[s] += w * df0;
                        sec_c1[s] += w * df1;
                        sec_c2[s] += w * df2;
                    }
                }
                for (int s = 0; s < num_walk_sec; ++s) {
                    if (sec_w[s] > 1e-12) {
                        double inv = 1.0 / sec_w[s];
                        sec_c0[s] = sec_d0[s] + sec_c0[s] * inv;
                        sec_c1[s] = sec_d1[s] + sec_c1[s] * inv;
                        sec_c2[s] = sec_d2[s] + sec_c2[s] * inv;
                        Col::space_wrap(sec_c0[s], sec_c1[s], sec_c2[s]);
                        sec_ca[s] *= inv;
                    }
                }
                for (int s = 0; s < num_walk_sec; ++s) {
                    double ow = 0.0, oc0 = 0.0, oc1 = 0.0, oc2 = 0.0, oca = 0.0;
                    double ref0 = 0.0, ref1 = 0.0, ref2 = 0.0;
                    bool has_ref = false;
                    for (int t = 0; t < num_walk_sec; ++t) {
                        if (t == s || sec_w[t] <= 1e-12) continue;
                        double wt = sec_w[t];
                        ow += wt;
                        oca += wt * sec_ca[t];
                        if (!has_ref) {
                            ref0 = sec_c0[t]; ref1 = sec_c1[t]; ref2 = sec_c2[t];
                            has_ref = true;
                        } else {
                            double df0, df1, df2;
                            Col::space_diff(ref0, ref1, ref2, sec_c0[t], sec_c1[t], sec_c2[t], df0, df1, df2);
                            oc0 += wt * df0;
                            oc1 += wt * df1;
                            oc2 += wt * df2;
                        }
                    }
                    if (ow > 1e-12) {
                        double inv = 1.0 / ow;
                        double m0 = ref0 + oc0 * inv, m1 = ref1 + oc1 * inv, m2 = ref2 + oc2 * inv;
                        Col::space_wrap(m0, m1, m2);
                        sec_opp_idx[s] = (int)opp_colors.size();
                        opp_colors.push_back({m0, m1, m2, oca * inv});
                    } else {
                        sec_opp_idx[s] = -1;
                    }
                }
            }

            for (int i = 0; i < deg; ++i) {
                if (!valid[i]) continue;
                int s = wedge_sec[i] - sec_offset;
                if (s < 0) continue;
                int oi = sec_opp_idx[s];
                if (oi >= 0) {
                    star[i]->scratch_idx = oi;
                }
            }
        }

        if (!in_scope) continue;

        std::fill_n(d0, deg, 0.0);
        std::fill_n(d1, deg, 0.0);
        std::fill_n(d2, deg, 0.0);
        std::fill_n(da, deg, 0.0);
        std::fill_n(touched_k, deg, (uint8_t)0);
        std::fill_n(clamp_l, deg, (uint8_t)0);
        std::fill_n(clamp_r, deg, (uint8_t)0);

        // --- Term 1: Contour contrast across e->line() (Contour ΔE) ---
        if (c_contrast != 0.0 && c_contrast_len != 0.0 && num_topo_sec > 0 && sectors.lines > 0) {
            std::fill_n(sec_rho, num_topo_sec, 0.0);
            std::fill_n(sec_ilen_cnt, num_topo_sec, 0);
            for (int k = 0; k < deg; ++k) {
                int pm = (k == 0) ? (deg - 1) : (k - 1);
                if (!valid[k] || !valid[pm] || is_line[k]) continue;
                int ls = topo_sec[k];
                if (ls < 0) continue;
                sec_rho[ls] += edge_len[k] * inv_l_ref;
                ++sec_ilen_cnt[ls];
            }
            for (int ls = 0; ls < num_topo_sec; ++ls) {
                if (sec_ilen_cnt[ls] > 0) {
                    sec_rho[ls] /= (double)sec_ilen_cnt[ls];
                }
            }
        }
        int cached_sym_sl = -1, cached_sym_sr = -1;
        double cached_sym_c = 0.0;
        auto contrast_pair_gains = [&](int sl, int sr, double& c_l, double& c_r) {
            if (c_contrast_len == 0.0) {
                c_l = c_contrast;
                c_r = c_contrast;
                return;
            }
            const bool is_power = (contrast_len_mode >= 2);
            const bool is_sym   = (contrast_len_mode == 1 || contrast_len_mode == 3);
            if (is_sym && ((sl == cached_sym_sl && sr == cached_sym_sr) ||
                           (sl == cached_sym_sr && sr == cached_sym_sl))) {
                c_l = cached_sym_c;
                c_r = cached_sym_c;
                return;
            }
            double rho_l = (sl >= 0 && sl < num_topo_sec) ? sec_rho[sl] : 0.0;
            double rho_r = (sr >= 0 && sr < num_topo_sec) ? sec_rho[sr] : 0.0;
            auto mult = [&](double rho) -> double {
                if (rho <= 0.0) return 1.0;
                if (is_power) return std::pow(1.0 + rho, c_contrast_len);
                return (c_contrast_len >= 0.0)
                    ? (1.0 + c_contrast_len * rho)
                    : (1.0 / (1.0 - c_contrast_len * rho));
            };
            auto clamp_c = [](double v) -> double {
                return std::max(-1.0, std::min(1.0, v));
            };
            if (is_sym) {
                double m = mult(0.5 * (rho_l + rho_r));
                c_l = clamp_c(c_contrast * m);
                c_r = c_l;
                cached_sym_sl = sl;
                cached_sym_sr = sr;
                cached_sym_c = c_l;
            } else {
                c_l = clamp_c(c_contrast * mult(rho_l));
                c_r = clamp_c(c_contrast * mult(rho_r));
            }
        };

        if (c_contrast != 0.0 && num_topo_sec >= 2 && sectors.lines > 0) {
            if (!reused_sec_sums) {
                std::fill_n(sec_w, num_topo_sec, 0.0);
                std::fill_n(sec_c0, num_topo_sec, 0.0);
                std::fill_n(sec_c1, num_topo_sec, 0.0);
                std::fill_n(sec_c2, num_topo_sec, 0.0);
                std::fill_n(sec_ca, num_topo_sec, 0.0);
                if (!periodic) {
                    for (int k = 0; k < deg; ++k) {
                        int ls = topo_sec[k];
                        if (ls < 0 || !valid[k]) continue;
                        double w = tri_area[k];
                        sec_w[ls]  += w;
                        sec_c0[ls] += w * s0[k];
                        sec_c1[ls] += w * s1[k];
                        sec_c2[ls] += w * s2[k];
                        sec_ca[ls] += w * star[k]->c.a;
                    }
                    for (int ls = 0; ls < num_topo_sec; ++ls) {
                        if (sec_w[ls] > 1e-12) {
                            double inv_w = 1.0 / sec_w[ls];
                            sec_c0[ls] *= inv_w;
                            sec_c1[ls] *= inv_w;
                            sec_c2[ls] *= inv_w;
                            sec_ca[ls] *= inv_w;
                        }
                    }
                } else {
                    std::fill_n(sec_cnt, num_topo_sec, 0);
                    for (int k = 0; k < deg; ++k) {
                        int ls = topo_sec[k];
                        if (ls < 0 || !valid[k]) continue;
                        double w = tri_area[k];
                        sec_w[ls]  += w;
                        sec_ca[ls] += w * star[k]->c.a;
                        if (sec_cnt[ls] == 0) {
                            sec_d0[ls] = s0[k]; sec_d1[ls] = s1[k]; sec_d2[ls] = s2[k];
                            sec_cnt[ls] = 1;
                        } else {
                            double df0, df1, df2;
                            Col::space_diff(sec_d0[ls], sec_d1[ls], sec_d2[ls], s0[k], s1[k], s2[k], df0, df1, df2);
                            sec_c0[ls] += w * df0;
                            sec_c1[ls] += w * df1;
                            sec_c2[ls] += w * df2;
                        }
                    }
                    for (int ls = 0; ls < num_topo_sec; ++ls) {
                        if (sec_w[ls] > 1e-12) {
                            double inv_w = 1.0 / sec_w[ls];
                            sec_c0[ls] = sec_d0[ls] + sec_c0[ls] * inv_w;
                            sec_c1[ls] = sec_d1[ls] + sec_c1[ls] * inv_w;
                            sec_c2[ls] = sec_d2[ls] + sec_c2[ls] * inv_w;
                            Col::space_wrap(sec_c0[ls], sec_c1[ls], sec_c2[ls]);
                            sec_ca[ls] *= inv_w;
                        }
                    }
                }
            } else {
                for (int ls = 0; ls < num_topo_sec; ++ls) {
                    if (sec_w[ls] > 1e-12) {
                        double inv_w = 1.0 / sec_w[ls];
                        sec_c0[ls] *= inv_w;
                        sec_c1[ls] *= inv_w;
                        sec_c2[ls] *= inv_w;
                        sec_ca[ls] *= inv_w;
                    }
                }
            }
            std::fill_n(sec_d0, num_topo_sec, 0.0);
            std::fill_n(sec_d1, num_topo_sec, 0.0);
            std::fill_n(sec_d2, num_topo_sec, 0.0);
            std::fill_n(sec_da, num_topo_sec, 0.0);
            std::fill_n(sec_cnt, num_topo_sec, 0);

            for (int i = 0; i < deg; ++i) {
                if (!is_line[i]) continue;
                int pm = (i == 0) ? (deg - 1) : (i - 1);
                int sl = topo_sec[i];
                int sr = topo_sec[pm];
                if (sl < 0 || sr < 0 || sl == sr) continue;
                if (sec_w[sl] <= 1e-12 || sec_w[sr] <= 1e-12) continue;

                Edge* e = star[i];
                Edge* sp = e->sprv();
                if (!sp || !sp->t || sp->t->invalid()) continue;
                if (do_len_guard) {
                    double d1_sq = edge_len_ac[i] * edge_len_ac[i];
                    double d2_sq = (star[pm] == sp && valid[pm])
                        ? (edge_len[pm] * edge_len[pm])
                        : Vec2(edge_vec_i(sp)).dot();
                    if (d1_sq > mixlen_guard_sq || d2_sq > mixlen_guard_sq) continue;
                }

                double c_l, c_r;
                contrast_pair_gains(sl, sr, c_l, c_r);
                double diff0, diff1, diff2;
                Col::space_diff(sec_c0[sl], sec_c1[sl], sec_c2[sl], sec_c0[sr], sec_c1[sr], sec_c2[sr], diff0, diff1, diff2);
                double diffa = sec_ca[sr] - sec_ca[sl];
                double da_l = (c_l > 0.0) ? (diffa * c_l) : 0.0;
                double da_r = (c_r > 0.0) ? (diffa * c_r) : 0.0;

                sec_d0[sl] += diff0 * c_l; sec_d1[sl] += diff1 * c_l; sec_d2[sl] += diff2 * c_l; sec_da[sl] += da_l; ++sec_cnt[sl];
                sec_d0[sr] -= diff0 * c_r; sec_d1[sr] -= diff1 * c_r; sec_d2[sr] -= diff2 * c_r; sec_da[sr] -= da_r; ++sec_cnt[sr];

                if (do_de_clamp) {
                    clamp_l[i] = 1;
                    touched_k[i] = 1;
                    clamp_r[pm] = 1;
                    touched_k[pm] = 1;
                }
            }

            for (int k = 0; k < deg; ++k) {
                int ls = topo_sec[k];
                if (ls < 0 || !valid[k] || sec_cnt[ls] <= 0) continue;
                double inv_c = 1.0 / (double)sec_cnt[ls];
                d0[k] += sec_d0[ls] * inv_c;
                d1[k] += sec_d1[ls] * inv_c;
                d2[k] += sec_d2[ls] * inv_c;
                da[k] += sec_da[ls] * inv_c;
                touched_k[k] = 1;
            }
        }

        // --- Term 2: Star weld (area-weighted convex smoothing across !e->line() edges) ---
        if (c_weld > 0.0 && deg > 1) {
            for (int k = 0; k < deg; ++k) {
                if (!valid[k]) continue;
                int km = (k == 0) ? (deg - 1) : (k - 1);
                int kp = (k + 1 == deg) ? 0 : (k + 1);
                double w_sum = tri_area[k];
                double n0 = 0.0, n1 = 0.0, n2 = 0.0, na = 0.0;
                bool has_nbr = false;
                if (!is_line[k] && valid[km]) {
                    double w = tri_area[km];
                    double df0, df1, df2;
                    Col::space_diff(s0[k], s1[k], s2[k], s0[km], s1[km], s2[km], df0, df1, df2);
                    n0 += w * df0;
                    n1 += w * df1;
                    n2 += w * df2;
                    na += w * (star[km]->c.a - star[k]->c.a);
                    w_sum += w;
                    has_nbr = true;
                }
                if (kp != km && !is_line[kp] && valid[kp]) {
                    double w = tri_area[kp];
                    double df0, df1, df2;
                    Col::space_diff(s0[k], s1[k], s2[k], s0[kp], s1[kp], s2[kp], df0, df1, df2);
                    n0 += w * df0;
                    n1 += w * df1;
                    n2 += w * df2;
                    na += w * (star[kp]->c.a - star[k]->c.a);
                    w_sum += w;
                    has_nbr = true;
                }
                if (has_nbr && w_sum > 1e-12 && (n0 != 0.0 || n1 != 0.0 || n2 != 0.0 || na != 0.0)) {
                    double sc = c_weld / w_sum;
                    d0[k] += n0 * sc; d1[k] += n1 * sc; d2[k] += n2 * sc; da[k] += na * sc;
                    touched_k[k] = 1;
                }
            }
        }

        // --- Term 3 (Inline): Pure interior Laplace (lap_free), along-contour Laplace (lap_along),
        // and non-contrast inner Laplace execute immediately in stack-local d0..da!
        // Only lap_inner_contrast rays on contour nodes are deferred to Pass 2b. ---
        const int node_sec_start = (int)lap_inner_sectors.size();
        if (any_lap) {
            if (break_count == 0) {
                if (lap_free) {
                    double num0 = 0.0, num1 = 0.0, num2 = 0.0, numA = 0.0, den = 0.0;
                    for (int k = 0; k < deg; ++k) {
                        int km = (k == 0) ? (deg - 1) : (k - 1);
                        double w_e = std::max(0.0, cot_ab[k] + cot_ca[km]);
                        if (w_e <= 1e-12) continue;
                        Edge* e_nxt = star[k]->nxt;
                        Edge* e_j   = star[k]->j;
                        if (!e_nxt || !e_nxt->t || e_nxt->t->invalid()) continue;
                        double b0, b1, b2;
                        read_base(e_nxt, b0, b1, b2);
                        double db0, db1, db2;
                        Col::space_diff(s0[k], s1[k], s2[k], b0, b1, b2, db0, db1, db2);
                        if (e_j && e_j->t && !e_j->t->invalid() && !epadding(e_j)) {
                            double j0, j1, j2, dj0, dj1, dj2;
                            read_base(e_j, j0, j1, j2);
                            Col::space_diff(s0[km], s1[km], s2[km], j0, j1, j2, dj0, dj1, dj2);
                            num0 += 0.5 * w_e * (db0 + dj0);
                            num1 += 0.5 * w_e * (db1 + dj1);
                            num2 += 0.5 * w_e * (db2 + dj2);
                            numA += 0.5 * w_e * ((e_nxt->c.a - star[k]->c.a) + (e_j->c.a - star[km]->c.a));
                        } else {
                            num0 += w_e * db0;
                            num1 += w_e * db1;
                            num2 += w_e * db2;
                            numA += w_e * (e_nxt->c.a - star[k]->c.a);
                        }
                        den += w_e;
                    }
                    if (den <= 1e-12) {
                        for (int k = 0; k < deg; ++k) {
                            int km = (k == 0) ? (deg - 1) : (k - 1);
                            double w_e = 1.0 / std::max(1.0, edge_len[k]);
                            Edge* e_nxt = star[k]->nxt;
                            Edge* e_j   = star[k]->j;
                            if (!e_nxt || !e_nxt->t || e_nxt->t->invalid()) continue;
                            double b0, b1, b2, db0, db1, db2;
                            read_base(e_nxt, b0, b1, b2);
                            Col::space_diff(s0[k], s1[k], s2[k], b0, b1, b2, db0, db1, db2);
                            if (e_j && e_j->t && !e_j->t->invalid() && !epadding(e_j)) {
                                double j0, j1, j2, dj0, dj1, dj2;
                                read_base(e_j, j0, j1, j2);
                                Col::space_diff(s0[km], s1[km], s2[km], j0, j1, j2, dj0, dj1, dj2);
                                num0 += 0.5 * w_e * (db0 + dj0);
                                num1 += 0.5 * w_e * (db1 + dj1);
                                num2 += 0.5 * w_e * (db2 + dj2);
                                numA += 0.5 * w_e * ((e_nxt->c.a - star[k]->c.a) + (e_j->c.a - star[km]->c.a));
                            } else {
                                num0 += w_e * db0;
                                num1 += w_e * db1;
                                num2 += w_e * db2;
                                numA += w_e * (e_nxt->c.a - star[k]->c.a);
                            }
                            den += w_e;
                        }
                    }
                    if (den > 1e-12 && (num0 != 0.0 || num1 != 0.0 || num2 != 0.0 || numA != 0.0)) {
                        double sc = (0.5 * c_lap) / den;
                        double ld0 = num0 * sc, ld1 = num1 * sc, ld2 = num2 * sc, ldA = numA * sc;
                        for (int k = 0; k < deg; ++k) {
                            d0[k] += ld0; d1[k] += ld1; d2[k] += ld2; da[k] += ldA;
                            touched_k[k] = 1;
                        }
                    }
                }
            } else if (first_break >= 0 && (lap_along || lap_inner)) {
                int start = 0;
                for (int end : sectors.ends) {
                    int const* r = sectors.order.data() + start;
                    int L = end - start;
                    start = end;
                    if (L <= 0) continue;

                    double num_a0 = 0.0, num_a1 = 0.0, num_a2 = 0.0, num_aA = 0.0, den_a = 0.0;
                    double num_i0 = 0.0, num_i1 = 0.0, num_i2 = 0.0, num_iA = 0.0, den_i = 0.0;
                    int deferred_ray_start = (int)lap_inner_rays.size();

                    // Start boundary ray r[0]
                    {
                        int k0 = r[0];
                        Edge* ek0 = star[k0];
                        bool is_contour_ray = (is_line[k0] != 0);
                        if (is_contour_ray && lap_along) {
                            Edge* e_nxt = ek0->nxt;
                            if (e_nxt && e_nxt->t && !e_nxt->t->invalid()) {
                                double b0, b1, b2, db0, db1, db2;
                                read_base(e_nxt, b0, b1, b2);
                                double w0 = 1.0 / std::max(1.0, edge_len[k0]);
                                if (w0 > 1e-12) {
                                    Col::space_diff(s0[k0], s1[k0], s2[k0], b0, b1, b2, db0, db1, db2);
                                    num_a0 += w0 * db0;
                                    num_a1 += w0 * db1;
                                    num_a2 += w0 * db2;
                                    num_aA += w0 * (e_nxt->c.a - ek0->c.a);
                                    den_a  += w0;
                                }
                            }
                        } else if (!is_contour_ray && lap_inner) {
                            Edge* e_nxt = ek0->nxt;
                            if (e_nxt && e_nxt->t && !e_nxt->t->invalid()) {
                                double w0 = std::max(0.0, cot_ab[k0]);
                                if (w0 > 1e-12) {
                                    if (lap_inner_contrast) {
                                        lap_inner_rays.push_back({e_nxt, nullptr, ek0, nullptr, w0});
                                    } else {
                                        double b0, b1, b2, db0, db1, db2;
                                        read_base(e_nxt, b0, b1, b2);
                                        Col::space_diff(s0[k0], s1[k0], s2[k0], b0, b1, b2, db0, db1, db2);
                                        num_i0 += w0 * db0;
                                        num_i1 += w0 * db1;
                                        num_i2 += w0 * db2;
                                        num_iA += w0 * (e_nxt->c.a - ek0->c.a);
                                        den_i  += w0;
                                    }
                                }
                            }
                        }
                    }

                    // Interior support rays between adjacent sector wedges r[m-1] and r[m]
                    if (lap_inner) {
                        for (int m = 1; m < L; ++m) {
                            int km = r[m - 1];
                            int k  = r[m];
                            double wm = std::max(0.0, cot_ab[k] + cot_ca[km]);
                            if (wm <= 1e-12) continue;
                            Edge* ek  = star[k];
                            Edge* ekm = star[km];
                            Edge* e_nxt = ek->nxt;
                            Edge* e_j   = ek->j;
                            if (!e_nxt || !e_nxt->t || e_nxt->t->invalid()) continue;
                            bool j_ok = (e_j && e_j->t && !e_j->t->invalid() && !epadding(e_j));
                            if (lap_inner_contrast) {
                                lap_inner_rays.push_back({e_nxt, j_ok ? e_j : nullptr, ek, ekm, wm});
                            } else {
                                double b0, b1, b2, db0, db1, db2;
                                read_base(e_nxt, b0, b1, b2);
                                Col::space_diff(s0[k], s1[k], s2[k], b0, b1, b2, db0, db1, db2);
                                if (j_ok) {
                                    double j0, j1, j2, dj0, dj1, dj2;
                                    read_base(e_j, j0, j1, j2);
                                    Col::space_diff(s0[km], s1[km], s2[km], j0, j1, j2, dj0, dj1, dj2);
                                    num_i0 += 0.5 * wm * (db0 + dj0);
                                    num_i1 += 0.5 * wm * (db1 + dj1);
                                    num_i2 += 0.5 * wm * (db2 + dj2);
                                    num_iA += 0.5 * wm * ((e_nxt->c.a - ek->c.a) + (e_j->c.a - ekm->c.a));
                                } else {
                                    num_i0 += wm * db0;
                                    num_i1 += wm * db1;
                                    num_i2 += wm * db2;
                                    num_iA += wm * (e_nxt->c.a - ek->c.a);
                                }
                                den_i += wm;
                            }
                        }
                    }

                    // End boundary ray C->A of last wedge r[L-1]
                    {
                        int kL = r[L - 1];
                        int next_ray = (kL + 1 == deg) ? 0 : (kL + 1);
                        Edge* ekL = star[kL];
                        bool is_contour_ray = (is_line[next_ray] != 0);
                        if (is_contour_ray && lap_along) {
                            Edge* e_prv = ekL->prv;
                            if (e_prv && e_prv->t && !e_prv->t->invalid()) {
                                double b0, b1, b2, db0, db1, db2;
                                read_base(e_prv, b0, b1, b2);
                                double wL = 1.0 / std::max(1.0, edge_len_ac[kL]);
                                if (wL > 1e-12) {
                                    Col::space_diff(s0[kL], s1[kL], s2[kL], b0, b1, b2, db0, db1, db2);
                                    num_a0 += wL * db0;
                                    num_a1 += wL * db1;
                                    num_a2 += wL * db2;
                                    num_aA += wL * (e_prv->c.a - ekL->c.a);
                                    den_a  += wL;
                                }
                            }
                        } else if (!is_contour_ray && lap_inner) {
                            Edge* e_prv = ekL->prv;
                            if (e_prv && e_prv->t && !e_prv->t->invalid()) {
                                double wL = std::max(0.0, cot_ca[kL]);
                                if (wL > 1e-12) {
                                    if (lap_inner_contrast) {
                                        lap_inner_rays.push_back({e_prv, nullptr, ekL, nullptr, wL});
                                    } else {
                                        double b0, b1, b2, db0, db1, db2;
                                        read_base(e_prv, b0, b1, b2);
                                        Col::space_diff(s0[kL], s1[kL], s2[kL], b0, b1, b2, db0, db1, db2);
                                        num_i0 += wL * db0;
                                        num_i1 += wL * db1;
                                        num_i2 += wL * db2;
                                        num_iA += wL * (e_prv->c.a - ekL->c.a);
                                        den_i  += wL;
                                    }
                                }
                            }
                        }
                    }

                    if (den_a > 1e-12 || den_i > 1e-12) {
                        double ld0 = 0.0, ld1 = 0.0, ld2 = 0.0, ldA = 0.0;
                        if (den_a > 1e-12) {
                            double sc_a = (0.5 * c_lap) / den_a;
                            ld0 += num_a0 * sc_a; ld1 += num_a1 * sc_a; ld2 += num_a2 * sc_a; ldA += num_aA * sc_a;
                        }
                        if (den_i > 1e-12) {
                            double sc_i = (0.5 * c_lap_inner) / den_i;
                            ld0 += num_i0 * sc_i; ld1 += num_i1 * sc_i; ld2 += num_i2 * sc_i; ldA += num_iA * sc_i;
                        }
                        if (ld0 != 0.0 || ld1 != 0.0 || ld2 != 0.0 || ldA != 0.0) {
                            for (int m = 0; m < L; ++m) {
                                int km = r[m];
                                d0[km] += ld0; d1[km] += ld1; d2[km] += ld2; da[km] += ldA;
                                touched_k[km] = 1;
                            }
                        }
                    }

                    int deferred_ray_count = (int)lap_inner_rays.size() - deferred_ray_start;
                    if (deferred_ray_count > 0) {
                        // Mark sector wedges so they get compact delta_list slots below.
                        for (int m = 0; m < L; ++m) touched_k[r[m]] = 1;
                        // Temporarily store sectors.order start offset in dst_start; rebound below.
                        lap_inner_sectors.push_back({deferred_ray_start, deferred_ray_count, start - L, L});
                    }
                }
            }
        }

        // Flush ONLY touched wedges into delta_list (compact 48B entries, zero untouched traffic!).
        for (int k = 0; k < deg; ++k) {
            if (!touched_k[k]) {
                didx[k] = -1;
                continue;
            }
            didx[k] = (int)delta_list.size();
            delta_list.push_back({
                star[k],
                wedge_sec[k],
                d0[k], d1[k], d2[k], da[k],
                clamp_l[k], clamp_r[k]
            });
        }

        // Bind delta_list target slots for any deferred lap_inner_contrast sectors on this node.
        for (int si = node_sec_start; si < (int)lap_inner_sectors.size(); ++si) {
            LapInnerSector& sec = lap_inner_sectors[si];
            int ord_s = sec.dst_start;
            sec.dst_start = (int)lap_sector_deltas.size();
            for (int m = 0; m < sec.dst_count; ++m) {
                lap_sector_deltas.push_back(didx[sectors.order[ord_s + m]]);
            }
        }
    }

    // --- Pass 2b: Deferred lap_inner_contrast rays ONLY (tiny L1-hot subset on contour nodes) ---
    for (LapInnerSector const& sec : lap_inner_sectors) {
        double num_i0 = 0.0, num_i1 = 0.0, num_i2 = 0.0, num_iA = 0.0, den_i = 0.0;
        for (int ri = sec.ray_start; ri < sec.ray_start + sec.ray_count; ++ri) {
            LapInnerRay const& ray = lap_inner_rays[ri];
            double b0, b1, b2, ba;
            bool has_b = read_opp(ray.e_nxt, b0, b1, b2, ba);
            if (ray.ekm) {
                double j0, j1, j2, ja;
                bool has_j = ray.e_j && read_opp(ray.e_j, j0, j1, j2, ja);
                if (has_b && has_j) {
                    double db0, db1, db2, dj0, dj1, dj2;
                    Col::space_diff(ray.ek->o[0], ray.ek->o[1], ray.ek->o[2], b0, b1, b2, db0, db1, db2);
                    Col::space_diff(ray.ekm->o[0], ray.ekm->o[1], ray.ekm->o[2], j0, j1, j2, dj0, dj1, dj2);
                    num_i0 += 0.5 * ray.w * (db0 + dj0);
                    num_i1 += 0.5 * ray.w * (db1 + dj1);
                    num_i2 += 0.5 * ray.w * (db2 + dj2);
                    num_iA += 0.5 * ray.w * ((ba - ray.ek->c.a) + (ja - ray.ekm->c.a));
                    den_i  += ray.w;
                } else if (has_j) {
                    double dj0, dj1, dj2;
                    Col::space_diff(ray.ekm->o[0], ray.ekm->o[1], ray.ekm->o[2], j0, j1, j2, dj0, dj1, dj2);
                    num_i0 += ray.w * dj0;
                    num_i1 += ray.w * dj1;
                    num_i2 += ray.w * dj2;
                    num_iA += ray.w * (ja - ray.ekm->c.a);
                    den_i  += ray.w;
                } else if (has_b) {
                    double db0, db1, db2;
                    Col::space_diff(ray.ek->o[0], ray.ek->o[1], ray.ek->o[2], b0, b1, b2, db0, db1, db2);
                    num_i0 += ray.w * db0;
                    num_i1 += ray.w * db1;
                    num_i2 += ray.w * db2;
                    num_iA += ray.w * (ba - ray.ek->c.a);
                    den_i  += ray.w;
                }
            } else if (has_b) {
                double db0, db1, db2;
                Col::space_diff(ray.ek->o[0], ray.ek->o[1], ray.ek->o[2], b0, b1, b2, db0, db1, db2);
                num_i0 += ray.w * db0;
                num_i1 += ray.w * db1;
                num_i2 += ray.w * db2;
                num_iA += ray.w * (ba - ray.ek->c.a);
                den_i  += ray.w;
            }
        }
        if (den_i > 1e-12 && (num_i0 != 0.0 || num_i1 != 0.0 || num_i2 != 0.0 || num_iA != 0.0)) {
            double sc_i = (0.5 * c_lap_inner) / den_i;
            double ld0 = num_i0 * sc_i, ld1 = num_i1 * sc_i, ld2 = num_i2 * sc_i, ldA = num_iA * sc_i;
            for (int di = sec.dst_start; di < sec.dst_start + sec.dst_count; ++di) {
                SpaceDelta& dk = delta_list[lap_sector_deltas[di]];
                dk.c0 += ld0; dk.c1 += ld1; dk.c2 += ld2; dk.a += ldA;
            }
        }
    }

    // Pass 2b (Merge ΔE clamp guard): identical to apply_line_color_rule()
    const bool clamp_merge = do_de_clamp && merge_color_dist_th > 0.0;
    ColorWriteback output(clamp_merge && !Col::shared_coordinates() ? merge_color_dist_th : 0.0);
    if (clamp_merge && Col::shared_coordinates()) {
        const double R = merge_color_dist_th / space_scale;
        const double R_sq = R * R;

        auto ray_sphere_t = [&](SpaceDelta const& sd, Edge* nb) -> double {
            if (!nb || !nb->t || nb->t->invalid() || nb->t->type == Tri::Padding) return 1.0;
            double q0, q1, q2;
            read_base(nb, q0, q1, q2);
            double w0 = sd.e->o[0] - q0;
            double w1 = sd.e->o[1] - q1;
            double w2 = sd.e->o[2] - q2;
            double w_sq = w0 * w0 + w1 * w1 + w2 * w2;
            if (w_sq >= R_sq) return 1.0;

            double v0 = w0 + sd.c0;
            double v1 = w1 + sd.c1;
            double v2 = w2 + sd.c2;
            double v_sq = v0 * v0 + v1 * v1 + v2 * v2;
            if (v_sq <= R_sq) return 1.0;

            double a = sd.c0 * sd.c0 + sd.c1 * sd.c1 + sd.c2 * sd.c2;
            if (a <= 1e-24) return 1.0;
            double b = w0 * sd.c0 + w1 * sd.c1 + w2 * sd.c2;
            double c = w_sq - R_sq;
            double disc = b * b - a * c;
            if (disc < 0.0) disc = 0.0;
            double t = (-b + std::sqrt(disc)) / a;
            if (t < 0.0) t = 0.0;
            if (t > 1.0) t = 1.0;
            return t;
        };

        for (auto& sd : delta_list) {
            Edge* e = sd.e;
            if (!e || !e->t || e->t->invalid()) continue;
            double t_max = 1.0;
            if (sd.clamp_left && e->prv) {
                t_max = std::min(t_max, ray_sphere_t(sd, e->prv->j));
            }
            if (sd.clamp_right) {
                t_max = std::min(t_max, ray_sphere_t(sd, e->sprv()));
            }
            if (t_max < 1.0) {
                sd.c0 *= t_max;
                sd.c1 *= t_max;
                sd.c2 *= t_max;
                sd.a  *= t_max;
            }
        }
    }

    const bool use_coherent_walk =
        (!periodic && sphere_walk.sigma > 0.0 && next_sector_id > 0);
    static std::vector<SphereWalkGuide> sec_guides;
    static std::vector<uint8_t> sec_ready;
    if (use_coherent_walk) {
        sec_guides.resize(next_sector_id);
        sec_ready.assign(next_sector_id, 0);
    }

    // Identical targets are common within welded sectors. A shared guide
    // consumes randomness only on its first use, so repeating the conversion
    // in the same sector cannot advance the walk. Never reuse across sectors
    // when walk is active; when walk == 0, conversion is deterministic everywhere.
    int previous_sector = -1;
    bool has_previous = false;
    double previous_target[4] = {};
    Col previous_color;
    for (auto const& sd : delta_list) {
        if (sd.c0 == 0.0 && sd.c1 == 0.0 && sd.c2 == 0.0 && sd.a == 0.0) continue;
        Edge* e = sd.e;
        if (!e || !e->t || e->t->invalid()) continue;
        double nx = e->o[0] + sd.c0;
        double ny = e->o[1] + sd.c1;
        double nz = e->o[2] + sd.c2;
        const double alpha = e->c.a + sd.a;
        const double target[] = {nx, ny, nz, alpha};
        if (has_previous &&
            ((use_coherent_walk && sd.sector_id >= 0 && sd.sector_id == previous_sector) ||
             sphere_walk.sigma == 0.0) &&
            std::memcmp(target, previous_target, sizeof(target)) == 0) {
            output.write(sd, previous_color);
            continue;
        }
        // Fast single-conversion in-gamut path (avoids calling lab/oklab_to_linear_rgb twice!).
        if (!Col::try_from_space_in_gamut(nx, ny, nz, alpha, previous_color, fast)) {
            if (use_coherent_walk && sd.sector_id >= 0) {
                int sid = sd.sector_id;
                if (!sec_ready[sid]) {
                    double wz = 2.0 * sphere_walk.uniform() - 1.0;
                    double phi = 2.0 * PI * sphere_walk.uniform();
                    double sr = std::sqrt(std::max(0.0, 1.0 - wz * wz));
                    sec_guides[sid] = {
                        sphere_walk.sigma,
                        sr * std::cos(phi),
                        sr * std::sin(phi),
                        wz,
                        0.5 + sphere_walk.uniform()
                    };
                    sec_ready[sid] = 1;
                }
                previous_color = Col::from_space(nx, ny, nz, alpha, nullptr, &sec_guides[sid], fast);
            } else {
                previous_color = Col::from_space(nx, ny, nz, alpha, &sphere_walk, nullptr, fast);
            }
        }
        has_previous = true;
        previous_sector = sd.sector_id;
        std::copy_n(target, 4, previous_target);
        output.write(sd, previous_color);
    }
    output.commit();
}
void Complex::apply_radial_push() {
    if (automata_radial_push == 0.0) return;
    const double cx = (double)_canvas.x;
    const double cy = (double)_canvas.y;
    if (cx <= 0.0 || cy <= 0.0) return;

    const double max_step = automata_radial_push * ev_quant;
    const double half_pi = 1.57079632679489661923;
    const double pi = 3.14159265358979323846;

    auto apply_falloff = [&](double r_norm) -> double {
        if (automata_radial_falloff <= 0.0) return 1.0;
        double kr = automata_radial_falloff * r_norm;
        if (automata_radial_mode == 1) {
            return 1.0 / (1.0 + kr * kr);
        }
        return std::exp(-kr);
    };

    std::vector<std::pair<Node*, Vec2i>> moves;
    moves.reserve(nodes.size());

    for (auto n : ns) {
        if (n->invalid() || n->type != Node::Floating) continue;
        if (automata_scope.active && !automata_scope.contains(*this, n)) continue;
        double x = (double)n->cp.x;
        double y = (double)n->cp.y;
        double v = std::max(-1.0, std::min(1.0, y / cy));

        Vec2 dv(0.0, 0.0);
        if (automata_radial_field == 1) {
            // 1D unidirectional radial wave along Y (circularly centered in Log-polar):
            // max at y=0, smoothly 0 at periodic seam y=+-cy.
            double w = std::cos(half_pi * v) * apply_falloff(std::fabs(v));
            if (w <= 0.0) continue;
            dv.y = max_step * w;
        } else if (automata_radial_field == 2) {
            // 1D bipolar concentric ring source/sink along Y (circularly centered in Log-polar):
            // sin(pi*v) is 0 at y=0 and y=+-cy; speed>0 pushes away from y=0, speed<0 pulls into y=0.
            double w = std::sin(pi * v) * apply_falloff(std::fabs(v));
            double step_y = max_step * w;
            if (y * step_y < 0.0 && std::fabs(step_y) > 0.9 * std::fabs(y)) {
                step_y = -0.9 * y;
            }
            if (step_y == 0.0) continue;
            dv.y = step_y;
        } else {
            // 2D point radial push from (0, 0) toward all 4 borders.
            double r = std::hypot(x, y);
            if (r < 1e-6) continue;
            double u = std::max(-1.0, std::min(1.0, x / cx));
            double w = std::cos(half_pi * u) * std::cos(half_pi * v);
            if (w <= 0.0) continue;
            w *= apply_falloff(std::hypot(u, v));
            double step = max_step * w;
            if (step < -0.9 * r) step = -0.9 * r;
            dv = Vec2((x / r) * step, (y / r) * step);
        }

        if (automata_scope.active) {
            dv *= automata_scope.weight(*this, n);
        }
        Vec2i target = (Vec2(n->cp) + dv).round();
        if (target != n->cp) {
            moves.emplace_back(n, target);
        }
    }

    for (auto const& mv : moves) {
        if (mv.first->invalid()) continue;
        if (move_mode == Consec) {
            move_consec(*mv.first, mv.second);
        } else {
            move(*mv.first, mv.second);
        }
    }
    if (move_mode != Consec) {
        move_nodes();
    }
}

void Complex::apply_torus_drift() {
    if (!torus_mode || (automata_drift_x == 0.0 && automata_drift_y == 0.0)) return;
    int64_t dx = (int64_t)std::llround(automata_drift_x * ev_quant);
    int64_t dy = (int64_t)std::llround(automata_drift_y * ev_quant);
    if (dx == 0 && dy == 0) return;

    // A uniform translation of all vertices on a flat torus is an exact isometry:
    // every edge vector and triangle area is preserved identically once every node is wrapped.
    for (auto n : ns) {
        if (n->invalid()) continue;
        n->cp.x += dx;
        n->cp.y += dy;
        n->pp = n->cp;
    }
    for (auto n : ns) {
        if (n->invalid()) continue;
        wrap_node(*n);
    }
}

bool Complex::automata(double* phase_ms)
{
    AutomataProfile profile(phase_ms);
    auto refresh_contours = [&](bool dirty_only = false) {
        color_to_line(dirty_only);
        profile.finish(AutomataProfile::Contours);
    };
    ++automata_counter;
    ++iteration_count;
    last_delaunay_flips = 0;

    // Refresh contour weights before every step so intermediate redraws (femton_prepare_frame)
    // can never alter the outcome of the next automata step.
    refresh_contours();

    // Unified automata pipeline shared by both Boids and BFS:
    //   kinetics -> radial/drift -> color mix -> decimate -> refract -> delaunay -> sederberg
    if (boids_mode) {
        automata_boids(profile);
    } else {
        automata_contour_bfs(profile);
    }
    if (automata_radial_push != 0.0) {
        apply_radial_push();
    }
    if (!automata_scope.active && torus_mode && (automata_drift_x != 0.0 || automata_drift_y != 0.0)) {
        apply_torus_drift();
    }
    profile.finish(AutomataProfile::Motion);
    refresh_contours(true);

    if (do_color_mix) {
        if (!boids_mode) {
            apply_line_color_rule();
            profile.finish(AutomataProfile::Color);
            refresh_contours();
        }
        if (do_harmonic_color) {
            apply_harmonic_star_color_rule(true, fast_automata);
            profile.finish(AutomataProfile::Color);
            refresh_contours();
        }
    }

    // After the full color passes only flips, collapses and splits change
    // contour weights. Normal splitting can also recolor existing corners.
    if (do_decimate) {
        for (auto it = nodes.begin(); it != nodes.end(); ++it) {
            Node* n = *it;
            if (n->invalid()) continue;
            if (automata_scope.active && !automata_scope.contains(*this, n)) continue;
            minlengthmerge(*n);
            decimate(*n, fast_automata && torus_mode && !line_normal && !n->contours_dirty);
        }
        profile.finish(AutomataProfile::Decimate);
        refresh_contours(true);
    }

    if (do_refracture) {
        for (auto it = nodes.begin(); it != nodes.end(); ++it) {
            Node* n = *it;
            if (n->invalid()) continue;
            if (automata_scope.active && !automata_scope.contains(*this, n)) continue;
            refracture(*n);
        }
        profile.finish(AutomataProfile::Refract);
        refresh_contours(true);
    }

    if (norm_split) {
        split_normal_creases();
        profile.finish(AutomataProfile::Refract);
        refresh_contours();
    }

    if (delaunay_mode != 2) {
        if (automata_scope.active) {
            delaunify_in_scope(delaunay_mode == 1);
        } else if (fast_automata) {
            delaunify_bounded(delaunay_mode == 1);
        } else {
            delaunify(delaunay_mode == 1);
        }
        profile.finish(AutomataProfile::Delaunay);
        refresh_contours(true);
    }

    if (do_sederberg && !automata_scope.active) {
        lawson_simple(false);
        profile.finish(AutomataProfile::Sederberg);
        refresh_contours(true);
    }

    waste();
    profile.finish(AutomataProfile::Waste);
    return true;
}

bool Complex::AutomataScope::contains(Complex const& c, Node const* n) const {
    if (!active) return true;
    if (!n || n->invalid()) return false;
    double dx = (double)n->cp.x - center.x;
    double dy = (double)n->cp.y - center.y;
    if (c.torus_mode) {
        if (c.period_x > 0) dx -= std::round(dx / (double)c.period_x) * (double)c.period_x;
        if (c.period_y > 0) dy -= std::round(dy / (double)c.period_y) * (double)c.period_y;
    }
    return (dx * dx + dy * dy) <= radius_sq;
}

double Complex::AutomataScope::weight(Complex const& c, Node const* n) const {
    if (!active) return 1.0;
    if (!n || n->invalid() || radius <= 0.0) return 0.0;
    double dx = (double)n->cp.x - center.x;
    double dy = (double)n->cp.y - center.y;
    if (c.torus_mode) {
        if (c.period_x > 0) dx -= std::round(dx / (double)c.period_x) * (double)c.period_x;
        if (c.period_y > 0) dy -= std::round(dy / (double)c.period_y) * (double)c.period_y;
    }
    double d2 = dx * dx + dy * dy;
    if (d2 >= radius_sq) return 0.0;
    if (falloff_gamma <= 0.0) return 1.0;
    double t = 1.0 - std::sqrt(d2) / radius;
    if (t <= 0.0) return 0.0;
    return std::pow(t, falloff_gamma);
}

bool Complex::automata_in_radius(Vec2 center, double radius, double falloff_gamma) {
    if (radius <= 0.0) return false;
    struct ScopeGuard {
        AutomataScope& s;
        AutomataScope prev;
        ScopeGuard(AutomataScope& s_, Vec2 c, double r, double g) : s(s_), prev(s_) {
            s.active = true;
            s.center = c;
            s.radius = r;
            s.radius_sq = r * r;
            s.falloff_gamma = g;
        }
        ~ScopeGuard() { s = prev; }
    } guard(automata_scope, center, radius, falloff_gamma);
    return automata();
}

/*Delaunay stuff*/

bool Complex::jt_inside_circumcircle(Edge* e) {
    Vec2i a(e->n->cp), b(lifted_nxt_cp(e)), c(lifted_prv_cp(e)), d(lifted_nxt_cp(e->j->nxt));
    Vec2i u = a - d, v = b - d, w = c - d;
    __int128 uu = (__int128)u.x * u.x + (__int128)u.y * u.y;
    __int128 vv = (__int128)v.x * v.x + (__int128)v.y * v.y;
    __int128 ww = (__int128)w.x * w.x + (__int128)w.y * w.y;
    __int128 vw = (__int128)v.x * w.y - (__int128)v.y * w.x;
    __int128 uw = (__int128)u.x * w.y - (__int128)u.y * w.x;
    __int128 uv = (__int128)u.x * v.y - (__int128)u.y * v.x;
    return (uu * vw - vv * uw + ww * uv) > 0;
}

bool Complex::constrained(Edge* e) {
    // A diagonal swap removes both half-edges. Either line flag protects it.
    if (!e || !e->j || e->quasi_line() || !quad_is_planar(e)) return true;
    // Earlier flips in this sweep can create contours before weights refresh.
    // Only recheck when the planarity thresholds don't already exclude them.
    return (color_dist_th < merge_color_dist_th ||
            (line_normal && refract_cos_thresh > merge_cos_thresh)) && contour_edge(e);
}

bool Complex::flip_delaunay(Edge* e, bool constrained) {
    e->delaunay_dirty = false;
    if(epadding(e) || jpadding(e) || !jt_inside_circumcircle(e))
        return false;
    if(constrained && this->constrained(e))
        return false;
    // Ensure quad is strictly convex before flipping
    Vec2i p = e->n->cp, r = lifted_nxt_cp(e), s = lifted_prv_cp(e), q = lifted_nxt_cp(e->j->nxt);
    if (Vec2i::area(p, q, s) <= 0 || Vec2i::area(r, s, q) <= 0)
        return false;
    if (torus_mode && !can_flip_torus(e)) {
        // A flip elsewhere in the vertex star can remove a duplicate diagonal
        // without changing either of the two triangles. Retry this guard.
        e->delaunay_dirty = true;
        return false;
    }
    Edge* j = e->j;
    Core::dflip(e, true, 1.0);
    // Only the two changed triangles and their twins see a different quad.
    for (Edge* h : {e, e->nxt, e->prv, j, j->nxt, j->prv}) {
        h->delaunay_dirty = h->j->delaunay_dirty = true;
    }
    ++last_delaunay_flips;
    ++total_delaunay_flips;
    return true;
}

void Complex::delaunify_bounded(bool constrained) {
    // Preserve scan order. A failed symmetric test also clears the twin
    // until either incident triangle changes. A blocked torus diagonal
    // remains dirty because a distant flip may unblock it.
    for (auto t : ts) t->a.delaunay_dirty = t->b.delaunay_dirty = t->c.delaunay_dirty = true;
    // Bound the tail on difficult meshes. Any unfinished work is
    // reconsidered from scratch after the next automata step.
    for (int pass = 0; pass < 8; ++pass) {
        bool flipped = false;
        for (auto t : ts) {
            for (Edge* e : {&t->a, &t->b, &t->c}) {
                if (!e->delaunay_dirty || !e->j) continue;
                Edge* j = e->j;
                if (constrained && e->quasi_line()) {
                    e->delaunay_dirty = j->delaunay_dirty = false;
                } else if (flip_delaunay(e, constrained)) {
                    flipped = true;
                } else {
                    j->delaunay_dirty = e->delaunay_dirty;
                }
            }
        }
        if (!flipped) break;
    }
}

void Complex::delaunify(bool constrained) {
    bool f;
    int iter = 0;
    do {
        f = false;
        // Preserve the original in-place sweep order, including rechecks
        // later in this same sweep. Never trust dirty flags across calls.
        for (auto t : ts) {
            for (Edge* e : {&t->a, &t->b, &t->c}) {
                if (iter == 0 || e->delaunay_dirty)
                    f |= flip_delaunay(e, constrained);
            }
        }
    } while(f && ++iter < 1000);
}

void Complex::delaunify_in_scope(bool constrained) {
    if (!automata_scope.active) {
        delaunify(constrained);
        return;
    }
    bool f;
    int iter = 0;
    do {
        f = false;
        for (auto t : ts) {
            if (!automata_scope.contains(*this, t->a.n) &&
                !automata_scope.contains(*this, t->b.n) &&
                !automata_scope.contains(*this, t->c.n)) {
                continue;
            }
            for (Edge* e : {&t->a, &t->b, &t->c}) {
                if (iter == 0 || e->delaunay_dirty)
                    f |= flip_delaunay(e, constrained);
            }
        }
    } while (f && ++iter < 200);
}


bool Complex::redelaunay(Edge* e)
{
    if(jpadding(e) || epadding(e)) return false;

    if(constrained(e)) return false;

    if(jt_inside_circumcircle(e)) {
        Core::dflip(e, true, 1.0);
        redelaunay(e);
        redelaunay(e->prv);
        redelaunay(e->nxt->j->prv);
        redelaunay(e->nxt->j->nxt);
        return true;
    }

    return false;
}

void Complex::delaunay(Node& n)
{
    if(n.invalid()) return;
    for(Node::iterator j = n.begin(); j != n.end(); ++j) {
        if(redelaunay(*j)) j = n.begin();
    }
}

