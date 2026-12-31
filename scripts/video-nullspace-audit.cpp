// Fixed Yellbighorn crop, y measured from the top of the source image.
// Read the exported mesh, including quantization and post-fit hygiene.
#include "complex/image_observations.h"
#include "state.h"
#include <iostream>
#include <sstream>
#include <iomanip>

int main() {
    Tri::Cross::Root::init_mpzs();
    view = new Camera();
    W=480; H=270;
    observations::model=observations::Center;
    std::cout << "frame,region,empty,under,colored,needles,short_thin\n";
    for(int i=0;i<150;i++) {
        std::ostringstream s;
        s<<"qua/"<<std::setw(4)<<std::setfill('0')<<i<<".qua";
        com=State::load_from(s.str());
        if (!com) throw std::runtime_error("missing mesh");
        unit=2.*com->canvas().x/W;
        int count=0,empty=0,under=0,colored=0,needles=0,shortThin=0;
        for(auto t:com->ts) {
            auto p=corners(t);
            auto q=(p[0]+p[1]+p[2])/3.;
            if(q.x<115 || q.x>305 || H-q.y<75 || H-q.y>250) continue;
            ++count;
            auto f=observations::current(&t->a);
            empty+=f.rows.empty();
            under+=f.rows.size()<3;
            bool saturated=false;
            for(auto c:f.color) {
                auto bounds=std::minmax_element(c.begin(),c.end());
                saturated|=(*bounds.second-*bounds.first)*255>80.0001;
            }
            colored+=saturated;
            double longest2=0;
            for(int j=0;j<3;j++) {
                auto d=p[j]-p[(j+1)%3];
                longest2=std::max(longest2,d.dot(d));
            }
            if(longest2>20*cross(p)) {
                if(longest2>64) ++needles;
                else ++shortThin;
            }
        }
        std::cout<<i<<','<<count<<','<<empty<<','<<under<<','<<colored<<','<<needles<<','<<shortThin<<'\n';
        delete com;
    }
}
