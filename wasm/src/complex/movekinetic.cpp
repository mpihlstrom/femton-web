#include "complex.h"
#include "kinetic_poly.h"
#include "common/color.h"
#include "common/common.h"
#include "globals.h"

#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <cmath>
#include <algorithm>

using namespace kinetic;

namespace {

inline Edge* canonical_edge(Edge* e) {
    return (e < e->j) ? e : e->j;
}

inline ExactPoly dot_poly(Vec2i x0, Vec2i x1) {
    int64_t x0x0 = x0 & x0;
    int64_t x0x1 = x0 & x1;
    int64_t x1x1 = x1 & x1;
    return ExactPoly({
        BigInt(x0x0),
        BigInt(-2 * x0x0 + 2 * x0x1),
        BigInt(x0x0 - 2 * x0x1 + x1x1)
    });
}

inline ExactPoly wedge_poly(Vec2i x0, Vec2i x1, Vec2i y0, Vec2i y1) {
    int64_t x0y0 = x0 ^ y0;
    int64_t x0y1 = x0 ^ y1;
    int64_t x1y0 = x1 ^ y0;
    int64_t x1y1 = x1 ^ y1;
    return ExactPoly({
        BigInt(x0y0),
        BigInt(-2 * x0y0 + x0y1 + x1y0),
        BigInt(x0y0 - x0y1 - x1y0 + x1y1)
    });
}

inline ExactPoly tri_area_poly(Node const* a, Node const* b, Node const* c) {
    Vec2i ab0 = b->pp - a->pp, ab1 = b->cp - a->cp;
    Vec2i ac0 = c->pp - a->pp, ac1 = c->cp - a->cp;
    return wedge_poly(ab0, ab1, ac0, ac1);
}

inline ExactPoly tri_area_poly(Tri const* t) {
    return tri_area_poly(t->a.n, t->b.n, t->c.n);
}

inline ExactPoly edge_len2_poly(Edge const* e) {
    Vec2i ab0 = e->nxt->n->pp - e->n->pp;
    Vec2i ab1 = e->nxt->n->cp - e->n->cp;
    return dot_poly(ab0, ab1);
}

// Quartic InCircle polynomial P(t) for edge e (p->r in tri (p,r,s), opposite node q in e->j->t):
// P(t) = (u.u)(v^w) - (v.v)(u^w) + (w.w)(u^v)  where u = p-q, v = r-q, w = s-q.
// P(t) > 0 iff q is strictly inside circumcircle(p, r, s) (Delaunay violated).
inline ExactPoly edge_incircle_poly(Edge const* e) {
    Node const* p = e->n;
    Node const* r = e->nxt->n;
    Node const* s = e->prv->n;
    Node const* q = e->j->prv->n;

    Vec2i u0 = p->pp - q->pp, u1 = p->cp - q->cp;
    Vec2i v0 = r->pp - q->pp, v1 = r->cp - q->cp;
    Vec2i w0 = s->pp - q->pp, w1 = s->cp - q->cp;

    return dot_poly(u0, u1) * wedge_poly(v0, v1, w0, w1)
         - dot_poly(v0, v1) * wedge_poly(u0, u1, w0, w1)
         + dot_poly(w0, w1) * wedge_poly(u0, u1, v0, v1);
}

inline bool node_moved(Node const* n) {
    return n->pp != n->cp;
}

inline double tri_area_at(Tri const* t, double tau) {
    Vec2 a = t->a.n->ppcp(tau);
    Vec2 b = t->b.n->ppcp(tau);
    Vec2 c = t->c.n->ppcp(tau);
    return std::fabs((b - a) ^ (c - a));
}

inline void update_tri_edge_weights(Complex* com, Tri* t) {
    if (!t || t->invalid()) return;
    for (auto e : *t) {
        if (!e->j || !e->j->t) continue;
        if (jpadding(e) || epadding(e)) {
            e->w = e->j->w = 1.0;
            continue;
        }
        double cdist = edge_color_dist(e);
        if (cdist < com->color_dist_th)
            e->w = e->j->w = 0.0;
        else
            e->w = e->j->w = cdist;
    }
}

struct KineticEvent {
    enum Kind {
        Delaunay = 0,
        Collinear = 1
    };

