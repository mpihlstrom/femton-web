// Optional measurement only. Follow logical destinations across Consec merges,
// even if the surviving allocation originally belonged to the moving node.
namespace splitAudit {
struct Pair {
    Node *p, *q;
    int birth, id;
};
std::vector<Pair> live;
std::ofstream out, details;
const char *phase = "budget";
int index = 0, frame = 0;

void observe(const char *phase) {
    if (!out.is_open()) return;
    for (auto &a : live) {
        out << a.id << ',' << a.birth << ',' << frame << ',' << phase;
        for (auto n : {a.p, a.q}) {
            if (n) out << ',' << pos(n).x << ',' << H-pos(n).y;
            else out << ",,";
        }
        out << ',';
        if (a.p && a.q) out << length(pos(a.p)-pos(a.q));
        out << '\n';
    }
    live.erase(std::remove_if(live.begin(),live.end(),[](auto &a){return !a.p || !a.q;}),live.end());
}
void measure() {
    for (auto &a : live) {
        if (!a.p || !a.q) continue;
        auto p = pos(a.p), q = pos(a.q);
        bool adjacent = false, needle = false;
        for (auto e : *a.p) {
            if (e->nxt->n != a.q) continue;
            adjacent = true;
            for (auto h : {e,e->j}) {
                auto r = pos(h->prv->n);
                double l = std::max({length(p-q), length(p-r), length(q-r)});
                if (l > 8 && l*l > 20*std::abs((p-r)^(q-r))) needle = true;
            }
        }
        details << frame << ',' << a.id << ',' << a.birth << ',' << p.x << ',' << H-p.y
                << ',' << q.x << ',' << H-q.y << ',' << adjacent;
        for (auto n : {a.p,a.q}) {
            int color = 0, motion = 0;
            for (auto h : *n) {
                color += h->line();
                motion += length(h->motion-h->sprv()->motion) > .75;
            }
            details << ',' << std::max(1,color) << ',' << std::max(1,motion);
        }
        details << ',' << needle << ",,\n";
    }
}
void merge(Node *src, Node *dst) {
    for (auto &a : live) {
        if (details.is_open() && a.p && a.q && (src==a.p || src==a.q)) {
            const char *why = (dst==a.p || dst==a.q) ? "joined" : src==a.p ? "P" : "Q";
            details << frame << ',' << a.id << ',' << a.birth << ",,,,,,,,,,," << why << ',' << phase << '\n';
        }
        for (auto n : {&a.p, &a.q}) {
            if (*n==src) *n=nullptr;
            else if (*n==dst && dst->invalid()) *n=src;
        }
    }
}
}
