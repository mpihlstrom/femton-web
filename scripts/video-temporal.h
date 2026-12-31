// Included inside video-track's anonymous namespace. The field is sampled
// on the source frame, before advection or any image-driven correction.
namespace temporal {
struct Site {
    Tri *face;
    Vec3 weights;
    Vec2 p;
    double score;
};

// Flux through a 12 px square and deviatoric strain. A rigid translation
// or rotation scores zero. Tangential slip and compression still count.
double boundary(Vec2 p) {
    constexpr int r = 6;
    int x = int(p.x), y = int(p.y);
    if (x < r || x >= W - r || y < r || y >= H - r)
        return 0;
    auto v = [&](int i, int j) {
        return velocity::sourceVelocity((y + j) * W + x + i);
    };
    Vec2 dx(0, 0), dy(0, 0);
    for (int s : {-4, 0, 4}) {
        dx += v(r, s) - v(-r, s);
        dy += v(s, r) - v(s, -r);
    }
    double div = dx.x + dy.y;
    double shear = std::hypot(dx.x - dy.y, dx.y + dy.x);
    return (std::max(0., div) + .45 * shear + .2 * std::max(0., -div)) / (6 * r);
}

std::vector<Forecast> prepare(int expansion, int nodeSplit) {
    double distance = 0;
    for (auto n : com->ns)
        if (n->type_() == Node::Floating)
            distance += length(displacement(n));
    int budget = expansion ? expansion : std::clamp(2 + int(distance / 290), 2, 12) / 2;
    if (!expansion)
        budget *= velocity::density;
    std::vector<Site> sites;
    for (auto t : com->ts) {
        auto p = corners(t);
        if (cross(p) < 24 || !activity::triangle(t))
            continue;
        Site best{t, Vec3(1. / 3), {}, 0};
        // Include the centroid and search the interior of large faces.
        auto probe = [&](Vec3 w) {
            Vec2 q = p[0] * w.x + p[1] * w.y + p[2] * w.z;
            double radius = std::min({length(q - p[0]), length(q - p[1]), length(q - p[2])});
            if (radius < 4)
                return;
            double signal = boundary(q);
            if (signal < .045)
                return;
            double score = std::min(.28, signal) * std::min(24., radius) *
                           std::sqrt(std::min({w.x, w.y, w.z}));
            if (score > best.score)
                best = {t, w, q, score};
        };
        probe(Vec3(1. / 3));
        int k = cross(p) > 160 ? 9 : 5;
        for (int i = 1; i < k - 1; ++i)
            for (int j = 1; j < k - i; ++j)
                probe(Vec3(i, j, k - i - j) / double(k));
        if (best.score > 0)
            sites.push_back(best);
    }
    std::stable_sort(sites.begin(), sites.end(), [](auto &a, auto &b) { return a.score > b.score; });
    std::vector<Forecast> result;
    std::unordered_set<Node *> blocked;
    // Spend up to half of the same birth budget on separated sectors.
    // Remaining slots, including rejected proposals, go to triangle splits.
    std::vector<tear::Proposal> proposals;
    if (nodeSplit) proposals = tear::candidates();
    if (nodeSplit && std::getenv("VIDEO_TEAR_BORDER")) {
        // Use the same border attenuation as cornerVelocity. The score
        // is quadratic in the expected opening speed.
        for (auto &p : proposals) {
            Vec2 v = pos(p.node);
            double scale = std::clamp(std::min({v.x, v.y, W-v.x, H-v.y}) / 21., 0., 1.);
            p.score *= scale * scale;
        }
        std::stable_sort(proposals.begin(), proposals.end(),
                         [](auto &a, auto &b) { return a.score > b.score; });
    }
    // Diagnostic window only for the Yellelk replay. Do not relax the
    // opening test or change the split budget.
    if (nodeSplit && std::getenv("VIDEO_TEAR_WINDOW")) {
        std::stable_partition(proposals.begin(), proposals.end(), [](auto &proposal) {
            Vec2 v = pos(proposal.node);
            return v.x >= 150 && v.x < 240 && H-v.y >= 220 && H-v.y < 330;
        });
    }
    for (auto proposal:proposals) {
        if (int(result.size()) >= (budget+1)/2) break;
        auto p=proposal.node;
        if (blocked.count(p) || p->invalid() || !activity::star(p)) continue;
        auto protect=blocked;
        protect.insert(p);
        for (auto h:*p) protect.insert(h->nxt->n);
        Edge *remove=expansion ? nullptr : cheapStar(&protect);
        if (!expansion && !remove) break;
        Patch old,merged;
        double cost=0;
        if (remove) {
            collapseTrial(remove,old,merged,true);
            cost=trialScore(old,merged,0).pay;
        }
        auto fresh=tear::apply(proposal,nodeSplit==2);
        if (!fresh) continue;
        if (splitAudit::out.is_open())
            splitAudit::live.push_back({p, fresh, splitAudit::frame, ++splitAudit::index});
        torn.insert(p);
        torn.insert(fresh);
        newborn.insert(fresh);
        blocked=std::move(protect);
        blocked.insert(fresh);
        if (remove) {
            for (auto h:*remove->n) blocked.insert(h->nxt->n);
            blocked.insert(remove->n);
            collapseNode(remove);
            for (auto &f:merged) f.commit();
            ++pairs;
            transferCost+=cost;
        }
        result.push_back({fresh,nullptr,nullptr,pos(fresh),{},0,0,cost,true});
    }
    for (auto &s : sites) {
        if (int(result.size()) >= budget)
            break;
        auto t = s.face;
        if (t->invalid() || blocked.count(t->a.n) || blocked.count(t->b.n) || blocked.count(t->c.n))
            continue;
        auto protect = blocked;
        for (auto e : *t)
            protect.insert(e->n);
        Edge *remove = expansion ? nullptr : cheapStar(&protect);
        if (!expansion && !remove)
            break;
        Patch old, merged;
        double cost = 0;
        if (remove) {
            collapseTrial(remove, old, merged, true);
            cost = trialScore(old, merged, 0).pay;
        }
        auto fresh = com->split(*t, s.weights);
        if (!fresh)
            continue;
        newborn.insert(fresh);
        blocked = std::move(protect);
        blocked.insert(fresh);
        if (remove) {
            for (auto e : *remove->n)
                blocked.insert(e->nxt->n);
            blocked.insert(remove->n);
            collapseNode(remove);
            for (auto &f : merged)
                f.commit();
            ++pairs;
            transferCost += cost;
        }
        result.push_back({fresh, nullptr, nullptr, pos(fresh), {}, 0, 0, cost});
    }
    com->waste();
    return result;
}
} // namespace temporal
