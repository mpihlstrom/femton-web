#include "thesis.h"
#include "common/common.h"
#include "globals.h"

#include <cmath>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace thesis {

namespace {

constexpr double INV_SUB = 1.0 / (double)SUBPIXEL_SCALE;

struct Vec3d {
    double x, y, z;
    Vec3d() : x(0), y(0), z(0) {}
    Vec3d(double x, double y, double z) : x(x), y(y), z(z) {}
    Vec3d operator+(const Vec3d& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vec3d operator-(const Vec3d& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3d operator*(double s) const { return { x * s, y * s, z * s }; }
    double dot(const Vec3d& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3d cross(const Vec3d& o) const {
        return {
            y * o.z - z * o.y,
            z * o.x - x * o.z,
            x * o.y - y * o.x
        };
    }
    double norm() const { return std::sqrt(x * x + y * y + z * z); }
};

inline Vec3d node_pos3(const Node* n, double z_scale) {
    return Vec3d(
        (double)n->cp.x * INV_SUB,
        (double)n->cp.y * INV_SUB,
        n->color.intensity() * z_scale
    );
}

// Unnormalized 3D cross-product normal N = (b - a) x (c - a)  (eq. 8)
// Note: for CCW triangles in 2D, N.z = 2 * Area_2D > 0, and ||N|| = 2 * Area_3D.
inline Vec3d tri_normal_raw(const Node* a, const Node* b, const Node* c, double z_scale) {
    Vec3d pa = node_pos3(a, z_scale);
    Vec3d pb = node_pos3(b, z_scale);
    Vec3d pc = node_pos3(c, z_scale);
    return (pb - pa).cross(pc - pa);
}

inline Vec3d tri_normal_raw(const Tri* t, double z_scale) {
    return tri_normal_raw(t->a.n, t->b.n, t->c.n, z_scale);
}

inline Vec3d tri_unit_normal(const Tri* t, double z_scale) {
    Vec3d n = tri_normal_raw(t, z_scale);
    double len = n.norm();
    if (len < 1e-12) return Vec3d(0.0, 0.0, 1.0);
    return n * (1.0 / len);
}

// Cost between two triangles defined by raw normals na, nb:
// SSC (eq. 7): ||gradA|| ||gradB|| - gradA . gradB, where grad = (-Nx/Nz, -Ny/Nz)
// ASC (eq. 9): ||NA|| ||NB|| - NA . NB
inline double pair_cost(const Vec3d& na, const Vec3d& nb, CostType cost) {
    if (cost == Cost_SSC) {
        double az = std::fabs(na.z) > 1e-12 ? na.z : 1e-12;
        double bz = std::fabs(nb.z) > 1e-12 ? nb.z : 1e-12;
        double gax = -na.x / az, gay = -na.y / az;
        double gbx = -nb.x / bz, gby = -nb.y / bz;
        double la = std::sqrt(gax * gax + gay * gay);
        double lb = std::sqrt(gbx * gbx + gby * gby);
        double val = la * lb - (gax * gbx + gay * gby);
        return val > 0.0 ? val : 0.0;
    } else {
        // ASC (eq. 9)
        double la = na.norm();
        double lb = nb.norm();
        double val = la * lb - na.dot(nb);
        return val > 0.0 ? val : 0.0;
    }
}

inline double edge_cost_current(const Edge* e, CostType cost, double z_scale) {
    if (!e || !e->j || !e->t || !e->j->t) return 0.0;
    if (e->t->invalid() || e->j->t->invalid()) return 0.0;
    Vec3d na = tri_normal_raw(e->t, z_scale);
    Vec3d nb = tri_normal_raw(e->j->t, z_scale);
    return pair_cost(na, nb, cost);
}

inline bool quad_is_strictly_convex(const Edge* e) {
    Vec2i p = e->n->cp;
    Vec2i r = e->nxt->n->cp;
    Vec2i s = e->prv->n->cp;
    Vec2i q = e->j->prv->n->cp;
    return Vec2i::area(p, q, s) > 0 && Vec2i::area(r, s, q) > 0;
}

inline bool should_flip_ddt(Edge* e, CostType cost, OptProc proc, double z_scale, double& delta_cost) {
    delta_cost = 0.0;
    if (!e || !e->j || epadding(e) || jpadding(e)) return false;
    if (!quad_is_strictly_convex(e)) return false;

    if (cost == Cost_Delaunay) {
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

    Edge* j = e->j;
    const Node* p = e->n;
    const Node* r = e->nxt->n;
    const Node* s = e->prv->n;
    const Node* q = j->prv->n;

    // Current normals for t1=(p,r,s) and t2=(r,p,q)
    Vec3d n_old1 = tri_normal_raw(p, r, s, z_scale);
    Vec3d n_old2 = tri_normal_raw(r, p, q, z_scale);
    // Flipped normals for new_t1=(p,q,s) and new_t2=(r,s,q)
    Vec3d n_new1 = tri_normal_raw(p, q, s, z_scale);
    Vec3d n_new2 = tri_normal_raw(r, s, q, z_scale);

    double old_c = pair_cost(n_old1, n_old2, cost);
    double new_c = pair_cost(n_new1, n_new2, cost);

    if (proc == Opt_LOP) {
        // Include the 4 surrounding edges of the quadrilateral (Fig. 6):
        //   e->prv (s->p): old tri is t1, new tri is new_t1 (p,q,s)
        //   j->nxt (p->q): old tri is t2, new tri is new_t1 (p,q,s)
        //   e->nxt (r->s): old tri is t1, new tri is new_t2 (r,s,q)
        //   j->prv (q->r): old tri is t2, new tri is new_t2 (r,s,q)
        auto add_outer = [&](const Edge* oe, const Vec3d& n_old, const Vec3d& n_new) {
            if (!oe || !oe->j || !oe->j->t || oe->j->t->invalid()) return;
            Vec3d n_ext = tri_normal_raw(oe->j->t, z_scale);
            old_c += pair_cost(n_old, n_ext, cost);
            new_c += pair_cost(n_new, n_ext, cost);
        };
        add_outer(e->prv, n_old1, n_new1);
        add_outer(j->nxt, n_old2, n_new1);
        add_outer(e->nxt, n_old1, n_new2);
        add_outer(j->prv, n_old2, n_new2);
    }

    if (new_c + 1e-11 < old_c * (1.0 - 1e-9)) {
        delta_cost = new_c - old_c;
        return true;
    }
    return false;
}

inline int node_degree(const Node* n) {
    int deg = 0;
    for (auto e : *n) { (void)e; ++deg; }
    return deg;
}

// Link condition check for safe edge collapse n -> target along edge e (e->n == n, e->nxt->n == target)
inline bool can_collapse_edge(const Edge* e) {
    if (!e || !e->j || !e->t || !e->j->t) return false;
    if (e->t->invalid() || e->j->t->invalid()) return false;
    const Node* n = e->n;
    const Node* s = e->nxt->n;
    if (!n || !s || n->invalid() || s->invalid()) return false;
    if (n->type != Node::Floating) return false;
    if (s->type == Node::Padding) return false;

    const Node* opp1 = e->prv->n;
    const Node* opp2 = e->j->prv->n;
    if (!opp1 || !opp2 || opp1 == opp2) return false;
    if (node_degree(opp1) < 4 || node_degree(opp2) < 4) return false;

    // Count shared neighbors between n and s: must be exactly 2 (opp1 and opp2)
    std::unordered_set<const Node*> n_neigh;
    for (auto ne : *n) {
        n_neigh.insert(ne->nxt->n);
    }
    int shared = 0;
    for (auto se : *s) {
        if (n_neigh.count(se->nxt->n)) ++shared;
    }
    if (shared != 2) return false;

    // Verify no incident triangle around n would invert when n moves onto s->cp
    // (skipping the two triangles e->t and e->j->t which are removed by the collapse)
    for (auto ne : *n) {
        if (ne->t == e->t || ne->t == e->j->t) continue;
        if (ne->t->type == Tri::Padding) continue;
        Vec2i a = s->cp;
        Vec2i b = ne->nxt->n->cp;
        Vec2i c = ne->prv->n->cp;
        if (Vec2i::area(a, b, c) <= 0) return false;
    }

    return true;
}

inline double compute_node_measure(const Node* n, MeasureType m, double z_scale) {
    double sum_x = 0.0, sum_y = 0.0, sum_z = 0.0;
    double sum_xx = 0.0, sum_yy = 0.0, sum_xy = 0.0;
    int k = 0;
    for (auto e : *n) {
        if (e->t->invalid()) continue;
        Vec3d un = tri_unit_normal(e->t, z_scale);
        sum_x += un.x;
        sum_y += un.y;
        sum_z += un.z;
        sum_xx += un.x * un.x;
        sum_yy += un.y * un.y;
        sum_xy += un.x * un.y;
        ++k;
    }
    if (k <= 1) return 0.0;

    if (m == Measure_EM) {
        // Eq. (11): EM = 1 - mean(n_z)
        double em = 1.0 - (sum_z / (double)k);
        return em > 0.0 ? em : 0.0;
    } else if (m == Measure_RM) {
        // Eq. (12-15): first eigenvalue of 2x2 covariance matrix of (n_x, n_y)
        double mx = sum_x / (double)k;
        double my = sum_y / (double)k;
        double inv = 1.0 / (double)(k - 1);
        double cxx = (sum_xx - (double)k * mx * mx) * inv;
        double cyy = (sum_yy - (double)k * my * my) * inv;
        double cxy = (sum_xy - (double)k * mx * my) * inv;
        double tr = cxx + cyy;
        double diff = cxx - cyy;
        double disc = std::sqrt(std::max(0.0, 0.25 * diff * diff + cxy * cxy));
        double l1 = 0.5 * tr + disc;
        return l1 > 0.0 ? l1 : 0.0;
    } else {
        // Eq. (16-17): REM = first eigenvalue of 2x2 autocorrelation matrix A (no mean subtraction)
        double inv = 1.0 / (double)(k - 1);
        double axx = sum_xx * inv;
        double ayy = sum_yy * inv;
        double axy = sum_xy * inv;
        double tr = axx + ayy;
        double diff = axx - ayy;
        double disc = std::sqrt(std::max(0.0, 0.25 * diff * diff + axy * axy));
        double l1 = 0.5 * tr + disc;
        return l1 > 0.0 ? l1 : 0.0;
    }
}

inline double cot_angle_3d(const Vec3d& a, const Vec3d& b, const Vec3d& c) {
    // Angle at vertex c between (a - c) and (b - c)  (eq. 20)
    Vec3d u = a - c;
    Vec3d v = b - c;
    double sin_mag = u.cross(v).norm();
    if (sin_mag < 1e-9) return 0.0;
    double cot_v = u.dot(v) / sin_mag;
    // Clamp extreme obtuse/acute cotangents for numerical stability
    return std::max(-20.0, std::min(20.0, cot_v));
}

} // namespace

// ---------------------------------------------------------------------------
// 1. Khalimsky plane pixel-image mesh reconstruction (Sec 3.1, Fig 5)
// ---------------------------------------------------------------------------
Complex* build_khalimsky_mesh(const uint8_t* rgba, int W, int H, bool grayscale) {
    if (!rgba || W < 2 || H < 2) return nullptr;

    Complex* c = new Complex(false);
    int64_t half_w = ((int64_t)(W - 1) * SUBPIXEL_SCALE) / 2;
    int64_t half_h = ((int64_t)(H - 1) * SUBPIXEL_SCALE) / 2;
    c->_canvas = Vec2i(half_w, half_h);

    // Create W x H pixel nodes (gy = 0 is bottom row, gy = H - 1 is top row)
    std::vector<Node*> grid((size_t)W * (size_t)H, nullptr);
    for (int gy = 0; gy < H; ++gy) {
        int img_y = H - 1 - gy;
        int64_t py = -half_h + (int64_t)gy * SUBPIXEL_SCALE;
        for (int gx = 0; gx < W; ++gx) {
            int64_t px = -half_w + (int64_t)gx * SUBPIXEL_SCALE;
            size_t pix = ((size_t)img_y * (size_t)W + (size_t)gx) * 4;
            double r = rgba[pix + 0] / 255.0;
            double g = rgba[pix + 1] / 255.0;
            double b = rgba[pix + 2] / 255.0;
            if (grayscale) {
                double lum = 0.21267 * r + 0.71516 * g + 0.07217 * b;
                r = g = b = lum;
            }
            Node::Type nt = Node::Floating;
            bool on_x = (gx == 0 || gx == W - 1);
            bool on_y = (gy == 0 || gy == H - 1);
            if (on_x && on_y) nt = Node::Corner;
            else if (on_x || on_y) nt = Node::Border;

            Node* n = new Node(Vec2i(px, py), nt, Col(r, g, b, 1.0));
            grid[(size_t)gy * (size_t)W + (size_t)gx] = n;
            c->nodes.push_back(n);
        }
    }

    // Create 4 outer Padding nodes (same topology convention as config.cpp)
    int64_t pad_dist = std::max(half_w, half_h) * 3;
    Node* pS = new Node(Vec2i(0, -pad_dist), Node::Padding, Col::Black);
    Node* pE = new Node(Vec2i(pad_dist, 0), Node::Padding, Col::Black);
    Node* pN = new Node(Vec2i(0, pad_dist), Node::Padding, Col::Black);
    Node* pW = new Node(Vec2i(-pad_dist, 0), Node::Padding, Col::Black);
    c->nodes.push_back(pS);
    c->nodes.push_back(pE);
    c->nodes.push_back(pN);
    c->nodes.push_back(pW);

    struct CellEdges {
        Edge* south = nullptr;
        Edge* east = nullptr;
        Edge* north = nullptr;
        Edge* west = nullptr;
    };
    int cw = W - 1;
    int ch = H - 1;
    std::vector<CellEdges> cells((size_t)cw * (size_t)ch);

    // Create interior Khalimsky triangles with alternating diagonals (Fig. 5)
    for (int gy = 0; gy < ch; ++gy) {
        for (int gx = 0; gx < cw; ++gx) {
            Node* bl = grid[(size_t)gy * W + gx];
            Node* br = grid[(size_t)gy * W + (gx + 1)];
            Node* tl = grid[(size_t)(gy + 1) * W + gx];
            Node* tr = grid[(size_t)(gy + 1) * W + (gx + 1)];

            CellEdges& ce = cells[(size_t)gy * cw + gx];
            if (((gx + gy) & 1) == 0) {
                // Diagonal BL -- TR
                Tri* t_lo = new Tri(bl, br, tr, Tri::Regular, bl->color);
                Tri* t_hi = new Tri(bl, tr, tl, Tri::Regular, bl->color);
                t_lo->c.link(&t_hi->a);
                c->trigons.push_back(t_lo);
                c->trigons.push_back(t_hi);

                ce.south = &t_lo->a; // BL -> BR
                ce.east  = &t_lo->b; // BR -> TR
                ce.north = &t_hi->b; // TR -> TL
                ce.west  = &t_hi->c; // TL -> BL

                bl->setentry(&t_lo->a);
                br->setentry(&t_lo->b);
                tr->setentry(&t_hi->b);
                tl->setentry(&t_hi->c);
            } else {
                // Diagonal TL -- BR
                Tri* t_lo = new Tri(bl, br, tl, Tri::Regular, bl->color);
                Tri* t_hi = new Tri(br, tr, tl, Tri::Regular, br->color);
                t_lo->b.link(&t_hi->c);
                c->trigons.push_back(t_lo);
                c->trigons.push_back(t_hi);

                ce.south = &t_lo->a; // BL -> BR
                ce.east  = &t_hi->a; // BR -> TR
                ce.north = &t_hi->b; // TR -> TL
                ce.west  = &t_lo->c; // TL -> BL

                bl->setentry(&t_lo->a);
                br->setentry(&t_hi->a);
                tr->setentry(&t_hi->b);
                tl->setentry(&t_lo->c);
            }

            if (gx > 0) {
                ce.west->link(cells[(size_t)gy * cw + (gx - 1)].east);
            }
            if (gy > 0) {
                ce.south->link(cells[(size_t)(gy - 1) * cw + gx].north);
            }
        }
    }

    // Build Padding strip along all 4 sides + 4 corner padding triangles
    std::vector<Tri*> padS(cw), padE(ch), padN(cw), padW(ch);

    // South border (gx = 0..cw-1): edge BL->BR, padding tri (BR, BL, pS) CCW
    for (int gx = 0; gx < cw; ++gx) {
        Edge* be = cells[gx].south;
        Tri* pt = new Tri(be->nxt->n, be, be->n, nullptr, pS, nullptr, Tri::Padding, Col::Black);
        if (gx > 0) pt->b.link(&padS[gx - 1]->c);
        padS[gx] = pt;
        c->trigons.push_back(pt);
    }
    // East border (gy = 0..ch-1): edge BR->TR, padding tri (TR, BR, pE) CCW
    for (int gy = 0; gy < ch; ++gy) {
        Edge* be = cells[(size_t)gy * cw + (cw - 1)].east;
        Tri* pt = new Tri(be->nxt->n, be, be->n, nullptr, pE, nullptr, Tri::Padding, Col::Black);
        if (gy > 0) pt->b.link(&padE[gy - 1]->c);
        padE[gy] = pt;
        c->trigons.push_back(pt);
    }
    // North border (gx = cw-1 down to 0): edge TR->TL, padding tri (TL, TR, pN) CCW
    for (int gx = cw - 1; gx >= 0; --gx) {
        Edge* be = cells[(size_t)(ch - 1) * cw + gx].north;
        Tri* pt = new Tri(be->nxt->n, be, be->n, nullptr, pN, nullptr, Tri::Padding, Col::Black);
        if (gx < cw - 1) pt->b.link(&padN[gx + 1]->c);
        padN[gx] = pt;
        c->trigons.push_back(pt);
    }
    // West border (gy = ch-1 down to 0): edge TL->BL, padding tri (BL, TL, pW) CCW
    for (int gy = ch - 1; gy >= 0; --gy) {
        Edge* be = cells[(size_t)gy * cw].west;
        Tri* pt = new Tri(be->nxt->n, be, be->n, nullptr, pW, nullptr, Tri::Padding, Col::Black);
        if (gy < ch - 1) pt->b.link(&padW[gy + 1]->c);
        padW[gy] = pt;
        c->trigons.push_back(pt);
    }

    // 4 Corner padding triangles closing the outer ring (all CCW!)
    Node* cBL = grid[0];
    Node* cBR = grid[W - 1];
    Node* cTR = grid[(size_t)(H - 1) * W + (W - 1)];
    Node* cTL = grid[(size_t)(H - 1) * W];

    // SE corner: (pS, pE, cBR) -> a: pS->pE (outer), b: pE->cBR links padE[0]->b, c: cBR->pS links padS[cw-1]->c
    Tri* cornSE = new Tri(pS, nullptr, pE, &padE[0]->b, cBR, &padS[cw - 1]->c, Tri::Padding, Col::Black);
    // NE corner: (pE, pN, cTR) -> b: pN->cTR links padN[cw-1]->b, c: cTR->pE links padE[ch-1]->c
    Tri* cornNE = new Tri(pE, nullptr, pN, &padN[cw - 1]->b, cTR, &padE[ch - 1]->c, Tri::Padding, Col::Black);
    // NW corner: (pN, pW, cTL) -> b: pW->cTL links padW[ch-1]->b, c: cTL->pN links padN[0]->c
    Tri* cornNW = new Tri(pN, nullptr, pW, &padW[ch - 1]->b, cTL, &padN[0]->c, Tri::Padding, Col::Black);
    // SW corner: (pW, pS, cBL) -> b: pS->cBL links padS[0]->b, c: cBL->pW links padW[0]->c
    Tri* cornSW = new Tri(pW, nullptr, pS, &padS[0]->b, cBL, &padW[0]->c, Tri::Padding, Col::Black);

    pS->setentry(&cornSE->a);
    pE->setentry(&cornNE->a);
    pN->setentry(&cornNW->a);
    pW->setentry(&cornSW->a);

    c->trigons.push_back(cornSE);
    c->trigons.push_back(cornNE);
    c->trigons.push_back(cornNW);
    c->trigons.push_back(cornSW);

    return c;
}

// ---------------------------------------------------------------------------
// 2. Feature Measures: EM, RM, REM (Sec 3.7 - 3.9)
// ---------------------------------------------------------------------------
double compute_measures(Complex& com, MeasureType measure, double z_scale) {
    double max_m = 0.0;
    for (auto n : com.ns) {
        double m = compute_node_measure(n, measure, z_scale);
        n->w_ = m;
        if (m > max_m) max_m = m;
    }
    return max_m;
}

// ---------------------------------------------------------------------------
// 3. Data Dependent Triangulation: Delaunay, SSC, ASC with LOP or NOP
// ---------------------------------------------------------------------------
DdtStats run_ddt(Complex& com, CostType cost, OptProc proc, double z_scale, int max_passes) {
    DdtStats stats;

    // Compute initial total cost (for SSC / ASC)
    if (cost != Cost_Delaunay) {
        for (auto t : com.ts) {
            for (auto e : *t) {
                if (e->j && e < e->j && !epadding(e) && !jpadding(e)) {
                    stats.cost_before += edge_cost_current(e, cost, z_scale);
                }
            }
        }
    }

    double cur_cost = stats.cost_before;
    for (int pass = 0; pass < max_passes; ++pass) {
        int pass_flips = 0;
        double pass_delta = 0.0;
        for (auto t : com.ts) {
            Edge* es[3] = { &t->a, &t->b, &t->c };
            for (Edge* e : es) {
                if (!e->j || epadding(e) || jpadding(e)) continue;
                double d = 0.0;
                if (should_flip_ddt(e, cost, proc, z_scale, d)) {
                    Core::oflip(e);
                    ++pass_flips;
                    ++stats.flips;
                    pass_delta += d;
                }
            }
        }
        cur_cost += pass_delta;
        if (pass_flips == 0) break;
        // Stop early if cost reduction is below 0.05% of initial cost (Sec 3.5)
        if (cost != Cost_Delaunay && stats.cost_before > 1e-12 &&
            std::fabs(pass_delta) / stats.cost_before < 0.0005 && max_passes > 1) {
            break;
        }
    }

    if (cost != Cost_Delaunay) {
        stats.cost_after = 0.0;
        for (auto t : com.ts) {
            for (auto e : *t) {
                if (e->j && e < e->j && !epadding(e) && !jpadding(e)) {
                    stats.cost_after += edge_cost_current(e, cost, z_scale);
                }
            }
        }
    }
    return stats;
}

// ---------------------------------------------------------------------------
// 4. Discrete Surface Flows (Sec 3.10 - 3.12)
// ---------------------------------------------------------------------------
int step_flow(Complex& com, const FlowParams& params) {
    // For DDT Flow (Sec 3.10), re-arrange edges via DDT before applying Umbrella operator
    if (params.flow_type == Flow_DDT) {
        run_ddt(com, params.ddt_cost, params.ddt_opt, params.z_scale, 1);
    }

    // Precompute vertex measures when needed by anisotropic / thresholded flows
    if (params.flow_type == Flow_Thresholded) {
        compute_measures(com, params.measure, params.z_scale);
    } else if (params.flow_type == Flow_SoftAnisotropic) {
        compute_measures(com, Measure_EM, params.z_scale);
    }

    struct Update {
        Node* n;
        Vec2i new_cp;
        Col new_col;
        bool move_pos;
    };

    std::vector<Update> updates;
    updates.reserve(com.nodes.size());

    const double step = params.step_size;
    const double cscale = params.color_scale;
    const double zscale = params.z_scale;

    for (auto n : com.ns) {
        if (n->type != Node::Floating) continue;

        Vec2 dp(0.0, 0.0);
        Col dc(0.0, 0.0, 0.0, 0.0);

        if (params.flow_type == Flow_Umbrella || params.flow_type == Flow_DDT) {
            // Eq. (18): U(x_i) = (1/k) sum_j (x_j - x_i)
            int k = 0;
            for (auto e : *n) {
                const Node* nb = e->nxt->n;
                if (nb->type == Node::Padding) continue;
                dp += Vec2(nb->cp - n->cp);
                dc.r += nb->color.r - n->color.r;
                dc.g += nb->color.g - n->color.g;
                dc.b += nb->color.b - n->color.b;
                ++k;
            }
            if (k <= 0) continue;
            dp /= (double)k;
            dc.r /= (double)k;
            dc.g /= (double)k;
            dc.b /= (double)k;
        } else {
            // Curvature operator K(x_i) (Eq. 19 - 20, Fig. 8)
            Vec3d xi = node_pos3(n, zscale);
            double w_sum = 0.0;
            for (auto e : *n) {
                const Node* nb = e->nxt->n;
                if (nb->type == Node::Padding) continue;
                if (!e->j || e->t->invalid() || e->j->t->invalid()) continue;

                Vec3d xj = node_pos3(nb, zscale);
                Vec3d x_prev = node_pos3(e->prv->n, zscale);     // opposite in e->t
                Vec3d x_next = node_pos3(e->j->prv->n, zscale);  // opposite in e->j->t

                double cot_a = cot_angle_3d(xi, xj, x_prev);
                double cot_b = cot_angle_3d(xi, xj, x_next);
                double w = cot_a + cot_b;
                if (w < 0.0) w = 0.0; // keep weights non-negative for stable explicit Euler

                dp += Vec2(nb->cp - n->cp) * w;
                dc.r += (nb->color.r - n->color.r) * w;
                dc.g += (nb->color.g - n->color.g) * w;
                dc.b += (nb->color.b - n->color.b) * w;
                w_sum += w;
            }
            if (w_sum < 1e-9) continue;
            dp /= w_sum;
            dc.r /= w_sum;
            dc.g /= w_sum;
            dc.b /= w_sum;

            if (params.flow_type == Flow_SoftAnisotropic) {
                // Eq. (24): n3^gamma * K(x_i), where n3 = 1 - EM
                double n3 = std::max(0.0, std::min(1.0, 1.0 - n->w_));
                double aw = std::pow(n3, params.gamma);
                dp *= aw;
                dc.r *= aw; dc.g *= aw; dc.b *= aw;
            } else if (params.flow_type == Flow_Thresholded) {
                // Eq. (25): T(m, a, w): K(x_i) if m < a, else -w * K(x_i)
                double m = n->w_;
                if (m >= params.threshold) {
                    double sw = -params.sharpen_w;
                    dp *= sw;
                    dc.r *= sw; dc.g *= sw; dc.b *= sw;
                }
            }
        }

        // Clamp screen-space displacement per step to avoid wild jumps on extreme sharpening
        double max_disp = 2.0 * SUBPIXEL_SCALE;
        double dp_len = dp.l2() * step;
        Vec2 disp = dp * step;
        if (dp_len > max_disp && dp_len > 1e-9) {
            disp *= (max_disp / dp_len);
        }

        Vec2i target_cp = (Vec2(n->cp) + disp).round();
        // Keep floating vertices strictly inside the image rectangle (1 subpixel margin)
        int64_t lim_x = com._canvas.x - 1;
        int64_t lim_y = com._canvas.y - 1;
        if (target_cp.x < -lim_x) target_cp.x = -lim_x;
        if (target_cp.x >  lim_x) target_cp.x =  lim_x;
        if (target_cp.y < -lim_y) target_cp.y = -lim_y;
        if (target_cp.y >  lim_y) target_cp.y =  lim_y;

        Col new_col(
            n->color.r + dc.r * step * cscale,
            n->color.g + dc.g * step * cscale,
            n->color.b + dc.b * step * cscale,
            1.0
        );
        new_col.clamp();

        updates.push_back({ n, target_cp, new_col, target_cp != n->cp });
    }

    int moved_count = 0;
    for (const auto& u : updates) {
        u.n->color = u.new_col;
        if (u.move_pos) {
            if (com.move(*u.n, u.new_cp)) {
                ++moved_count;
            }
        }
    }

    if (moved_count > 0) {
        com.move_nodes();
        com.waste();
    }
    return moved_count;
}

// ---------------------------------------------------------------------------
// 5. REM-guided Mesh Decimation via EPT (Sec 3.14, Fig 19)
// ---------------------------------------------------------------------------
int step_decimate(Complex& com, MeasureType measure, double threshold, double min_edge_px, double z_scale) {
    compute_measures(com, measure, z_scale);

    const double min_edge_units2 = (min_edge_px * SUBPIXEL_SCALE) * (min_edge_px * SUBPIXEL_SCALE);
    int collapsed = 0;

    if (com.move_mode == Complex::Consec) {
        // Sequential collapse via Consec EPT (exact thesis algorithm)
        std::vector<Node*> candidates;
        candidates.reserve(com.nodes.size());
        for (auto n : com.ns) {
            if (n->type == Node::Floating) candidates.push_back(n);
        }

        for (Node* n : candidates) {
            if (n->invalid() || n->type != Node::Floating) continue;

            // Find shortest incident edge
            Edge* best_e = nullptr;
            double best_len2 = 1e30;
            for (auto e : *n) {
                if (e->nxt->n->type == Node::Padding) continue;
                Vec2 dv(e->nxt->n->cp - n->cp);
                double d2 = dv.dot();
                if (d2 < best_len2) {
                    best_len2 = d2;
                    best_e = e;
                }
            }
            if (!best_e) continue;

            bool small_edge = (min_edge_px > 0.0 && best_len2 < min_edge_units2);
            if (!small_edge && n->w_ >= threshold) continue;
            if (!can_collapse_edge(best_e)) continue;

            Vec2i dst = best_e->nxt->n->cp;
            auto res = com.move_consec(*n, dst);
            if (res == Core::EqPos) {
                ++collapsed;
            }
        }
        com.waste();
    } else {
        // Concurrent batch collapse via Concur EPT on an independent vertex set
        std::unordered_set<const Node*> locked;
        std::vector<std::pair<Node*, Vec2i>> batch;

        for (auto n : com.ns) {
            if (n->type != Node::Floating) continue;
            if (locked.count(n)) continue;

            Edge* best_e = nullptr;
            double best_len2 = 1e30;
            for (auto e : *n) {
                if (e->nxt->n->type == Node::Padding) continue;
                Vec2 dv(e->nxt->n->cp - n->cp);
                double d2 = dv.dot();
                if (d2 < best_len2) {
                    best_len2 = d2;
                    best_e = e;
                }
            }
            if (!best_e) continue;

            bool small_edge = (min_edge_px > 0.0 && best_len2 < min_edge_units2);
            if (!small_edge && n->w_ >= threshold) continue;
            if (!can_collapse_edge(best_e)) continue;

            Node* target = best_e->nxt->n;
            if (locked.count(target)) continue;

            // Check that no 1-ring neighbor of n or target is already locked
            bool conflict = false;
            for (auto e : *n) { if (locked.count(e->nxt->n)) { conflict = true; break; } }
            if (!conflict) {
                for (auto e : *target) { if (locked.count(e->nxt->n)) { conflict = true; break; } }
            }
            if (conflict) continue;

            // Lock n, target, and their 1-rings
            locked.insert(n);
            locked.insert(target);
            for (auto e : *n) locked.insert(e->nxt->n);
            for (auto e : *target) locked.insert(e->nxt->n);

            batch.push_back({ n, target->cp });
        }

        for (const auto& mv : batch) {
            if (com.move(*mv.first, mv.second)) {
                ++collapsed;
            }
        }
        if (collapsed > 0) {
            com.move_nodes();
            com.waste();
        }
    }

    return collapsed;
}

} // namespace thesis
