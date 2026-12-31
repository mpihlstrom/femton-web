#include "complex.h"
#include "common/color.h"
#include "util.h"
#include "common/common.h"

#include <cmath>
#include <algorithm>

#include <vector>

#include "globals.h"

#define ortsin(a,b) Vector3d::ort_sin((a),(b))

bool Complex::clip(Vec2i& c, Vec2i& p) {
    bool clipped = false;
    if(p.x <= -c.x) { p.x = -c.x; clipped = true; }
    else if(p.x >= c.x) { p.x = c.x; clipped = true; }
    if(p.y <= -c.y) { p.y = -c.y; clipped = true; }
    else if(p.y >= c.y) { p.y = c.y; clipped = true; }
    return clipped;
}

void Complex::clipd(Vec2i c, Vec2& p)
{
    if(p.x < -c.x) p.x = -c.x;
    else if(p.x > c.x) p.x = c.x;
    if(p.y < -c.y) p.y = -c.y;
    else if(p.y > c.y) p.y = c.y;
}

void Complex::move_nodes()
{
    if(move_mode == Concur) move_nodes_concur();
    else if(move_mode == Consec) move_nodes_consec();
}

double intersect(Vec2 a, Vec2 b, Vec2 p, Vec2 q) {
    double n = (b-a)^(a-p);
    double d = (b-a)^(q-p);
    return n / d;
}

Node* Complex::line_split_node(Node* n, Vec2 p1)
{
    if(n->type == Node::Padding)
        return n;
    clipd(_canvas - Vec2(1), p1);
    if(n->cp == p1)
        return n;

    for(auto f : *n) {
        if(f->t->type != Tri::Regular)
            continue;
        auto e = f->nxt;
        double t = intersect(e->n->cp, e->nxt->n->cp, f->n->cp, p1);
        double s = intersect(p1, f->n->cp, e->n->cp, e->nxt->n->cp);

        if(s >= 0.0 && s <= 1.0 && t > 0) {
            if(t < 1.0) {
                Node* m = split_edge(e, (1-s));
                if(m != nullptr) {
                    return line_split_node(m, p1);
                }
                auto np = (Vec2(n->cp) + (p1 - Vec2(n->cp)) * t).round() + ((p1 - Vec2(n->cp)).unit()).round();
                auto u = f->t->p2u(f->n->cp, e->n->cp, e->nxt->n->cp, np);
                if(u.x < u.y && u.x < u.z) {
                    if(n->type == Node::Floating) {
                        move_consec(*n, np);
                        return line_split_node(n, p1);
                    }
                    return n;
                }
                return (u.y < u.x && u.y < u.z)? e->nxt->n : e->n;
            }
            Node* m = split(*e->t, Vec3(1.0/3.0));
            if(m == nullptr)
                return n;
            move_consec(*m, p1);
            return m;
        }
    }
    return nullptr;
}




Node* Complex::split(Tri& t, Vec2 coord) {
    return split(t, Vec3(coord, 1.0-coord.x-coord.y));
}

/*       c1 o                            a3 o b2
           / \                             /|\
          /   \                           / | \
         /     \                         /  |  \
        /       \                       /   |   \
       /         \                     /    |c2  \
      /           \       ----->      /  c3.o.    \
     /             \                 /   .´ c1`.   \
    /               \               /  .´       `.  \
   /                 \             / .´           `. \
  /                   \        b3 /.´               `.\ a2
 o---------------------o b1      o´-------------------`o
a1                               a1                  b1      */
Node* Complex::split(Tri &t, Vec3 u) {
    Node &na = *t.a.n, &nb = *t.b.n, &nc = *t.c.n;

    Vec2i pa = na.cp;
    Vec2i pb = lifted_nxt_cp(&t.a);
    Vec2i pc = lifted_prv_cp(&t.a);

    auto p = Vec2(pa) * u.x + Vec2(pb) * u.y + Vec2(pc) * u.z;
    Vec2i p2_lifted = p.round();

    const int Min_ar = 0;
    int64_t ar1, ar2, ar3;
    if((ar1 = Vec2i::area(pa, pb, p2_lifted)) <= Min_ar || (ar2 = Vec2i::area(pb, pc, p2_lifted)) <= Min_ar || (ar3 = Vec2i::area(pc, pa, p2_lifted)) <= Min_ar)
        return nullptr;

    Vec2i p2 = p2_lifted;
    int8_t qx = 0, qy = 0;
    if (torus_mode) {
        while (p2.x >= _canvas.x)  { p2.x -= period_x; ++qx; }
        while (p2.x < -_canvas.x)  { p2.x += period_x; --qx; }
        while (p2.y >= _canvas.y)  { p2.y -= period_y; ++qy; }
        while (p2.y < -_canvas.y)  { p2.y += period_y; --qy; }
    }

    int8_t sax = t.a.sx, say = t.a.sy;
    int8_t sbx = t.b.sx, sby = t.b.sy;
    int8_t scx = t.c.sx, scy = t.c.sy;

    Edge* e = &t.a;

    double nmw =  t.a.n->w_ * u.x + t.b.n->w_ * u.y + t.c.n->w_ * u.z;
    double nmcontrast =  t.a.n->contrast * u.x + t.b.n->contrast * u.y + t.c.n->contrast * u.z;
    Vec2 nmv =  t.a.n->v * u.x + t.b.n->v * u.y + t.c.n->v * u.z;

    Node &nm = *(new Node(p2, e->prv, Col(na.color*u[0] + nb.color*u[1] + nc.color*u[2])));
    e->prv->n = &nm; //re-assign node c to the created node
    Tri &t1 = t,
           &t2 = *(new Tri(&nb, e->nxt->j, &nc, nullptr, &nm, e->nxt, e->t->type, t1.color)),
           &t3 = *(new Tri(&nc, e->prv->j, &na, e->prv, &nm, &t2.b, e->t->type, t1.color));
    t1.id = ++gid; //though only a transmutation of trigon t, the trigon t1 should take on a new identity.
    if(nb.entry() ==  e->nxt) nb.setentry(&t2.a); //this will ensure entry nodes on
    if(nc.entry() ==  e->prv) nc.setentry(&t3.a); //border edges for border nodes.
    nm.w_ = nmw;
    nm.contrast = nmcontrast;
    nm.v = nmv;

    // Assign exact torus shifts for the 3 sub-triangles (pa -> p2 has shift (qx, qy))
    // t1 = (a, b, m): a->b (sa), b->m (q - sa), m->a (-q)
    t1.a.sx = sax;                  t1.a.sy = say;
    t1.b.sx = (int8_t)(qx - sax);   t1.b.sy = (int8_t)(qy - say);
    t1.c.sx = (int8_t)(-qx);        t1.c.sy = (int8_t)(-qy);
    // t2 = (b, c, m): b->c (sb), c->m (q + sc), m->b (sa - q)
    t2.a.sx = sbx;                  t2.a.sy = sby;
    t2.b.sx = (int8_t)(qx + scx);   t2.b.sy = (int8_t)(qy + scy);
    t2.c.sx = (int8_t)(sax - qx);   t2.c.sy = (int8_t)(say - qy);
    // t3 = (c, a, m): c->a (sc), a->m (q), m->c (-q - sc)
    t3.a.sx = scx;                  t3.a.sy = scy;
    t3.b.sx = qx;                   t3.b.sy = qy;
    t3.c.sx = (int8_t)(-qx - scx);  t3.c.sy = (int8_t)(-qy - scy);

    Col t1ac = t1.a.c;
    Col t1bc = t1.b.c;
    Col t1cc = t1.c.c;

    Col mix(
        t1ac.r * u.x + t1bc.r * u.y + t1cc.r * u.z,
        t1ac.g * u.x + t1bc.g * u.y + t1cc.g * u.z,
        t1ac.b * u.x + t1bc.b * u.y + t1cc.b * u.z,
        t1ac.a * u.x + t1bc.a * u.y + t1cc.a * u.z
    );

    t2.a.c = t1bc;
    t2.b.c = t1cc;
    t2.c.c = mix;

    t3.a.c = t1cc;
    t3.b.c = t1ac;
    t3.c.c = mix;

    t1.c.c = mix;
#ifndef __EMSCRIPTEN__
    const Vec2 va = t1.a.motion, vb = t1.b.motion, vc = t1.c.motion;
    t2.a.motion = vb;
    t2.b.motion = vc;
    t3.a.motion = vc;
    t3.b.motion = va;
    t1.c.motion = t2.c.motion = t3.c.motion = va*u.x + vb*u.y + vc*u.z;
#endif

    t2.a.w = t1.b.w;
    t3.a.w = t1.c.w;
    t1.b.w = t1.c.w = t2.b.w = t3.b.w = 0;

    t1._area = ar1; t2._area = ar2; t3._area = ar3; //set as a bonus.

    trigons.push_back(&t2);
    trigons.push_back(&t3);
    nodes.push_front(&nm);
    return &nm;
}

