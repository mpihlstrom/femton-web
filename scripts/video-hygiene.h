// Fixed-budget counterpart of the free automaton's short-edge pass.
// Require a planar fan after collapse, without a colour or motion veto.
namespace hygiene {
bool safe(Edge *e) {
    auto dst = e->nxt->n;
    if (dst->type_() != Node::Floating)
        return false;
    for (auto h : *e->n) {
        auto v = h->nxt->n;
        if (v != e->prv->n && v != e->j->prv->n)
            for (auto j : *dst)
                if (j->nxt->n == v)
                    return false;
        if (v != dst && h->prv->n != dst && Vec2i::area(dst->cp, v->cp, h->prv->n->cp) <= 0)
            return false;
    }
    return true;
}

int sweep(int frame, std::ostream &births) {
    std::vector<Node *> order;
    for (auto n : com->ns)
        if (n->type_() == Node::Floating)
            order.push_back(n);
    int count = 0;
    // Consec handles flips during contact. A merge can expose another
    // short edge at a vertex already visited, so repeat to a fixed point.
    int previous;
    do {
      previous = count;
      for (auto n : order) {
        if (n->invalid()) continue;
        Edge *cut = nullptr;
        double best = .35;
        for (auto e : *n) {
            double len = length(tear::ray(e));
            if (len <= best && (populationStudy ? e->nxt->n->type_() != Node::Padding : safe(e))) {
                best = len;
                cut = e;
            }
        }
        if (!cut) continue;
        auto dst = cut->nxt->n;
        collapseNode(cut);
        if (!n->invalid() && !dst->invalid()) throw std::runtime_error("missing contact");
        ++count;
      }
    } while (populationStudy && count != previous);
    if (!count) return 0;
    com->waste();
    if (freeNodes) { target -= count; return count; }
    com->color_to_line();
    // Reinvest freed nodes by interpolation. Prefer long contours; if there
    // are too few, use long interior support edges to restore the budget.
    int remaining = count;
    while (remaining) {
        std::vector<std::pair<double,Edge *>> ranked;
        for (auto t : com->ts)
            for (auto e : *t) {
                if (!e->first_half() || jpadding(e)) continue;
                double len = length(tear::ray(e));
                if (len <= 8.) continue;
                ranked.emplace_back(len + (e->quasi_line() ? W + H : 0), e);
            }
        std::stable_sort(ranked.begin(), ranked.end(), [](auto a, auto b){return a.first>b.first;});
        std::unordered_set<Tri *> used;
        int before = remaining;
        for (auto [rank,e] : ranked) {
            if (used.count(e->t) || used.count(e->j->t)) continue;
            auto t = e->t, u = e->j->t;
            Vec2 mid = (pos(e->n)+pos(e->nxt->n))*.5;
            if (length(mid-pos(e->prv->n)) <= .36 || length(mid-pos(e->j->prv->n)) <= .36) continue;
            auto fresh = com->split_edge(e, .5, int64_t(.02*unit*unit));
            if (!fresh) continue;
            used.insert(t);
            used.insert(u);
            newborn.insert(fresh);
            auto p = pos(fresh);
            births << frame << ',' << p.x << ',' << H-p.y << ',' << p.x << ',' << H-p.y
                   << ",,,,0,hygiene,,,,,,\n";
            if (!--remaining) break;
        }
        if (remaining == before) throw std::runtime_error("cannot restore hygiene budget");
    }
    pairs += count;
    return count;
}
} // namespace hygiene
