// Included inside video-track's anonymous namespace. The field is sampled
// on the source frame, before advection or any image-driven correction.
namespace temporal {
int remaining=0;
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
    auto limits=growth::limits(budget);
    const bool adaptive=growth::policy=="auto";
    const bool grow = expansion || freeNodes;
    std::vector<Site> sites;
    if (!contourBirths) for (auto t : com->ts) {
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
    if (nodeSplit && limits.tears) proposals = tear::candidates();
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
    const char *layers = std::getenv("VIDEO_LAYER_SCORE");
    const double threshold = layers ? std::stod(layers) : 0.;
    const bool study = std::getenv("VIDEO_ELK_BRANCH");
    const bool branch = study && splitAudit::frame > 230;
    const bool sectorEdges = (!study || branch) && !std::getenv("VIDEO_LEGACY_CUT");
    for (auto proposal:proposals) {
        if (proposal.score < threshold) continue;
        if (int(result.size()) >= limits.tears) break;
        auto p=proposal.node;
        if (blocked.count(p) || p->invalid() || !activity::star(p)) continue;
        if (branch && splitAudit::frame <= 248 && std::getenv("VIDEO_ELK_SUPPRESS")) {
            Vec2 v = pos(p);
            if (v.x >= 140 && v.x < 190 && H-v.y >= 230 && H-v.y < 300) continue;
        }
        auto protect=freeNodes ? std::unordered_set<Node *>{} : blocked;
        protect.insert(p);
        for (auto h:*p) protect.insert(h->nxt->n);
        Edge *remove=grow ? nullptr : cheapStar(&protect);
        if (!grow && !remove) break;
        Patch old,merged;
        double cost=0;
        if (remove) {
            collapseTrial(remove,old,merged,true);
            cost=trialScore(old,merged,0).pay;
        }
        auto fresh = layers ? tear::apply(proposal,true,.42,true,tear::ColorRule::Flow,sectorEdges)
                            : tear::apply(proposal,nodeSplit==2,.42,false,tear::ColorRule::Sector,sectorEdges);
        if (!fresh) continue;
        if (splitAudit::out.is_open())
            splitAudit::live.push_back({p, fresh, splitAudit::frame, ++splitAudit::index});
        torn.insert(p);
        torn.insert(fresh);
        newborn.insert(fresh);
        if (freeNodes) blocked.insert(protect.begin(),protect.end());
        else blocked=std::move(protect);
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
    // Reserve up to a quarter of the early budget for long contour edges.
    // Existing sites remain safe because touched faces are blocked below.
    if (layers && limits.edges && edgeStudy!="off") {
        struct Candidate { double score; Edge *edge; bool color; double length, jump; };
        std::vector<Candidate> edges;
        for (auto t : com->ts) {
            if (t->invalid()) continue;
            for (auto e : *t) {
                if (!e->first_half() || jpadding(e)) continue;
                double len = length(tear::ray(e));
                if (len <= growth::lengthLimit) continue;
                Vec2 a=e->motion-e->j->nxt->motion, b=e->nxt->motion-e->j->motion;
                double jump=std::sqrt((a.dot()+(a&b)+b.dot())/3.);
                bool color = growth::colorJump < 0 ? e->quasi_line() : edge_color_dist(e) > growth::colorJump;
                bool motion = jump > growth::jump;
                if (edgeStudy=="color" ? color : edgeStudy=="motion" ? motion : color || motion)
                    edges.push_back({edgeStudy=="color" ? len : len*(.35+std::min(jump,4.)),e,color,len,jump});
            }
        }
        std::stable_sort(edges.begin(),edges.end(),[](auto a,auto b){return a.score>b.score;});
        int slots=limits.edges;
        for (auto [rank,e,color,len,jump]:edges) {
            if ((adaptive && int(result.size())>=budget) || (slots<=0 && edgeStudy!="extra")) break;
            if (slots<=0 && jump<=growth::jump) continue;
            if (e->t->invalid() || e->j->t->invalid()) continue;
            Node *a=e->n, *b=e->nxt->n, *c=e->prv->n, *d=e->j->prv->n;
            if (blocked.count(a)||blocked.count(b)||blocked.count(c)||blocked.count(d)) continue;
            auto protect=freeNodes ? std::unordered_set<Node *>{} : blocked;
            protect.insert({a,b,c,d});
            auto remove=freeNodes ? nullptr : cheapStar(&protect);
            if (!freeNodes && !remove) break;
            Patch old,merged;
            double cost=0;
            if (remove) {
                collapseTrial(remove,old,merged,true);
                cost=trialScore(old,merged,0).pay;
            }
            auto fresh=com->split_edge(e,.5);
            if (!fresh) continue;
            if (edgeAudit.is_open())
                edgeAudit << auditFrame << ',' << pos(fresh).x << ',' << H-pos(fresh).y
                          << ',' << color << ',' << (jump>growth::jump) << ',' << (slots<=0)
                          << ',' << len << ',' << jump << '\n';
            --slots;
            newborn.insert(fresh);
            torn.insert(fresh);
            if (freeNodes) blocked.insert(protect.begin(),protect.end());
            else blocked=std::move(protect);
            blocked.insert(fresh);
            if (remove) {
                for (auto h:*remove->n) blocked.insert(h->nxt->n);
                blocked.insert(remove->n);
                collapseNode(remove);
                for (auto &f:merged) f.commit();
                ++pairs;
                transferCost+=cost;
            }
            result.push_back({fresh,a,b,pos(fresh),{},0,0,cost});
        }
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
        Edge *remove = grow ? nullptr : cheapStar(&protect);
        if (!grow && !remove)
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
    remaining=adaptive ? budget-int(result.size()) : limits.faces;
    return result;
}
} // namespace temporal
