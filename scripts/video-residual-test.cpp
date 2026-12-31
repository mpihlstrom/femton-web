// Run from a video study folder with initial.qua and params.txt.
#define main unusedTrackingEntry
#include "video-track.cpp"
#undef main
#include <cassert>

int main() {
    Root::init_mpzs();
    view=new Camera();
    VideoParams params;
    W=params.width; H=params.height; target=params.nodes;
    com=State::load_from("initial.qua");
    unit=2.*com->canvas().x/W;
    observations::model=observations::Center;
    velocity::points=unified=true;
    velocity::source=false;
    velocity::backward.resize(W*H);
    residual.resize(W*H);
    image.resize(W*H);
    for(int id=0;id<W*H;id++) velocity::backward[id]={float(id%W)*.25f, float(id/W)*.5f};
    Tri *test=nullptr;
    for(auto t:com->ts) {
        auto site=interior::evaluate(t);
        assert(site.score()==0); // perfectly affine, including large gradients
        if(site.count>100) test=t;
    }
    assert(test);
    auto face=current(&test->a);
    for(auto &r:face.rows) residual[r.id].fill(15./255);
    auto color=interior::evaluate(test);
    assert(color.cScore>0 && color.vScore==0);
    for(auto &r:face.rows) {
        residual[r.id].fill(0);
        velocity::backward[r.id][1]=float((r.id%W+r.id/W)%2)*10;
    }
    auto motion=interior::evaluate(test);
    assert(motion.cScore==0 && motion.vScore>0);
    snapshot();
    pure::enabled=true;
    colors(1);
    std::ostringstream births;
    interior::insert(1,1,births);
    assert(target==params.nodes+1 && newborn.size()==1);
    check();
    double previous=loss();
    assert(std::abs(previous-colors(0))<1e-5);
    std::cout<<"affine, RGB, non-affine motion, topology and residual checks passed\n";
}
