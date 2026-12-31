// Optional free-population pass after short-edge hygiene, before export.
// Re-evaluate the current star, since Consec can edit adjacent faces.
namespace decimation {
// Shared rules used to be selected on top of VIDEO_DECIMATE=jump.
// Keep explicit choices (including an empty archive control) reproducible.
std::string selectedMode() {
    if (const char *rule=std::getenv("VIDEO_RULE"); rule && *rule) return rule;
    if (const char *legacy=std::getenv("VIDEO_DECIMATE")) return legacy;
    if (contourBirths && nullspace::enabled && std::getenv("VIDEO_PURE") &&
        std::getenv("VIDEO_LAYER_SCORE") && !std::getenv("VIDEO_SKIP_HYGIENE"))
        return "observed";
    return "";
}
const std::string mode=selectedMode();
std::ofstream log;
const double jumpLimit=std::getenv("VIDEO_MERGE_SPEED") ? std::stod(std::getenv("VIDEO_MERGE_SPEED")) : .75;
const bool relaxedColor=std::getenv("VIDEO_RELAX_COLOR")!=nullptr;
struct ColorLimits {
    double line=com->color_dist_th, merge=com->merge_color_dist_th, cosine=com->merge_cos_thresh;
    ColorLimits() {
        if(relaxedColor) {
            com->color_dist_th=growth::setting("VIDEO_DECIMATE_COLOR",6);
            com->merge_color_dist_th=growth::setting("VIDEO_DECIMATE_MEAN",5);
            com->merge_cos_thresh=std::cos(growth::setting("VIDEO_DECIMATE_ANGLE",10)*std::acos(-1.)/180.);
        }
    }
    ~ColorLimits() {
        com->color_dist_th=line;
        com->merge_color_dist_th=merge;
        com->merge_cos_thresh=cosine;
    }
};
void init() {
    if (mode.empty()) return;
    if (mode!="off" && mode!="jump" && mode!="normal" && mode!="star" && mode!="paired" &&
        mode!="crease" && mode!="observed" && mode!="guarded")
        throw std::runtime_error("unknown decimation rule");
    if (!contourBirths || !velocity::points ||
        !nullspace::enabled || !std::getenv("VIDEO_LAYER_SCORE") || std::getenv("VIDEO_SKIP_HYGIENE"))
        throw std::runtime_error("decimation requires free contour population, E and nullspace");
    if (!(jumpLimit>0 && std::isfinite(jumpLimit))) throw std::runtime_error("invalid motion tolerance");
    log.open("decimation.csv");
    log<<"frame,short,color_ok,motion_veto,normal_veto,removed\n";
}

// Normals to the two graphs z=v_x and z=v_y. One frame converts
// velocity to height in source pixels, independent of fixed-point scale.
Vec3 normal(Edge *e, bool y) {
    auto point = [=](Edge *h) {
        Vec2 p=pos(h->n)-pos(e->n), v=h->motion-e->motion;
        return Vec3(p,y?v.y:v.x);
    };
    Vec3 a=point(e->nxt)^point(e->prv);
    return a/a.length();
}
bool smooth(Node *n) {
    // Match can_merge_star: average the two face normals per ray, then
    // compare each ray to the area-weighted average for the whole star.
    for (bool y:{false,true}) {
        Vec3 sum(0.);
        std::vector<Vec3> rays;
        for (auto e:*n) {
            Edge *p=e->sprv();
            Vec3 v=normal(e,y)+normal(p,y);
            if (!(v.length()>1e-12)) return false;
            v=v/v.length();
            rays.push_back(v);
            sum+=v*(double(e->t->area())+double(p->t->area()));
        }
        if (!(sum.length()>1e-12)) return false;
        Vec3 avg=sum/sum.length();
        for (auto v:rays) if (v.dot(avg)<com->merge_cos_thresh) return false;
    }
    return true;
}

bool continuous(Node *n) {
    for(auto e:*n) {
        Vec2 a=e->motion-e->j->nxt->motion, b=e->nxt->motion-e->j->motion;
        if (a.dot()>jumpLimit*jumpLimit || a.dot()+(a&b)+b.dot()>3*jumpLimit*jumpLimit) return false;
    }
    return true;
}

int sweep(int frame,int shortCount,std::ostream &births) {
    if (mode=="off") {
        log<<frame<<','<<shortCount<<",0,0,0,0\n";
        return shortCount;
    }
    int colorOK=0, motionVeto=0, normalVeto=0, removed=0;
    splitAudit::phase="decimate";
    ColorLimits limits;
    if(frame==1) std::cerr<<"decimation "<<mode<<" thresholds "<<com->color_dist_th<<" "<<com->merge_color_dist_th<<" "<<com->merge_cos_thresh<<" "<<jumpLimit<<"\n";
    using namespace attributeRule;
    const auto &rule=mode;
    const bool observe=rule=="observed" || rule=="guarded";
    const bool legacy=rule=="jump" || rule=="normal";
    if (!legacy) {
        // Synchronize both fields before testing. Thereafter Consec carries
        // their attributes through changes to the star.
        for(auto t:com->ts) velocity::assign(&t->a,velocity::fit(current(&t->a)));
    }
    for (auto n:com->ns) {
        if (n->invalid() || n->type_()!=Node::Floating) continue;
        if(legacy && !com->can_merge_star(n)) continue;
        if(rule=="star" && !centered<Color>(n,com->merge_color_dist_th)) continue;
        if((rule=="paired" || rule=="crease") && !jumps<Color>(n,com->color_dist_th)) continue;
        Edge *nearest=nullptr;
        double best=unbounded;
        for(auto e:*n) {
            if (legacy && com->quasi_line(e)) { nearest=nullptr; break; }
            if (e->nxt->n->type_()==Node::Padding) continue;
            double distance=tear::ray(e).dot();
            if (distance<best) { best=distance; nearest=e; }
        }
        if (!nearest) continue;
        Patch trial;
        if(observe) {
            auto verdict=mergeTrial::evaluate(nearest,trial);
            if(verdict==mergeTrial::KeepColor) continue;
            ++colorOK;
            if(verdict==mergeTrial::KeepMotion) { ++motionVeto; continue; }
        } else ++colorOK;
        // The last gradient/diagonal pass may have changed the geometry.
        if(legacy) {
            for(auto e:*n) velocity::assign(e,velocity::fit(current(e)));
            if (!continuous(n)) { ++motionVeto; continue; }
            if (decimation::mode=="normal" && !decimation::smooth(n)) { ++normalVeto; continue; }
        } else {
            if (!observe && !(rule=="star" ? centered<Motion>(n,jumpLimit) : jumps<Motion>(n,jumpLimit))) {
                ++motionVeto; continue;
            }
            if (rule!="paired" && rule!="observed" && (!attributeRule::smooth<Color>(n) || !attributeRule::smooth<Motion>(n))) {
                ++normalVeto; continue;
            }
        }
        auto dst=nearest->nxt->n;
        collapseNode(nearest);
        if(observe) mergeTrial::apply(trial);
        if (!n->invalid() && !dst->invalid()) throw std::runtime_error("missing decimation contact");
        ++removed;
    }
    splitAudit::phase="hygiene";
    if (removed) {
        com->waste();
        target-=removed;
        shortCount+=hygiene::sweep(frame,births);
    }
    log<<frame<<','<<shortCount<<','<<colorOK<<','<<motionVeto<<','<<normalVeto<<','<<removed<<'\n';
    if(observe && !shortCount && !removed) colors(0);
    return shortCount+removed;
}
}