Node* Complex::split_edge(Tri &t, Vec2 u2) {
    double f;
    Edge const* e;
    t.u_2_e_q(Vec3(u2, 1-u2.x-u2.y), &e, &f);
    return split_edge(e, f);
}

/*     s                     s
      / \                   /|\
     /   \                 / | \
    /     \               / c2  b2
   /       \             /   |   \
  /         \           /    |    \
 p-----e---->r  ---->  p--e--o-a2--r
  \         /           \    | c4 /
   \       /             \   |   /
    \     /               \ a4  b4
     \   /                 \ | /
      \ /                   \|/
       q                     q

Splits a pair along a given edge.
calculates and stores trigon areas.
maintains entry edges within the trigon pair that is split. */
Node* Complex::split_edge(Edge const* e, double f, int64_t ma) {
    if(e->nxt->n->type == Node::Padding)
        return nullptr;
    if(isnan(f) || isinf(f))
        return nullptr;

    Edge* j = e->j;
    Edge* em = const_cast<Edge*>(e);

    Node *p = e->n, *q = j->prv->n, *r = j->n, *s = e->prv->n;

    int8_t s_pr_x = e->sx,       s_pr_y = e->sy;
    int8_t s_rs_x = e->nxt->sx,  s_rs_y = e->nxt->sy;
    int8_t s_sp_x = e->prv->sx,  s_sp_y = e->prv->sy;
    int8_t s_pq_x = j->nxt->sx,  s_pq_y = j->nxt->sy;
    int8_t s_qr_x = j->prv->sx,  s_qr_y = j->prv->sy;

    // Lift all 4 quad vertices into p's local covering sheet
    Vec2i Pp = p->cp;
    Vec2i Pr = lifted_nxt_cp(e);
    Vec2i Ps = lifted_prv_cp(e);
    Vec2i Pq = lifted_nxt_cp(j->nxt);

    Vec2 op_lifted = (Vec2(Pp) * f + Vec2(Pr) * (1.0 - f)).round();
    Vec2i opi_lifted = op_lifted;

    //Pre-calculate areas (successful split).
    int64_t ar1, ar2, ar3, ar4;
    if((ar1 = Vec2i::area(Pp, opi_lifted, Ps)) <= ma || (ar2 = Vec2i::area(opi_lifted, Pr, Ps)) <= ma || (ar3 = Vec2i::area(Pp, Pq, opi_lifted)) <= ma || (ar4 = Vec2i::area(opi_lifted, Pq, Pr)) <= ma)
        return nullptr;

    Vec2i opi = opi_lifted;
    int8_t qx = 0, qy = 0;
    if (torus_mode) {
        while (opi.x >= _canvas.x)  { opi.x -= period_x; ++qx; }
        while (opi.x < -_canvas.x)  { opi.x += period_x; --qx; }
        while (opi.y >= _canvas.y)  { opi.y -= period_y; ++qy; }
        while (opi.y < -_canvas.y)  { opi.y += period_y; --qy; }
    }

    double ow = e->n->w_ * f + e->nxt->n->w_ * (1-f);
    double ocontrast = e->n->contrast * f + e->nxt->n->contrast * (1-f);

    Vec2 pv = p->v*f;
    Vec2 rv = r->v*(1-f);
    Vec2 ov = pv + rv;

    // Capture half-edge colors before splitting edge p -> r (f weights p, 1-f weights r)
    Col c_p1 = e->c;
    Col c_r1 = e->nxt->c;
    Col c_s1 = e->prv->c;
    Col c_o1 = Col::lerp(c_r1, c_p1, f);

    Col c_r3 = j->c;
    Col c_p3 = j->nxt->c;
    Col c_q3 = j->prv->c;
    Col c_o3 = Col::lerp(c_r3, c_p3, f);

    p->contours_dirty = q->contours_dirty = r->contours_dirty = s->contours_dirty = true;
    Node* o = new Node(opi, e->nxt, p->color*f + r->color*(1-f));
    Tri *t1 = e->t,
           *t2 = new Tri(o, nullptr, r, e->nxt->j, e->prv->n, e->nxt, t1->type, t1->color);
    e->nxt->n = o;
    if(r->entry() ==  e->nxt) r->setentry(&t2->b);
    o->setentry(&t2->a);
    if(!torus_mode && (epadding(e) || jpadding(e))) o->type = Node::Border;
    j->n = o;
    Tri *t3 = j->t,
        *t4 = new Tri(o, j->prv, q, j->prv->j, r, &t2->a, t3->type, t3->color);
    if(r->entry() == j) r->setentry(&t4->c);
    if(q->entry() == j->prv) q->setentry(&t4->b);

    // Assign exact torus shifts on all 12 half-edges of the 4 resulting triangles:
    // s_po = (qx, qy), s_or = s_pr - s_po, s_os = -s_sp - s_po, s_oq = s_pq - s_po
    int8_t s_or_x = (int8_t)(s_pr_x - qx), s_or_y = (int8_t)(s_pr_y - qy);
    int8_t s_os_x = (int8_t)(-s_sp_x - qx), s_os_y = (int8_t)(-s_sp_y - qy);
    int8_t s_oq_x = (int8_t)(s_pq_x - qx), s_oq_y = (int8_t)(s_pq_y - qy);

    // t1 = (p, o, s)
    em->sx = qx;                     em->sy = qy;
    em->nxt->sx = s_os_x;            em->nxt->sy = s_os_y;
    em->prv->sx = s_sp_x;            em->prv->sy = s_sp_y;
    // t2 = (o, r, s)
    t2->a.sx = s_or_x;               t2->a.sy = s_or_y;
    t2->b.sx = s_rs_x;               t2->b.sy = s_rs_y;
    t2->c.sx = (int8_t)(-s_os_x);    t2->c.sy = (int8_t)(-s_os_y);
    // t3 = (o, p, q)
    j->sx = (int8_t)(-qx);           j->sy = (int8_t)(-qy);
    j->nxt->sx = s_pq_x;             j->nxt->sy = s_pq_y;
    j->prv->sx = (int8_t)(-s_oq_x);  j->prv->sy = (int8_t)(-s_oq_y);
    // t4 = (o, q, r)
    t4->a.sx = s_oq_x;               t4->a.sy = s_oq_y;
    t4->b.sx = s_qr_x;               t4->b.sy = s_qr_y;
    t4->c.sx = (int8_t)(-s_or_x);    t4->c.sy = (int8_t)(-s_or_y);

    // Assign exact interpolated half-edge colors on both sides of the split edge
    e->c = c_p1;
    e->nxt->c = c_o1;
    e->prv->c = c_s1;

    t2->a.c = c_o1;
    t2->b.c = c_r1;
    t2->c.c = c_s1;

    j->c = c_o3;
    j->nxt->c = c_p3;
    j->prv->c = c_q3;

    t4->a.c = c_o3;
    t4->b.c = c_q3;
    t4->c.c = c_r3;
#ifndef __EMSCRIPTEN__
    // Preserve each side independently, including a velocity jump.
    t2->b.motion = em->nxt->motion;
    t2->c.motion = em->prv->motion;
    t2->a.motion = em->nxt->motion = em->motion*f + t2->b.motion*(1-f);
    t4->b.motion = j->prv->motion;
    t4->c.motion = j->motion;
    t4->a.motion = j->motion = j->nxt->motion*f + t4->c.motion*(1-f);
#endif
    o->w_ = ow;
    o->contrast = ocontrast;

    o->v = ov;

    t2->a.w = e->w;
    t2->b.w = e->nxt->w;
    t4->c.w = j->w;
    t4->b.w = j->prv->w;
    e->nxt->w = j->prv->w = 0;

    t3->_area = ar3;
    t4->_area = ar4;
    t1->_area = ar1;
    t2->_area = ar2;

    trigons.push_back(t2);
    trigons.push_back(t4);
    nodes.push_front(o);
    return o;
}

