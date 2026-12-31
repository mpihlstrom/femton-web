// Isolated experiment in video-free. No measurements or prescribed
// propagation path after seeding. Positive y is up in simulation space.
namespace crack {
int run(int steps) {
    double speed, drift, threshold, dt;
    int cells, seed, equilibrium, upkeep;
    if (!(std::ifstream("case.txt") >> cells >> speed >> drift >> seed >> equilibrium >> upkeep >>
          threshold >> dt))
        throw std::runtime_error("missing experiment settings");
    int substeps = 1, repeat = 0;
    std::ifstream("substeps.txt") >> substeps >> repeat;
    double maxLength = 2.; // Legacy runs use 2 px. The I study supplies 8.
    int flat = 0;
    std::ifstream("scale.txt") >> maxLength >> flat;
    int tee=0, color=0;
    std::ifstream("colors.txt") >> tee >> color;
    const auto rule = color==4 ? tear::ColorRule::Flow : color==3 ? tear::ColorRule::Continue :
                      color==2 ? tear::ColorRule::MeanI : tear::ColorRule::Sector;
    std::vector<uint8_t> blank(cells * cells * 4, 255);
    com = image_mesh::build_khalimsky_pixel_mesh(blank.data(), cells, cells, image_mesh::PixelQuads, W, H);
    unit = 2. * com->canvas().x / W;
    Node *center = nullptr;
    for (auto n : com->ns)
        if (n->cp.x == 0 && n->cp.y == 0)
            center = n;
    if (!center)
        throw std::runtime_error("missing central vertex");
    for (auto t : com->ts) {
        int side = (t->a.n->cp.x + t->b.n->cp.x + t->c.n->cp.x) < 0 ? -1 : 1;
        bool roof = tee && (t->a.n->cp.y + t->b.n->cp.y + t->c.n->cp.y)>0;
        for (auto e : *t) {
            Vec2 v = pos(e->n);
            double shade = .84 + .12 * std::cos(v.x * .12) * std::cos(v.y * .12);
            e->c = side < 0 ? Col(.9 * shade, .49 * shade, .27 * shade)
                            : Col(.19 * shade, .61 * shade, .65 * shade);
            if (roof) e->c=Col(.98,.85,.39);
            if (flat) e->c = Col(.42, .62, .55);
            // Taper far from the interface to avoid crushing the outer columns.
            double taper = std::min(1., (W * .5 - std::abs(v.x - W * .5)) / (W * .25));
            e->motion = Vec2((drift + (roof?0:side * speed)) * taper, 0);
        }
    }
    std::ofstream events("events.csv");
    events << "step,x,y,score,vx,vy,seed,touches,gapAngle,substep,low_vx,high_vx,color_lines\n";
    std::cout << "step,nodes,crossings,limited,travel,requested,splits,merges,kddt\n";
    save(0);
    for (int i = 1; i <= steps; i++) {
        crossings = blocked = splits = merges = diagonals = 0;
        travel = proposed = 0;
        for (int sub = 0; sub < substeps; ++sub) {
            if (!sub || repeat) {
                std::vector<tear::Proposal> proposals;
                if (i == 1 && sub == 0) {
                    if (seed)
                        proposals.push_back({center, {1, 0}, 0, {drift, 0}, {2*speed,0}});
                } else
                    proposals = tear::candidates();
                std::unordered_set<Node *> blockedNodes;
                for (auto &p : proposals) {
                    if ((i > 1 || sub) && p.score < threshold)
                        continue;
                    if (blockedNodes.count(p.node))
                        continue;
                    // Passive probe: is a face at the equilibrium speed already
                    // incident at this site? Never used to accept a proposal.
                    double gapAngle = 0;
                    for (auto e : *p.node) {
                        auto atRest = [&](Edge *h) { return length(h->motion - Vec2(drift, 0)) < 1e-8; };
                        if (atRest(e) && atRest(e->nxt) && atRest(e->prv))
                            gapAngle += tear::width(e);
                    }
                    int lines = 0;
                    for (auto e : *p.node) lines += e->line();
                    double half = std::abs(p.relative.x)*.5;
                    auto q = tear::apply(p, color!=0, .42, equilibrium, rule);
                    if (!q)
                        continue;
                    ++splits;
                    auto v = pos(p.node);
                    events << i << ',' << v.x << ',' << H - v.y << ',' << p.score << ',' << p.equilibrium.x
                           << ',' << p.equilibrium.y << ',' << (i == 1 && !sub) << ',' << (gapAngle>0) << ',' << gapAngle << ',' << sub << ',' << p.equilibrium.x-half << ',' << p.equilibrium.x+half << ',' << lines << '\n';
                    for (auto n : {p.node, q})
                        for (auto h : *n)
                            blockedNodes.insert(h->nxt->n);
                }
            }
            advance(false, dt / substeps);
        }
        if (upkeep & 1)
            hygiene(false, false);
        if (upkeep & 2)
            kddt();
        if (upkeep & 4)
            refract(maxLength);
        save(i);
    }
    delete com;
    return 0;
}
} // namespace crack
