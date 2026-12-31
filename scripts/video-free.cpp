// Autonomous continuation from a single .qua and its matching corner velocities.
// No frame reader, regression, DIS, optical flow or image target.
#include "complex/image_fit.h"
#include "state.h"
#include "video-params.h"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

namespace {
double length(Vec2 p) { return std::hypot(p.x, p.y); }
Vec2 pixel(Vec2i p) { return Vec2(p) / unit + Vec2(W * .5, H * .5); }
Vec2i grid(Vec2 p) { return ((p - Vec2(W * .5, H * .5)) * unit).round(); }
#include "video-split.h"
// Only the two newly created bridges inherit the angular mean of the
// pre-existing faces on their own side. Existing corner data stay intact.
void inheritSide(Node *p, Node *q) {
    for (auto n : {p,q}) {
        Vec2 sum(0,0);
        double total=0;
        Node *other = n==p ? q : p;
        for (auto h:*n) {
            if (h->nxt->n==other || h->prv->n==other) continue;
            double w=tear::width(h);
            sum+=(h->motion+h->nxt->motion+h->prv->motion)*(w/3.);
            total+=w;
        }
        if (total>0)
            for (auto h:*n)
                if (h->nxt->n==other || h->prv->n==other)
                    h->motion=sum/total;
    }
}
int crossings, blocked, splits, merges, diagonals;
double travel, proposed;
bool emphasizeMotion = false, extraPasses = false;
using Key = std::array<int64_t, 6>;
Key key(Vec2i a, Vec2i b, Vec2i c) { return {a.x, a.y, b.x, b.y, c.x, c.y}; }

void restore() {
    std::map<Key, Edge *> lookup;
    for (auto t : com->ts)
        for (auto e : *t)
            lookup.emplace(key(e->n->cp, e->nxt->n->cp, e->prv->n->cp), e);
    std::unordered_set<Tri *> seen;
    std::ifstream src("seed.csv");
    std::string line;
    while (std::getline(src, line)) {
        std::replace(line.begin(), line.end(), ',', ' ');
        std::istringstream s(line);
        double v[16];
        for (double &x : v)
            if (!(s >> x))
                throw std::runtime_error("bad velocity record");
        auto corner = [&](int i) { return grid(Vec2(v[i], H - v[i + 1])); };
        auto e = lookup.at(key(corner(1), corner(3), corner(5)));
        if (!seen.insert(e->t).second)
            throw std::runtime_error("duplicate velocity");
        for (int i = 10; i < 16; i += 2, e = e->nxt)
            e->motion = Vec2(v[i], -v[i + 1]);
    }
    if (seen.size() * 3 != lookup.size())
        throw std::runtime_error("missing velocities");
    std::cerr << seen.size() << " matched faces, scale " << unit << " grid units per pixel\n";
}

bool selectSector = false;
std::unordered_map<Node *, Vec2> persistent;
Vec2 motion(Node *n) {
    if (persistent.count(n))
        return persistent.at(n);
    Vec2 sum(0, 0);
    double total = 0;
    for (auto e : *n) {
        Vec2 a = pos(e->nxt->n) - pos(n), b = pos(e->prv->n) - pos(n);
        double angle = std::atan2(std::abs(a ^ b), a & b);
        sum += e->motion * angle;
        total += angle;
    }
    auto mean = sum / total;
    if (!selectSector)
        return mean;
    Vec2 best = mean;
    double distance = 1e30;
    for (auto e : *n) {
        double cost = (mean - e->motion).dot();
        if (cost < distance) {
            distance = cost;
            best = e->motion;
        }
    }
    return best;
}

// As in video-track, subdivide to isolate a single transverse crossing.
// Use exact grid orientation here so a thin but valid face can keep moving.
bool admissible(Node *n, Vec2i q, int &events) {
    events = 0;
    if (std::abs(q.x) >= com->canvas().x || std::abs(q.y) >= com->canvas().y)
        return false;
    auto a = n->cp;
    for (auto e : *n) {
        auto b = e->nxt->n->cp, c = e->prv->n->cp;
        auto det = Vec2i::area(q, b, c);
        if (det > 0)
            continue;
        if (!det || ++events > 1 || jpadding(e->nxt) || Vec2i::area(a, b, q) <= 0 ||
            Vec2i::area(a, q, c) <= 0)
            return false;
        auto d = e->nxt->j->prv->n->cp;
        if (Vec2i::area(b, d, q) <= 0 || Vec2i::area(d, c, q) <= 0)
            return false;
    }
    return true;
}

void advance(bool limited, double dt = 1.) {
    std::set<std::pair<int64_t, int64_t>> sites;
    for (auto n : com->ns)
        sites.emplace(n->cp.x, n->cp.y);
    struct Track {
        Node *n;
        Vec2 start, d;
    };
    std::vector<Track> tracks;
    int steps = 1;
    for (auto n : com->ns)
        if (n->type_() == Node::Floating) {
            auto d = motion(n)*dt;
            tracks.push_back({n, pos(n), d});
            proposed += length(d);
            steps = std::max(steps, int(std::ceil(length(d) / .75)));
        }
    for (int i = 1; i <= steps; i++)
        for (auto &t : tracks) {
            Vec2 a = pos(t.n), d = t.start + t.d * (double(i) / steps) - a;
            if (length(d) > .75)
                d *= .75 / length(d);
            for (int j = 0; j < 14; j++, d *= .5) {
                auto dest = grid(a + d);
                if (dest == t.n->cp)
                    break;
                int events;
                if (!limited) {
                    if (std::abs(dest.x) >= com->canvas().x || std::abs(dest.y) >= com->canvas().y ||
                        sites.count({dest.x, dest.y}))
                        continue;
                    sites.erase({t.n->cp.x, t.n->cp.y});
                    sites.emplace(dest.x, dest.y);
                    auto result = com->move_consec(*t.n, dest);
                    if (result != Core::Flipped && result != Core::NoFlip)
                        throw std::runtime_error("collision");
                    crossings += result == Core::Flipped;
                    break;
                }
                if (!admissible(t.n, dest, events))
                    continue;
                if (com->move_consec(*t.n, dest) != (events ? Core::Flipped : Core::NoFlip))
                    throw std::runtime_error("unexpected crossing");
                crossings += events;
                break;
            }
        }
    for (auto &t : tracks) {
        travel += length(pos(t.n) - t.start);
        blocked += length(pos(t.n) - t.start - t.d) > .05;
    }
}

// RMS jump across an edge, including the linear variation along it.
double jump(Edge *e) {
    auto j = e->j;
    Vec2 a = e->motion - j->nxt->motion, b = e->nxt->motion - j->motion;
    return std::sqrt((a.dot() + (a & b) + b.dot()) / 3.);
}
bool protectedEdge(Edge *e) { return e->quasi_line() || jump(e) > (emphasizeMotion ? .2 : .75); }

void refract(double maxLength = 2.) {
    com->color_to_line();
    std::vector<std::pair<double, Edge *>> ranked;
    for (auto t : com->ts)
        for (auto e : *t)
            if (e->first_half() && !jpadding(e) && protectedEdge(e)) {
                double len = length(pos(e->n) - pos(e->nxt->n));
                if (len > maxLength)
                    ranked.emplace_back(len * ((emphasizeMotion ? .0875 : .35) + std::min(jump(e), 4.)), e);
            }
    std::stable_sort(ranked.begin(), ranked.end(), [](auto a, auto b) { return a.first > b.first; });
    std::unordered_set<Tri *> touched;
    for (auto [score, e] : ranked) {
        if (splits >= 80)
            break;
        if (touched.count(e->t) || touched.count(e->j->t))
            continue;
        auto t = e->t, u = e->j->t;
        if (com->split_edge(e, .5, int64_t(.02 * unit * unit))) {
            touched.insert(t);
            touched.insert(u);
            ++splits;
        }
    }
}

// Collapse only when the star remains a planar fan without additional flips.
bool safeCollapse(Edge *e) {
    Node *n = e->n, *dst = e->nxt->n;
    if (dst->type_() != Node::Floating)
        return false;
    for (auto h : *n) {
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
// Protect both sides of each disappearing triangle, including the two
// edges at the destination that will acquire a different neighbour.
bool motionContour(Edge *e, bool endpoints) {
    if (jpadding(e))
        return false;
    const double limit = emphasizeMotion ? .2 : .75;
    if (!endpoints)
        return jump(e) > limit;
    return length(e->motion - e->j->nxt->motion) > limit ||
           length(e->nxt->motion - e->j->motion) > limit;
}
bool losesContour(Edge *e, bool endpoints) {
    for (auto h : *e->n)
        if (motionContour(h, endpoints))
            return true;
    return motionContour(e->nxt, endpoints) || motionContour(e->j->prv, endpoints);
}
void hygiene(bool guard, bool endpoints) {
    com->color_to_line();
    std::vector<Node *> order;
    for (auto n : com->ns)
        if (n->type_() == Node::Floating)
            order.push_back(n);
    for (auto n : order) {
        if (n->invalid())
            continue;
        Edge *closest = nullptr;
        double best = 1e30;
        bool line = false;
        for (auto e : *n) {
            if (protectedEdge(e))
                line = true;
            double len = length(pos(e->nxt->n) - pos(n));
            if (len < best) {
                best = len;
                closest = e;
            }
        }
        if (best > .35 && (line || best > 3. || !com->can_merge_star(n, true)))
            continue;
        if (closest && safeCollapse(closest) && !(guard && losesContour(closest, endpoints)) &&
            com->merge_edge(closest))
            ++merges;
    }
    com->waste();
}

// Monotonicity cost as in Femton DDT, applied to the two velocity surfaces.
using Normals = std::array<Vec3, 2>;
Normals normals(Edge *a, Edge *b, Edge *c) {
    auto u = pos(b->n) - pos(a->n), v = pos(c->n) - pos(a->n);
    auto s = b->motion - a->motion, r = c->motion - a->motion;
    return {Vec3(u, s.x) ^ Vec3(v, r.x), Vec3(u, s.y) ^ Vec3(v, r.y)};
}
double bend(Normals a, Normals b) {
    double total = 0;
    for (int i = 0; i < 2; ++i) {
        Vec2 p(a[i].x, a[i].y), q(b[i].x, b[i].y);
        total += (length(p) * length(q) - (p & q)) / (a[i].length() * b[i].length());
    }
    return total;
}
// Bound change at the endpoints and at the intersection of the two diagonals.
// Those are all vertices of the common refinement of the two triangulations.
bool retained(Edge *e) {
    auto j = e->j;
    auto c = e->prv, d = j->prv;
    Vec2 p = pos(e->n), q = pos(c->n), u = pos(j->n) - p, v = pos(d->n) - q;
    double a = ((q - p) ^ v) / (u ^ v), b = ((q - p) ^ u) / (u ^ v);
    auto w = c->motion * (1 - b) + d->motion * b;
    for (auto h : {e, j}) {
        auto t = h == e ? a : 1 - a;
        if (length(h->motion - h->j->nxt->motion) > .25)
            return false;
        if (length(w - (h->motion * (1 - t) + h->nxt->motion * t)) > .25)
            return false;
        for (int k = 0; k < 3; ++k) {
            double z = c->c[k] * (1 - b) + d->c[k] * b;
            if (std::abs(z - h->c[k] * (1 - t) - h->nxt->c[k] * t) > 6. / 255)
                return false;
            if (std::abs(h->c[k] - h->j->nxt->c[k]) > 6. / 255)
                return false;
        }
    }
    return true;
}
void kddt() {
    com->color_to_line();
    std::unordered_set<Tri *> touched;
    for (auto t : com->ts)
        for (auto e : *t) {
            auto j = e->j;
            if (!e->first_half() || jpadding(e) || touched.count(t) || touched.count(j->t) ||
                protectedEdge(e))
                continue;
            auto c = e->prv, d = j->prv;
            auto a = pos(e->n), b = pos(j->n), p = pos(c->n), q = pos(d->n);
            if (cross({a, q, p}) <= .02 || cross({b, p, q}) <= .02 || !retained(e))
                continue;
            bool first = cross({a, b, p}) >= cross({b, a, q});
            auto old1 = normals(e, e->nxt, c), old2 = normals(j, j->nxt, d);
            auto next1 = normals(first ? e : j->nxt, d, c), next2 = normals(first ? e->nxt : j, c, d);
            double gain = bend(old1, old2) - bend(next1, next2);
            auto side = [&](Edge *h, Normals before, Normals after) {
                if (jpadding(h) || protectedEdge(h))
                    return;
                auto x = h->j;
                auto other = normals(x, x->nxt, x->prv);
                gain += bend(other, before) - bend(other, after);
            };
            side(c, old1, next1);
            side(e->nxt, old1, next2);
            side(j->nxt, old2, next1);
            side(d, old2, next2);
            if (gain > 1e-4) {
                touched.insert(t);
                touched.insert(j->t);
                Core::dflip(e, true, 1.);
                ++diagonals;
            }
        }
}

int countNodes() {
    int n = 0;
    for (auto p : com->ns) {
        if (p->entry()->n != p)
            throw std::runtime_error("entry");
        ++n;
    }
    return n;
}

void check() {
    int n = countNodes(), f = 0, b = 0;
    int64_t area = 0;
    for (auto t : com->ts) {
        auto a = Vec2i::area(t->a.n->cp, t->b.n->cp, t->c.n->cp);
        if (a <= 0)
            throw std::runtime_error("inversion");
        area += a;
        ++f;
        for (auto e : *t) {
            if (!e->j || e->j->j != e || e->j->n != e->nxt->n || e->j->nxt->n != e->n)
                throw std::runtime_error("twin");
            if (!std::isfinite(e->motion.dot()))
                throw std::runtime_error("velocity");
        }
    }
    for (auto p : com->ns)
        b += p->type_() != Node::Floating;
    if (f != 2 * n - 2 - b || area != 8LL * com->canvas().x * com->canvas().y)
        throw std::runtime_error("coverage");
}

void save(int frame) {
    check();
    std::ostringstream name;
    name << std::setfill('0') << std::setw(4) << frame;
    std::ofstream out("field/" + name.str() + ".bin", std::ios::binary);
    for (auto t : com->ts) {
        t->color = (t->a.c + t->b.c + t->c.c) / 3.;
        for (auto e : *t) {
            auto p = pos(e->n);
            float a[] = {float(p.x), float(H - p.y), float(e->motion.x), float(-e->motion.y)};
            out.write((char *)a, sizeof(a));
        }
    }
    std::ofstream nodes("field/" + name.str() + ".nodes", std::ios::binary);
    for (auto n : com->ns) {
        auto p = pos(n);
        float values[] = {float(n->id), float(p.x), float(H - p.y)};
        nodes.write((char *)values, sizeof(values));
        Vec3 sum(0.);
        int count = 0;
        for (auto e : *n)
            if (!epadding(e)) {
                sum += e->c;
                ++count;
            }
        n->color = sum / double(count);
    }
    com->color_to_line();
    if (!nodes || !out || !State::export_to(*com, "qua/" + name.str() + ".qua"))
        throw std::runtime_error("export");
    std::cout << frame << "," << countNodes() << "," << crossings << "," << blocked << "," << travel << ","
              << proposed << "," << splits << "," << merges << "," << diagonals << std::endl;
}
#include "video-crack.h"
} // namespace

int main(int argc, char **argv) {
    if (argc != 3)
        return 1;
    Root::init_mpzs();
    view = new Camera();
    VideoParams params;
    W = params.width;
    H = params.height;
    if (std::string(argv[2]) == "crack")
        return crack::run(std::stoi(argv[1]));
    com = State::load_from("seed.qua");
    if (!com || countNodes() != params.nodes)
        throw std::runtime_error("seed");
    unit = 2. * com->canvas().x / W;
    restore();
    std::cout << "step,nodes,crossings,limited,travel,requested,splits,merges,kddt\n";
    std::string mode(argv[2]);
    emphasizeMotion = mode == "contour" || mode == "both";
    extraPasses = mode == "passes" || mode == "both";
    const bool guard = mode == "guard" || mode == "ends";
    const auto evidence = mode == "joint" ? tear::Evidence::Joint :
                          mode == "meanonly" ? tear::Evidence::MeanOnly :
                          (mode == "interior" || mode == "side") ? tear::Evidence::Interior : tear::Evidence::Motion;
    const bool tearing = mode == "tear" || mode == "bleed" || evidence != tear::Evidence::Motion;
    std::ofstream log;
    if (tearing) {
        log.open("tears.csv");
        log << "step,p,q,x,y,initial,after\n";
    }
    const bool useKddt = tearing || guard || mode == "kddt" || mode == "sector" || emphasizeMotion || extraPasses;
    if (mode != "inertia" && mode != "full" && mode != "base" && mode != "refract" && mode != "hygiene" &&
        !useKddt)
        throw std::runtime_error("unknown motion rule");
    selectSector = mode == "sector";
    if (mode == "inertia")
        for (auto n : com->ns)
            if (n->type_() == Node::Floating)
                persistent.emplace(n, motion(n));
    save(0);
    for (int i = 1; i <= std::stoi(argv[1]); ++i) {
        crossings = blocked = splits = merges = diagonals = 0;
        travel = proposed = 0;
        struct Opening {Node *p,*q; Vec2 start; double gap;};
        std::vector<Opening> openings;
        if (tearing) {
            std::unordered_set<Node*> blocked;
            for (auto proposal:tear::candidates(evidence)) {
                auto p=proposal.node;
                if (blocked.count(p)) continue;
                auto q=tear::apply(proposal,mode=="bleed");
                if (!q) continue;
                if (mode == "side") inheritSide(p,q);
                for (auto n:{p,q}) for (auto h:*n) blocked.insert(h->nxt->n);
                openings.push_back({p,q,pos(p),length(pos(q)-pos(p))});
                if (++splits==12) break;
            }
        }
        advance(mode == "base");
        for (auto &o:openings)
            log << i << "," << o.p->id << "," << o.q->id << "," << o.start.x << "," << H-o.start.y
                << "," << o.gap << "," << length(pos(o.q)-pos(o.p)) << "\n";
        if (mode == "hygiene" || useKddt)
            hygiene(guard, mode == "ends");
        if (useKddt)
            for (int pass = 0; pass < (extraPasses ? 5 : 1); ++pass) {
                int before = diagonals;
                kddt();
                if (before == diagonals)
                    break;
            }
        if (mode != "base" && mode != "full" && mode != "inertia")
            refract();
        save(i);
    }
    delete com;
}