void Complex::randomize()
{
    for(auto t : ts) {
        t->a.c = Col::random();
        t->b.c = Col::random();
        t->c.c = Col::random();
        t->sync_color();
    }
}

Tri* Complex::inside(Vec2i const& p) const {
    for(Trigons::const_iterator i = trigons.begin(); i != trigons.end(); ++i) {
        Tri& t = **i;
        if(t.invalid()) continue;
        if(t.inside(p)) return &t;
    }
    return nullptr;
}

void Complex::waste() {
    for(Trigons::iterator it = trigons.begin(); it != trigons.end();) {
        if((*it)->status == Tri::Dead) {
            delete *it;
            it = trigons.erase(it);
            continue;
        }
        ++it;
    }

    for(Nodes::iterator it = nodes.begin(); it != nodes.end();) {
        if((*it)->status == Node::Dead) {
            delete *it;
            it = nodes.erase(it);
            continue;
        }
        ++it;
    }
}

Complex::~Complex() {
    for(Nodes::iterator i = nodes.begin(); i != nodes.end(); ++i) delete (*i);
    for(Trigons::iterator i = trigons.begin(); i != trigons.end(); ++i) delete (*i);
}

void Complex::wrap_node(Node& n) {
    if (!torus_mode || n.invalid() || period_x <= 0 || period_y <= 0) return;
    int64_t qx = 0, qy = 0;
    while (n.cp.x >= _canvas.x)  { n.cp.x -= period_x; n.pp.x -= period_x; ++qx; }
    while (n.cp.x < -_canvas.x)  { n.cp.x += period_x; n.pp.x += period_x; --qx; }
    while (n.cp.y >= _canvas.y)  { n.cp.y -= period_y; n.pp.y -= period_y; ++qy; }
    while (n.cp.y < -_canvas.y)  { n.cp.y += period_y; n.pp.y += period_y; --qy; }
    if (qx != 0 || qy != 0) {
        for (auto e : n) {
            e->sx = (int8_t)(e->sx - qx);
            e->sy = (int8_t)(e->sy - qy);
            if (e->j) {
                e->j->sx = (int8_t)(e->j->sx + qx);
                e->j->sy = (int8_t)(e->j->sy + qy);
            }
        }
    }
}

bool Complex::can_collapse_torus(Edge const* e) const {
    if (!torus_mode) return true;
    if (!e || !e->j || !e->n || !e->nxt || !e->nxt->n) return false;
    Node* a = e->n;
    Node* b = e->nxt->n;
    if (a == b) return false;
    Node* c = e->prv->n;
    Node* d = e->j->prv->n;
    if (c == d) return false;

    // Link Condition for simplicial complexes on a closed surface:
    // N(a) ∩ N(b) must be strictly {c, d} (prevents self-loops and parallel edges on the torus).
    for (auto ea : *a) {
        Node* na = ea->nxt->n;
        if (na == b || na == c || na == d) continue;
        for (auto eb : *b) {
            if (eb->nxt->n == na) return false;
        }
    }

    // 1-sheeted covering guard: keep every resulting edge within < W/3 in x and < H/3 in y.
    int64_t max_dx = period_x / 3;
    int64_t max_dy = period_y / 3;
    Vec2i pb_lifted = lifted_nxt_cp(e);
    for (auto ea : *a) {
        Node* na = ea->nxt->n;
        if (na == b) continue;
        Vec2i pna_lifted = lifted_nxt_cp(ea);
        Vec2i dv = pna_lifted - pb_lifted;
        if (std::abs(dv.x) >= max_dx || std::abs(dv.y) >= max_dy) return false;
        // Guard against shift overflow beyond [-1, 1]
        int sx_new = (int)ea->sx - (int)e->sx;
        int sy_new = (int)ea->sy - (int)e->sy;
        if (sx_new < -1 || sx_new > 1 || sy_new < -1 || sy_new > 1) return false;
    }
    return true;
}

bool Complex::can_flip_torus(Edge const* e) const {
    if (!torus_mode) return true;
    if (!e || !e->j) return false;
    Node* c = e->prv->n;
    Node* d = e->j->prv->n;
    if (c == d) return false;

    // New diagonal C -> D must not already exist as an edge in C's star (prevents parallel edges).
    for (auto ec : *c) {
        if (ec->nxt->n == d) return false;
    }

    // New diagonal shift s_{C->D} = s_{C->A} + s_{A->D}
    int nsx = (int)e->prv->sx + (int)e->j->nxt->sx;
    int nsy = (int)e->prv->sy + (int)e->j->nxt->sy;
    if (nsx < -1 || nsx > 1 || nsy < -1 || nsy > 1) return false;

    // 1-sheeted covering guard: new diagonal within < W/3 in x and < H/3 in y.
    Vec2i Pc = lifted_prv_cp(e);
    Vec2i Pd = lifted_nxt_cp(e->j->nxt);
    Vec2i dv = Pd - Pc;
    if (std::abs(dv.x) >= period_x / 3 || std::abs(dv.y) >= period_y / 3) return false;

    return true;
}

