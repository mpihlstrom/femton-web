#include "complex/image_fit.h"
#include <cassert>
namespace {
double length(Vec2 p) { return std::hypot(p.x, p.y); }
Vec2i grid(Vec2 p) { return ((p - Vec2(W * .5, H * .5)) * unit).round(); }
#include "video-split.h"
void test(char kind, bool mix, tear::ColorRule rule = tear::ColorRule::Sector) {
    com = new Complex();
    W = H = 128;
    unit = 100;
    auto p = new Node({0, 0}, nullptr);
    com->nodes.push_back(p);
    Node *v[8];
    Tri *t[8];
    for (int i = 0; i < 8; i++) {
        v[i] = new Node((Vec2(cos(i * M_PI / 4), sin(i * M_PI / 4)) * 4000).round(), nullptr);
        com->nodes.push_back(v[i]);
    }
    for (int i = 0; i < 8; i++) {
        int side = (i < 2 || i >= 6) ? 1 : -1;
        bool vertical = i % 4 == 1 || i % 4 == 2;
        double c = (kind == 'T' && i < 4) ? 1. : side > 0 ? .6 : .1;
        t[i] = new Tri(p, v[i], v[(i + 1) % 8], Tri::Regular, Col(c, c, c, 1));
        t[i]->a.motion = Vec2(kind == 'X' && vertical ? 0 : side * 2, 0);
        v[i]->setentry(&t[i]->b);
        com->trigons.push_back(t[i]);
        t[i]->_area = t[i]->area();
    }
    p->setentry(&t[0]->a);
    for (int i = 0; i < 8; i++) {
        auto &a = t[i]->a;
        a.link(&t[(i + 7) % 8]->c);
        a.w = a.c.r != a.sprv()->c.r;
    }
    if (kind == 'M') {
        // Only the upper colour sector and lower motion sector delimit
        // this cut. The spokes at 0 and 180 degrees are support edges.
        for (int i = 0; i < 8; ++i) t[i]->a.w = i == 1 || i == 2;
        Vec2 r(1,.15);
        assert(tear::cut(p,r,false).edge == &t[0]->a);
        assert(tear::cut(p,r).edge == &t[1]->a);
        assert(tear::cut(p,r * -1.).edge == &t[6]->a);
        assert(!tear::cut(p,Vec2(-1,0)).edge);
        // No colour boundaries: both cuts use motion alone.
        for (auto h : *p) h->w = 0;
        assert(tear::cut(p,r).edge == &t[2]->a);
        assert(tear::cut(p,r * -1.).edge == &t[6]->a);
        delete com;
        return;
    }
    auto proposal = tear::propose(p);
    assert(proposal.score > 0 && std::abs(proposal.direction.x) == 1);
    for (auto h : *p)
        h->motion *= -1.;
    assert(tear::propose(p).score == 0);
    for (auto h : *p)
        h->motion *= -1.;
    assert(!com->split_node(&t[6]->a, &t[2]->a, {-10, 0}, true, true));
    auto q = tear::apply(proposal, mix, .42, false, rule);
    assert(q && com->nodes.size() == 10 && com->trigons.size() == 10);
    int64_t area = 0, expected = 0;
    for (int i = 0; i < 8; ++i)
        expected += v[i]->cp ^ v[(i + 1) % 8]->cp;
    for (auto f : com->trigons) {
        assert(f->area() > 0 && f->area() == f->_area);
        area += f->area();
        for (auto e : *f)
            if (e->j)
                assert(e->j->j == e && e->n == e->j->nxt->n && e->j->n == e->nxt->n);
    }
    assert(area == expected);
    for (auto n : {p, q})
        for (auto h : *n)
            assert(h->n == n);
    for (auto f : com->trigons)
        if (f->a.n != p && f->a.n != q) {
            assert(f->b.motion.x == f->c.motion.x);
            assert(std::abs(f->b.motion.x) == (kind == 'X' ? 0 : 2));
            if (kind == 'T' && f->a.n->cp.y > 0)
                assert(f->a.c.r == 1.);
            if (kind == 'T' && f->a.n->cp.y < 0)
                assert((f->a.c.r == 1.) == (rule == tear::ColorRule::Continue));
            if (kind == 'I' && rule != tear::ColorRule::Sector)
                for (auto h : *f) assert(std::abs(h->c.r-.35)<1.e-10);
            assert(f->b.c.r == f->c.c.r);
            if (mix && kind == 'T')
                assert(f->b.c.r == 1.);
            else
                assert(f->b.c.r == f->a.c.r);
        }
    delete com;
}
} // namespace
int main() {
    test('M',false);
    for (char c : std::string("TIX"))
        for (bool mix : {false, true})
            test(c, mix);
    test('I',true,tear::ColorRule::MeanI);
    test('I',true,tear::ColorRule::Flow);
    test('T',true,tear::ColorRule::Continue);
}
