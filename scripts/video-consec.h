// A proposed point-model step is evaluated on the actual Consec result.
// Record only the moving star and quads reached as the motion proceeds.
namespace kinetic {
struct Journal {
    struct Side {
        Edge *e;
        Node *node;
        Edge *twin;
        double weight;
        Col color;
        Vec2 motion;
        int8_t sx, sy;
        void restore() const {
            e->n = node;
            e->j = twin;
            e->w = weight;
            e->c = color;
            e->motion = motion;
            e->sx = sx;
            e->sy = sy;
        }
    };
    struct Entry {
        Node *node;
        Edge *edge;
        bool dirty;
    };
    struct FaceState {
        Tri *t;
        Tri::Type type;
        Col color;
    };
    Node *node;
    Vec2i cp, pp;
    std::vector<Side> sides;
    std::vector<Entry> entries;
    std::vector<FaceState> faces;
    Patch old;
    int flips = 0;
    bool accepted = false;
    static inline thread_local Journal *active = nullptr;

    void remember(Edge *e) {
        for (auto &s : faces)
            if (s.t == e->t) return;
        faces.push_back({e->t,e->t->type,e->t->color});
        old.push_back(current(e));
    }
    static void record(Edge *e) {
        auto &j = *active;
        ++j.flips;
        for (auto side : {e,e->j}) {
            j.remember(side);
            for (auto h : *side->t) {
                j.entries.push_back({h->n,h->n->entry(),h->n->contours_dirty});
                for (auto k : {h,h->j})
                    j.sides.push_back({k,k->n,k->j,k->w,k->c,k->motion,k->sx,k->sy});
            }
        }
    }
    explicit Journal(Node *n) : node(n), cp(n->cp), pp(n->pp) {
        for (auto e : *n) remember(e);
        active = this;
        Core::beforeKineticFlip = record;
    }
    ~Journal() {
        Core::beforeKineticFlip = nullptr;
        active = nullptr;
        if (accepted) return;
        node->cp = cp;
        node->pp = pp;
        for (auto it=sides.rbegin(); it!=sides.rend(); ++it) it->restore();
        for (auto it=entries.rbegin(); it!=entries.rend(); ++it) {
            it->node->setentry(it->edge);
            it->node->contours_dirty = it->dirty;
        }
        for (auto &s : faces) {
            s.t->type = s.type;
            s.t->color = s.color;
        }
    }
};

bool optimize(Node *n, Vec2 d, int &flips, bool joint) {
    for (int attempt=0; attempt<2; ++attempt, d*=.4) {
        Vec2i dest = destination(n,grid(pos(n)+d));
        if (dest == n->cp) break;
        Journal j(n);
        if (com->move_consec(*n,dest)==Core::EqPos)
            throw std::runtime_error("unexpected contact during trial");
        Patch trial;
        for (auto &s : j.faces) {
            if (s.t->area()<=0) throw std::runtime_error("invalid trial");
            trial.push_back(current(&s.t->a));
        }
        auto score = trialScore(j.old,trial,1);
        double change = score.delta + .08*score.pay + (joint ? velocity::change(j.old,trial) : 0.);
        if (!(change < -1e-5)) continue;
        commit(j.old,trial);
        j.accepted = true;
        updatePosition(j.cp,dest);
        flips += j.flips;
        if (j.flips>1) ++chains;
        return true;
    }
    return false;
}
}
