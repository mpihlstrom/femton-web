// Planar, interior-to-neighbour collapse. The ordinary movement journal
// records the moving fan and every flip. Contact also relinks the destination
// fan, retires two faces and can exchange the surviving node allocation.
namespace mergeTrial {
struct Contact {
    Node *a,*b;
    Node::Type ta,tb;
    Col ca,cb;
    std::vector<std::pair<Tri*,Tri::Status>> status;
    kinetic::Journal change;
    explicit Contact(Edge *e) : a(e->n),b(e->nxt->n),ta(a->type),tb(b->type),
        ca(a->color),cb(b->color),change(a) {
        for(auto n:{a,b}) for(auto h:*n) {
            status.emplace_back(h->t,h->t->status);
            for(auto k:*h->t) {
                change.entries.push_back({k->n,k->n->entry(),k->n->contours_dirty});
                for(auto s:{k,k->j}) if(s)
                    change.sides.push_back({s,s->n,s->j,s->w,s->c,s->motion,s->sx,s->sy});
            }
        }
        if(com->move_consec(*a,b->cp)!=Core::EqPos || a->invalid()==b->invalid())
            throw std::runtime_error("expected a single contact");
    }
    ~Contact() {
        a->type=ta; b->type=tb;
        a->color=ca; b->color=cb;
        a->status=b->status=Node::Live;
        for(auto [t,s]:status) t->status=s;
        // change unwinds the remaining edits after this destructor body.
    }
};
struct Loss {
    double color=0, motion=0;
    std::vector<int> samples;
    void fitFace(Face &f) {
        // Independent, identical starting convention on both sides. E gives
        // each sample one owner. Only use the global residual as scratch.
        auto surface=fit(f.p);
        std::copy_n(surface.c,3,f.color.begin());
        for(auto &r:f.rows) {
            samples.push_back(r.id);
            for(int k=0;k<3;k++) residual[r.id][k]=-image[r.id][k];
        }
        f.apply(1);
        f.optimize();
        for(auto &r:f.rows) color+=metric::norm2(residual[r.id]);
        motion+=velocity::fit(f).error;
    }
};
enum Verdict { KeepColor, KeepMotion, Remove };
Verdict evaluate(Edge *e,Patch &trial) {
    Contact contact(e);
    Loss before,after;
    for(auto &f:contact.change.old) before.fitFace(f);
    for(auto &state:contact.change.faces) {
        if(state.t->invalid()) continue;
        trial.push_back(current(&state.t->a));
        after.fitFace(trial.back());
    }
    for(auto ids:{&before.samples,&after.samples}) std::sort(ids->begin(),ids->end());
    if(before.samples!=after.samples) throw std::runtime_error("different sample support");
    // Total permitted increase, expressed as one pixel's worth of error.
    if((after.color-before.color)*255*255 > 3*growth::colorLoss*growth::colorLoss) return KeepColor;
    if(after.motion-before.motion > growth::motionLoss*growth::motionLoss) return KeepMotion;
    return Remove;
}
void apply(Patch &trial) {
    for(auto &f:trial) {
        if(f.edge->t->invalid() || f.p[0]!=pos(f.edge->n) ||
           f.p[1]!=pos(f.edge->nxt->n) || f.p[2]!=pos(f.edge->prv->n))
            throw std::runtime_error("collapse replay mismatch");
        nullspace::refine(f);
        f.commit();
        velocity::assign(f.edge,velocity::fit(f));
    }
}
}
