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
            auto cdist = edge_color_dist(e);
            if(cdist < color_dist_th)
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

bool Complex::automata()
{
    ++automata_counter;

    // 1. Chaos flow configuration (from 2018 blend.cpp edger_flat) on all nodes
    for (auto n : ns) {
        if (n->invalid() || n->type == Node::Corner || n->type == Node::Padding)
            continue;

        Vec2 v;
        int count = 0;
        for (auto e : *n) {
            if (epadding(e) || jpadding(e))
                continue;

            if (e->t->color.i() - e->j->t->color.i() > 0.0) {
                v += Vec2(e->nxt->n->cp - e->n->cp) * 0.2;
                ++count;
            } else {
                e->t->color += (e->j->t->color - e->t->color) * (0.5 * 0.3);
            }
        }
        if (count < 1)
            continue;

        if (!norm_smooth) {
            v /= (double)count;
            move(*n, (Vec2(n->cp) + v * automata_scale).round());
        } else if (v.l2() > 1e-12) {
            v.norm();
            move(*n, (Vec2(n->cp) + v * (automata_scale * 20.0)).round());
        }
    }

    move_nodes();
    color_to_line();

    // 2. Global contour split_line (same min_split_length = ev_quant * 3 as Brush::split_line)
    const double min_split_length = ev_quant * 3.0;
    auto candidates = trigons;
    for (auto t : Eutris(&candidates)) {
        for (auto e : *t) {
            if (!e->line())
                continue;
            if (flip_delaunay(e)) {
                candidates.push_back(e->t);
                candidates.push_back(e->j->t);
            }
            if (e->v().length() < min_split_length * 2.0)
                continue;
            if (Node* new_n = split_edge(e, 0.5)) {
                for (auto i : *new_n)
                    candidates.push_back(i->t);
            }
        }
    }

    // 3. Same canvas treatment as Brush::treat_canvas()
    color_to_line();
    if (move_mode != KineticDelaunay && move_mode != Hybrid) {
        delaunify();
    }
    purge();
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

