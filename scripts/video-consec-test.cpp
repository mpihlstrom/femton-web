// Run from a population study directory with initial.qua and params.txt.
#define main unusedTrackingEntry
#include "video-track.cpp"
#undef main
#include <cassert>

static std::string capture() {
    std::ostringstream s;
    auto put = [&](const auto &v) { s.write(reinterpret_cast<const char*>(&v),sizeof(v)); };
    for (auto n : com->ns) {
        put(n->color); put(n->status); put(n->cp); put(n->pp); put(n->entry()); put(n->type); put(n->contours_dirty);
    }
    for (auto t : com->ts) {
        put(t->status); put(t->color); put(t->type);
        for (auto e : *t) {
            put(e->n); put(e->j); put(e->w); put(e->c); put(e->motion); put(e->sx); put(e->sy);
        }
    }
    return s.str();
}

int main() {
    Root::init_mpzs();
    view = new Camera();
    VideoParams params;
    W=params.width; H=params.height; target=params.nodes;
    com=State::load_from("initial.qua");
    unit=2.*com->canvas().x/W;
    image.resize(W*H);
    observations::model=observations::Center;
    kinetic::indexPositions();
    int id=0;
    for (auto t : com->ts)
        for (auto e : *t) e->motion=Vec2(++id,1.);
    auto original=capture();
    int steps=0, longest=0;
    for (auto n : com->ns) {
        if (n->type_()!=Node::Floating) continue;
        {
            kinetic::Journal change(n);
            Vec2 delta=Vec2(std::cos(steps),std::sin(steps))*35.;
            auto result=com->move_consec(*n,kinetic::destination(n,grid(pos(n)+delta)));
            assert(result!=Core::EqPos);
            longest=std::max(longest,change.flips);
        }
        check();
        assert(original==capture());
        for(auto e:*n) {
            { mergeTrial::Contact collapse(e); }
            check();
            assert(original==capture());
        }
        if (++steps==100) break;
    }
    std::cout << steps << " rollbacks, longest chain " << longest << std::endl;
    assert(longest>1);
}
