namespace kinetic {
const std::string mode = std::getenv("VIDEO_CONSEC") ? std::getenv("VIDEO_CONSEC") :
    (contourBirths && std::getenv("VIDEO_PURE") ? "open" : "");
const bool positiveDiagonals = mode=="open";
const bool full = mode=="full" || positiveDiagonals;
const bool direct = mode=="transport" || full;
int inactive = 0;
int chains = 0, contacts = 0, flips = 0;
void countFlip(Edge *) { ++flips; }
using Key = std::pair<int64_t,int64_t>;
std::set<Key> occupied;
void indexPositions() {
    occupied.clear();
    for (auto n : com->ns) occupied.emplace(n->cp.x,n->cp.y);
}
void updatePosition(Vec2i from, Vec2i to) {
    occupied.erase({from.x,from.y});
    occupied.emplace(to.x,to.y);
}
// A lattice collision would delete a tracked node in the middle of a
// proposal. Keep it separate by one grid unit and merge during hygiene.
Vec2i destination(Node *n, Vec2i q) {
    auto bounds = com->canvas();
    auto inside = [](int64_t x, int64_t half) { return std::max(-half+1,std::min(half-1,x)); };
    q = Vec2i(inside(q.x,bounds.x),inside(q.y,bounds.y));
    if (q==n->cp || !occupied.count({q.x,q.y})) return q;
    ++contacts;
    for (int r=1;;++r)
        for (int dx=-r;dx<=r;++dx)
            for (int dy=-r;dy<=r;++dy) {
                if (std::max(std::abs(dx),std::abs(dy))!=r) continue;
                Vec2i v(q.x+dx,q.y+dy);
                if (std::abs(v.x)<bounds.x && std::abs(v.y)<bounds.y &&
                    (v==n->cp || !occupied.count({v.x,v.y}))) return v;
            }
}
}