bool Complex::stitch_to_torus() {
    if (torus_mode) return true;
    const int64_t cx = _canvas.x;
    const int64_t cy = _canvas.y;
    if (cx <= 0 || cy <= 0) return false;
    const int64_t W = 2 * cx;
    const int64_t H = 2 * cy;

    auto key_xy = [](int64_t x, int64_t y) -> uint64_t {
        uint64_t ux = (uint64_t)(x + (1LL << 30));
        uint64_t uy = (uint64_t)(y + (1LL << 30));
        return (ux << 32) ^ uy;
    };

    // 1. Index all canonical interior/left/bottom regular nodes (x < +cx, y < +cy)
    std::unordered_map<uint64_t, Node*> canon_by_xy;
    std::vector<Node*> live_reg_nodes;
    for (auto n : nodes) {
        if (n->status == Node::Dead || n->type == Node::Padding) continue;
        live_reg_nodes.push_back(n);
        if (n->cp.x < cx && n->cp.y < cy) {
            canon_by_xy[key_xy(n->cp.x, n->cp.y)] = n;
        }
    }

    // 2. Map every live regular node to (canonical Node*, sheet offset (qx, qy))
    struct CanonMap { Node* cn; int8_t qx, qy; };
    std::unordered_map<Node*, CanonMap> node_map;
    for (Node* n : live_reg_nodes) {
        int64_t tx = n->cp.x, ty = n->cp.y;
        int8_t qx = 0, qy = 0;
        if (tx == cx) { tx = -cx; qx = 1; }
        if (ty == cy) { ty = -cy; qy = 1; }
        auto it = canon_by_xy.find(key_xy(tx, ty));
        if (it == canon_by_xy.end()) {
            return false; // Border vertices do not match pairwise across opposite edges
        }
        node_map[n] = { it->second, qx, qy };
    }

    // 3. Collect regular triangles and rebind their vertices & shifts
    std::vector<Tri*> reg_tris;
    for (auto t : trigons) {
        if (t->status == Tri::Dead) continue;
        if (t->type == Tri::Regular) {
            reg_tris.push_back(t);
        } else {
            t->status = Tri::Dead;
        }
    }
    if (reg_tris.empty()) return false;

    // Collect border half-edges (formerly adjacent to Padding triangles) to stitch pairwise
    std::vector<Edge*> border_edges;
    for (Tri* t : reg_tris) {
        Edge* es[3] = { &t->a, &t->b, &t->c };
        CanonMap cm[3];
        for (int k = 0; k < 3; ++k) {
            cm[k] = node_map.at(es[k]->n);
        }
        for (int k = 0; k < 3; ++k) {
            int kn = (k + 1) % 3;
            bool was_border = (!es[k]->j || es[k]->j->t->type == Tri::Padding);
            es[k]->n = cm[k].cn;
            es[k]->sx = (int8_t)(cm[kn].qx - cm[k].qx);
            es[k]->sy = (int8_t)(cm[kn].qy - cm[k].qy);
            if (was_border) {
                es[k]->j = nullptr;
                border_edges.push_back(es[k]);
            }
        }
    }

    // 4. Pairwise link opposite border half-edges: e(u->v, s) <-> f(v->u, -s)
    for (size_t i = 0; i < border_edges.size(); ++i) {
        Edge* e = border_edges[i];
        if (e->j) continue;
        Node* u = e->n;
        Node* v = e->nxt->n;
        Edge* match = nullptr;
        for (size_t k = i + 1; k < border_edges.size(); ++k) {
            Edge* f = border_edges[k];
            if (f->j) continue;
            if (f->n == v && f->nxt->n == u && f->sx == -e->sx && f->sy == -e->sy) {
                match = f;
                break;
            }
        }
        if (!match) return false;
        e->link(match);
    }

    // 5. Retire padding and duplicate +cx/+cy nodes, mark survivors Floating, assign valid entry edges
    for (auto n : nodes) {
        if (n->status == Node::Dead) continue;
        if (n->type == Node::Padding) {
            n->status = Node::Dead;
            continue;
        }
        auto it = node_map.find(n);
        if (it == node_map.end() || it->second.cn != n) {
            n->status = Node::Dead;
        } else {
            n->type = Node::Floating;
            n->pp = n->cp;
        }
    }

    for (Tri* t : reg_tris) {
        t->a.n->setentry(&t->a);
        t->b.n->setentry(&t->b);
        t->c.n->setentry(&t->c);
    }

    torus_mode = true;
    period_x = W;
    period_y = H;
    waste();
    recompute_resolution();
    color_to_line();
    return true;
}

static Col sample_torus_color(SphereWalk& rng, double color_std) {
    if (color_std < 0.0) {
        return Col(rng.uniform(), rng.uniform(), rng.uniform(), 1.0);
    }
    if (color_std <= 0.0) {
        return Col::from_oklab_sphere(0.0, 0.0, 0.0, 1.0, nullptr);
    }
    constexpr double TWO_PI = 6.28318530717958647692;
    auto gauss = [&]() -> double {
        double u1 = std::max(1e-12, rng.uniform());
        double u2 = rng.uniform();
        return std::sqrt(-2.0 * std::log(u1)) * std::cos(TWO_PI * u2);
    };
    double gx = gauss() * color_std;
    double gy = gauss() * color_std;
    double gz = gauss() * color_std;
    return Col::from_oklab_sphere(gx, gy, gz, 1.0, nullptr);
}

