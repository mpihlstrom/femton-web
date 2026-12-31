// Planar, angular sectors around one interior vertex. Use snxt (CCW)
// explicitly: the starting edge of a sector belongs to that sector.
namespace tear {
enum class Evidence { Motion, Joint, Interior, MeanOnly };
struct Sector {
    Vec3 color{0,0,0};
    double angle = 0;
    Vec2 velocity{0, 0}, radial{0, 0};
};
struct Cut {
    Edge *edge = nullptr;
    bool outgoing = false;
    double influence = 0;
};
struct Proposal {
    Node *node;
    Vec2 direction{0, 0};
    double score = 0;
    Vec2 equilibrium{0,0};
    Vec2 relative{0,0}; // winning sector difference, for the synthetic study
};
double angle(Vec2 a, Vec2 b) { return std::atan2(std::abs(a ^ b), a & b); }
Vec2 ray(Edge *e) { return pos(e->nxt->n) - pos(e->n); }
double width(Edge *e) { return angle(ray(e), ray(e->snxt())); }
Proposal propose(Node *n, Evidence rule = Evidence::Motion) {
    Proposal best{n};
    auto observation = [rule](Edge *e) {
        if (rule == Evidence::Interior || rule == Evidence::MeanOnly)
            return (e->motion + e->nxt->motion + e->prv->motion) / 3.;
        return e->motion;
    };
    bool joint = rule == Evidence::Joint || rule == Evidence::Interior;
    auto boundary = [&](Edge *h) {
        return (joint && h->line()) || length(observation(h) - observation(h->sprv())) > .75;
    };
    Edge *start = nullptr;
    for (auto e : *n)
        if (boundary(e)) {
            start = e;
            break;
        }
    if (!start)
        return best;
    std::vector<Sector> sectors;
    auto h = start;
    do {
        if (boundary(h))
            sectors.emplace_back();
        auto &s = sectors.back();
        Vec2 a = ray(h), b = ray(h->snxt());
        double w = angle(a, b);
        s.angle += w;
        s.velocity += observation(h) * w;
        if (joint) s.color += Vec3(h->c.r,h->c.g,h->c.b)*w;
        // Exact integral of (cos theta, sin theta) over this corner.
        Vec2 r = b / length(b) - a / length(a);
        s.radial += Vec2(r.y, -r.x);
        h = h->snxt();
    } while (h != start);
    for (auto &s : sectors) {
        if (joint) s.color /= s.angle;
        s.velocity /= s.angle;
        s.radial /= s.angle;
    }
    for (size_t i = 0; i < sectors.size(); ++i)
        for (size_t j = 0; j < i; ++j) {
            auto &a = sectors[i], &b = sectors[j];
            Vec2 v = b.velocity - a.velocity;
            double speed = length(v);
            // Color can at most double the evidence. No motion, no opening.
            double gain = 1.;
            if (joint) {
                double dc = Col(a.color).dist(Col(b.color));
                gain += dc / (dc + std::max(1.e-6, com->color_dist_th));
            }
            if (speed * gain <= .75)
                continue;
            Vec2 d = v / speed;
            double x = d & b.radial, y = d & a.radial;
            if (x <= 0 || y >= 0)
                continue;
            double opening = speed * (x - y) * .5 * gain;
            if (opening < .4)
                continue;
            double score = opening * opening * a.angle * b.angle / (a.angle + b.angle);
            if (score > best.score)
                best = {n, d, score, (a.velocity+b.velocity)*.5, v};
        }
    return best;
}
// Pick each end independently. A positive projection is necessary for
// the bridge triangle to have the right orientation. Keep colour influence
// tied to the ideal ray, even when the nearest sector edge is farther away.
bool motionBoundary(Edge *e) {
    return length(e->motion - e->sprv()->motion) > .75;
}
Cut cut(Node *n, Vec2 r, bool sectorEdges = true) {
    for (auto h : *n) {
        Vec2 a = ray(h), b = ray(h->snxt());
        if ((a ^ r) < 0 || (r ^ b) < 0)
            continue;
        double l = angle(a, r), u = angle(r, b);
        Cut out = l <= u ? Cut{h, true} : Cut{h->snxt(), false};
        if (sectorEdges) {
            Edge *chosen = nullptr;
            double best = M_PI;
            for (auto k : *n) {
                if (!k->line() && !motionBoundary(k)) continue;
                Vec2 dir = ray(k);
                if ((dir & r) <= 0.) continue;
                double diff = angle(dir,r);
                if (diff < best || (diff == best && k == out.edge)) {
                    chosen = k;
                    best = diff;
                }
            }
            if (!chosen) return {};
            if (chosen != out.edge)
                out = {chosen, (ray(chosen) ^ r) > 0.};
        }
        Edge *e = h;
        while (!e->line()) {
            e = e->sprv();
            if (e == h)
                return out; // No distinguished colour bisector.
            l += width(e);
        }
        for (e = h->snxt(); !e->line(); e = e->snxt())
            u += width(e);
        out.influence = 4 * l * u / ((l + u) * (l + u));
        return out;
    }
    return {};
}
enum class ColorRule { Sector, MeanI, Continue, Flow };
Node *apply(const Proposal &p, bool mix, double gap = .42, bool equilibrium = false,
            ColorRule colorRule = ColorRule::Sector, bool sectorEdges = true) {
    Vec2 normal(p.direction.y, -p.direction.x);
    Cut a = cut(p.node, normal, sectorEdges), b = cut(p.node, normal * (-1.), sectorEdges);
    if (!a.edge || !b.edge)
        return nullptr;
    // Read both traces before rewiring. The two cuts may inherit the
    // same side on a tie, so their direct colours are not a reliable pair.
    bool meanI = false;
    Col center, farA, farB;
    if (mix && colorRule != ColorRule::Sector && a.edge->line() && b.edge->line()) {
        int lines = 0;
        for (auto e : *p.node) lines += e->line();
        meanI = lines == 2 && a.edge != b.edge;
        if (meanI) {
            auto mean = [](const Col &x, const Col &y) { return (x + y) * .5; };
            center = mean(mean(a.edge->c, a.edge->sprv()->c), mean(b.edge->c, b.edge->sprv()->c));
            farA = mean(a.edge->nxt->c, a.edge->j->c);
            farB = mean(b.edge->nxt->c, b.edge->j->c);
        }
    }
    // Where a third sector is already moving with the opening, carry
    // its local colour into the new faces. Use only incident corners.
    Vec3 carried(0.);
    double weight = 0;
    if (mix && colorRule == ColorRule::Flow) {
        for (auto h : *p.node) {
            double distance = length(h->motion - p.equilibrium);
            if (distance >= .375) continue;
            double w = width(h) * (1. - distance/.375);
            carried += Vec3(h->c.r,h->c.g,h->c.b)*w;
            weight += w;
        }
    }
    for (; gap >= .025; gap *= .5) {
        Vec2i dest = grid(pos(p.node) + p.direction * gap);
        auto q = com->split_node(a.edge, b.edge, dest, a.outgoing, b.outgoing);
        if (!q)
            continue;
        if (equilibrium)
            for (auto face : {a.edge->j->t, b.edge->j->t})
                for (auto h : *face)
                    h->motion = p.equilibrium;
        if (mix) {
            auto x = a.edge->j->t, y = b.edge->j->t;
            auto cx = x->b.c, cy = y->b.c;
            x->b.c = x->c.c = Col::lerp(cx, cy, b.influence * (1 - a.influence));
            y->b.c = y->c.c = Col::lerp(cy, cx, a.influence * (1 - b.influence));
            if (weight > 0) {
                Col c(carried / weight);
                for (auto face : {x,y}) {
                    face->b.c = face->c.c = c;
                    // Retain a matching old trace at the remote endpoint
                    // where one exists. Else extend the advancing tip.
                    auto h = face->a.j;
                    auto k = face->c.j;
                    if (length(h->motion-p.equilibrium) < .375) face->a.c = h->nxt->c;
                    else if (length(k->nxt->motion-p.equilibrium) < .375) face->a.c = k->c;
                    else face->a.c = c;
                }
            } else if (meanI) {
                x->b.c = x->c.c = y->b.c = y->c.c = center;
                x->a.c = farA;
                y->a.c = farB;
            } else if (colorRule == ColorRule::Continue || colorRule == ColorRule::Flow) {
                // A cut on a colour boundary has no unique far-side trace.
                // Extend the colour coming through the opposite sector.
                if (a.edge->line())
                    x->a.c = Col::lerp(x->a.c, cy, b.influence * (1 - a.influence));
                if (b.edge->line())
                    y->a.c = Col::lerp(y->a.c, cx, a.influence * (1 - b.influence));
            }
            x->sync_color();
            y->sync_color();
        }
        return q;
    }
    return nullptr;
}
std::vector<Proposal> candidates(Evidence rule = Evidence::Motion) {
    com->color_to_line();
    std::vector<Proposal> out;
    for (auto n : com->ns)
        if (n->type_() == Node::Floating) {
            auto p = propose(n, rule);
            if (p.score > 0)
                out.push_back(p);
        }
    std::stable_sort(out.begin(), out.end(), [](auto &a, auto &b) { return a.score > b.score; });
    return out;
}
} // namespace tear