    Kind kind = Delaunay;
    ExactRoot root;
    Edge* edge = nullptr;    // canonical edge (for Delaunay) or flip_e (for Collinear)
    Tri* tri = nullptr;      // target triangle (for Collinear)
    uint64_t gen = 0;
    int overlap = 0;
    int seq = 0;
};

// Min-heap comparator (returns true if 'a' has LOWER priority than 'b', i.e., a comes AFTER b)
struct KineticEventAfter {
    bool operator()(const KineticEvent* a, const KineticEvent* b) const {
        int c = ExactRoot::compare(a->root, b->root);
        if (c != 0) return c > 0;
        // At equal exact time: overlaps first, then Collinear before Delaunay, then FIFO seq
        if (a->overlap != b->overlap) return a->overlap < b->overlap;
        if (a->kind != b->kind) return a->kind < b->kind;
        return a->seq > b->seq;
    }
};

// Find earliest time t* in [t_cur, 1] where triangle area f(t) hits <= 0
// (ignoring t_cur itself if f(t_cur) == 0 and f(t_cur + eps) > 0, i.e., freshly opened triangle).
bool find_collinear_event(const ExactPoly& f, const ExactRoot& t_cur, ExactRoot& out_root) {
    if (f.is_zero()) {
        // Identically collinear triangle (degenerate)
        out_root = t_cur;
        return true;
    }
    if (f.degree() == 0) {
        if (f.c[0].sgn() <= 0) {
            out_root = t_cur;
            return true;
        }
        return false;
    }

    auto roots = isolate_roots_unit(f);

    // Check sign immediately right of t_cur (if t_cur < 1)
    if (ExactRoot::compare(t_cur, ExactRoot::one()) < 0) {
        int s_right = eval_sign_right_of(f, t_cur, roots);
        if (s_right <= 0) {
            out_root = t_cur;
            return true;
        }
    }

    // Otherwise f(t_cur + eps) > 0, so look for earliest root strictly in (t_cur, 1]
    for (const auto& r : roots) {
        if (ExactRoot::compare(r, t_cur) > 0) {
            out_root = r;
            return true;
        }
    }
    return false;
}

// Local pair removal along edge e (keeps e->n, retires e->nxt->n, e->t, e->j->t).
// Returns the surviving node or nullptr if degenerate removal was handled.
Node* remove_overlap_edge(Edge* e, std::vector<Tri*>& affected_tris, std::vector<Edge*>& affected_edges) {
    Node* n = e->n;
    Node* s = e->nxt->n;
    Edge* j = e->j;
    Tri* et = e->t;
    Tri* jt = j->t;

    if (Complex::remove_self_folded_tri(e) ||
        Complex::remove_self_folded_tri(e->nxt) ||
        Complex::remove_self_folded_tri(e->prv)) {
        return nullptr;
    }
    if (Complex::remove_double_linked_tri(e) || Complex::remove_double_linked_tri(j)) {
        return nullptr;
    }

    // Preserve stricter node type (Border/Corner/Padding over Floating)
    if (s->type > n->type) {
        std::swap(e, j);
        std::swap(n, s);
        std::swap(et, jt);
    }

    Edge *eprv = e->prv, *enxt = e->nxt;
    Edge *jprv = j->prv, *jnxt = j->nxt;

    bool n_moved = (n->pp != n->cp);
    bool s_moved = (s->pp != s->cp);
    if (n_moved && !s_moved) {
        Core::inherit_collapse_color(e, n, s);
    } else if (s_moved && !n_moved) {
        Core::inherit_collapse_color(e, s, n);
    }

    int star_guard = 0;
    for (auto i = jprv->j; i != enxt && ++star_guard < 4096; i = i->snxt()) {
        i->n = n;
        affected_tris.push_back(i->t);
    }

    n->setentry(eprv->j);
    if (eprv->n->entry() == eprv) eprv->n->setentry(enxt->j);
    if (jprv->n->entry() == jprv) jprv->n->setentry(jnxt->j);

    enxt->j->link(eprv->j);
    jnxt->j->link(jprv->j);

    et->retire();
    jt->retire();
    s->status = Node::Dead;

    if (eprv->j) affected_edges.push_back(eprv->j);
    if (jprv->j) affected_edges.push_back(jprv->j);
    for (auto i : *n) {
        affected_tris.push_back(i->t);
        for (auto te : *i->t) affected_edges.push_back(te);
    }
    return n;
}

} // namespace