Complex* Complex::create_octave_torus(double octaves, int cols, uint32_t seed, double color_std) {
    if (octaves < 1.0) octaves = 1.0;
    if (octaves > 12.0) octaves = 12.0;
    const double two_pi = 6.28318530717958647692;
    const double ln2    = 0.69314718055994530942;
    const double aspect = (octaves * ln2) / two_pi; // H / W for exact conformal K-octave log-polar torus

    Complex* c = new Complex(false);
    const int64_t cx = c->Units;
    const int64_t cy = std::max<int64_t>(8192, (int64_t)std::llround((double)c->Units * aspect));
    const int64_t W = 2 * cx;
    const int64_t H = 2 * cy;
    c->_canvas = Vec2i(cx, cy);
    c->torus_mode = true;
    c->period_x = W;
    c->period_y = H;

    // Enforce even grid dimensions so the alternating Khalimsky checkerboard diagonals
    // wrap seamlessly across both periodic seams (every node has degree 4 or 8).
    int nx = std::max(4, std::min(128, cols));
    if (nx & 1) ++nx;
    int ny = (int)std::llround((double)nx * aspect * 0.5) * 2;
    ny = std::max(4, std::min(128, ny));

    // Deterministic seeded PRNG so reloading (R) with the same Walk seed reproduces the exact starting mesh,
    // with a unique random color on every half-edge (matching rand20.qua / randomize()).
    SphereWalk rng{0.0, seed ^ 0x9e3779b9u};
    auto rand_col = [&]() -> Col {
        return sample_torus_color(rng, color_std);
    };

    std::vector<Node*> grid((size_t)nx * (size_t)ny, nullptr);
    auto node_at = [&](int ix, int iy) -> Node* {
        return grid[(size_t)iy * (size_t)nx + (size_t)ix];
    };

    for (int iy = 0; iy < ny; ++iy) {
        int64_t y = -cy + (H * iy) / ny;
        for (int ix = 0; ix < nx; ++ix) {
            int64_t x = -cx + (W * ix) / nx;
            Node* n = new Node(Vec2i(x, y), Node::Floating, rand_col());
            n->w_ = 0;
            n->contrast = 1;
            c->nodes.push_back(n);
            grid[(size_t)iy * (size_t)nx + (size_t)ix] = n;
        }
    }

    struct CellEdges { Edge *S, *E, *N, *W; };
    std::vector<CellEdges> cells((size_t)nx * (size_t)ny);
    auto idx = [&](int ix, int iy) -> size_t {
        return (size_t)iy * (size_t)nx + (size_t)ix;
    };

    for (int iy = 0; iy < ny; ++iy) {
        int iy1 = (iy + 1) % ny;
        int8_t qy1 = (iy + 1 == ny) ? 1 : 0;
        for (int ix = 0; ix < nx; ++ix) {
            int ix1 = (ix + 1) % nx;
            int8_t qx1 = (ix + 1 == nx) ? 1 : 0;

            Node* bl = node_at(ix,  iy);
            Node* br = node_at(ix1, iy);
            Node* tr = node_at(ix1, iy1);
            Node* tl = node_at(ix,  iy1);

            CellEdges& ce = cells[idx(ix, iy)];
            Tri* t0 = nullptr;
            Tri* t1 = nullptr;

            if (((ix + iy) & 1) == 0) {
                // Khalimsky diagonal bl -- tr
                t0 = new Tri(bl, br, tr, Tri::Regular, rand_col());
                t0->a.sx = qx1;  t0->a.sy = 0;
                t0->b.sx = 0;    t0->b.sy = qy1;
                t0->c.sx = -qx1; t0->c.sy = -qy1;

                t1 = new Tri(bl, tr, tl, Tri::Regular, rand_col());
                t1->a.sx = qx1;  t1->a.sy = qy1;
                t1->b.sx = -qx1; t1->b.sy = 0;
                t1->c.sx = 0;    t1->c.sy = -qy1;

                t0->c.link(&t1->a);
                ce.S = &t0->a; // bl -> br
                ce.E = &t0->b; // br -> tr
                ce.N = &t1->b; // tr -> tl
                ce.W = &t1->c; // tl -> bl
            } else {
                // Khalimsky diagonal tl -- br
                t0 = new Tri(bl, br, tl, Tri::Regular, rand_col());
                t0->a.sx = qx1;  t0->a.sy = 0;
                t0->b.sx = -qx1; t0->b.sy = qy1;
                t0->c.sx = 0;    t0->c.sy = -qy1;

                t1 = new Tri(br, tr, tl, Tri::Regular, rand_col());
                t1->a.sx = 0;    t1->a.sy = qy1;
                t1->b.sx = -qx1; t1->b.sy = 0;
                t1->c.sx = qx1;  t1->c.sy = -qy1;

                t0->b.link(&t1->c);
                ce.S = &t0->a; // bl -> br
                ce.E = &t1->a; // br -> tr
                ce.N = &t1->b; // tr -> tl
                ce.W = &t0->c; // tl -> bl
            }

            t0->a.c = rand_col(); t0->b.c = rand_col(); t0->c.c = rand_col();
            t1->a.c = rand_col(); t1->b.c = rand_col(); t1->c.c = rand_col();

            c->trigons.push_back(t0);
            c->trigons.push_back(t1);
        }
    }

    // Link horizontal (left<->right) and vertical (bottom<->top) neighbors across periodic seams
    for (int iy = 0; iy < ny; ++iy) {
        int iy_prev = (iy + ny - 1) % ny;
        for (int ix = 0; ix < nx; ++ix) {
            int ix_next = (ix + 1) % nx;
            CellEdges& ce = cells[idx(ix, iy)];
            ce.S->link(cells[idx(ix, iy_prev)].N);
            ce.E->link(cells[idx(ix_next, iy)].W);
        }
    }

    for (int iy = 0; iy < ny; ++iy) {
        for (int ix = 0; ix < nx; ++ix) {
            node_at(ix, iy)->setentry(cells[idx(ix, iy)].S);
        }
    }

    c->recompute_resolution();
    c->color_to_line();
    return c;
}

