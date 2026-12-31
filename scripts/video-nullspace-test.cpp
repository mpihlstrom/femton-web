#include "complex/image_observations.h"
#include <cassert>
#include <iostream>
using observations::Face;
#include "video-nullspace.h"

int main() {
    using namespace nullspace;
    auto near=[](RGB x,RGB expected) {
        for(int i=0;i<3;i++) assert(std::abs(x[i]-expected[i])<1e-10);
    };
    // One point fixes the mean. The desired affine fit saturates both bounds.
    near(plane({.5,.5,.5},{1./3,1./3,1./3},{0.,2.,4.}),{0.,.5,1.});
    near(plane({.5,.5,.5},{1./3,1./3,1./3},{1.8,2.,2.2}),{.3,.5,.7});
    near(plane({0.,0.,0.},{1.,0.,0.},{2.,2.,2.}),{0.,2./3,2./3});
    near(line({.1,.4,.7},{1.,-1.,0.},{0.,2.,3.}),{0.,.5,.7});
    W=H=8;
    image.assign(W*H,RGB{.25,.5,.75});
    observations::model=observations::Center;
    auto check=[&](Points p,int count) {
        Face f(nullptr,p,false);
        assert(int(f.rows.size())==count);
        for(auto &c:f.color) c={0.,0.,0.};
        if(count) for(auto &c:f.color) c={.25,.5,.75};
        // Pixel centres all lie on y=.5. Perturb by an affine function
        // vanishing on that line, including in the three-sample case.
        if(count) for(int i=0;i<3;i++) f.color[i][0]+=.2*(p[i].y-.5);
        refine(f);
        for(auto c:f.color) near(c,{.25,.5,.75});
    };
    check({Vec2(0,0),Vec2(.25,0),Vec2(0,.25)},0);
    for(int n=1;n<=3;n++) check({Vec2(0,0),Vec2(2*n,0),Vec2(0,1)},n);
    std::cout<<"nullspace checks passed\n";
}
