#include "complex.h"
#include "common/color.h"
#include "util.h"
#include "common/common.h"

#include <math.h>
#include <map>
#include <unordered_set>
#include <algorithm>

#include <vector>

#include "globals.h"

#define ortsin(a,b) Vector3d::ort_sin((a),(b))

Vec2 Complex::nearestDelta(Vec2 d) const {
    if (periodic) {
        d.x = ::remainder(d.x, 2.0 * _canvas.x);
        d.y = ::remainder(d.y, 2.0 * _canvas.y);
    }
    return d;
}

void Complex::wrapNode(Node& node) {
    if (!periodic || node.invalid()) return;
    if (zoom) {
        int level = 0;
        auto radius = [&]() { return std::max(std::abs(node.cp.x), std::abs(node.cp.y)); };
        if (radius() == 0) return;
        while (radius() >= _canvas.x) { node.cp /= 2; --level; }
        while (radius() < _canvas.x / 2) { node.cp *= 2; ++level; }
        if (level) {
            node.octave = ((node.octave + level) % octaves + octaves) % octaves;
            node.pp = node.np = node.cp;
            for (auto e : node) e->setShift(e->shift + Period({}, level));
        }
        return;
    }
    Vec2i translation;
    for (auto axis : {0, 1}) {
        auto x = axis ? node.cp.y : node.cp.x;
        auto half = axis ? _canvas.y : _canvas.x;
        auto period = 2 * half;
        auto local = ((x + half) % period + period) % period - half;
        (axis ? translation.y : translation.x) = x - local;
    }
    if (translation.is_zero()) return;
    node.cp -= translation;
    node.pp -= translation;
    node.np -= translation;
    for (Edge* e : node) e->setShift(e->shift - translation);
}

// Work on a freshly loaded mesh. Discard it on failure, before replacing the live scene.
bool Complex::sewPeriodic() {
    if (_canvas.x <= 0 || _canvas.y <= 0) return false;
    std::map<std::pair<int64_t, int64_t>, Node*> unique;
    std::unordered_map<Node*, Node*> representative;
    for (Node* n : nodes) {
        if (n->type == Node::Padding) {
            n->status = Node::Dead;
            continue;
        }
        Vec2i p = n->cp;
        if (p.x == _canvas.x) p.x = -_canvas.x;
        if (p.y == _canvas.y) p.y = -_canvas.y;
        auto result = unique.emplace(std::make_pair(p.x,p.y), n);
        representative[n] = result.first->second;
        if (!result.second) n->status = Node::Dead;
    }
    std::map<std::pair<Node*, Node*>, Edge*> pending;
    for (Tri* t : trigons) {
        if (t->type == Tri::Padding) {
            t->status = Tri::Dead;
            continue;
        }
        for (Edge* e : *t) {
            Node* a = representative.at(e->n);
            Node* b = representative.at(e->nxt->n);
            e->shift = e->delta() - (b->cp - a->cp);
            auto it = pending.find({b,a});
            if (it == pending.end()) {
                if (!pending.emplace(std::make_pair(a,b),e).second) return false;
            } else {
                e->link(it->second);
                pending.erase(it);
            }
        }
        for (Edge* e : *t) {
            e->n = representative.at(e->n);
            e->n->setentry(e);
        }
    }
    if (!pending.empty()) return false;
    waste();
    periodic = true;
    for (Node* n : nodes) {
        n->type = Node::Floating;
        wrapNode(*n);
    }
    return validPeriodic();
}

