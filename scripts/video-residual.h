// Target frame, after the first correction pass. The RGB residual and
// backward DIS samples now refer to the same pixel centres.
namespace interior {
const std::string mode = std::getenv("VIDEO_INTERIOR") ? std::getenv("VIDEO_INTERIOR") : "";
std::ofstream audit;
const double rgbLimit=growth::setting("VIDEO_INTERIOR_RGB",12.);
const double motionLimit=std::getenv("VIDEO_INTERIOR_SPEED") ?
    std::stod(std::getenv("VIDEO_INTERIOR_SPEED")) : .75;
void init() {
    if(mode.empty()) return;
    if((mode!="rgb" && mode!="flow" && mode!="both") || (decimation::mode.empty() || decimation::mode=="normal") ||
       velocity::direct::enabled || !velocity::active)
        throw std::runtime_error("interior study requires decimation, E and DIS");
    if (!(rgbLimit>0 && motionLimit>0 && std::isfinite(motionLimit))) throw std::runtime_error("invalid interior speed");
    audit.open("interior.csv");
    audit<<"frame,x,y,samples,rgb_rmse,motion_rms,rgb_score,motion_score\n";
}
struct Site {
    Tri *t;
    size_t count;
    double rgb,motion,cScore,vScore;
    double score() const { return std::max(cScore,vScore); }
};
Site evaluate(Tri *t) {
    auto f=current(&t->a);
    double n=f.rows.size();
    double color=0;
    for(auto &r:f.rows) color+=metric::norm2(residual[r.id]);
    // The affine velocity model has two scalar outputs. Its error is
    // summed squared vector distance, already minimized on this face.
    double speed=velocity::fit(f).error;
    double rgb=n ? 255*std::sqrt(color/(3*n)) : 0;
    double motion=n ? std::sqrt(speed/n) : 0;
    auto excess=[n](double x){return n*std::max(0.,x*x-1.);};
    return {t,f.rows.size(),rgb,motion,mode=="flow"?0.:excess(rgb/rgbLimit),
            mode=="rgb"?0.:excess(motion/motionLimit)};
}
void insert(int frame,int slots,std::ostream &births) {
    if(slots<=0) return;
    std::vector<Site> sites;
    for(auto t:com->ts) {
        auto s=evaluate(t);
        if(s.score()>0) sites.push_back(s);
    }
    std::stable_sort(sites.begin(),sites.end(),[](auto &a,auto &b){return a.score()>b.score();});
    for(auto &s:sites) {
        auto parent=current(&s.t->a);
        auto n=com->split(*s.t,Vec3(1./3));
        if(!n) continue;
        ++target;
        newborn.insert(n);
        parent.apply(-1);
        // The three children inherit the parent surface, then obtain
        // independent fits. Subsequent optimizer passes can move the node.
        for(auto h:*n) {
            auto f=current(h);
            f.apply(1);
            f.optimize();
            nullspace::refine(f);
            f.commit();
            velocity::assign(h,velocity::fit(f));
        }
        auto p=pos(n);
        audit<<frame<<','<<p.x<<','<<H-p.y<<','<<s.count<<','<<s.rgb<<','<<s.motion
             <<','<<s.cScore<<','<<s.vScore<<'\n';
        births<<frame<<','<<p.x<<','<<H-p.y<<",,,,,,0,interior,,,,,,\n";
        if(!--slots) break;
    }
}
}
