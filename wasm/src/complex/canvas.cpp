#include "globals.h"
#include "complex/complex.h"
#include "contour.h"
#include <algorithm>
#include <unordered_set>

void Complex::color_to_line() {
    for (auto t : ts) {
        for (auto e : *t) {
            if (jpadding(e) || epadding(e)) {
                e->w = 1.0;
                continue;
            }
            double d_ae = half_edge_color_dist(e);
            e->w = (d_ae > color_dist_th) ? d_ae : 0.0;
        }
    }
}

bool Complex::can_merge_star(Node* n) const
{
    if (!n || n->invalid() || n->type == Node::Corner || n->type == Node::Padding)
        return false;

    std::vector<Edge*> star;
    for (auto e : *n) {
        if (!e->t || e->t->invalid()) continue;
        star.push_back(e);
    }
    if (star.size() < 2)
        return false;

    // Common local edge length scale for the star so 3D surface normals
    // using signed CIELAB L* (intensity() in [0, 1]) are exact and scale-invariant
    // (a planar L* gradient yields cosine == 1.0 even on irregular triangles).
    double len_sum = 0.0;
    for (auto e : star) {
        len_sum += Vec2(e->nxt->n->cp - e->n->cp).l2();
    }
    double mean_len = len_sum / (double)star.size();
    if (mean_len < 1e-12)
        return false;
    double inv_len = 1.0 / mean_len;

    auto tri_cross = [inv_len](Edge* e, Vec3& out_cp) -> bool {
        if (!e || !e->t || e->t->invalid()) return false;
        Edge* f = e->nxt;
        Edge* g = e->prv;
        Vec2 ef = Vec2(f->n->cp - e->n->cp) * inv_len;
        Vec2 ge = Vec2(e->n->cp - g->n->cp) * inv_len;
        if (ef.l2() < 1e-12 || ge.l2() < 1e-12) return false;

        Vec3 v1(ef, f->c.intensity() - e->c.intensity());
        Vec3 v2(ge, e->c.intensity() - g->c.intensity());
        Vec3 cp = v1 ^ v2;
        if (cp.length() < 1e-12) return false;
        cp.norm();
        out_cp = cp;
        return true;
    };

    // Weight for each regular half-edge e in the star:
    //   w_e = area(e, e->snxt()) + area(e->sprv(), e)
    // Cross-product vector for each e:
    //   cp_e = norm( (cross(e, e->snxt()) + cross(e->sprv(), e)) / 2 )
    std::vector<double> weights;
    std::vector<Vec3> cps;
    weights.reserve(star.size());
    cps.reserve(star.size());

    double w_sum = 0.0;
    double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.0;
    Vec3 sum_cp(0.0, 0.0, 0.0);

    for (auto e : star) {
        double a_next = (double)e->t->area();
        if (a_next <= 0.0) return false;

        Vec3 cp_next;
        if (!tri_cross(e, cp_next)) return false;

        Edge* sp = e->sprv();
        double a_prev = 0.0;
        Vec3 cp_e = cp_next;

        if (sp && sp->t && !sp->t->invalid()) {
            a_prev = (double)sp->t->area();
            if (a_prev <= 0.0) return false;
            Vec3 cp_prev;
            if (!tri_cross(sp, cp_prev)) return false;
            cp_e = (cp_next + cp_prev) * 0.5;
            if (cp_e.length() < 1e-12) return false;
            cp_e.norm();
        }

        double w_e = a_next + a_prev;
        if (w_e <= 0.0) return false;

        weights.push_back(w_e);
        cps.push_back(cp_e);
        w_sum += w_e;

        sr += e->c.r * w_e;
        sg += e->c.g * w_e;
        sb += e->c.b * w_e;
        sa += e->c.a * w_e;
        sum_cp += cp_e * w_e;
    }

    if (w_sum <= 1e-12)
        return false;

    // Criterion (1): every regular half-edge e is within merge_color_dist_th (CIELAB Delta E)
    // of the area-weighted mean color of the star.
    double inv_w = 1.0 / w_sum;
    Col avg_col(sr * inv_w, sg * inv_w, sb * inv_w, sa * inv_w);
    for (auto e : star) {
        if (e->c.dist(avg_col) > merge_color_dist_th)
            return false;
    }

    // Criterion (2): every e's adjacent-averaged cross-product vector cp_e has
    // cosine similarity >= merge_cos_thresh with the area-weighted mean vector.
    if (sum_cp.length() < 1e-12)
        return false;
    Vec3 avg_cp = sum_cp;
    avg_cp.norm();

    for (auto const& cp : cps) {
        if (cp.dot(avg_cp) < merge_cos_thresh)
            return false;
    }

    return true;
}