Complex* Complex::create_khalimsky_torus(int target_count, uint32_t seed, double color_std) {
    // Nearest even grid side g ≈ sqrt(N) (down to 2x2) so alternating Khalimsky diagonals wrap seamlessly across both torus seams
    const int clamped = std::max(4, std::min(1600, target_count));
    int g = (int)std::llround(std::sqrt((double)clamped) * 0.5) * 2;
    g = std::max(2, std::min(128, g));

    Complex* c = new Complex(false);
    const int64_t cx = c->Units;
    const int64_t cy = c->Units;
    const int64_t W = 2 * cx;
    const int64_t H = 2 * cy;
    c->_canvas = Vec2i(cx, cy);
    c->torus_mode = true;
    c->period_x = W;
    c->period_y = H;

    SphereWalk rng{0.0, seed ^ 0x9e3779b9u};
    auto rand_col = [&]() -> Col {
        return sample_torus_color(rng, color_std);
    };

    std::vector<Node*> grid((size_t)g * (size_t)g, nullptr);
    auto node_at = [&](int ix, int iy) -> Node* {
        return grid[(size_t)iy * (size_t)g + (size_t)ix];
    };

    for (int iy = 0; iy < g; ++iy) {
        int64_t y = -cy + (H * iy) / g;
        for (int ix = 0; ix < g; ++ix) {
            int64_t x = -cx + (W * ix) / g;
            Node* n = new Node(Vec2i(x, y), Node::Floating, rand_col());
            n->w_ = 0;
            n->contrast = 1;
            c->nodes.push_back(n);
            grid[(size_t)iy * (size_t)g + (size_t)ix] = n;
        }
    }

    struct CellEdges { Edge *S, *E, *N, *W; };
    std::vector<CellEdges> cells((size_t)g * (size_t)g);
    auto idx = [&](int ix, int iy) -> size_t {
        return (size_t)iy * (size_t)g + (size_t)ix;
    };

    for (int iy = 0; iy < g; ++iy) {
        int iy1 = (iy + 1) % g;
        int8_t qy1 = (iy + 1 == g) ? 1 : 0;
        for (int ix = 0; ix < g; ++ix) {
            int ix1 = (ix + 1) % g;
            int8_t qx1 = (ix + 1 == g) ? 1 : 0;

            Node* bl = node_at(ix,  iy);
            Node* br = node_at(ix1, iy);
            Node* tr = node_at(ix1, iy1);
            Node* tl = node_at(ix,  iy1);

            CellEdges& ce = cells[idx(ix, iy)];
            Tri* t0 = nullptr;
            Tri* t1 = nullptr;

            if (((ix + iy) & 1) == 0) {
                // Khalimsky diagonal bl -- tr
                t0 = new Tri(bl, br, tr, Tri::Regular, rand_col());
                t0->a.sx = qx1;  t0->a.sy = 0;
                t0->b.sx = 0;    t0->b.sy = qy1;
                t0->c.sx = -qx1; t0->c.sy = -qy1;

                t1 = new Tri(bl, tr, tl, Tri::Regular, rand_col());
                t1->a.sx = qx1;  t1->a.sy = qy1;
                t1->b.sx = -qx1; t1->b.sy = 0;
                t1->c.sx = 0;    t1->c.sy = -qy1;

                t0->c.link(&t1->a);
                ce.S = &t0->a; // bl -> br
                ce.E = &t0->b; // br -> tr
                ce.N = &t1->b; // tr -> tl
                ce.W = &t1->c; // tl -> bl
            } else {
                // Khalimsky diagonal tl -- br
                t0 = new Tri(bl, br, tl, Tri::Regular, rand_col());
                t0->a.sx = qx1;  t0->a.sy = 0;
                t0->b.sx = -qx1; t0->b.sy = qy1;
                t0->c.sx = 0;    t0->c.sy = -qy1;

                t1 = new Tri(br, tr, tl, Tri::Regular, rand_col());
                t1->a.sx = 0;    t1->a.sy = qy1;
                t1->b.sx = -qx1; t1->b.sy = 0;
                t1->c.sx = qx1;  t1->c.sy = -qy1;

                t0->b.link(&t1->c);
                ce.S = &t0->a; // bl -> br
                ce.E = &t1->a; // br -> tr
                ce.N = &t1->b; // tr -> tl
                ce.W = &t0->c; // tl -> bl
            }

            // Unique random color on every half-edge (matching rand20_torus.qua / populate_boids_random)
            t0->a.c = rand_col(); t0->b.c = rand_col(); t0->c.c = rand_col();
            t1->a.c = rand_col(); t1->b.c = rand_col(); t1->c.c = rand_col();
            t0->sync_color();
            t1->sync_color();

            c->trigons.push_back(t0);
            c->trigons.push_back(t1);
        }
    }

    for (int iy = 0; iy < g; ++iy) {
        int iy_prev = (iy + g - 1) % g;
        for (int ix = 0; ix < g; ++ix) {
            int ix_next = (ix + 1) % g;
            CellEdges& ce = cells[idx(ix, iy)];
            ce.S->link(cells[idx(ix, iy_prev)].N);
            ce.E->link(cells[idx(ix_next, iy)].W);
        }
    }

    for (int iy = 0; iy < g; ++iy) {
        for (int ix = 0; ix < g; ++ix) {
            node_at(ix, iy)->setentry(cells[idx(ix, iy)].S);
        }
    }

    c->recompute_resolution();
    c->color_to_line();
    return c;
}

Complex* Complex::create_bw_quad_torus() {
    Complex* c = new Complex(false);
    const int64_t cx = c->Units;
    const int64_t cy = c->Units;
    const int64_t W = 2 * cx;
    const int64_t H = 2 * cy;
    c->_canvas = Vec2i(cx, cy);
    c->torus_mode = true;
    c->period_x = W;
    c->period_y = H;

    const Col black(0.01, 0.01, 0.01, 1.0);
    const Col white(0.99, 0.99, 0.99, 1.0);

    // Minimal 1-quad, 2-triangle torus: single canonical vertex at (-cx, -cy).
    //   t_black (bottom-right): (-cx,-cy) -> (+cx,-cy) -> (+cx,+cy)
    //   t_white (top-left):     (-cx,-cy) -> (+cx,+cy) -> (-cx,+cy)
    Node* v0 = new Node(Vec2i(-cx, -cy), Node::Floating, Col(0.5, 0.5, 0.5, 1.0));
    v0->w_ = 0;
    v0->contrast = 1;
    c->nodes.push_back(v0);

    Tri* t_black = new Tri(v0, v0, v0, Tri::Regular, black);
    t_black->a.sx = 1;  t_black->a.sy = 0;  // bottom: (-cx,-cy) -> (+cx,-cy)
    t_black->b.sx = 0;  t_black->b.sy = 1;  // right:  (+cx,-cy) -> (+cx,+cy)
    t_black->c.sx = -1; t_black->c.sy = -1; // diag:   (+cx,+cy) -> (-cx,-cy)
    t_black->set_color(black);
    t_black->_area = W * H;

    Tri* t_white = new Tri(v0, v0, v0, Tri::Regular, white);
    t_white->a.sx = 1;  t_white->a.sy = 1;  // diag:   (-cx,-cy) -> (+cx,+cy)
    t_white->b.sx = -1; t_white->b.sy = 0;  // top:    (+cx,+cy) -> (-cx,+cy)
    t_white->c.sx = 0;  t_white->c.sy = -1; // left:   (-cx,+cy) -> (-cx,-cy)
    t_white->set_color(white);
    t_white->_area = W * H;

    t_black->c.link(&t_white->a); // diagonal
    t_black->a.link(&t_white->b); // bottom <-> top seam
    t_black->b.link(&t_white->c); // right  <-> left seam

    v0->setentry(&t_black->a);

    c->trigons.push_back(t_black);
    c->trigons.push_back(t_white);
    c->cola = black;
    c->colb = white;
    c->recompute_resolution();
    return c;
}

