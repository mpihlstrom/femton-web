// Run from a video study folder containing params.txt and initial.qua.
#define main unusedTrackingEntry
#include "video-track.cpp"
#undef main
#include <cassert>

int main() {
    Root::init_mpzs();
    view=new Camera();
    VideoParams params;
    W=params.width; H=params.height;
    com=State::load_from("initial.qua");
    unit=2.*com->canvas().x/W;
    int checked=0;
    for(auto n:com->ns) {
        if(n->type_()!=Node::Floating) continue;
        for(auto e:*n) for(auto h:*e->t) {
            Vec2 p=pos(h->n)-pos(n);
            h->motion=Vec2(2+p.x*.2,-3+p.y*.4);
        }
        for(auto e:*n) for(auto h:*e->t) h->c=Col(.5,.5,.5);
        // All three attribute tests run without an image or flow samples.
        using namespace attributeRule;
        assert(centered<Color>(n,5) && centered<Motion>(n,1.5));
        assert(jumps<Color>(n,6) && jumps<Motion>(n,1.5));
        assert(smooth<Color>(n) && smooth<Motion>(n));
        auto edge=n->entry();
        edge->nxt->c=Col(1.,1.,1.);
        assert(!jumps<Color>(n,6) && centered<Color>(n,5));
        edge->nxt->c=Col(.5,.5,.5);
        // A single affine velocity graph can have a large nonzero slope.
        assert(decimation::continuous(n));
        assert(decimation::smooth(n));
        auto h=n->entry();
        h->motion.x+=.76;
        assert(!decimation::continuous(n));
        h->motion.x-=.76;
        h->nxt->motion.x+=2.;
        assert(!decimation::continuous(n)); // jump only at the opposite end
        for(auto e:*n) for(auto j:*e->t)
            j->motion=Vec2(j->n==n ? 100. : 0.,0.);
        // Continuous field with a sharp peak at the centre.
        assert(decimation::continuous(n));
        assert(!decimation::smooth(n));
        assert(jumps<Motion>(n,1.5) && !smooth<Motion>(n));
        if(++checked==50) break;
    }
    assert(checked==50);
    std::cout<<checked<<" motion stars passed\n";
}