bool Complex::validPeriodic() const {
    if (!periodic || _canvas.x <= 0 || _canvas.y <= 0 || nodes.empty()) return false;
    size_t faces = 0, vertices = 0;
    double winding = 0;
    int64_t total = 0;
    for (Tri* t : trigons) {
        if (t->status == Tri::Dead) continue;
        ++faces;
        if (t->invalid() || t->area() <= 0) return false;
        if (zoom) {
            // The fan of a face must not enclose the singularity.
            auto a = t->a.n->cp, b = t->a.endPoint(), c = t->a.thirdPoint();
            if ((a^b) >= 0 && (b^c) >= 0 && (c^a) >= 0) return false;
        } else total += t->area();
        if (!(t->a.shift + t->b.shift + t->c.shift).is_zero()) return false;
        for (Edge* e : *t) {
            if (!e->j || e->j->t->invalid() || e->n->invalid() || e->j->j != e || e->j->n != e->nxt->n ||
                !(e->shift + e->j->shift).is_zero() ||
                e->shift.offset.x % (2 * _canvas.x) || e->shift.offset.y % (2 * _canvas.y)) return false;
            // In (log2 radius, angle) the area of one ring is 2π.
            // Pair the boundary integrals of log2(r) dθ using the level
            // of the SAME vertex in the two face charts (anchored at a).
            if (zoom && (e->n->octave - e->nxt->n->octave - e->shift.level) % octaves != 0)
                return false;
            if (zoom && e->firstHalf()) {
                auto level = [](Edge* h) {
                    if (h == &h->t->a) return 0;
                    return h == &h->t->b ? h->t->a.shift.level : -h->t->c.shift.level;
                };
                int gap = level(e) - level(e->j->nxt);
                if (gap) {
                    Vec2 a = e->n->p(), b = e->nxt->n->p();
                    winding += gap * std::atan2(a ^ b, a & b);
                }
            }
        }
    }
    if (zoom && std::abs(winding - octaves * 2 * M_PI) > 1e-7) return false;
    size_t visited = 0;
    for (Node* n : nodes) {
        if (n->status == Node::Dead) continue;
        ++vertices;
        if (zoom) {
            auto r = std::max(std::abs(n->cp.x), std::abs(n->cp.y));
            if (r < _canvas.x / 2 || r >= _canvas.x) return false;
        }
        if (n->type != Node::Floating || !n->entry()) return false;
        for (Edge* e : *n)
            if (e->n != n || ++visited > 3 * faces) return false;
    }
    return faces == 2 * vertices && visited == 3 * faces && (zoom || total == 8 * _canvas.x * _canvas.y);
}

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
    if (periodic) p1 = n->p() + nearestDelta(p1 - n->p());
    else clipd(_canvas - Vec2(1), p1);
    if(n->cp == p1)
        return n;

    for(auto f : *n) {
        if(f->t->type != Tri::Regular)
            continue;
        auto e = f->nxt;
        double t = intersect(f->endPoint(), f->thirdPoint(), f->n->cp, p1);
        double s = intersect(p1, f->n->cp, f->endPoint(), f->thirdPoint());

        if(s >= 0.0 && s <= 1.0 && t > 0) {
            if(t < 1.0) {
                Node* m = split_edge(e, (1-s));
                if(m != nullptr) {
                    return line_split_node(m, p1);
                }
                auto np = (Vec2(n->cp) + (p1 - Vec2(n->cp)) * t).round() + ((p1 - Vec2(n->cp)).unit()).round();
                auto u = f->t->p2u(f->n->cp, f->endPoint(), f->thirdPoint(), np);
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
            move_consec(*m, periodic ? m->p() + nearestDelta(p1 - m->p()) : p1);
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

    auto p = Vec2(t.a.n->p()*u.x + Vec2(t.a.endPoint())*u.y + Vec2(t.a.thirdPoint())*u.z);
    Vec2i p2 = p.round();
    if (zoom) p2 = snapZoom(p2);

    const Vec2i bPos = t.a.endPoint(), cPos = t.a.thirdPoint();
    const Period ab = t.a.shift, bc = t.b.shift, ca = t.c.shift;
    const int Min_ar = 0;
    int64_t ar1, ar2, ar3;
    if((ar1 = Vec2i::area(na.cp, bPos, p2)) <= Min_ar || (ar2 = Vec2i::area(bPos, cPos, p2)) <= Min_ar || (ar3 = Vec2i::area(cPos, na.cp, p2)) <= Min_ar)
        return nullptr;

    Edge* e = &t.a;

    double nmw =  t.a.n->w_ * u.x + t.b.n->w_ * u.y + t.c.n->w_ * u.z;
    double nmcontrast =  t.a.n->contrast * u.x + t.b.n->contrast * u.y + t.c.n->contrast * u.z;
    Vec2 nmv =  t.a.n->v * u.x + t.b.n->v * u.y + t.c.n->v * u.z;

    Node &nm = *(new Node(p2, e->prv, Col(na.color*u[0] + nb.color*u[1] + nc.color*u[2])));
    e->prv->n = &nm; //re-assign node c to the created node
    Tri &t1 = t,
           &t2 = *(new Tri(&nb, e->nxt->j, &nc, nullptr, &nm, e->nxt, e->t->type, t1.color)),
           &t3 = *(new Tri(&nc, e->prv->j, &na, e->prv, &nm, &t2.b, e->t->type, t1.color));
    t2.a.setShift(bc);
    t3.a.setShift(ca);
    t1.b.setShift(ab * -1);
    t1.c.setShift(Vec2i());
    t2.b.setShift(ca);
    nm.octave = na.octave;
    wrapNode(nm);
    t1.id = ++gid; //though only a transmutation of trigon t, the trigon t1 should take on a new identity.
    if(nb.entry() ==  e->nxt) nb.setentry(&t2.a); //this will ensure entry nodes on
    if(nc.entry() ==  e->prv) nc.setentry(&t3.a); //border edges for border nodes.
    nm.w_ = nmw;
    nm.contrast = nmcontrast;
    nm.v = nmv;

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

    Vec2 op = (e->n->p() * f + Vec2(e->endPoint()) * (1-f)).round();
    Vec2i opi = op;
    if (zoom) opi = snapZoom(opi);

    Node *p = e->n, *q = j->prv->n, *r = j->n, *s = e->prv->n;

    const Vec2i R = e->endPoint(), S = e->thirdPoint(), Q = e->oppositePoint();
    const Period pr = e->shift, rs = e->nxt->shift, qr = j->prv->shift;
    //Pre-calculate areas (successful split).
    int64_t ar1, ar2, ar3, ar4;
    if((ar1 = Vec2i::area(p->p_(), opi, S)) <= ma || (ar2 = Vec2i::area(opi, R, S)) <= ma || (ar3 = Vec2i::area(p->p_(), Q, opi)) <= ma || (ar4 = Vec2i::area(opi, Q, R)) <= ma)
        return nullptr;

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

    Node* o = new Node(opi, e->nxt, p->color*f + r->color*(1-f));
    Tri *t1 = e->t,
           *t2 = new Tri(o, nullptr, r, e->nxt->j, e->prv->n, e->nxt, t1->type, t1->color);
    e->nxt->n = o;
    if(r->entry() ==  e->nxt) r->setentry(&t2->b);
    o->setentry(&t2->a);
    if(epadding(e) || jpadding(e)) o->type = Node::Border;
    j->n = o;
    Tri *t3 = j->t,
        *t4 = new Tri(o, j->prv, q, j->prv->j, r, &t2->a, t3->type, t3->color);
    if(r->entry() == j) r->setentry(&t4->c);
    if(q->entry() == j->prv) q->setentry(&t4->b);

    j->setShift(Vec2i());
    t2->a.setShift(pr);
    t2->b.setShift(rs);
    t4->b.setShift(qr);
    e->nxt->setShift(pr + rs);
    t4->a.setShift(pr - qr);
    o->octave = p->octave;
    wrapNode(*o);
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
        if(t.inside(periodic ? Vec2i(t.na().p() + nearestDelta(Vec2(p) - t.na().p())) : p)) return &t;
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


// Reserve one low bit for lifting a neighbor from the next smaller ring.
Vec2i Complex::snapZoom(Vec2i p) const {
    int step = std::max(std::abs(p.x), std::abs(p.y)) >= _canvas.x ? 4 : 2;
    return Vec2i((Vec2(p) / step).round()) * step;
}

bool Complex::buildZoomRing(int bands, int side) {
    if (bands < 1 || bands > 8 || side < 4 || side > 64) return false;
    octaves = bands;
    zoomSide = side;
    periodic = zoom = true;
    move_mode = Consec;
    const int count = 4 * side;
    const int layers = std::max(3, (side * 3 + 5) / 10);
    const int rows = layers * octaves;
    std::vector<std::vector<Node*>> grid(rows, std::vector<Node*>(count));
    std::unordered_set<uint32_t> colors;
    SphereWalk palette{1.0, 20};
    for (int r = 0; r < rows; ++r) {
        double radius = _canvas.x * std::exp2(double(r % layers) / layers - 1);
        for (int i = 0; i < count; ++i) {
            Vec2 p(radius, radius * (2.0 * (i % side) / side - 1));
            for (int j = 0; j < i / side; ++j) p = Vec2(-p.y, p.x);
            auto n = new Node(snapZoom(p.round()), Node::Floating, Col::White);
            // Rows grow outward. All bands use the same local integer grid.
            n->octave = octaves - 1 - r / layers;
            grid[r][i] = n;
            nodes.push_back(n);
        }
    }

    std::map<std::pair<Node*, Node*>, Edge*> pending;
    auto face = [&](Node* a, Node* b, Node* c, int ab, int bc) {
        auto t = new Tri(a, b, c, Tri::Regular, Col());
        trigons.push_back(t);
        t->a.shift.level = ab;
        t->b.shift.level = bc;
        t->c.shift.level = -ab - bc;
        for (auto e : *t) {
            do {
                e->c = Col{palette.uniform(), palette.uniform(), palette.uniform()};
            } while (!colors.insert(e->c.to32()).second);
            e->n->setentry(e);
            auto other = pending.find({e->nxt->n, e->n});
            if (other == pending.end()) pending.emplace(std::make_pair(e->n, e->nxt->n), e);
            else {
                e->link(other->second);
                pending.erase(other);
            }
        }
        t->sync_color();
    };
    for (int r = 0; r < rows; ++r) {
        int next = (r + 1) % rows;
        int level = next % layers == 0 ? 1 : 0;
        for (int i = 0; i < count; ++i) {
            int j = (i + 1) % count;
            face(grid[r][i], grid[next][i], grid[next][j], level, 0);
            face(grid[r][i], grid[next][j], grid[r][j], level, -level);
        }
    }
    return pending.empty() && validPeriodic();
}