Complex* Complex::create_bw_hourglass_torus() {
    Complex* c = new Complex(false);
    const int64_t cx = c->Units;
    const int64_t cy = c->Units;
    const int64_t W = 2 * cx;
    const int64_t H = 2 * cy;
    c->_canvas = Vec2i(cx, cy);
    c->torus_mode = true;
    c->period_x = W;
    c->period_y = H;

    const Col black(0.01, 0.01, 0.01, 1.0);
    const Col white(0.99, 0.99, 0.99, 1.0);

    // 4-triangle hourglass torus matching planar Blank B/W split:
    //   - Top and bottom triangles are black (black hourglass wrapping vertically across the torus seam)
    //   - Left and right triangles are white (white background wrapping horizontally across the torus seam)
    //   - Only the two diagonals (X through (0,0) and (-cx,-cy)) are B/W contours.
    Node* v0 = new Node(Vec2i(-cx, -cy), Node::Floating, Col(0.5, 0.5, 0.5, 1.0));
    Node* vc = new Node(Vec2i(0, 0),     Node::Floating, Col(0.5, 0.5, 0.5, 1.0));
    v0->w_ = vc->w_ = 0;
    v0->contrast = vc->contrast = 1;
    c->nodes.push_back(v0);
    c->nodes.push_back(vc);

    const int64_t tri_area = (W * H) / 2;

    // 1. Bottom (black): vc(0,0) -> BL(-cx,-cy) -> BR(+cx,-cy)
    Tri* t_bot = new Tri(vc, v0, v0, Tri::Regular, black);
    t_bot->a.sx = 0;  t_bot->a.sy = 0;
    t_bot->b.sx = 1;  t_bot->b.sy = 0;
    t_bot->c.sx = -1; t_bot->c.sy = 0;
    t_bot->set_color(black);
    t_bot->_area = tri_area;

    // 2. Right (white): vc(0,0) -> BR(+cx,-cy) -> TR(+cx,+cy)
    Tri* t_right = new Tri(vc, v0, v0, Tri::Regular, white);
    t_right->a.sx = 1;  t_right->a.sy = 0;
    t_right->b.sx = 0;  t_right->b.sy = 1;
    t_right->c.sx = -1; t_right->c.sy = -1;
    t_right->set_color(white);
    t_right->_area = tri_area;

    // 3. Top (black): vc(0,0) -> TR(+cx,+cy) -> TL(-cx,+cy)
    Tri* t_top = new Tri(vc, v0, v0, Tri::Regular, black);
    t_top->a.sx = 1;  t_top->a.sy = 1;
    t_top->b.sx = -1; t_top->b.sy = 0;
    t_top->c.sx = 0;  t_top->c.sy = -1;
    t_top->set_color(black);
    t_top->_area = tri_area;

    // 4. Left (white): vc(0,0) -> TL(-cx,+cy) -> BL(-cx,-cy)
    Tri* t_left = new Tri(vc, v0, v0, Tri::Regular, white);
    t_left->a.sx = 0; t_left->a.sy = 1;
    t_left->b.sx = 0; t_left->b.sy = -1;
    t_left->c.sx = 0; t_left->c.sy = 0;
    t_left->set_color(white);
    t_left->_area = tri_area;

    // Diagonals meeting at vc and v0
    t_bot->c.link(&t_right->a);
    t_right->c.link(&t_top->a);
    t_top->c.link(&t_left->a);
    t_left->c.link(&t_bot->a);

    // Periodic seams (black <-> black vertically, white <-> white horizontally)
    t_bot->b.link(&t_top->b);
    t_right->b.link(&t_left->b);

    vc->setentry(&t_bot->a);
    v0->setentry(&t_bot->b);

    c->trigons.push_back(t_bot);
    c->trigons.push_back(t_right);
    c->trigons.push_back(t_top);
    c->trigons.push_back(t_left);
    c->cola = black;
    c->colb = white;
    c->recompute_resolution();
    return c;
}

Complex* Complex::create_black_grid_torus(int grid_n) {
    int n = std::max(1, std::min(32, grid_n));
    Complex* c = new Complex(false);
    const int64_t cx = c->Units;
    const int64_t cy = c->Units;
    const int64_t W = 2 * cx;
    const int64_t H = 2 * cy;
    c->_canvas = Vec2i(cx, cy);
    c->torus_mode = true;
    c->period_x = W;
    c->period_y = H;

    const Col black(0.01, 0.01, 0.01, 1.0);
    std::vector<Node*> grid((size_t)n * (size_t)n, nullptr);
    auto node_at = [&](int ix, int iy) -> Node* {
        return grid[(size_t)iy * (size_t)n + (size_t)ix];
    };

    for (int iy = 0; iy < n; ++iy) {
        int64_t y = -cy + (H * iy) / n;
        for (int ix = 0; ix < n; ++ix) {
            int64_t x = -cx + (W * ix) / n;
            Node* nd = new Node(Vec2i(x, y), Node::Floating, black);
            nd->w_ = 0;
            nd->contrast = 1;
            c->nodes.push_back(nd);
            grid[(size_t)iy * (size_t)n + (size_t)ix] = nd;
        }
    }

    struct CellEdges { Edge *S, *E, *N, *W; };
    std::vector<CellEdges> cells((size_t)n * (size_t)n);
    auto idx = [&](int ix, int iy) -> size_t {
        return (size_t)iy * (size_t)n + (size_t)ix;
    };

    for (int iy = 0; iy < n; ++iy) {
        int iy1 = (iy + 1) % n;
        int8_t qy1 = (iy + 1 == n) ? 1 : 0;
        for (int ix = 0; ix < n; ++ix) {
            int ix1 = (ix + 1) % n;
            int8_t qx1 = (ix + 1 == n) ? 1 : 0;

            Node* bl = node_at(ix,  iy);
            Node* br = node_at(ix1, iy);
            Node* tr = node_at(ix1, iy1);
            Node* tl = node_at(ix,  iy1);

            Tri* t0 = new Tri(bl, br, tr, Tri::Regular, black);
            t0->a.sx = qx1;  t0->a.sy = 0;
            t0->b.sx = 0;    t0->b.sy = qy1;
            t0->c.sx = -qx1; t0->c.sy = -qy1;
            t0->set_color(black);

            Tri* t1 = new Tri(bl, tr, tl, Tri::Regular, black);
            t1->a.sx = qx1;  t1->a.sy = qy1;
            t1->b.sx = -qx1; t1->b.sy = 0;
            t1->c.sx = 0;    t1->c.sy = -qy1;
            t1->set_color(black);

            t0->c.link(&t1->a);
            CellEdges& ce = cells[idx(ix, iy)];
            ce.S = &t0->a;
            ce.E = &t0->b;
            ce.N = &t1->b;
            ce.W = &t1->c;

            c->trigons.push_back(t0);
            c->trigons.push_back(t1);
        }
    }

    for (int iy = 0; iy < n; ++iy) {
        int iy_prev = (iy + n - 1) % n;
        for (int ix = 0; ix < n; ++ix) {
            int ix_next = (ix + 1) % n;
            CellEdges& ce = cells[idx(ix, iy)];
            ce.S->link(cells[idx(ix, iy_prev)].N);
            ce.E->link(cells[idx(ix_next, iy)].W);
        }
    }

    for (int iy = 0; iy < n; ++iy) {
        for (int ix = 0; ix < n; ++ix) {
            node_at(ix, iy)->setentry(cells[idx(ix, iy)].S);
        }
    }

    c->cola = black;
    c->colb = black;
    c->recompute_resolution();
    return c;
}

