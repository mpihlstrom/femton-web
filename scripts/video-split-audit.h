// Optional measurement only. Follow logical destinations across Consec merges,
// even if the surviving allocation originally belonged to the moving node.
namespace splitAudit {
struct Pair {
    Node *p, *q;
    int birth, id;
};
std::vector<Pair> live;
std::ofstream out;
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
void merge(Node *src, Node *dst) {
    for (auto &a : live)
        for (auto n : {&a.p, &a.q}) {
            if (*n==src) *n=nullptr;
            else if (*n==dst && dst->invalid()) *n=src;
        }
}
}
