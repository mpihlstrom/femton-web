#include "globals.h"
#include "complex/complex.h"
#include "contour.h"
#include <unordered_set>

void Complex::color_to_line() {
    for(auto t : ts) {
        for(auto e : *t) {
            if(jpadding(e) || epadding(e)) {
                e->w = e->j->w = 1.0;
                continue;
            }
            auto cdist = e->t->color.dist_2015(e->j->t->color);
            if(cdist <= color_dist_th)
                e->w = e->j->w = 0;
            else
                e->w = e->j->w = cdist;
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

    // Criterion (1): every regular half-edge e is within merge_color_dist_th of the
    // area-weighted mean color of the star.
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
    for(auto e : *n) {
        if (jpadding(e) || epadding(e)) {
            e->w = e->j->w = 1.0;
            continue;
        }
        auto cdist = edge_color_dist(e);
        if(cdist < com->color_dist_th)
            e->w = e->j->w = 0;
        else
            e->w = e->j->w = cdist;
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

bool Complex::contour_tri(Edge const* e) const {
    // Match HEAD 2015-07-16 complex.h:13: compare e->t->color and e->j->t->color directly
    // (including across border edges where j->t is Black padding, so refracture_flat splits border edges).
    if (!e || !e->j || !e->t || !e->j->t) return false;
    return e->t->color.dist_2015(e->j->t->color) > color_dist_th;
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

            // 2015-07-16 HEAD chaos flow configuration (blend.cpp edger_flat) operating on Tri::color.
            // Default (reverse_flow == false) swaps e->t <-> e->j->t so our Y-up WebGL mesh matches
            // 2015's Y-down visual chirality; reverse_flow == true mirrors the swirl handedness
            // while keeping darker->brighter diffusion identical.
            Tri* t_hi = reverse_flow ? e->t : e->j->t;
            Tri* t_lo = reverse_flow ? e->j->t : e->t;
            if (t_hi->color.intensity_2015() - t_lo->color.intensity_2015() > 0.0) {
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

void Complex::blend_flat(Node& n) {
    if (n.invalid()) return;
    const double blendlen = 300.0;
    std::vector<Edge*> star;
    for (auto e : n) star.push_back(e);

    for (auto e : star) {
        if (n.invalid()) return;
        if (e->t->invalid() || e->n != &n) continue;
        if (epadding(e) || jpadding(e)) continue;
        if (!e->nxt || !e->nxt->j || jpadding(e->nxt)) continue;

        if (contour_tri(e->nxt)) {
            double len = Vec2(e->nxt->n->cp - e->nxt->j->prv->n->cp).l2();
            if (len > blendlen) {
                // 2018 split(e, dr) -> femton-web split_edge(e, 1.0 - dr, ma)
                split_edge(e->nxt->j->nxt, 1.0 - (blendlen / len), refract_split_area_min);
            } else {
                e->t->color += (e->j->t->color - e->t->color) * 0.5;
            }
        }
    }
}

void Complex::refracture_flat(Node& n) {
    if (n.invalid()) return;
    const double max_len = units_per_pixel * refract_len_px;
    std::vector<Edge*> star;
    for (auto e : n) star.push_back(e);

    for (auto e : star) {
        if (n.invalid()) return;
        if (e->t->invalid() || e->n != &n) continue;
        // Match HEAD 2015-07-16 blend.cpp:309-320: only skip padding-triangle edges, NOT border edges
        // whose twin j->t is Padding (so stretched border edges > 2*UPP split just like in (copy).fem).
        if (epadding(e) || e->nxt->n->type == Node::Padding) continue;

        double len = Vec2(e->nxt->n->cp - e->n->cp).l2();
        if (len > max_len && contour_tri(e)) {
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

    Edge* mergee = nullptr;
    double min_d2 = 1e300;
    for (auto e : n) {
        // Match HEAD 2015-07-16 blend.cpp:295: skip only padding(e), NOT jpadding(e), so border nodes
        // adjacent to Black padding are preserved just like in (copy).fem.
        if (epadding(e)) continue;
        Vec2i dv = e->nxt->n->cp - e->n->cp;
        double d2 = (double)dv.x * (double)dv.x + (double)dv.y * (double)dv.y;
        if (d2 < min_d2) {
            min_d2 = d2;
            mergee = e;
        }
        if (e->t->color.dist_2015(e->j->t->color) > merge_color_dist_th) {
            return;
        }
    }
    if (n.type == Node::Border) {
        mergee = n.border();
    }
    if (mergee) {
        merge_edge(mergee);
    }
}

bool Complex::redelaunay_tri(Edge* e, int depth) {
    if (depth > 32 || !e || !e->j || epadding(e) || jpadding(e)) return false;
    if (contour_tri(e)) return false;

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

void Complex::process(Node& n) {
    if (n.invalid()) return;
    if (do_blend) blend_flat(n);
    if (do_refracture) refracture_flat(n);
    minlengthmerge(n);
    if (do_decimate) decimate_flat(n);
    if (do_delaunay && move_mode != KineticDelaunay && move_mode != Hybrid) delaunay_tri(n);
}

void Complex::process() {
    for (auto it = nodes.begin(); it != nodes.end(); ++it) {
        Node* n = *it;
        if (!n->invalid()) {
            process(*n);
        }
    }
}

bool Complex::automata()
{
    ++automata_counter;
    ++iteration_count;
    last_delaunay_flips = 0;

    // 2018 op.cpp iterate() when facecolor == true:
    //   1. edger_flat() (chaos flow on Tri::color)
    //   2. process()    (blend_flat, refracture_flat, minlengthmerge, decimate_flat, delaunay_tri)
    edger_flat();
    process();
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
    return e->line();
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

