// Free population. No frame can recursively split its own new faces.
namespace growth {
const bool studio = std::getenv("VIDEO_STUDIO_FREE") != nullptr;
const std::string policy = studio && std::getenv("VIDEO_GROWTH") ? std::getenv("VIDEO_GROWTH") : "auto";
double setting(const char *key,double fallback) {
    auto raw=std::getenv(key);
    if(!studio || !raw) return fallback;
    double v=std::stod(raw);
    if(!std::isfinite(v) || v<0) throw std::runtime_error(key);
    return v;
}
const double lengthLimit=setting("VIDEO_REFRACT_LENGTH",8);
const double jump=setting("VIDEO_REFRACT_JUMP",.75);
const double colorJump=setting("VIDEO_REFRACT_COLOR",-1);
const double colorLoss=setting("VIDEO_LOSS_RGB",12);
const double motionLoss=setting("VIDEO_LOSS_MOTION",.2);
struct Limits { int tears, edges, faces; };
Limits limits(int budget) {
    constexpr int all=std::numeric_limits<int>::max();
    if(policy=="auto") return {(budget+1)/2,(budget+3)/4,0};
    if(policy=="unlimited") return {all,all,all};
    if(policy!="custom") throw std::runtime_error("unknown growth policy");
    auto cap=[](const char *name){
        double v=setting(name,0);
        if(v>2147483647 || v!=std::floor(v)) throw std::runtime_error(name);
        return int(v);
    };
    return {cap("VIDEO_MAX_TEARS"),cap("VIDEO_MAX_EDGES"),cap("VIDEO_MAX_FACES")};
}
}