void Complex::move_nodes_kinetic(bool hybrid)
{
    last_delaunay_flips = 0;
    last_collinear_flips = 0;

    if (mv_nodes.empty()) return;

    // Ensure valid starting Delaunay state at t = 0 before applying motion
    color_to_line();
    delaunify(hybrid);
    color_to_line();

    // Commit target positions cp = np (pp holds t = 0 positions)
    for (auto n : mv_nodes) {
        n->cp = n->np;
    }

    std::priority_queue<KineticEvent*, std::vector<KineticEvent*>, KineticEventAfter> pq;
    std::unordered_map<Edge*, uint64_t> edge_gen;
    std::unordered_map<Tri*, uint64_t> tri_gen;
    int seq = 0;

    auto schedule_tri = [&](Tri* t, const ExactRoot& t_cur) {
        if (!t || t->invalid()) return;
        uint64_t g = ++tri_gen[t];

        if (!node_moved(t->a.n) && !node_moved(t->b.n) && !node_moved(t->c.n)) {
            return;
        }

        ExactPoly f = tri_area_poly(t);
        ExactRoot ev_root;
        if (!find_collinear_event(f, t_cur, ev_root)) return;

        // Classify edge lengths at ev_root
        ExactPoly ga = edge_len2_poly(&t->a);
        ExactPoly gb = edge_len2_poly(&t->b);
        ExactPoly gc = edge_len2_poly(&t->c);

        int overlap = 0;
        Edge* flip_e = nullptr;
        if (eval_poly_sign_at(ga, ev_root) == 0) { ++overlap; flip_e = &t->a; }
        if (eval_poly_sign_at(gb, ev_root) == 0) { ++overlap; flip_e = &t->b; }
        if (eval_poly_sign_at(gc, ev_root) == 0) { ++overlap; flip_e = &t->c; }

        if (!overlap) {
            int sab = eval_poly_sign_at(ga - gb, ev_root);
            int sbc = eval_poly_sign_at(gb - gc, ev_root);
            int sca = eval_poly_sign_at(gc - ga, ev_root);
            if (sab >= 0 && sca <= 0) flip_e = &t->a;
            else if (sbc >= 0 && sab <= 0) flip_e = &t->b;
            else flip_e = &t->c;
        }

        if (!flip_e) return;

        auto* ev = new KineticEvent();
        ev->kind = KineticEvent::Collinear;
        ev->root = std::move(ev_root);
        ev->edge = flip_e;
        ev->tri = t;
        ev->gen = g;
        ev->overlap = overlap;
        ev->seq = ++seq;
        pq.push(ev);
    };

    auto schedule_edge = [&](Edge* e, const ExactRoot& t_cur) {
        if (!e || !e->j || !e->t || !e->j->t) return;
        if (e->t->invalid() || e->j->t->invalid()) return;
        if (epadding(e) || jpadding(e)) return;

        Edge* ce = canonical_edge(e);
        uint64_t g = ++edge_gen[ce];

        // In hybrid mode, contour edges are constrained and NOT flipped by Delaunay events
        if (hybrid && ce->line()) return;

        Node const* p = ce->n;
        Node const* r = ce->nxt->n;
        Node const* s = ce->prv->n;
        Node const* q = ce->j->prv->n;
        if (!node_moved(p) && !node_moved(r) && !node_moved(s) && !node_moved(q)) {
            return;
        }

        ExactPoly P = edge_incircle_poly(ce);
        ExactRoot ev_root;
        if (!find_first_positive_crossing(P, t_cur, ev_root)) return;

        auto* ev = new KineticEvent();
        ev->kind = KineticEvent::Delaunay;
        ev->root = std::move(ev_root);
        ev->edge = ce;
        ev->tri = nullptr;
        ev->gen = g;
        ev->overlap = 0;
        ev->seq = ++seq;
        pq.push(ev);
    };

    // Initial scheduling around all moving nodes at t = 0
    ExactRoot t_zero = ExactRoot::zero();
    std::unordered_set<Tri*> init_tris;
    std::unordered_set<Edge*> init_edges;

    for (auto n : mv_nodes) {
        for (auto e : *n) {
            Tri* t = e->t;
            if (t->invalid()) continue;
            init_tris.insert(t);
            for (auto te : *t) {
                if (te->j && !epadding(te) && !jpadding(te)) {
                    init_edges.insert(canonical_edge(te));
                }
                // Neighbor triangles sharing a moved edge also have moving opposite nodes for their other edges
                if (te->j && te->j->t && !te->j->t->invalid()) {
                    for (auto nte : *te->j->t) {
                        if (nte->j && !epadding(nte) && !jpadding(nte)) {
                            init_edges.insert(canonical_edge(nte));
                        }
                    }
                }
            }
        }
    }

    for (auto* t : init_tris) schedule_tri(t, t_zero);
    for (auto* e : init_edges) schedule_edge(e, t_zero);

    auto reschedule_quad = [&](Tri* t1, Tri* t2, const ExactRoot& t_now) {
        update_tri_edge_weights(this, t1);
        update_tri_edge_weights(this, t2);
        schedule_tri(t1, t_now);
        schedule_tri(t2, t_now);

        std::unordered_set<Edge*> quad_edges;
        auto collect = [&](Tri* t) {
            if (!t || t->invalid()) return;
            for (auto te : *t) {
                if (te->j && !epadding(te) && !jpadding(te)) {
                    quad_edges.insert(canonical_edge(te));
                }
            }
        };
        collect(t1);
        collect(t2);
        for (auto* qe : quad_edges) {
            schedule_edge(qe, t_now);
        }
    };

    // Main event loop
    const int MAX_EVENTS = 250000;
    int processed = 0;

    while (!pq.empty() && processed < MAX_EVENTS) {
        KineticEvent* ev = pq.top();
        pq.pop();

        struct AutoDelete {
            KineticEvent* p;
            ~AutoDelete() { delete p; }
        } guard{ev};

        if (ev->kind == KineticEvent::Delaunay) {
            Edge* ce = ev->edge;
            if (!ce || !ce->j || !ce->t || !ce->j->t) continue;
            if (ce->t->invalid() || ce->j->t->invalid()) continue;
            if (epadding(ce) || jpadding(ce)) continue;
            if (edge_gen[ce] != ev->gen) continue;
            if (hybrid && ce->line()) continue;

            // Exact convexity check of the quad at ev->root before flipping:
            // New triangles after oflip(ce) are (p, q, s) and (r, s, q).
            Node const* p = ce->n;
            Node const* r = ce->nxt->n;
            Node const* s = ce->prv->n;
            Node const* q = ce->j->prv->n;
            ExactPoly f1 = tri_area_poly(p, q, s);
            ExactPoly f2 = tri_area_poly(r, s, q);
            if (eval_poly_sign_at(f1, ev->root) <= 0 || eval_poly_sign_at(f2, ev->root) <= 0) {
                continue;
            }

            Edge* j = ce->j;
            double tau = ev->root.approx;
            if (std::isnan(tau) || std::isinf(tau)) tau = 1.0;
            else if (tau < 0.0) tau = 0.0;
            else if (tau > 1.0) tau = 1.0;
            Core::dflip(ce, !hybrid, tau);

            ++last_delaunay_flips;
            ++total_delaunay_flips;
            ++processed;

            reschedule_quad(ce->t, j->t, ev->root);

        } else {
            // Collinear / overlap event (Edge-Semantic)
            Tri* t = ev->tri;
            if (!t || t->invalid()) continue;
            if (tri_gen[t] != ev->gen) continue;

            Edge* e = ev->edge;
            if (!e || !e->j || !e->j->t) continue;

            if (ev->overlap >= 1) {
                std::vector<Tri*> aff_tris;
                std::vector<Edge*> aff_edges;
                remove_overlap_edge(e, aff_tris, aff_edges);
                ++processed;

                std::unordered_set<Tri*> uniq_t(aff_tris.begin(), aff_tris.end());
                std::unordered_set<Edge*> uniq_e;
                for (auto* at : uniq_t) {
                    if (!at || at->invalid()) continue;
                    update_tri_edge_weights(this, at);
                    schedule_tri(at, ev->root);
                    for (auto te : *at) {
                        if (te->j && !epadding(te) && !jpadding(te))
                            uniq_e.insert(canonical_edge(te));
                    }
                }
                for (auto* ae : aff_edges) {
                    if (ae && ae->j && !epadding(ae) && !jpadding(ae))
                        uniq_e.insert(canonical_edge(ae));
                }
                for (auto* ue : uniq_e) {
                    schedule_edge(ue, ev->root);
                }
            } else {
                Edge* j = e->j;
                double tau = ev->root.approx;
                if (std::isnan(tau) || std::isinf(tau)) tau = -1.0;
                else if (tau < 0.0) tau = 0.0;
                else if (tau > 1.0) tau = 1.0;
                flip(e, tau);
                ++last_collinear_flips;
                ++total_collinear_flips;
                ++processed;

                reschedule_quad(e->t, j->t, ev->root);
            }
        }
    }

    while (!pq.empty()) {
        delete pq.top();
        pq.pop();
    }

    set_node_type();
    for (auto* n : mv_nodes) {
        n->pp = n->cp;
    }

    mv_nodes.clear();
    mv_tris.clear();
    cross_counter = 0;

    color_to_line();
}