void Complex::populate_boids_random(int target_count, uint32_t seed, double color_std) {
    // Must be called after `com == this` so edge_vec_i / move_consec / delaunify use this torus's period.
    const int desired = std::max(1, std::min(1600, target_count));
    const int64_t cx = _canvas.x;
    const int64_t cy = _canvas.y;
    const int64_t W = period_x;
    const int64_t H = period_y;
    SphereWalk rng{0.0, seed ^ 0x517cc1b7u};

    auto shortest_torus_target = [&](Vec2i from, Vec2i to) -> Vec2i {
        int64_t dx = to.x - from.x;
        int64_t dy = to.y - from.y;
        if (dx >  W / 2) dx -= W;
        if (dx < -W / 2) dx += W;
        if (dy >  H / 2) dy -= H;
        if (dy < -H / 2) dy += H;
        return Vec2i(from.x + dx, from.y + dy);
    };

    auto rand_pos = [&]() -> Vec2i {
        int64_t x = -cx + (int64_t)std::floor(rng.uniform() * (double)W);
        int64_t y = -cy + (int64_t)std::floor(rng.uniform() * (double)H);
        if (x >= cx) x = cx - 1;
        if (y >= cy) y = cy - 1;
        return Vec2i(x, y);
    };

    int live_count = 0;
    for (auto n : ns) { if (!n->invalid()) ++live_count; }

    if (live_count == 1) {
        // Low-N random torus (N = 0..15): start from minimal 1-node 2-triangle torus,
        // translate the single vertex to a random torus position, then insert remaining
        // vertices via area-weighted interior triangle splits (no self-loop move_consec issues).
        for (auto n : ns) {
            if (!n->invalid()) {
                Vec2i rp = rand_pos();
                n->cp = rp;
                n->pp = rp;
                break;
            }
        }
        int attempts = 0;
        const int max_attempts = desired * 16 + 64;
        while (live_count < desired && attempts++ < max_attempts) {
            double total_area = 0.0;
            std::vector<Tri*> tris_live;
            tris_live.reserve(trigons.size());
            for (auto t : ts) {
                if (t->invalid()) continue;
                double a = (double)std::max<int64_t>(1, t->area());
                total_area += a;
                tris_live.push_back(t);
            }
            if (tris_live.empty()) break;

            double pick = rng.uniform() * total_area;
            Tri* chosen = tris_live.back();
            double acc = 0.0;
            for (Tri* t : tris_live) {
                acc += (double)std::max<int64_t>(1, t->area());
                if (acc >= pick) { chosen = t; break; }
            }

            // Uniform random interior barycentric point with 15% margin from edges
            double r1 = rng.uniform();
            double r2 = rng.uniform();
            if (r1 + r2 > 1.0) { r1 = 1.0 - r1; r2 = 1.0 - r2; }
            double u = 0.15 + 0.55 * r1;
            double v = 0.15 + 0.55 * r2;
            double w = 1.0 - u - v;
            if (Node* nn = split(*chosen, Vec3(u, v, w))) {
                if (!nn->invalid()) ++live_count;
            }
        }
    } else {
        // 1. Jitter the initial 4x4 grid nodes so no regular lattice remains
        std::vector<Node*> init_nodes;
        for (auto n : ns) {
            if (!n->invalid()) init_nodes.push_back(n);
        }
        int64_t jitter = W / 10;
        for (Node* n : init_nodes) {
            if (n->invalid()) continue;
            int64_t jx = (int64_t)std::llround((rng.uniform() * 2.0 - 1.0) * (double)jitter);
            int64_t jy = (int64_t)std::llround((rng.uniform() * 2.0 - 1.0) * (double)jitter);
            move_consec(*n, Vec2i(n->cp.x + jx, n->cp.y + jy));
        }
        delaunify(false);

        // 2. Split random triangles and move inserted vertices to random torus positions via move_consec
        //    (same construction strategy as legacy Window::new_canvas()), maintaining Delaunay along the way.
        std::vector<Tri*> live_tris;
        live_tris.reserve((size_t)desired * 2 + 32);
        for (auto t : ts) {
            if (!t->invalid()) live_tris.push_back(t);
        }

        int attempts = 0;
        const int max_attempts = desired * 8 + 128;
        while (live_count < desired && attempts++ < max_attempts && !live_tris.empty()) {
            // Pick a random live triangle
            size_t ti = std::min(live_tris.size() - 1, (size_t)std::floor(rng.uniform() * (double)live_tris.size()));
            Tri* t = live_tris[ti];
            if (!t || t->invalid()) {
                live_tris[ti] = live_tris.back();
                live_tris.pop_back();
                continue;
            }
            Node* nn = split(*t, Vec3(1.0 / 3.0, 1.0 / 3.0, 1.0 / 3.0));
            if (!nn) continue;

            // Add the two newly created triangles (pushed to back of trigons)
            auto it = trigons.end();
            if (it != trigons.begin()) { --it; if (!(*it)->invalid()) live_tris.push_back(*it); }
            if (it != trigons.begin()) { --it; if (!(*it)->invalid()) live_tris.push_back(*it); }

            Vec2i dst = shortest_torus_target(nn->cp, rand_pos());
            move_consec(*nn, dst);
            if (!nn->invalid()) {
                ++live_count;
                if ((live_count & 7) == 0) {
                    delaunify(false);
                }
            }
        }
    }

    // 3. Final unconstrained Delaunay pass, unique random half-edge colors (Edge::c), and random boid velocities
    delaunify(false);
    waste();

    auto rand_col = [&]() -> Col {
        return sample_torus_color(rng, color_std);
    };
    for (auto t : ts) {
        t->a.c = rand_col();
        t->b.c = rand_col();
        t->c.c = rand_col();
        t->sync_color();
    }

    for (auto n : ns) {
        if (n->invalid()) continue;
        n->color = rand_col();
        n->pp = n->cp;
    }
    init_boids_velocities();
}


// Each cut can inherit from its outgoing half-edge or from its twin's face.
// Reject before mutation if either bridge or any relocated face would invert.
Node* Complex::split_node(Edge* first, Edge* last, Vec2i q, bool fromFirst, bool fromLast) {
    if (torus_mode || !first || !last || first == last || first->n != last->n)
        return nullptr;
    Node* p = first->n;
    if (p->invalid() || p->type_() != Node::Floating ||
        std::abs(q.x) >= canvas().x || std::abs(q.y) >= canvas().y)
        return nullptr;
    Node *b = first->nxt->n, *a = last->nxt->n;
    if (Vec2i::area(a->cp,p->cp,q) <= 0 || Vec2i::area(b->cp,q,p->cp) <= 0)
        return nullptr;
    std::vector<Edge*> moving;
    for (Edge* h = first; h != last; h = h->snxt()) {
        if (h->t->invalid() || Vec2i::area(q,h->nxt->n->cp,h->prv->n->cp) <= 0)
            return nullptr;
        moving.push_back(h);
    }
    auto twinFirst = first->j, twinLast = last->j;
    auto n = new Node(q, first, p->color);
    for (auto h : moving) {
        h->n = n;
        h->t->_area = h->t->area();
        h->nxt->n->contours_dirty = true;
    }
    p->setentry(last);
    p->contours_dirty = n->contours_dirty = a->contours_dirty = true;
    auto upper = new Tri(a,last,p,nullptr,n,twinLast,Tri::Regular);
    auto lower = new Tri(b,first,n,&upper->b,p,twinFirst,Tri::Regular);
    auto inherit = [&](Tri* t, Edge* far, Edge* near) {
        t->a.c = far->c;
        t->b.c = t->c.c = near->c;
#ifndef __EMSCRIPTEN__
        t->a.motion = far->motion;
        t->b.motion = t->c.motion = near->motion;
#endif
        t->sync_color();
        t->_area = t->area();
        trigons.push_back(t);
    };
    inherit(upper,fromLast ? last->nxt : twinLast,fromLast ? last : twinLast->nxt);
    inherit(lower,fromFirst ? first->nxt : twinFirst,fromFirst ? first : twinFirst->nxt);
    nodes.push_front(n);
    return n;
}