void Complex::purge_nonlines()
{
    std::unordered_set<Node*> locked;
    for(auto n : ns) {
        if (locked.count(n)) continue;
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
                double d2 = Vec2(e->nxt->n->cp - n->cp).dot();
                if (d2 < best_len2) {
                    best_len2 = d2;
                    merge_e = e;
                }
            }
        }
        if (!merge_e) continue;
        if (locked.count(merge_e->nxt->n)) continue;

        if (merge(merge_e)) {
            locked.insert(n);
            for (auto e : *n) {
                locked.insert(e->nxt->n);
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
    for(auto i = 0; i < iters; ++i)
        for(auto t : ts)
            for(auto e : *t)
                if(e->line())
                    if(e->v().l2() > ev_quant*10)
                        split_edge(e, 0.5);

}


void color_to_line(Node* n) {
    for (auto e : *n) {
        if (jpadding(e) || epadding(e)) {
            e->w = e->j->w = 1.0;
            continue;
        }
        double d_ae = half_edge_color_dist(e);
        double d_bd = half_edge_color_dist(e->j);
        e->w = (d_ae > com->color_dist_th) ? d_ae : 0.0;
        e->j->w = (d_bd > com->color_dist_th) ? d_bd : 0.0;
    }
}

Node* checkremove_nonline(Node* n) {
    color_to_line(n);
    if (!com->can_merge_star(n)) return nullptr;
    Edge* merge_e = (n->type == Node::Border)? n->border() : n->entry();
    if (!merge_e || merge_e->nxt->n->type == Node::Padding) return nullptr;
    com->move_consec(*n, merge_e->nxt->n->cp);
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
    return half_edge_color_dist(e) > color_dist_th;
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
    if (n.invalid() || n.type == Node::Corner) return false;
    if (e->nxt->n->type == Node::Padding) return false;
    if (n.type == Node::Border && e != n.border()) return false;
    move_consec(n, e->nxt->n->cp);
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

void Complex::edger_flat() {
    for (auto it = nodes.begin(); it != nodes.end(); ++it) {
        Node* n = *it;
        if (n->invalid() || n->type == Node::Corner || n->type == Node::Padding)
            continue;

        Vec2 v;
        int count = 0;
        for (auto e : *n) {
            if (epadding(e) || jpadding(e))
                continue;

            // Chaos flow operating on Tri::color under the hood while contours, refract,
            // decimate/purge, Delaunay, and rendering operate on half-edge colors Edge::c.
            // Default (reverse_flow == false) swaps e->t <-> e->j->t so Y-up WebGL matches
            // 2015's Y-down chirality; reverse_flow == true mirrors swirl handedness.
            Tri* t_hi = reverse_flow ? e->t : e->j->t;
            Tri* t_lo = reverse_flow ? e->j->t : e->t;
            if (t_hi->color.intensity() - t_lo->color.intensity() > 0.0) {
                v += Vec2(e->nxt->n->cp - e->n->cp);
                ++count;
            } else {
                t_hi->color += (t_lo->color - t_hi->color) * diffuse_rate;
            }
        }
        if (count < 1)
            continue;

        Vec2i target;
        if (!norm_smooth) {
            v /= (double)count;
            target = (Vec2(n->cp) + v * automata_scale).round();
        } else if (v.l2() > 1e-12) {
            v.norm();
            target = (Vec2(n->cp) + v * (automata_scale * 20.0)).round();
        } else {
            continue;
        }

        if (move_mode == Consec) {
            move_consec(*n, target);
        } else {
            move(*n, target);
        }
    }

    if (move_mode != Consec) {
        move_nodes();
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

void Complex::blend_flat(Node& n) {
    if (n.invalid()) return;
    const double blendlen = std::max(0.1, blend_q) * ev_quant;
    std::vector<Edge*> star;
    for (auto e : n) star.push_back(e);

    for (auto e : star) {
        if (n.invalid()) return;
        if (e->t->invalid() || e->n != &n) continue;
        if (epadding(e) || jpadding(e)) continue;
        if (!e->nxt || !e->nxt->j || jpadding(e->nxt)) continue;

        if (quasi_line(e->nxt)) {
            double len = Vec2(e->nxt->n->cp - e->nxt->j->prv->n->cp).l2();
            if (len > blendlen) {
                // 2018 split(e, dr) -> femton-web split_edge(e, 1.0 - dr, ma)
                split_edge(e->nxt->j->nxt, 1.0 - (blendlen / len), refract_split_area_min);
            } else {
                e->c += (e->sprv()->c - e->c) * 0.5;
                e->nxt->c += (e->j->c - e->nxt->c) * 0.5;
            }
        }
    }
}

void Complex::mix_global() {
    double s = std::max(-1.0, std::min(1.0, mix_intensity));
    double c_mix = std::max(-1.0, std::min(1.0, mix_contour));
    double walk = std::max(0.0, sphere_walk);

    if (s != 0.0) {
        struct StarSample { Edge* e; double c0, c1, c2, alpha; };
        std::vector<StarSample> star_edges;
        for (auto n : ns) {
            star_edges.clear();
            double w_sum = 0.0;
            double s0 = 0.0, s1 = 0.0, s2 = 0.0, sa = 0.0;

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
                s0 += c0 * w_e;
                s1 += c1 * w_e;
                s2 += c2 * w_e;
                sa += e->c.a * w_e;
            }

            if (star_edges.empty() || w_sum <= 1e-12) continue;

            double inv_w = 1.0 / w_sum;
            double m0 = s0 * inv_w, m1 = s1 * inv_w, m2 = s2 * inv_w, ma = sa * inv_w;
            double q = 1.0 - s;

            for (auto const& st : star_edges) {
                st.e->c = Col::from_space(
                    st.c0 * q + m0 * s,
                    st.c1 * q + m1 * s,
                    st.c2 * q + m2 * s,
                    st.alpha * q + ma * s,
                    walk
                );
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
                updates.emplace_back(e, Col::lerp_space(e->c, e->nxt->c, c_mix, walk));
            }
        }
        for (auto& u : updates) {
            u.first->c = u.second;
        }
    }
}

void Complex::refracture_flat(Node& n) {
    if (n.invalid()) return;
    const double max_len = std::max(0.1, refract_q) * ev_quant;
    std::vector<Edge*> star;
    for (auto e : n) star.push_back(e);

    for (auto e : star) {
        if (n.invalid()) return;
        if (e->t->invalid() || e->n != &n) continue;
        if (epadding(e) || e->nxt->n->type == Node::Padding) continue;

        double len = Vec2(e->nxt->n->cp - e->n->cp).l2();
        bool is_contour = jpadding(e)
            ? (e->c.dist(e->nxt->c) > color_dist_th)
            : quasi_line(e);
        if (len > max_len && is_contour) {
            split_edge(e, 0.5, refract_split_area_min);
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
            Vec2i dv = e->nxt->n->cp - e->n->cp;
            double d2 = (double)dv.x * (double)dv.x + (double)dv.y * (double)dv.y;
            if (d2 < min_edge_length_sq) {
                short_e = e;
                break;
            }
        }
        if (!short_e) break;
        if (!merge_edge(short_e)) break;
    }
}

void Complex::decimate_flat(Node& n) {
    if (n.invalid() || n.type == Node::Corner) return;
    if (!can_merge_star(&n)) return;

    Edge* mergee = nullptr;
    if (n.type == Node::Border) {
        mergee = n.border();
    } else {
        double min_d2 = 1e300;
        for (auto e : n) {
            if (epadding(e) || e->nxt->n->type == Node::Padding) continue;
            Vec2i dv = e->nxt->n->cp - e->n->cp;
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

static inline Vec3 tri_poly_edge(Vec2i pa, double ia, Vec2i pb, double ib, Vec2i pc, double ic, double zscale) {
    Vec3 u(Vec2(pb - pa), (ib - ia) * zscale);
    Vec3 v(Vec2(pc - pa), (ic - ia) * zscale);
    return u ^ v;
}

static inline Vec3 tri_poly_edge(Tri const* t, double zscale) {
    return tri_poly_edge(
        t->a.n->cp, t->a.c.intensity(),
        t->b.n->cp, t->b.c.intensity(),
        t->c.n->cp, t->c.c.intensity(),
        zscale
    );
}

bool Complex::quad_is_planar(Edge const* e) const {
    if (!e || !e->j || epadding(e) || jpadding(e)) return false;
    Edge const* j = e->j;
    Vec2i pA = e->n->cp;
    Vec2i pB = e->nxt->n->cp;
    Vec2i pC = e->prv->n->cp;
    Vec2i pD = j->prv->n->cp;

    // Scale-invariant local edge length for the quad (matching can_merge_star)
    double mean_len = (
        Vec2(pB - pA).l2() +
        Vec2(pC - pB).l2() +
        Vec2(pA - pC).l2() +
        Vec2(pD - pA).l2() +
        Vec2(pB - pD).l2()
    ) * 0.2;
    if (mean_len < 1e-12) return false;

    Vec3 n1 = tri_poly_edge(
        pA, e->c.intensity(),
        pB, e->nxt->c.intensity(),
        pC, e->prv->c.intensity(),
        mean_len
    );
    Vec3 n2 = tri_poly_edge(
        pB, j->c.intensity(),
        pA, j->nxt->c.intensity(),
        pD, j->prv->c.intensity(),
        mean_len
    );
    double l1 = n1.length();
    double l2 = n2.length();
    if (l1 < 1e-12 || l2 < 1e-12) return false;
    n1 /= l1;
    n2 /= l2;
    return n1.dot(n2) >= merge_cos_thresh;
}

bool Complex::redelaunay_tri(Edge* e, int depth) {
    if (depth > 32 || !e || !e->j || epadding(e) || jpadding(e)) return false;
    if (quasi_line(e) || !quad_is_planar(e)) return false;

    Vec2i p = e->n->cp, r = e->nxt->n->cp, s = e->prv->n->cp, q = e->j->prv->n->cp;
    if (Vec2i::area(p, q, s) <= 0 || Vec2i::area(r, s, q) <= 0)
        return false;

    if (jt_inside_circumcircle(e)) {
        Core::dflip(e, false, 1.0);
        ++last_delaunay_flips;
        ++total_delaunay_flips;
        redelaunay_tri(e, depth + 1);
        redelaunay_tri(e->prv, depth + 1);
        redelaunay_tri(e->nxt->j->prv, depth + 1);
        redelaunay_tri(e->nxt->j->nxt, depth + 1);
        return true;
    }
    return false;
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

// --- Data-Dependent Triangulation (2015 sederberg.cpp / Yu-Morse-Sederberg 2001) on Edge::c ---

// Normalized Yu-Morse-Sederberg cost function (2015 sederberg.cpp:27-33):
// Normalizing p = u ^ v cancels out the 2*area factor (area-invariant) and bounds the
// 2D gradient projection in [0, 1], giving cost = |g1|*|g2| - g1.dot(g2) in [0, 2].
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

double Complex::ddt_flip(Edge* e, bool naive) {
    if (!e || !e->j || epadding(e) || jpadding(e)) return 0.0;
    // Applicable strictly when e is not a quasi-line (both d_ae and d_bd <= color_dist_th)
    if (quasi_line(e)) return 0.0;

    Edge* j = e->j;
    Node* n1 = e->n;
    Node* n2 = e->nxt->n;
    Node* n3 = e->prv->n;
    Node* n4 = j->prv->n;

    // Quad (n1, n4, n2, n3) must be strictly convex for the diagonal swap n1-n2 -> n3-n4
    if (Vec2i::area(n1->cp, n4->cp, n3->cp) <= 0 || Vec2i::area(n2->cp, n3->cp, n4->cp) <= 0)
        return 0.0;

    const double zscale = ev_quant * 5.0;
    double i_n1 = Col::lerp(e->c, j->nxt->c, 0.5).intensity();
    double i_n2 = Col::lerp(e->nxt->c, j->c, 0.5).intensity();
    double i_n3 = e->prv->c.intensity();
    double i_n4 = j->prv->c.intensity();

    Vec3 p_old1 = tri_poly_edge(e->t, zscale);
    Vec3 p_old2 = tri_poly_edge(j->t, zscale);
    Vec3 p_new1 = tri_poly_edge(n1->cp, i_n1, n4->cp, i_n4, n3->cp, i_n3, zscale);
    Vec3 p_new2 = tri_poly_edge(n2->cp, i_n2, n3->cp, i_n3, n4->cp, i_n4, zscale);

    double cost1 = scf_norm_edge(p_old1, p_old2);
    double cost2 = scf_norm_edge(p_new1, p_new2);

    if (!naive) {
        // 5-edge local neighborhood (2015 sederberg.cpp:80-86), skipping padding & sharp contours
        auto add_outer = [&](Edge* oe, Vec3 const& p_before, Vec3 const& p_after) {
            if (!oe || !oe->j || jpadding(oe) || quasi_line(oe)) return;
            Vec3 pn = tri_poly_edge(oe->j->t, zscale);
            cost1 += scf_norm_edge(p_before, pn);
            cost2 += scf_norm_edge(p_after, pn);
        };
        add_outer(e->prv, p_old1, p_new1); // n3 -> n1
        add_outer(e->nxt, p_old1, p_new2); // n2 -> n3
        add_outer(j->nxt, p_old2, p_new1); // n1 -> n4
        add_outer(j->prv, p_old2, p_new2); // n4 -> n2
    }

    double costdif = cost2 - cost1;
    if (costdif < -1e-12) {
        Core::dflip(e, false, 1.0);
        ++last_delaunay_flips;
        ++total_delaunay_flips;
        return costdif;
    }
    return 0.0;
}

int Complex::lawson_simple(bool naive) {
    int flips = 0;
    for (auto t : ts) {
        if (ddt_flip(&t->a, naive) < 0.0) ++flips;
        if (ddt_flip(&t->b, naive) < 0.0) ++flips;
        if (ddt_flip(&t->c, naive) < 0.0) ++flips;
    }
    return flips;
}

int Complex::lawson(bool naive, double slack, int max_passes) {
    double pre_cost = 0.0;
    for (auto t : ts) {
        for (auto e : *t) {
            if (e < e->j && !epadding(e) && !jpadding(e) && !quasi_line(e)) {
                pre_cost += scf_norm_edge(tri_poly_edge(e->t, ev_quant * 5.0), tri_poly_edge(e->j->t, ev_quant * 5.0));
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
    if (do_blend) blend_flat(n);
    if (do_refracture) refracture_flat(n);
    minlengthmerge(n);
    if (do_decimate) decimate_flat(n);
    if (do_delaunay) delaunay_tri(n);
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

void Complex::automata_contour_bfs() {
    // 1. Collect all nodes incident to interior Edge::c line() edges and build compact adjacency list
    std::vector<Node*> line_nodes;
    std::unordered_map<Node*, int> node_idx;
    line_nodes.reserve(nodes.size() / 2 + 16);
    node_idx.reserve(nodes.size() / 2 + 16);

    auto get_idx = [&](Node* n) -> int {
        auto it = node_idx.find(n);
        if (it != node_idx.end()) return it->second;
        int id = (int)line_nodes.size();
        node_idx.emplace(n, id);
        line_nodes.push_back(n);
        return id;
    };

    std::vector<std::vector<int>> adj;
    for (auto n : ns) {
        if (n->invalid()) continue;
        bool has_line = false;
        for (auto e : *n) {
            if (is_interior_line(e) && e->nxt->n->type != Node::Padding) {
                has_line = true;
                break;
            }
        }
        if (!has_line) continue;
        int u = get_idx(n);
        if ((int)adj.size() <= u) adj.resize(u + 1);
        for (auto e : *n) {
            if (!is_interior_line(e)) continue;
            Node* nb = e->nxt->n;
            if (!nb || nb->invalid() || nb->type == Node::Padding) continue;
            int v = get_idx(nb);
            if ((int)adj.size() <= v) adj.resize(v + 1);
            // Avoid duplicate parallel neighbor entries
            auto& au = adj[u];
            if (std::find(au.begin(), au.end(), v) == au.end()) {
                au.push_back(v);
            }
        }
    }

    const int N = (int)line_nodes.size();
    if (N == 0) return;

    const int ngh = std::max(1, automata_ngh);
    const int ngh2 = std::max(ngh, automata_ngh2);
    const int max_visited = 2 * ngh2 + 1; // Exact 1D-curve budget so dense grids stay O(N)
    const double step_unit = ev_quant;
    const double v3_gain = automata_v3_scale;
    const double v0_gain = automata_v0_scale;
    const double step_damp = automata_damp;

    std::vector<int> stamp(N, 0);
    int cur_stamp = 0;
    std::vector<int> q_node;
    std::vector<int> q_dist;
    q_node.reserve(max_visited + 16);
    q_dist.reserve(max_visited + 16);

    std::vector<std::pair<Node*, Vec2i>> moves;
    moves.reserve(N);

    for (int u = 0; u < N; ++u) {
        Node* n = line_nodes[u];
        if (n->invalid() || n->type != Node::Floating) continue;
        auto const& au = adj[u];
        if (au.empty()) continue;

        const bool is_tip = (au.size() == 1);
        if (is_tip && tip_mode == TipPin) continue;

        Vec2 p = n->p();

        // 1-hop Laplacian smoothing vector along incident line() edges
        Vec2 v0(0.0, 0.0);
        for (int nb : au) {
            v0 += line_nodes[nb]->p() - p;
        }
        v0 /= (double)au.size();

        // Bounded BFS along interior line() graph up to depth ngh2 (40) / max_visited (81)
        ++cur_stamp;
        q_node.clear();
        q_dist.clear();
        stamp[u] = cur_stamp;
        q_node.push_back(u);
        q_dist.push_back(0);

        Vec2 mid = p;
        size_t head = 0;
        while (head < q_node.size() && (int)q_node.size() < max_visited) {
            int cur = q_node[head];
            int d = q_dist[head];
            ++head;
            if (d >= ngh2) continue;
            for (int nb : adj[cur]) {
                if (stamp[nb] == cur_stamp) continue;
                stamp[nb] = cur_stamp;
                q_node.push_back(nb);
                q_dist.push_back(d + 1);
                mid += line_nodes[nb]->p();
                if ((int)q_node.size() >= max_visited) break;
            }
        }
        mid /= (double)q_node.size();

        // Near-neighborhood (depth 1..ngh) weighted repulsion target
        Vec2 pn(0.0, 0.0);
        double pws = 0.0;
        for (size_t qi = 1; qi < q_node.size(); ++qi) {
            if (q_dist[qi] > ngh) break;
            Vec2 q = line_nodes[q_node[qi]]->p();
            double pw = (q - mid).dot() / ((q - p).dot() + 1.0);
            pn += q * pw;
            pws += pw;
        }
        if (pws <= 1e-12) continue;
        pn /= pws;

        Vec2 v3 = (pn - p).unit0() * (step_unit * v3_gain);
        Vec2 v_raw;
        if (is_tip && tip_mode == TipGrow) {
            v_raw = v3 * -1.0;
        } else if (is_tip && tip_mode == TipRetract) {
            v_raw = v0 * v0_gain;
        } else {
            v_raw = v0 * v0_gain - v3;
        }
        Vec2 v = v_raw * (step_damp * automata_scale);
        Vec2i target = (Vec2(n->cp) + v).round();
        if (target != n->cp) {
            moves.emplace_back(n,  target);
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


/*
void Complex::automata_contour_bfs() {
    // 1. Collect all nodes incident to interior Edge::c line() edges and build compact adjacency list
    std::vector<Node*> line_nodes;
    std::unordered_map<Node*, int> node_idx;
    line_nodes.reserve(nodes.size() / 2 + 16);
    node_idx.reserve(nodes.size() / 2 + 16);

    auto get_idx = [&](Node* n) -> int {
        auto it = node_idx.find(n);
        if (it != node_idx.end()) return it->second;
        int id = (int)line_nodes.size();
        node_idx.emplace(n, id);
        line_nodes.push_back(n);
        return id;
    };

    std::vector<std::vector<int>> adj;
    for (auto n : ns) {
        if (n->invalid()) continue;
        bool has_line = false;
        for (auto e : *n) {
            if (is_interior_line(e) && e->nxt->n->type != Node::Padding) {
                has_line = true;
                break;
            }
        }
        if (!has_line) continue;
        int u = get_idx(n);
        if ((int)adj.size() <= u) adj.resize(u + 1);
        for (auto e : *n) {
            if (!is_interior_line(e)) continue;
            Node* nb = e->nxt->n;
            if (!nb || nb->invalid() || nb->type == Node::Padding) continue;
            int v = get_idx(nb);
            if ((int)adj.size() <= v) adj.resize(v + 1);
            // Avoid duplicate parallel neighbor entries
            auto& au = adj[u];
            if (std::find(au.begin(), au.end(), v) == au.end()) {
                au.push_back(v);
            }
        }
    }

    const int N = (int)line_nodes.size();
    if (N == 0) return;

    const int ngh = std::max(1, automata_ngh);
    const int ngh2 = std::max(ngh, automata_ngh2);
    const int max_visited = 2 * ngh2 + 1; // Exact 1D-curve budget so dense grids stay O(N)
    const double step_unit = ev_quant;
    const double v3_gain = automata_v3_scale;
    const double v0_gain = automata_v0_scale;
    const double step_damp = automata_damp;

    std::vector<int> stamp(N, 0);
    int cur_stamp = 0;
    std::vector<int> q_node;
    std::vector<int> q_dist;
    q_node.reserve(max_visited + 16);
    q_dist.reserve(max_visited + 16);

    std::vector<std::pair<Node*, Vec2i>> moves;
    moves.reserve(N);

    for (int u = 0; u < N; ++u) {
        Node* n = line_nodes[u];
        if (n->invalid() || n->type != Node::Floating) continue;
        auto const& au = adj[u];
        if (au.empty()) continue;

        const bool is_tip = (au.size() == 1);
        if (is_tip && tip_mode == TipPin) continue;

        Vec2 p = n->p();

        // 1-hop Laplacian smoothing vector along incident line() edges
        Vec2 v0(0.0, 0.0);
        for (int nb : au) {
            v0 += line_nodes[nb]->p() - p;
        }
        v0 /= (double)au.size();

        // Bounded BFS along interior line() graph up to depth ngh2 (40) / max_visited (81)
        ++cur_stamp;
        q_node.clear();
        q_dist.clear();
        stamp[u] = cur_stamp;
        q_node.push_back(u);
        q_dist.push_back(0);

        Vec2 mid = p;
        size_t head = 0;
        while (head < q_node.size() && (int)q_node.size() < max_visited) {
            int cur = q_node[head];
            int d = q_dist[head];
            ++head;
            if (d >= ngh2) continue;
            for (int nb : adj[cur]) {
                if (stamp[nb] == cur_stamp) continue;
                stamp[nb] = cur_stamp;
                q_node.push_back(nb);
                q_dist.push_back(d + 1);
                mid += line_nodes[nb]->p();
                if ((int)q_node.size() >= max_visited) break;
            }
        }
        mid /= (double)q_node.size();

        // Near-neighborhood (depth 1..ngh) weighted repulsion target
        Vec2 pn(0.0, 0.0);
        double pws = 0.0;
        for (size_t qi = 1; qi < q_node.size(); ++qi) {
            if (q_dist[qi] > ngh) break;
            Vec2 q = line_nodes[q_node[qi]]->p();
            double pw = (q - mid).dot() / ((q - p).dot() + 1.0);
            pn += q * pw;
            pws += pw;
        }
        if (pws <= 1e-12) continue;
        pn /= pws;

        Vec2 v3 = (pn - p).unit0() * (step_unit * 2.2);
        Vec2 v_raw;
        if (is_tip && tip_mode == TipGrow) {
            v_raw = v3 * -1.0;
        } else if (is_tip && tip_mode == TipRetract) {
            v_raw = v0;
        } else {
            v_raw = v0 - v3;
        }
        Vec2 v = v_raw * (0.6 * automata_scale);
        Vec2i target = (Vec2(n->cp) + v).round();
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
*/



void Complex::automata_contour_wall() {
    create_edge_contours();
    if (cntrs.empty()) return;

    const int ngh = std::max(1, automata_ngh);
    const int ngh2 = std::max(ngh, automata_ngh2);
    const double step_unit = ev_quant;
    const double v3_gain = automata_v3_scale;
    const double v0_gain = automata_v0_scale;
    const double step_damp = automata_damp;

    // Accumulate & average displacement per node so shared walls, branches, and degree-1 tips
    // receive symmetric averaged motion from all incident face-wall contour walks.
    std::unordered_map<Node*, Vec2> accum_v;
    std::unordered_map<Node*, int> accum_cnt;
    std::vector<Node*> order;
    accum_v.reserve(nodes.size() / 2 + 16);
    accum_cnt.reserve(nodes.size() / 2 + 16);

    for (auto cntr_p : cntrs) {
        Contour& cntr = *cntr_p;
        int cnt_sz = cntr.count();
        if (cnt_sz < 2) continue;

        int max_k2 = std::min(cnt_sz / 2, ngh2);
        int max_k1 = std::min(cnt_sz / 2, ngh);

        for (int i = 0; i < cnt_sz; ++i) {
            Edge* e = cntr[i];
            if (!e) continue;
            Node* n = e->n;
            if (!n || n->invalid() || n->type != Node::Floating) continue;

            Edge* prev_e = cntr[i - 1];
            if (!prev_e) continue;

            const bool is_tip = (prev_e == e->j);
            if (is_tip && tip_mode == TipPin) continue;

            Vec2 p = n->p();
            Vec2 v1 = e->v();
            Vec2 v2 = prev_e->v() * -1.0;
            Vec2 v0 = (v1 + v2) * 0.5;

            Vec2 mid = p;
            double midws = 1.0;
            for (int k = 1; k <= max_k2; ++k) {
                mid += cntr[i + k]->n->p() + cntr[i - k]->n->p();
                midws += 2.0;
            }
            mid /= midws;

            Vec2 pn(0.0, 0.0);
            double pws = 0.0;
            for (int k = 1; k <= max_k1; ++k) {
                Vec2 q1 = cntr[i + k]->n->p();
                Vec2 q2 = cntr[i - k]->n->p();
                double pw1 = (q1 - mid).dot() / ((q1 - p).dot() + 1.0);
                double pw2 = (q2 - mid).dot() / ((q2 - p).dot() + 1.0);
                pn += q1 * pw1 + q2 * pw2;
                pws += pw1 + pw2;
            }
            if (pws <= 1e-12) continue;
            pn /= pws;

            Vec2 v3 = (pn - p).unit0() * (step_unit * v3_gain);
            Vec2 v_raw;
            if (is_tip && tip_mode == TipGrow) {
                v_raw = v3 * -1.0;
            } else if (is_tip && tip_mode == TipRetract) {
                v_raw = v0 * v0_gain;
            } else {
                v_raw = v0 * v0_gain - v3;
            }
            Vec2 v = v_raw * (step_damp * automata_scale);

            auto it = accum_cnt.find(n);
            if (it == accum_cnt.end()) {
                order.push_back(n);
                accum_v[n] = v;
                accum_cnt[n] = 1;
            } else {
                accum_v[n] += v;
                it->second += 1;
            }
        }
    }

    for (Node* n : order) {
        if (n->invalid()) continue;
        int cnt = accum_cnt[n];
        if (cnt <= 0) continue;
        Vec2 v = accum_v[n] / (double)cnt;
        Vec2i target = (Vec2(n->cp) + v).round();
        if (target == n->cp) continue;
        if (move_mode == Consec) {
            move_consec(*n, target);
        } else {
            move(*n, target);
        }
    }
    if (move_mode != Consec) {
        move_nodes();
    }
}

void Complex::apply_line_color_rule() {
    double f1 = std::max(-1.0, std::min(1.0, line_blend_1));
    double f2 = std::max(-1.0, std::min(1.0, line_blend_2));
    double f3 = std::max(-1.0, std::min(1.0, line_blend_3));
    if (f1 == 0.0 && f2 == 0.0 && f3 == 0.0) return;

    int n1 = std::max(1, line_blend_split);
    int n2 = std::max(n1, line_blend_split_2);
    double walk = std::max(0.0, sphere_walk);
    const double mixlen = std::max(0.1, mix_q) * ev_quant;

    // Snapshot existing nodes so newly created split vertices are not traversed mid-pass.
    std::vector<Node*> orig_nodes;
    orig_nodes.reserve(nodes.size());
    for (auto n : ns) {
        if (!n->invalid()) orig_nodes.push_back(n);
    }

    std::vector<Edge*> line_edges;

    // Pass 1: Bound spatial color bleed by splitting the two transverse edges incident to n
    // on each blended line half-edge e (A->B):
    //  - e->prv (C->A): split e->prv->j (A->C) at distance <= mixlen from A
    //  - sp = e->j->nxt (A->D): split sp (A->D) at distance <= mixlen from A
    // Both splits keep Edge* e and Edge* sp anchored at A while preserving interpolated colors.
    for (Node* n : orig_nodes) {
        if (n->invalid()) continue;

        line_edges.clear();
        for (auto e : *n) {
            if (!e->t || e->t->invalid()) continue;
            if (!e->j || epadding(e) || jpadding(e)) continue;
            if (!e->line()) continue;
            line_edges.push_back(e);
        }

        int cnt = (int)line_edges.size();
        if (cnt == 0) continue;
        double f = (cnt < n1) ? f1 : (cnt < n2 ? f2 : f3);
        if (f == 0.0) continue;

        for (Edge* e : line_edges) {
            if (!e || !e->t || e->t->invalid() || e->n != n) continue;
            if (!e->j || epadding(e) || jpadding(e)) continue;

            // 1) len(e - e->prv) = |A - C|
            if (e->prv && e->prv->j) {
                double len1 = Vec2(e->n->cp - e->prv->n->cp).l2();
                if (len1 > mixlen) {
                    double ratio = (len1 < 1.5 * mixlen) ? 0.5 : (1.0 - (mixlen / len1));
                    split_edge(e->prv->j, ratio, refract_split_area_min);
                }
            }

            // 2) len(e->j->nxt->nxt - e->j->nxt) = |D - A|
            Edge* sp = e->sprv();
            if (sp && sp->t && !sp->t->invalid() && sp->nxt && sp->j) {
                double len2 = Vec2(sp->nxt->n->cp - sp->n->cp).l2();
                if (len2 > mixlen) {
                    double ratio = (len2 < 1.5 * mixlen) ? 0.5 : (1.0 - (mixlen / len2));
                    split_edge(sp, ratio, refract_split_area_min);
                }
            }
        }
    }

    // Pass 2: Topology is now fixed; accumulate symmetric color deltas in active color space.
    struct SpaceDelta { double c0 = 0.0, c1 = 0.0, c2 = 0.0, a = 0.0; };
    std::unordered_map<Edge*, SpaceDelta> deltas;

    for (Node* n : orig_nodes) {
        if (n->invalid()) continue;

        line_edges.clear();
        for (auto e : *n) {
            if (!e->t || e->t->invalid()) continue;
            if (!e->j || epadding(e) || jpadding(e)) continue;
            if (!e->line()) continue;
            line_edges.push_back(e);
        }

        // Color rule in active color space: symmetric lerp between e->c and e->sprv()->c
        //  - 1 <= cnt < n1  -> factor f1 (first slider,  [-1, 1])
        //  - n1 <= cnt < n2 -> factor f2 (second slider, [-1, 1])
        //  - cnt >= n2      -> factor f3 (third slider,  [-1, 1])
        int cnt = (int)line_edges.size();
        if (cnt == 0) continue;
        double f = (cnt < n1) ? f1 : (cnt < n2 ? f2 : f3);
        if (f == 0.0) continue;

        for (Edge* e : line_edges) {
            Edge* sp = e->sprv();
            if (!sp || !sp->t || sp->t->invalid()) continue;
            double len1 = Vec2(e->n->cp - e->prv->n->cp).l2();
            double len2 = Vec2(sp->nxt->n->cp - sp->n->cp).l2();
            if (len1 > mixlen * 1.05 || len2 > mixlen * 1.05) continue;

            double a0, a1, a2, b0, b1, b2;
            e->c.to_space(a0, a1, a2);
            sp->c.to_space(b0, b1, b2);
            double d0 = (b0 - a0) * f;
            double d1 = (b1 - a1) * f;
            double d2 = (b2 - a2) * f;
            double da = (sp->c.a - e->c.a) * f;
            auto& u0 = deltas[e];
            u0.c0 += d0; u0.c1 += d1; u0.c2 += d2; u0.a += da;
            auto& u1 = deltas[sp];
            u1.c0 -= d0; u1.c1 -= d1; u1.c2 -= d2; u1.a -= da;
        }
    }

    for (auto const& kv : deltas) {
        Edge* e = kv.first;
        if (!e || !e->t || e->t->invalid()) continue;
        double c0, c1, c2;
        e->c.to_space(c0, c1, c2);
        e->c = Col::from_space(
            c0 + kv.second.c0,
            c1 + kv.second.c1,
            c2 + kv.second.c2,
            e->c.a + kv.second.a,
            walk
        );
    }
}

void Complex::automata_line_smooth() {
    apply_line_color_rule();

    double scale = std::max(0.0, std::min(1.0, smooth_scale));
    if (scale <= 0.0) return;

    std::vector<std::pair<Node*, Vec2i>> moves;
    moves.reserve(nodes.size() / 2 + 16);

    for (auto n : ns) {
        if (n->invalid() || n->type != Node::Floating) continue;

        Vec2 v(0.0, 0.0);
        int move_cnt = 0;

        for (auto e : *n) {
            if (!e->t || e->t->invalid()) continue;
            if (!e->j || epadding(e) || jpadding(e)) continue;
            if (!e->line()) continue;
            if (e->nxt->n->type != Node::Padding) {
                v += e->v();
                ++move_cnt;
            }
        }

        if (move_cnt > 0) {
            Vec2 dv = (v / (double)move_cnt) * scale;
            Vec2i target = (Vec2(n->cp) + dv).round();
            if (target != n->cp) {
                moves.emplace_back(n, target);
            }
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

bool Complex::automata()
{
    ++automata_counter;
    ++iteration_count;
    last_delaunay_flips = 0;

    if (automata_mode == ChaosFlow) {
        // Chaos flow on Tri::color + process() on Edge::c (+ optional Sederberg DDT sweep)
        edger_flat();
    } else if (automata_mode == LineSmooth) {
        // Smooth kinetic rule on e->line() + symmetric 2+-line / 1-line Edge::c blend/repulsion
        color_to_line();
        automata_line_smooth();
    } else {
        // Edge::c contour automata (C:\femton rule generalized to arbitrary planar Edge::c line() graphs)
        color_to_line();
        if (do_refracture) {
            for (auto it = nodes.begin(); it != nodes.end(); ++it) {
                Node* n = *it;
                if (!n->invalid()) refracture_flat(*n);
            }
            color_to_line();
        }
        apply_line_color_rule();
        if (automata_mode == ContourWall) {
            automata_contour_wall();
        } else {
            automata_contour_bfs();
        }
    }

    if (do_mix) {
        color_to_line();
        mix_global();
        color_to_line();
    }

    process();
    if (do_sederberg) {
        lawson_simple(false);
    }
    waste();
    color_to_line();

    return true;
}

/*Delaunay stuff*/

bool Complex::jt_inside_circumcircle(Edge* e) {
    Vec2i a(e->t->a.n->cp), b(e->t->b.n->cp), c(e->t->c.n->cp), d(e->j->prv->n->cp);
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
    return e->quasi_line() || quasi_line(e) || !quad_is_planar(e);
}

bool Complex::flip_delaunay(Edge* e, bool constrained) {
    if(epadding(e) || jpadding(e) || (constrained && this->constrained(e)) || !jt_inside_circumcircle(e))
        return false;
    // Ensure quad is strictly convex before flipping
    Vec2i p = e->n->cp, r = e->nxt->n->cp, s = e->prv->n->cp, q = e->j->prv->n->cp;
    if (Vec2i::area(p, q, s) <= 0 || Vec2i::area(r, s, q) <= 0)
        return false;
    Core::dflip(e, !constrained, 1.0);
    return true;
}

void Complex::delaunify(bool constrained) {
    bool f;
    int iter = 0;
    do {
        f = false;
        for(auto t : ts) {
            f |= flip_delaunay(&t->a, constrained);
            f |= flip_delaunay(&t->b, constrained);
            f |= flip_delaunay(&t->c, constrained);
        }
    } while(f && ++iter < 1000);
}


bool Complex::redelaunay(Edge* e)
{
    if(jpadding(e) || epadding(e)) return false;

    if(constrained(e)) return false;

    if(jt_inside_circumcircle(e)) {
        Core::dflip(e, false, 1.0);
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

