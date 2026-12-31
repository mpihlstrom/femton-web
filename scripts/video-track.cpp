// One persistent planar Femton mesh. All coordinates in pixel units except
// at the Consec boundary. See video-fit.md for the experiment protocol.
#include "complex/image_observations.h"
#include "state.h"
#include "video-params.h"
#include "video-transport.h"
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {
namespace metric = videoMetric;
using observations::current;
using observations::Face;
using observations::Patch;
using observations::residual;
using Clock = std::chrono::steady_clock;
int target;
const bool populationStudy = std::getenv("VIDEO_POPULATION") != nullptr;
const bool freeNodes = populationStudy && std::string(std::getenv("VIDEO_POPULATION")) != "fixed";
const bool contourBirths = freeNodes && std::string(std::getenv("VIDEO_POPULATION")) == "contour";
const std::string edgeStudy = std::getenv("VIDEO_EDGE_STUDY") ? std::getenv("VIDEO_EDGE_STUDY") : "";
std::ofstream motionAudit, edgeAudit;
int auditFrame;
bool unified = false, sampleTransport = false;
int moves, crossings, diags, pairs, shortened;
struct DiagonalStats {
    int tested = 0, enabled = 0, imageWorse = 0, vetoed = 0;
} diagonalStats;
double flowDistance, diagCost, transferCost;
std::vector<std::array<float, 2>> flow;
std::vector<RGB> saved;
std::vector<unsigned> stamp;
unsigned generation;
double length(Vec2 p) { return std::hypot(p.x, p.y); }
Vec2 pixel(Vec2i p) { return Vec2(p) / unit + Vec2(W * .5, H * .5); }
Vec2i grid(Vec2 q) { return ((q - Vec2(W * .5, H * .5)) * unit).round(); }
double rmse(double s) { return 255 * std::sqrt(std::max(0., s) / (3. * W * H)); }
double loss() {
    double s = 0;
    for (auto &v : residual)
        if (metric::mix)
            s += metric::energy(v);
        else
            for (double c : v)
                s += c * c;
    return s;
}

// A node moving transversely through BC enters CBD. Test both replacement
// faces and the remaining star before calling Consec. Ambiguous events
// (vertex hits, multiple faces, grazes) cause step subdivision.
#include "video-kinetic.h"
enum Refusal { Border=1, Area=2, Multiple=4, Contact=8, Replacement=16 };
bool admissible(Node *n, Vec2 q, int &events, int *reasons = nullptr) {
    auto reject = [reasons](int why) {
        if (reasons) *reasons |= why;
        return false;
    };
    events = 0;
    const double inset = kinetic::mode.empty() ? .05 : 0.;
    // Tiny and exactly collinear faces have to agree with the integer
    // orientation test in Consec, even after rounding to the lattice.
    auto signedArea = [](Vec2 a, Vec2 b, Vec2 c) -> double {
        if (kinetic::mode.empty()) return cross({a,b,c});
        return Vec2i::area(grid(a),grid(b),grid(c))/(unit*unit);
    };
    const double minimum = kinetic::mode.empty() ? 1. : 0.;
    if (q.x <= inset || q.y <= inset || q.x >= W - inset || q.y >= H - inset)
        return reject(Border);
    Vec2 a = pos(n);
    for (auto e : *n) {
        Vec2 b = pos(e->nxt->n), c = pos(e->prv->n);
        double det = signedArea(q,b,c);
        if (det > minimum)
            continue;
        Edge *other = e->nxt->j;
        if (det >= 0) return reject(Area);
        if (++events > 1) return reject(Multiple);
        if (!other || other->t->invalid() || cross({a, b, q}) <= 1e-6 ||
            cross({a, q, c}) <= 1e-6)
            return reject(Contact);
        Vec2 d = pos(other->prv->n);
        if (signedArea(b,d,q) <= minimum || signedArea(d,c,q) <= minimum)
            return reject(Replacement);
    }
    return true;
}

#include "video-activity.h"

Vec2 sampleFlow(Vec2 a) {
    auto v = flow[std::clamp(int(a.y), 0, H - 1) * W + std::clamp(int(a.x), 0, W - 1)];
    Vec2 d(v[0], v[1]);
    // Lateral camera motion brings in new content at one edge. Don't
    // drive a whole row of nodes into a side of the fixed domain.
    double border = std::min({a.x, a.y, W - a.x, H - a.y});
    double factor = std::clamp(border / 21., .0, 1.);
    d *= factor;
    return d;
}
// Reduce the (possibly discontinuous) corner field to one transport
// vector per node. A split of an angular sector keeps its total vote.
Vec2 cornerVelocity(Node *n) {
    Vec2 sum(0,0);
    double total = 0;
    for (auto e : *n) {
        Vec2 a = pos(e->nxt->n)-pos(n), b = pos(e->prv->n)-pos(n);
        double angle = std::atan2(std::abs(a ^ b), a & b);
        sum += e->motion * angle;
        total += angle;
    }
    Vec2 p = pos(n);
    double border = std::min({p.x,p.y,W-p.x,H-p.y});
    return total > 0 ? sum * (std::clamp(border/21.,0.,1.) / total) : sampleFlow(p);
}
std::unordered_set<Node *> torn;
Vec2 displacement(Node *n) {
    if (!activity::star(n))
        return Vec2(0,0);
    Vec2 a = pos(n), d = unified && (!sampleTransport || torn.count(n)) ? cornerVelocity(n) : sampleFlow(a);
    Vec2 mean(0, 0);
    double total = 0;
    for (auto e : *n) {
        Vec2 delta = pos(e->nxt->n) - a;
        double weight = std::min(2., length(delta) / 35.);
        mean += delta * weight;
        total += weight;
    }
    mean /= total;
    double regularity = std::clamp((length(mean) - 23.) * .0025, 0., .055);
    d += mean * regularity;
    if (length(d) > 20.)
        d *= 20. / length(d);
    return d;
}
void advect() {
    struct Track {
        Node *n;
        Vec2 start, offset;
        int rejected = 0;
    };
    std::vector<Track> tracks;
    int steps = 1;
    for (auto n : com->ns)
        if (n->type_() == Node::Floating) {
            Vec2 a = pos(n);
            Vec2 d = displacement(n);
            if (activity::enabled && !activity::star(n)) ++kinetic::inactive;
            steps = std::max(steps, int(std::ceil(length(d) / 1.5)));
            tracks.push_back({n, a, d});
        }
    if (kinetic::direct) {
        kinetic::indexPositions();
        Core::beforeKineticFlip = kinetic::countFlip;
    }
    // Interleave nodes so their neighbors travel with them.
    for (int k = 1; k <= steps; k++)
        for (auto &t : tracks) {
            Vec2 a = pos(t.n), d = t.start + t.offset * (double(k) / steps) - a;
            if (kinetic::direct) {
                auto from = t.n->cp;
                auto dest = kinetic::destination(t.n,grid(a+d));
                if (from==dest) continue;
                kinetic::flips = 0;
                if (com->move_consec(*t.n,dest)==Core::EqPos)
                    throw std::runtime_error("unexpected contact during transport");
                kinetic::updatePosition(from,dest);
                crossings += kinetic::flips;
                if (kinetic::flips>1) ++kinetic::chains;
                continue;
            }
            if (length(d) > 1.5)
                d *= 1.5 / length(d);
            for (int tries = 0; tries < 8; ++tries, d *= .5) {
                auto dest = grid(a + d);
                if (dest == t.n->cp)
                    break;
                int events;
                if (!admissible(t.n, pixel(dest), events, &t.rejected)) {
                    ++shortened;
                    continue;
                }
                if (com->move_consec(*t.n, dest) != (events ? Core::Flipped : Core::NoFlip))
                    throw std::runtime_error("unpredicted crossing");
                crossings += events;
                break;
            }
        }
    Core::beforeKineticFlip = nullptr;
    for (const auto &t : tracks) {
        double moved = length(pos(t.n) - t.start);
        flowDistance += moved;
        if (motionAudit.is_open() && length(t.offset) >= .1 && moved == 0)
            motionAudit << auditFrame << ',' << t.start.x << ',' << H-t.start.y << ','
                        << length(t.offset) << ',' << t.rejected << '\n';
    }
}

// Pick a single set of old nodes per frame. Each owns several independent
// corner colors. Rank by the sum of their individual least-squares gains.
std::unordered_set<Node *> editable, newborn;
int retention;
struct CornerStep {
    RGB delta{};
    double gain = 0;
};
CornerStep coordinate(const Face &face, int corner) {
    CornerStep step;
    double m = 0;
    for (auto &row : face.rows) {
        double w = row.w[corner];
        m += w * w;
        for (int k = 0; k < 3; ++k)
            step.delta[k] -= w * residual[row.id][k];
    }
    if (metric::mix && m > 1e-12) {
        RGB b = step.delta;
        step.delta = {};
        for (int pass = 0; pass < 16; ++pass)
            for (int k = 0; k < 3; k++) {
                double c = face.color[corner][k];
                double next = std::clamp(step.delta[k] + metric::component(b, k) / (m * metric::diagonal(k)),
                                         -c, 1 - c);
                b[k] -= m * (next - step.delta[k]);
                step.delta[k] = next;
            }
        step.gain = m * metric::energy(step.delta);
        for (int k = 0; k < 3; k++)
            step.gain += 2 * step.delta[k] * metric::component(b, k);
    } else if (m > 1e-12)
        for (int k = 0; k < 3; ++k) {
            double c = face.color[corner][k], b = step.delta[k];
            double d = std::clamp(b / m, -c, 1 - c);
            step.gain += d * (2 * b - m * d);
            step.delta[k] = d;
        }
    else
        step.delta = {};
    return step;
}

void solveCorner(Face &face, int i) {
    auto step = coordinate(face, i);
    if (step.gain <= 1e-12)
        return;
    for (int k = 0; k < 3; ++k)
        face.color[i][k] += step.delta[k];
    for (auto &row : face.rows)
        for (int k = 0; k < 3; ++k)
            residual[row.id][k] += row.w[i] * step.delta[k];
}

void sparseColors(Patch &patch, bool select) {
    if (select) {
        std::unordered_map<Node *, double> gains;
        for (auto &f : patch) {
            if (!activity::face(f)) continue;
            Edge *e = f.edge;
            for (int i = 0; i < 3; ++i, e = e->nxt)
                gains[e->n] += coordinate(f, i).gain;
        }
        std::vector<std::pair<double, Node *>> order;
        for (auto n : com->ns)
            if (gains[n] > 1e-10)
                order.emplace_back(gains[n], n);
        std::stable_sort(order.begin(), order.end(), [](auto a, auto b) { return a.first > b.first; });
        int budget = target * (100 - retention) / 100;
        for (auto [gain, n] : order) {
            if (budget-- <= 0)
                break;
            editable.insert(n);
        }
    }
    for (auto &f : patch) {
        if (!activity::face(f)) continue;
        Edge *e = f.edge;
        for (int i = 0; i < 3; ++i, e = e->nxt)
            if (editable.count(e->n) || newborn.count(e->n))
                solveCorner(f, i);
        f.commit();
    }
}

// Compare whole multisets of outgoing corner colors. A valence change
// counts as a change even if all newly incident colors are copied.
std::vector<RGB> palette(Node *n) {
    std::vector<RGB> values;
    for (auto e : *n)
        if (!epadding(e))
            values.push_back({e->c.r, e->c.g, e->c.b});
    std::sort(values.begin(), values.end());
    return values;
}
struct Record {
    Vec2i position;
    std::vector<RGB> colors;
};
std::unordered_map<Node *, Record> originalNodes;
void snapshot() {
    editable.clear();
    newborn.clear();
    originalNodes.clear();
    for (auto n : com->ns)
        originalNodes.emplace(n, Record{n->cp, palette(n)});
}
void reportColors(std::ostream &out) {
    int moved = 0, unchanged = 0, reused = 0;
    for (auto n : com->ns) {
        if (newborn.count(n))
            continue;
        auto &old = originalNodes.at(n);
        if (n->cp == old.position)
            continue;
        ++moved;
        auto after = palette(n);
        if (after == old.colors)
            ++unchanged;
        if (std::all_of(after.begin(), after.end(), [&](const RGB &c) {
                return std::binary_search(old.colors.begin(), old.colors.end(), c);
            }))
            ++reused;
    }
    out << "," << moved << "," << unchanged << "," << reused;
}

#include "video-pure.h"
#include "video-nullspace.h"

struct Score {
    double delta, pay;
};
// Only touched pixels enter the transaction. Penalize the rendered change
// from the transported surface, using summed pixel coverage across all neighboring faces.
Score trialScore(const Patch &old, Patch &trial, double blend) {
    if (pure::flat() && blend > 0)
        for (auto &f : trial) pure::mean(f);
    std::vector<int> ids;
    ++generation;
    for (auto p : {&old, static_cast<const Patch *>(&trial)})
        for (auto &f : *p)
            for (auto &r : f.rows)
                if (stamp[r.id] != generation) {
                    stamp[r.id] = generation;
                    saved[r.id] = residual[r.id];
                    ids.push_back(r.id);
                }
    for (auto &f : old)
        f.apply(-1);
    for (auto &f : trial)
        f.apply(1);
    if (retention && blend > 0) {
        // Only a split may introduce new RGB values here. The new split point
        // is corner 1,0 on the first side and 1,0 on the second.
        if (blend < 1)
            for (int i = 0; i < 4; i++)
                solveCorner(trial[i], 1 - i % 2);
    } else if (blend > 0 && !pure::flat())
        for (auto &f : trial) {
            auto prev = f.color;
            metric::optimize(f);
            if (nullspace::enabled) nullspace::refine(f);
            if (blend < 1 && !pure::enabled) {
                f.apply(-1);
                for (int i = 0; i < 3; i++)
                    for (int k = 0; k < 3; k++)
                        f.color[i][k] =
                            prev[i][k] + std::clamp(blend * (f.color[i][k] - prev[i][k]), -.09, .09);
                f.apply(1);
            }
        }
    Score s{}, lum{};
    for (int id : ids) {
        for (int k = 0; k < 3; k++) {
            double a = saved[id][k], b = residual[id][k];
            s.delta += (b - a) * (b + a);
            s.pay += (b - a) * (b - a);
        }
        if (metric::mix) {
            double a = metric::luma(saved[id]), b = metric::luma(residual[id]);
            lum.delta += (b - a) * (b + a);
            lum.pay += (b - a) * (b - a);
        }
        residual[id] = saved[id];
    }
    if (metric::mix) {
        s.delta = (1 - metric::mix) * s.delta + 3 * metric::mix * lum.delta;
        s.pay = (1 - metric::mix) * s.pay + 3 * metric::mix * lum.pay;
    }
    if (pure::flat()) {
        s.delta = 0;
        for (auto &f : trial) s.delta += pure::error(f);
        for (auto &f : old) s.delta -= pure::error(f);
    }
    return s;
}
void commit(const Patch &old, const Patch &trial) {
    for (auto &f : old)
        f.apply(-1);
    for (auto &f : trial) {
        f.apply(1);
        f.commit();
    }
}

// Rebuild B from the actual mesh; retain integrated basis rows during
// each color solve. Damped changes start at the advected corner colors.
double colors(double step, bool select = false) {
    auto ts = faces();
    Patch p;
    for (auto t : ts)
        p.push_back(current(&t->a));
    for (int i = 0; i < W * H; i++)
        for (int k = 0; k < 3; k++)
            residual[i][k] = -image[i][k];
    for (auto &f : p)
        f.apply(1);
    double start = loss();
    if (step > 0 && pure::enabled) {
        for (auto &f : p) {
            if (pure::flat()) {
                f.apply(-1);
                pure::mean(f);
                f.apply(1);
            } else {
                f.optimize();
                if (nullspace::enabled) nullspace::refine(f);
            }
            f.commit();
        }
    } else if (step > 0 && retention)
        sparseColors(p, select);
    else if (step > 0)
        for (auto &f : p) {
            if (!activity::face(f)) continue;
            auto prev = f.color;
            metric::optimize(f);
            f.apply(-1);
            for (int i = 0; i < 3; i++)
                for (int k = 0; k < 3; k++)
                    f.color[i][k] = prev[i][k] + std::clamp(step * (f.color[i][k] - prev[i][k]), -.20, .20);
            f.apply(1);
            f.commit();
        }
    return start;
}

// Shape derivative of B at fixed corner colors. The interior derivative
// is -lambda_i * grad(color). Across the boundary, integrate the color jump
// times lambda_i and the shared pixel residual by two-point quadrature.
#include "video-velocity.h"

struct Force {
    Vec2 grad{0, 0};
    double scale = 0;
};
void gradient(std::unordered_map<Node *, Force> &forces, bool joint = false) {
    // Refitted point loss is constant between sample crossings. tryStep
    // still tests the discrete loss change when a sample switches sides.
    joint = joint && !velocity::points;
    std::unordered_map<Tri *, Vec2> velocityByFace;
    if (joint) {
        for (auto t : com->ts) {
            if (unified)
                velocity::assign(&t->a, velocity::fit(current(&t->a)));
            else
                velocityByFace.emplace(t, velocity::fit(current(&t->a)).mean);
        }
    }
    for (auto t : com->ts) {
        auto f = current(&t->a);
        Vec2 g[3];
        double det = cross(f.p), energy = 0;
        for (int k = 0; k < 3; ++k) {
            g[k] = Vec2(0, 0);
            for (int i = 0; i < 3; i++)
                g[k] += normal(f.p[(i + 1) % 3] - f.p[(i + 2) % 3]) * (f.color[i][k] / det);
            energy += (1 - metric::mix) * g[k].dot();
        }
        Vec2 gy = g[0] * metric::y[0] + g[1] * metric::y[1] + g[2] * metric::y[2];
        energy += 3 * metric::mix * gy.dot();
        Vec2 v[3] = {{0, 0}, {0, 0}, {0, 0}};
        for (auto &r : f.rows) {
            Vec2 h(0, 0);
            for (int k = 0; k < 3; ++k)
                h += g[k] * metric::component(residual[r.id], k);
            for (int i = 0; i < 3; i++)
                v[i] -= h * r.w[i];
        }
        int i = 0;
        for (auto e : *t) {
            auto &a = forces[e->n];
            a.grad += v[i++];
            a.scale += energy * det / 12;
            if (!e->first_half() || jpadding(e))
                continue;
            auto &b = forces[e->nxt->n];
            Vec2 p = pos(e->n), d = pos(e->nxt->n) - p, n = normal(d);
            double len = length(d);
            Vec2 left(0, 0), right(0, 0);
            if (joint && !unified) {
                left = velocityByFace.at(t);
                right = velocityByFace.at(e->j->t);
            }
            auto first = [](double x, double dx) {
                if (dx == 0)
                    return 2.;
                return ((dx > 0 ? std::floor(x) + 1 : std::ceil(x) - 1) - x) / dx;
            };
            double tx = first(p.x, d.x), ty = first(p.y, d.y);
            for (double u = 0; u < 1;) {
                double end = std::min({1., tx, ty}), mid = (u + end) / 2, h = (end - u) / 2;
                Vec2 q = p + d * mid;
                int id = std::clamp(int(q.y), 0, H - 1) * W + std::clamp(int(q.x), 0, W - 1);
                auto &r = residual[id];
                for (double s : {mid - h / std::sqrt(3.), mid + h / std::sqrt(3.)}) {
                    double x = 0, l = 0, dy = 0;
                    for (int k = 0; k < 3; k++) {
                        double jump = (1 - s) * (e->c[k] - e->j->nxt->c[k]) + s * (e->nxt->c[k] - e->j->c[k]);
                        x += jump * metric::component(r, k);
                        dy += metric::y[k] * jump;
                        l += jump * jump;
                    }
                    l = (1 - metric::mix) * l + 3 * metric::mix * dy * dy;
                    if (joint) {
                        // Envelope theorem: at the fitted optimum only the
                        // boundary term of half the squared error remains.
                        if (unified) {
                            left = e->motion*(1-s) + e->nxt->motion*s;
                            right = e->j->nxt->motion*(1-s) + e->j->motion*s;
                        }
                        Vec2 v = velocity::sample(id);
                        x += .5 * velocity::weight * ((left - v).dot() - (right - v).dot());
                        l += velocity::weight * (left - right).dot();
                    }
                    a.grad += n * (x * h * (1 - s));
                    b.grad += n * (x * h * s);
                    a.scale += len * l * h * (1 - s) * (1 - s);
                    b.scale += len * l * h * s * s;
                }
                if (tx <= end)
                    tx += 1 / std::abs(d.x);
                if (ty <= end)
                    ty += 1 / std::abs(d.y);
                u = end;
            }
        }
    }
}

// Finite differences on a generic subpixel star, away from grid-aligned
// edges where the one-sided derivatives may disagree. grad is for 1/2 SSE.
void verifyGradient() {
    std::unordered_map<Node *, Force> forces;
    gradient(forces, velocity::active);
    int checked = 0;
    double worst = 0;
    for (auto n : com->ns) {
        if (n->type_() != Node::Floating || ++checked > 12)
            continue;
        Patch old;
        for (auto e : *n)
            old.push_back(current(e));
        Vec2 p = pos(n);
        auto eval = [&](Vec2 q) {
            Patch trial;
            for (auto &o : old)
                trial.emplace_back(o.edge, Points{q, o.p[1], o.p[2]}, true);
            return trialScore(old, trial, 0).delta + velocity::change(old, trial);
        };
        constexpr double h = 1e-5;
        for (auto axis : {Vec2(1, 0), Vec2(0, 1)}) {
            double num = (eval(p + axis * h) - eval(p - axis * h)) / (4 * h);
            double diff = std::abs(num - (forces[n].grad & axis));
            worst = std::max(worst, diff);
        }
    }
    std::cerr << "Gradient max difference: " << worst << std::endl;
    if (worst > 1e-3)
        throw std::runtime_error("gradient");
}

bool allowCrossing = false;
int correctionFlips, transportFlips, transportMoves;
double transportGain;

#include "video-consec.h"

// Predict the same transversal mid-flip as Core::oflip. On crossing BC
// the moving vertex gets the far face's interpolated color at contact.
bool tryStep(Node *n, Vec2 d, int &flips, bool joint = false) {
    if (!activity::star(n)) return false;
    if (kinetic::full) return kinetic::optimize(n,d,flips,joint);
    Patch star;
    for (auto e : *n)
        star.push_back(current(e));
    for (int attempt = 0; attempt < 2; attempt++, d *= .4) {
        auto dest = grid(pos(n) + d);
        Vec2 q = pixel(dest);
        int events;
        if (!admissible(n, q, events) || (events && !allowCrossing))
            continue;
        Patch trial;
        Edge *opposite = nullptr;
        for (auto &o : star) {
            Vec2 b = o.p[1], c = o.p[2];
            if (cross({q, b, c}) > 0) {
                trial.emplace_back(o.edge, Points{q, b, c}, true);
                continue;
            }
            auto e = o.edge->nxt, j = e->j;
            opposite = j;
            auto far = current(j);
            Vec2 f = far.p[2];
            double t = cross(o.p) / (cross(o.p) - cross({q, b, c}));
            Vec2 contact = o.p[0] + (q - o.p[0]) * t;
            double u = std::clamp(((contact - c) & (b - c)) / (b - c).dot(), 0., 1.);
            RGB col{};
            for (int k = 0; k < 3; k++)
                col[k] = (1 - u) * far.color[0][k] + u * far.color[1][k];
            trial.emplace_back(e, Points{b, f, q}, true);
            trial.back().color = {far.color[1], far.color[2], col};
            trial.emplace_back(j, Points{c, q, f}, true);
            trial.back().color = {far.color[0], col, far.color[2]};
        }
        if (events)
            star.push_back(current(opposite));
        auto s = trialScore(star, trial, pure::enabled ? 1 : 0);
        if (s.delta + .08 * s.pay + (joint ? velocity::change(star, trial) : 0.) >= -1e-5) {
            if (events)
                star.pop_back();
            continue;
        }
        if (com->move_consec(*n, dest) != (events ? Core::Flipped : Core::NoFlip))
            throw std::runtime_error("correction");
        if (events) {
            ++flips;
            for (auto &f : star)
                f.apply(-1);
            // Use the colors and connectivity actually produced by Consec.
            for (auto e : *n) {
                auto f = current(e);
                if (pure::flat()) pure::mean(f);
                f.apply(1);
                if (pure::enabled) {
                    if (unified) f.optimize();
                    f.commit();
                }
            }
        } else
            commit(star, trial);
        return true;
    }
    return false;
}

void correct(double radius, bool joint = false) {
    if (kinetic::full) kinetic::indexPositions();
    if (pure::enabled) {
        // With point observations a refitted plane may have no positional
        // derivative. Use identical finite proposals in both experiments.
        std::unordered_map<Node *, double> risk;
        for (auto t : com->ts) {
            auto f = current(&t->a);
            double s = (pure::error(f) + velocity::weight * velocity::fit(f).error)
                       / std::pow(cross(f.p), .32);
            for (auto e : *t) risk[e->n] += s;
        }
        std::vector<std::pair<double, Node *>> order;
        for (auto n : com->ns)
            if (n->type_() == Node::Floating) order.emplace_back(-risk[n], n);
        std::stable_sort(order.begin(), order.end(), [](auto a, auto b) { return a.first < b.first; });
        int count = 0;
        for (auto [rank, n] : order) {
            if (++count > 130) break;
            double theta = count * 2.399963229728653;
            Vec2 d = Vec2(std::cos(theta), std::sin(theta)) * radius;
            for (Vec2 step : {d, d * -1., normal(d), normal(d) * -1.})
                if (tryStep(n, step, correctionFlips, joint)) {
                    ++moves;
                    break;
                }
        }
        return;
    }
    std::unordered_map<Node *, Force> forces;
    gradient(forces, joint);
    std::vector<std::pair<double, Node *>> order;
    for (auto n : com->ns)
        if (n->type_() == Node::Floating && activity::star(n))
            order.emplace_back(-forces[n].grad.dot() / (.015 + forces[n].scale), n);
    std::stable_sort(order.begin(), order.end(), [](auto a, auto b) { return a.first < b.first; });
    int tried = 0;
    for (auto [score, n] : order) {
        if (-score < .002 || ++tried > 130)
            break;
        auto f = forces[n];
        Vec2 d = f.grad * (-1. / (.015 + f.scale));
        if (length(d) > radius)
            d *= radius / length(d);
        if (tryStep(n, d, correctionFlips, joint))
            ++moves;
    }
}

struct Contour {
    double jump, angle, strength;
};

// Integrate the squared linear RGB jump exactly along the edge. For the
// crease, compare graph normals per channel at a height of 10 sample pixels.
Contour splitContour(Edge *e) {
    auto j = e->j;
    auto gradient = [](Edge *h, int k) {
        Vec2 a = pos(h->n), b = pos(h->nxt->n), c = pos(h->prv->n);
        return (normal(a - c) * (h->nxt->c[k] - h->c[k]) + normal(b - a) * (h->prv->c[k] - h->c[k])) *
               (10. / cross({a, b, c}));
    };
    double jump = 0, angle = 0;
    for (int k = 0; k < 3; ++k) {
        double a = e->c[k] - j->nxt->c[k], b = e->nxt->c[k] - j->c[k];
        jump += (a * a + a * b + b * b) / 9;
        auto u = gradient(e, k), v = gradient(j, k);
        double cosine = (1 + u.x * v.x + u.y * v.y) / (std::hypot(1., length(u)) * std::hypot(1., length(v)));
        angle += std::acos(std::clamp(cosine, -1., 1.)) * (60. / std::acos(-1.));
    }
    jump = 255 * std::sqrt(jump);
    double strength = 1 - std::exp(-std::pow(jump / 55, 2) - std::pow(angle / 55, 2));
    return {jump, angle, strength};
}

std::vector<std::pair<double, Edge *>> candidates(bool motionOnly = false) {
    std::unordered_map<Tri *, double> risk;
    for (auto t : com->ts) {
        auto f = current(&t->a);
        if (!activity::face(f)) continue;
        if (motionOnly) {
            risk[t] = velocity::fit(f).error / std::pow(cross(f.p), .32);
            continue;
        }
        double s = pure::flat() ? pure::error(f) : 0;
        if (!pure::flat()) for (auto &r : f.rows)
            if (metric::mix)
                s += metric::energy(residual[r.id]) * (r.w[0] + r.w[1] + r.w[2]);
            else
                for (double c : residual[r.id])
                    s += c * c * (r.w[0] + r.w[1] + r.w[2]);
        if (velocity::active)
            s += velocity::weight * velocity::fit(f).error;
        risk[t] = s / std::pow(cross(f.p), .32);
    }
    std::vector<std::pair<double, Edge *>> edges;
    for (auto t : com->ts)
        for (auto e : *t)
            if (e->first_half() && !jpadding(e) && (risk.count(t) || risk.count(e->j->t)))
                edges.emplace_back(((risk.count(t) ? risk.at(t) : 0.) + (risk.count(e->j->t) ? risk.at(e->j->t) : 0.)) *
                                       std::sqrt(std::min(100., length(pos(e->n) - pos(e->j->n)))),
                                   e);
    std::stable_sort(edges.begin(), edges.end(), [](auto a, auto b) { return a.first > b.first; });
    return edges;
}

// A signed motion vote in squared pixel units. An insignificant vote is
// neutral. An adverse vote can optionally block the swap unconditionally.
bool vote(double imageMargin, double gain, double area, double floor, double weight, bool veto) {
    double excess = std::max(0., std::abs(gain) - area*floor*floor);
    if (veto && gain < 0 && excess > 0)
        return false;
    return imageMargin + weight * std::copysign(excess, gain) > 0;
}

void diagonals(bool motionOnly, double motionFloor) {
    std::unordered_set<Tri *> touched;
    int tried = 0;
    for (auto [score, e] : candidates(motionOnly)) {
        Edge *j = e->j;
        if (touched.count(e->t) || touched.count(j->t))
            continue;
        Vec2 a = pos(e->n), b = pos(j->n), c = pos(e->prv->n), d = pos(j->prv->n);
        if (kinetic::positiveDiagonals ?
                Vec2i::area(e->n->cp,j->prv->n->cp,e->prv->n->cp)<=0 ||
                Vec2i::area(j->n->cp,e->prv->n->cp,j->prv->n->cp)<=0 :
                cross({a, d, c}) < 3 || cross({b, c, d}) < 3)
            continue;
        if (++tried > (velocity::active ? 420 : 145) || diags >= (velocity::active ? 60 : 18))
            break;
        Patch old, trial;
        old.push_back(current(e));
        old.push_back(current(j));
        trial.emplace_back(e, Points{a, d, c}, false);
        trial.emplace_back(j, Points{b, c, d}, false);
        if (retention) {
            trial[0].color = {old[0].color[0], old[1].color[2], old[0].color[2]};
            trial[1].color = {old[1].color[0], old[0].color[2], old[1].color[2]};
        }
        auto s = trialScore(old, trial, 1);
        double aspect = length(a - b) / length(c - d);
        // Compare both decisions on the same pair of triangles. Motion
        // can outweigh the image cost in either direction.
        double threshold = -(aspect > 1.8 ? .002 : .035);
        double imageCost = s.delta + .24 * s.pay;
        // Pure KDDT has no RGB, visual-change or aspect-ratio veto. Keep
        // ties (including roundoff on nearly uniform fields) unchanged.
        bool accept;
        if (motionOnly) {
            double before = velocity::fit(old[0]).error + velocity::fit(old[1]).error;
            double after = velocity::fit(trial[0]).error + velocity::fit(trial[1]).error;
            // The optional minimum is in px/frame, independent of quad area.
            double area = .5 * (cross(old[0].p) + cross(old[1].p));
            double roundoff = 1e-9 * std::max(1., before);
            accept = before - after > std::max(roundoff, area * motionFloor * motionFloor);
        } else {
            if (!velocity::active || (!motionFloor && !velocity::veto && velocity::voteWeight == velocity::weight)) {
                accept = imageCost + velocity::change(old, trial) < threshold;
            } else {
                double area = .5 * (cross(old[0].p) + cross(old[1].p));
                double gain = velocity::fit(old[0]).error + velocity::fit(old[1]).error
                            - velocity::fit(trial[0]).error - velocity::fit(trial[1]).error;
                accept = vote(threshold - imageCost, gain, area, motionFloor, velocity::voteWeight, velocity::veto);
            }
        }
        ++diagonalStats.tested;
        if (!accept) {
            diagonalStats.vetoed += imageCost < threshold;
            continue;
        }
        diagonalStats.enabled += imageCost >= threshold;
        diagonalStats.imageWorse += s.delta > 0;
        touched.insert(e->t);
        touched.insert(j->t);
        Core::dflip(e);
        commit(old, trial);
        diagCost += s.pay;
        ++diags;
    }
}

// Save a low-cost star for a paired collapse, excluding border and
// non-manifold edits. Restrict changes to a few stars per frame.
void collapseTrial(Edge *e, Patch &old, Patch &trial, bool preserve = false) {
    observations::collapsePatch(e, old, trial);
    if (!retention && !preserve)
        return;
    // Keep neighboring corners. Copy the closer of the two destination
    // colors incident to the collapsing edge into the replacement corner.
    for (auto &f : trial) {
        Edge *h = f.edge;
        auto a = e->nxt->c, b = e->j->c;
        auto c = (h->c - a).dot() < (h->c - b).dot() ? a : b;
        f.color[0] = {c.r, c.g, c.b};
        for (int i = 1; i < 3; ++i) {
            h = h->nxt;
            f.color[i] = {h->c.r, h->c.g, h->c.b};
        }
    }
}

Edge *cheapStar(const std::unordered_set<Node *> *blocked = nullptr, bool legacy = false) {
    std::vector<std::pair<double, Node *>> order;
    for (auto n : com->ns)
        if (n->type_() == Node::Floating) {
            if (!activity::star(n)) continue;
            if (legacy && retention && newborn.count(n))
                continue;
            if (blocked) {
                bool overlap = blocked->count(n);
                for (auto e : *n)
                    if (blocked->count(e->nxt->n))
                        overlap = true;
                if (overlap)
                    continue;
            }
            double cost = 0;
            for (auto e : *n) {
                double v = 0;
                for (int k = 0; k < 3; k++) {
                    double step = e->c[k] - e->j->nxt->c[k];
                    double slope = e->c[k] - e->nxt->c[k];
                    v += step * step + .25 * slope * slope;
                }
                cost += cross(corners(e->t)) * (v + .002);
            }
            order.emplace_back(cost, n);
        }
    std::stable_sort(order.begin(), order.end(), [](auto a, auto b) { return a.first < b.first; });
    double best = 1.e30;
    Edge *chosen = nullptr;
    int tried = 0;
    for (auto [rank, n] : order) {
        // Tiny stars created by tears can occupy the whole shortlist.
        // Keep the original ranking but look for the first feasible fallback.
        if (++tried > 6 && (chosen || !std::getenv("VIDEO_LAYER_SCORE")))
            break;
        for (auto e : *n) {
            auto dst = e->nxt->n;
            if (dst->invalid())
                continue;
            bool ok = true;
            for (auto h : *n) {
                auto v = h->nxt->n;
                if (v != e->prv->n && v != e->j->prv->n)
                    for (auto j : *dst)
                        if (j->nxt->n == v)
                            ok = false;
                if (v != dst && h->prv->n != dst && cross({pos(dst), pos(v), pos(h->prv->n)}) <= 1.)
                    ok = false;
            }
            if (!ok)
                continue;
            Patch old, trial;
            collapseTrial(e, old, trial, blocked != nullptr);
            auto s = trialScore(old, trial, blocked ? 0 : 1);
            double merit = blocked ? s.pay : s.delta + .45 * s.pay;
            merit += velocity::change(old, trial);
            if (merit < best) {
                best = merit;
                chosen = e;
            }
        }
    }
    return chosen;
}

#include "video-split-audit.h"
void collapseNode(Edge *remove) {
    Node *src = remove->n, *dst = remove->nxt->n;
    editable.erase(src);
    newborn.erase(src);
    originalNodes.erase(src);
    if (!com->merge_edge(remove))
        throw std::runtime_error("merge");
    splitAudit::merge(src, dst);
    // Consec may keep the moving node's allocation on contact.
    // Follow the identity at the destination regardless of allocation.
    if (dst->invalid()) {
        if (editable.erase(dst))
            editable.insert(src);
        if (newborn.erase(dst))
            newborn.insert(src);
        else {
            originalNodes.emplace(src, std::move(originalNodes.at(dst)));
            originalNodes.erase(dst);
        }
    }
}
// Score a collapse without refitting colors. Only the removed corner is
// replaced, using the closer of the two destination colors on this edge.
bool transportedTrial(Edge *e, Patch &trial) {
    auto n = e->n, dst = e->nxt->n;
    if (dst->invalid())
        return false;
    for (auto h : *n) {
        auto v = h->nxt->n;
        if (v != e->prv->n && v != e->j->prv->n)
            for (auto j : *dst)
                if (j->nxt->n == v)
                    return false;
        if (v == dst || h->prv->n == dst)
            continue;
        Points p{pos(dst), pos(v), pos(h->prv->n)};
        if (cross(p) <= 1.)
            return false;
    }
    for (auto h : *n) {
        if (h->nxt->n == dst || h->prv->n == dst)
            continue;
        trial.emplace_back(h, Points{pos(dst), pos(h->nxt->n), pos(h->prv->n)}, true);
        auto a = e->nxt->c, b = e->j->c;
        auto c = (h->c - a).dot() < (h->c - b).dot() ? a : b;
        trial.back().color[0] = {c.r, c.g, c.b};
    }
    return true;
}

// Evaluate all interior stars on equal terms. A freshly split contour
// can have high contrast yet still be cheap to collapse along the chord.
void pruneTransport(int remaining) {
    while (remaining > 0) {
        std::vector<std::pair<double, Edge *>> ranked;
        for (auto n : com->ns) {
            if (n->type_() != Node::Floating)
                continue;
            Patch old;
            for (auto h : *n)
                old.push_back(current(h));
            Edge *choice = nullptr;
            double best = 1e30;
            for (auto e : *n) {
                Patch trial;
                if (!transportedTrial(e, trial))
                    continue;
                auto score = trialScore(old, trial, 0);
                double merit = score.delta + .45 * score.pay;
                merit += velocity::change(old, trial);
                if (merit < best) {
                    best = merit;
                    choice = e;
                }
            }
            if (choice)
                ranked.emplace_back(best + (activity::star(n) ? 0. : 1e20), choice);
        }
        std::stable_sort(ranked.begin(), ranked.end(), [](auto a, auto b) { return a.first < b.first; });
        // Select disjoint stars before mutating any edge pointers.
        std::unordered_set<Node *> occupied;
        std::vector<Edge *> selected;
        for (auto [score, e] : ranked) {
            bool overlap = occupied.count(e->n);
            for (auto h : *e->n)
                if (occupied.count(h->nxt->n))
                    overlap = true;
            if (overlap)
                continue;
            occupied.insert(e->n);
            for (auto h : *e->n)
                occupied.insert(h->nxt->n);
            selected.push_back(e);
            if (int(selected.size()) == remaining)
                break;
        }
        if (selected.empty())
            throw std::runtime_error("no valid post-transport collapse");
        for (auto e : selected) {
            Patch old, trial;
            for (auto h : *e->n)
                old.push_back(current(h));
            if (!transportedTrial(e, trial))
                throw std::runtime_error("collapse conflict");
            transferCost += trialScore(old, trial, 0).pay;
            collapseNode(e);
            commit(old, trial);
            --remaining;
            ++pairs;
        }
        com->waste();
    }
}

struct Forecast {
    Node *node, *a, *b;
    Vec2 start;
    Contour contour;
    double bend, predicted, cost;
    bool tearBirth = false;
};

#include "video-split.h"
#include "video-growth.h"
#include "video-temporal.h"
#include "video-hygiene.h"
#include "video-common-rule.h"
#include "video-merge-trial.h"
#include "video-decimate.h"
#include "video-residual.h"

// Approximate transported pixel loss inside a patch. Combine both sides
// before squaring. At its outer boundary use the covered fraction only.
double projectedLoss(const Patch &patch) {
    std::vector<int> ids;
    ++generation;
    for (auto &f : patch)
        for (auto &r : f.rows) {
            if (stamp[r.id] != generation) {
                stamp[r.id] = generation;
                saved[r.id] = {};
                ids.push_back(r.id);
            }
            for (int i = 0; i < 3; i++)
                for (int k = 0; k < 3; k++)
                    saved[r.id][k] += r.w[i] * (f.color[i][k] - image[r.id][k]);
        }
    double sum = 0;
    for (int id : ids)
        if (metric::mix)
            sum += metric::energy(saved[id]);
        else
            for (double x : saved[id])
                sum += x * x;
    return sum;
}

struct Proposal {
    Edge *edge;
    std::array<Node *, 4> nodes;
    Contour contour;
    double score, bend, gain, effect;
};

std::vector<Forecast> prepareRefract(int mode, int expansion, bool sharedBudget) {
    std::vector<Proposal> proposals;
    std::unordered_map<Node *, Vec2> transported;
    double distance = 0;
    for (auto n : com->ns) {
        auto d = n->type_() == Node::Floating ? displacement(n) : Vec2(0, 0);
        transported[n] = pos(n) + d;
        distance += length(d);
    }
    int budget = std::clamp(2 + int(distance / 290), 2, 12);
    if (mode >= 3 && !expansion)
        budget /= 2;
    if (expansion)
        budget = sharedBudget ? std::min(budget, expansion) : expansion;
    for (auto t : com->ts)
        for (auto e : *t) {
            if (!e->first_half() || jpadding(e))
                continue;
            auto j = e->j;
            Vec2 x = pos(e->n), y = pos(j->n), mid = (x + y) * .5;
            if (length(x - y) < 8 || cross(corners(t)) < 4 || cross(corners(j->t)) < 4)
                continue;
            Vec2 a = transported[e->n], b = transported[j->n], c = transported[e->prv->n],
                 d = transported[j->prv->n];
            Vec2 q = mid + sampleFlow(mid);
            double bend = length(q - (a + b) * .5);
            if (bend < .25 ||
                std::min({cross({a, q, c}), cross({q, b, c}), cross({q, a, d}), cross({q, d, b})}) < 1.)
                continue;
            auto info = splitContour(e);
            double score = bend * info.strength;
            if (score < .1)
                continue;
            proposals.push_back({e, {e->n, j->n, e->prv->n, j->prv->n}, info, score, bend, 0, 0});
        }
    auto byScore = [](auto &a, auto &b) { return a.score > b.score; };
    std::stable_sort(proposals.begin(), proposals.end(), byScore);
    if (proposals.size() > size_t(8 * budget))
        proposals.resize(8 * budget);
    for (auto &p : proposals) {
        auto e = p.edge;
        Vec2 mid = (pos(e->n) + pos(e->j->n)) * .5, q = mid + sampleFlow(mid);
        Patch straight, bent;
        for (auto h : {e, e->j}) {
            Vec2 a = transported[h->n], b = transported[h->nxt->n], c = transported[h->prv->n];
            straight.emplace_back(h, Points{a, b, c}, true);
            bent.emplace_back(h, Points{a, q, c}, true);
            bent.emplace_back(h, Points{q, b, c}, true);
            for (int k = 0; k < 3; k++)
                bent[bent.size() - 2].color[1][k] = bent.back().color[0][k] = (h->c[k] + h->nxt->c[k]) * .5;
        }
        p.gain = projectedLoss(straight) - projectedLoss(bent);
        // For pure flow use the magnitude of the predicted visual change
        // as a budget, without consulting the target for its sign.
        p.effect = mode == 1 ? trialScore(straight, bent, 0).pay : p.gain;
        if (mode >= 2)
            p.score *= std::max(0., p.gain);
    }
    std::stable_sort(proposals.begin(), proposals.end(), byScore);
    std::vector<Forecast> result;
    // Plan non-overlapping operations on the original mesh. No exemption
    // survives this batch. The regular recycle pass can remove a new node.
    std::unordered_set<Node *> touched;
    for (auto &p : proposals) {
        if (int(result.size()) >= budget)
            break;
        if (p.score <= 0 ||
            std::any_of(p.nodes.begin(), p.nodes.end(), [&](Node *n) { return touched.count(n); }))
            continue;
        if (expansion) {
            if (p.effect <= .05)
                continue;
            Node *fresh = com->split_edge(p.edge, .5);
            if (!fresh)
                continue;
            newborn.insert(fresh);
            touched.insert(p.nodes.begin(), p.nodes.end());
            result.push_back({fresh, p.nodes[0], p.nodes[1], pos(fresh), p.contour, p.bend, p.gain, 0});
            continue;
        }
        auto blocked = touched;
        blocked.insert(p.nodes.begin(), p.nodes.end());
        Edge *remove = cheapStar(&blocked);
        if (!remove)
            continue;
        Patch old, merged;
        collapseTrial(remove, old, merged, true);
        auto cost = trialScore(old, merged, 0).pay;
        if (p.effect <= cost + .05)
            continue;
        Node *fresh = com->split_edge(p.edge, .5);
        if (!fresh)
            continue;
        newborn.insert(fresh);
        touched.insert(p.nodes.begin(), p.nodes.end());
        touched.insert(fresh);
        touched.insert(remove->n);
        for (auto h : *remove->n)
            touched.insert(h->nxt->n);
        collapseNode(remove);
        for (auto &f : merged)
            f.commit();
        result.push_back({fresh, p.nodes[0], p.nodes[1], pos(fresh), p.contour, p.bend, p.gain, cost});
        ++pairs;
        transferCost += cost;
    }
    com->waste();
    return result;
}

// Hold other nodes and all transported colors fixed, then move the new
// node back to the transported chord midpoint if the star stays valid.
void measureRefract(int frame, const std::vector<Forecast> &batch, std::ostream &births, int extra) {
    std::vector<std::pair<Vec2i, std::string>> records;
    std::ostringstream line;
    for (auto &v : batch) {
        if (!v.a) {
            Vec2 q = pos(v.node);
            line << frame << "," << v.start.x << "," << H - v.start.y << "," << q.x << "," << H - q.y
                 << ",,,,0," << (v.tearBirth ? "tear" : "temporal") << ",,," << v.cost << ",,";
            records.emplace_back(v.node->cp, line.str());
            line.str("");
            continue;
        }
        Vec2 q = pos(v.node), straight = (pos(v.a) + pos(v.b)) * .5;
        Patch old, trial;
        bool valid = true;
        for (auto h : *v.node) {
            Points triangle{straight, pos(h->nxt->n), pos(h->prv->n)};
            if (cross(triangle) <= 1e-6) {
                valid = false;
                break;
            }
            old.push_back(current(h));
            trial.emplace_back(h, triangle, true);
        }
        line << frame << "," << v.start.x << "," << H - v.start.y << "," << q.x << "," << H - q.y << ","
             << v.contour.jump << "," << v.contour.angle << "," << v.contour.strength << ",0,flow," << v.bend
             << "," << v.predicted << "," << v.cost << "," << length(q - straight) << ",";
        if (valid)
            line << trialScore(old, trial, 0).delta;
        records.emplace_back(v.node->cp, line.str());
        line.str("");
    }
    // Collapses never move their destinations. Track by exact grid
    // position because Consec can swap allocations during a merge.
    if (extra)
        pruneTransport(extra);
    for (auto &[cp, row] : records) {
        births << row << ",";
        if (extra)
            births << std::any_of(newborn.begin(), newborn.end(), [&](Node *n) { return n->cp == cp; });
        births << "\n";
    }
}

// Incoming flow lives on the previous frame. Approximate the inverse
// warp along a candidate edge and measure outward flux across a small box.
// Average three samples per side to suppress isolated flow outliers.
double opening(Vec2 mid) {
    Vec2 p = mid - sampleFlow(mid);
    constexpr double r = 8;
    if (std::min({p.x, p.y, W - p.x, H - p.y}) <= r)
        return 0;
    auto raw = [](Vec2 q) { return flow[int(q.y) * W + int(q.x)]; };
    double flux = 0;
    for (double t : {-r * .75, 0., r * .75}) {
        flux += raw(p + Vec2(r, t))[0] - raw(p + Vec2(-r, t))[0];
        flux += raw(p + Vec2(t, r))[1] - raw(p + Vec2(t, -r))[1];
    }
    return std::clamp(flux / (6 * r), 0., .20);
}

void recycle(int frame, std::ostream &births, bool legacy, int early, int mode) {
    auto edges = candidates();
    // Distribute a small number of trials across the highest-error edges.
    int budget = std::clamp(2 + int(flowDistance / 290), 2, 12) - early;
    for (int pass = 0; pass < budget; pass++) {
        bool motion = (mode == 3 || mode == 5) && pass < (budget + 1) / 2;
        std::unordered_map<Edge *, double> fractions;
        if (motion) {
            for (auto &[rank, e] : edges) {
                Vec2 a = pos(e->n), b = pos(e->j->n);
                double len = length(b - a);
                if (len < 8)
                    continue;
                double best = 0, fraction = .5;
                int steps = mode == 5 ? 1 : std::clamp(int(len / 8), 1, 24);
                for (int i = 1; i < 2 * steps; ++i) {
                    double u = double(i) / (2 * steps);
                    double rate = opening(a + (b - a) * u);
                    if (rate > best) {
                        best = rate;
                        fraction = u;
                    }
                }
                fractions[e] = fraction;
                rank *= (mode == 5 ? .002 : .0003) + best * best;
            }
            std::stable_sort(edges.begin(), edges.end(), [](auto a, auto b) { return a.first > b.first; });
        }
        Edge *remove = cheapStar(nullptr, legacy);
        if (!remove)
            break;
        std::unordered_set<Node *> forbidden;
        for (auto e : *remove->n)
            forbidden.insert(e->nxt->n);
        forbidden.insert(remove->n);
        Patch low, merged;
        collapseTrial(remove, low, merged);
        auto cost = trialScore(low, merged, 1);
        double threshold = .08 + std::max(0., cost.delta + .45 * cost.pay + velocity::change(low, merged));
        double best = 0;
        constexpr double penalty = .25;
        Edge *cut = nullptr;
        double split = .5;
        Vec2i dest;
        Patch chosen, original;
        int tried = 0;
        for (auto [rank, e] : edges) {
            Edge *j = e->j;
            if (forbidden.count(e->n) || forbidden.count(j->n) || forbidden.count(e->prv->n) ||
                forbidden.count(j->prv->n))
                continue;
            Vec2 a = pos(e->n), b = pos(j->n), c = pos(e->prv->n), d = pos(j->prv->n);
            if (length(b - a) < 8)
                continue;
            if (++tried > 9)
                break;
            Patch old;
            old.push_back(current(e));
            old.push_back(current(j));
            double u = motion ? fractions.at(e) : .5;
            Vec2 mid = a * (1 - u) + b * u;
            for (double shift : {-2., 2., -.6, .6, 0.}) {
                if ((!motion || mode == 5) && !shift)
                    continue;
                Vec2 q = pixel(grid(mid + normal(b - a) * (shift / length(b - a))));
                if (std::min({cross({a, q, c}), cross({q, b, c}), cross({q, a, d}), cross({q, d, b})}) < 1.)
                    continue;
                Patch trial;
                auto side = [&](Edge *h, Vec2 x, Vec2 y, Vec2 z, double t) {
                    // Two independent split colors preserve a preexisting line.
                    trial.emplace_back(h, Points{x, q, z}, true);
                    trial.emplace_back(h, Points{q, y, z}, true);
                    for (int k = 0; k < 3; k++)
                        trial[trial.size() - 2].color[1][k] = trial.back().color[0][k] =
                            h->c[k] * (1 - t) + h->nxt->c[k] * t;
                };
                side(e, a, b, c, u);
                side(j, b, a, d, 1 - u);
                auto s = trialScore(old, trial, .55);
                double gain = -s.delta - penalty * s.pay - threshold - velocity::change(old, trial);
                if (gain > best) {
                    best = gain;
                    cut = e;
                    split = u;
                    dest = grid(q);
                    original = old;
                    chosen = std::move(trial);
                }
            }
        }
        if (!cut)
            break;
        // Score the pair jointly: spatially disjoint stars can share pixels.
        for (auto &f : low)
            original.push_back(std::move(f));
        for (auto &f : merged)
            chosen.push_back(std::move(f));
        auto joint = trialScore(original, chosen, 0);
        if (joint.delta + penalty * joint.pay + velocity::change(original, chosen) >= -.05)
            break;
        double birthDelta = 0;
        for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 3; ++k) {
                auto &side = original[i / 2].color;
                double t = i < 2 ? split : 1 - split;
                double midpoint = side[0][k] * (1 - t) + side[1][k] * t;
                double change = chosen[i].color[1 - i % 2][k] - midpoint;
                birthDelta += change * change;
            }
        auto info = splitContour(cut);
        Vec2 mid = pos(cut->n) * (1 - split) + pos(cut->j->n) * split;
        auto j = cut->j;
        collapseNode(remove);
        auto fresh = com->split_edge(cut, 1 - split);
        if (!fresh)
            throw std::runtime_error("split");
        newborn.insert(fresh);
        // New faces are (a,m,c), (m,b,c), (m,a,d), (m,d,b).
        chosen[1].edge = cut->nxt->j->nxt;
        // side(j) used (b,m,d) and (m,a,d); rotate (b,m,d) to (m,d,b).
        std::swap(chosen[2], chosen[3]);
        chosen[2].edge = j;
        chosen[3].edge = j->prv->j;
        if (fresh->cp != dest && com->move_consec(*fresh, dest) != Core::NoFlip)
            throw std::runtime_error("split motion");
        for (auto &f : original)
            f.apply(-1);
        for (auto &f : chosen)
            f.apply(1);
        std::rotate(chosen[3].color.begin(), chosen[3].color.begin() + 1, chosen[3].color.end());
        for (auto &f : chosen)
            f.commit();
        com->waste();
        transferCost += joint.pay;
        births << frame << "," << mid.x << "," << H - mid.y << "," << pixel(dest).x << ","
               << H - pixel(dest).y << "," << info.jump << "," << info.angle << "," << info.strength << ","
               << 255 * std::sqrt(birthDelta / 12) << (motion ? ",opening" : ",fit") << ",,,,,,\n";
        ++pairs;
        if (pass + 1 < budget)
            edges = candidates();
    }
}

void check(int extra = 0) {
    int n = 0, f = 0;
    int64_t area = 0;
    for (auto node : com->ns) {
        ++n;
        if (node->entry()->n != node)
            throw std::runtime_error("entry");
    }
    for (auto t : com->ts) {
        ++f;
        auto a = Vec2i::area(t->a.n->cp, t->b.n->cp, t->c.n->cp);
        if (a <= 0)
            throw std::runtime_error("nonpositive");
        area += a;
        for (auto e : *t)
            if (!e->j || e->j->j != e || e->j->n != e->nxt->n || e->j->nxt->n != e->n)
                throw std::runtime_error("twin");
    }
    if (n != target + extra || area != 8LL * com->canvas().x * com->canvas().y)
        throw std::runtime_error("budget or area");
    int border = 0;
    for (auto node : com->ns)
        if (node->type_() != Node::Floating)
            border++;
    if (f != 2 * n - 2 - border)
        throw std::runtime_error("Euler");
}

#include "video-sliced.h"

void save(int frame) {
    check();
    std::ostringstream key;
    key << std::setw(4) << std::setfill('0') << frame;
    std::string base = "qua/" + key.str();
    for (auto t : com->ts)
        t->color = (t->a.c + t->b.c + t->c.c) / 3.;
    for (auto n : com->ns) {
        Vec3 sum(0.);
        int count = 0;
        for (auto e : *n)
            if (!epadding(e)) {
                sum += e->c;
                count++;
            }
        n->color = sum / double(count);
    }
    com->color_to_line();
    if (!State::export_to(*com, base + ".qua"))
        throw std::runtime_error("export");
}
} // namespace

int main(int argc, char **argv) {
    srand(42);
    Root::init_mpzs();
    view = new Camera();
    VideoParams params;
    if (!edgeStudy.empty()) {
        if (!contourBirths || (edgeStudy!="color" && edgeStudy!="motion" &&
            edgeStudy!="mixed" && edgeStudy!="extra" && !(growth::studio && edgeStudy=="off")))
            throw std::runtime_error("invalid edge study");
        edgeAudit.open("edges.csv");
        edgeAudit << "frame,x,y,color,motion,extra,length,jump\n";
        motionAudit.open("blocked.csv");
        motionAudit << "frame,x,y,wanted,reasons\n" << std::setprecision(12);
    }
    std::ofstream kineticLog;
    if (!kinetic::mode.empty()) {
        if ((!kinetic::direct && kinetic::mode!="area") || !contourBirths ||
            !std::getenv("VIDEO_PURE") || !params.unified || params.correction)
            throw std::runtime_error("Consec study requires pure E, contour births and no extra correction");
        kineticLog.open("kinetic.csv");
        kineticLog << "frame,chains,contacts,inactive\n";
    }
    std::ofstream populations;
    if (populationStudy) {
        if ((!params.nodeSplit && !growth::studio) || params.expansion || !std::getenv("VIDEO_LAYER_SCORE"))
            throw std::runtime_error("population study requires motion splits and no temporary budget");
        populations.open("counts.txt");
        if (!growth::studio) splitAudit::details.open("lineage.csv");
        splitAudit::details << "frame,id,birth,px,py,qx,qy,adjacent,pc,pm,qc,qm,needle,exit,phase\n";
    }
    W = params.width;
    H = params.height;
    target = params.nodes;
    allowCrossing = params.crossings;
    metric::mix = params.luma / 100.;
    retention = params.retention;
    const bool useTransport = params.correction >= 2;
    std::ofstream slicedLog;
    if (params.correction >= 3) {
        slicedLog.open("sliced.csv");
        slicedLog << "frame,scale,before_rmse,trial_rmse,flips,accepted\n";
    }
    const bool extraGradient = params.correction == 1;
    std::ofstream vectors;
    if (useTransport) {
        vectors.open("transport.csv");
        vectors << "frame,x,y,dx,dy,accepted\n";
    }
    const bool sharedBudget = std::getenv("VIDEO_SHARED_BUDGET") != nullptr;
    std::ofstream births("births.csv");
    births << "frame,x,y,dest_x,dest_y,jump_rgb,angle_deg,strength,birth_rgb_rms,method,predicted_bend,"
              "predicted_gain,collapse_cost,actual_bend,actual_gain,kept_after_prune\n";
    if (!growth::studio && params.nodeSplit && (populationStudy || std::getenv("VIDEO_SPLIT_AUDIT"))) {
        splitAudit::out.open("pairs.csv");
        splitAudit::out << "pair,birth,frame,phase,px,py,qx,qy,gap\n" << std::setprecision(12);
    }
    velocity::active = params.refract == 7;
    unified = params.unified;
    velocity::points = params.points;
    sampleTransport = velocity::points || std::getenv("VIDEO_SAMPLE_TRANSPORT");
    velocity::voteWeight = params.voteWeight;
    velocity::veto = params.veto;
    velocity::coherence = params.coherence / 100.;
    velocity::density = params.density;
    if (std::getenv("VIDEO_VELOCITY_CONTROL"))
        velocity::weight = velocity::voteWeight = 0;
    std::ofstream field;
    if (velocity::active) {
        velocity::backward.resize(W * H);
        field.open("velocity.csv");
        field << "frame,ax,ay,bx,by,cx,cy,vx,vy,sse";
        if (unified)
            field << ",avx,avy,bvx,bvy,cvx,cvy";
        field << "\n" << std::setprecision(12);
    }
    flow.resize(W * H);
    saved.resize(W * H);
    stamp.resize(W * H);
    image.resize(W * H);
    residual.resize(W * H);
    pure::enabled = std::getenv("VIDEO_PURE") != nullptr;
    if (pure::enabled) {
        if (!velocity::active || unified != velocity::points || retention || params.expansion ||
            params.correction || (params.changedOnly && !kinetic::positiveDiagonals) || params.luma || params.coherence)
            throw std::runtime_error("unsupported pure comparison settings");
        sampleTransport = true;
    }
    if (const char *mode = std::getenv("VIDEO_DIRECT")) {
        const std::string method(mode);
        velocity::direct::neighbors = method == "neighbors";
        if (!pure::enabled || !unified ||
            (!velocity::direct::neighbors && method != "search" && method != "zero"))
            throw std::runtime_error("VIDEO_DIRECT requires pure E and search, neighbors or zero");
        velocity::direct::enabled = true;
        velocity::direct::search = method != "zero";
        sampleTransport = false;
    }
    if (nullspace::enabled && (!pure::enabled || !unified || velocity::coherence))
        throw std::runtime_error("nullspace requires pure E without coherence");
    decimation::init();
    interior::init();
    observations::model = pure::enabled && unified ? observations::Center : observations::Average;
    com = State::load_from("initial.qua");
    if (!com)
        throw std::runtime_error("initial");
    unit = 2. * com->canvas().x / W;
    std::ifstream in("frames.bin", std::ios::binary);
    std::vector<unsigned char> data(3 * W * H);
    std::cout << "frame,flow_px,subdivisions,crossings,corrections,diagonals,transfers,passes,prev_rmse,"
                 "advected_rmse,final_rmse,diagonal_change,transfer_change,seconds,moved_nodes,unchanged_"
                 "moved,reused_moved,extra_nodes,kept_after_prune,expanded_rmse,rgb_rmse,luma_rmse,"
                 "correction_flips,transport_moves,transport_flips,transport_gain,change_rmse,track_fraction,"
                 "diagonal_trials,motion_enabled,motion_image_worse,motion_vetoed"
              << std::endl;
    for (int frame = 0; frame < (argc > 1 ? std::stoi(argv[1]) : 100000); frame++) {
        auto start = Clock::now();
        if (!in.read((char *)data.data(), data.size())) {
            if (!in.eof() || in.gcount() || frame == 0)
                throw std::runtime_error("frame input");
            break;
        }
        if (velocity::direct::enabled) velocity::direct::previous = image;
        if (params.changedOnly)
            activity::update(data);
        for (int i = 0; i < W * H; i++)
            for (int k = 0; k < 3; k++)
                image[i][k] = data[i * 3 + k] / 255.;
        kinetic::chains = kinetic::contacts = kinetic::inactive = 0;
        moves = crossings = diags = pairs = shortened = 0;
        diagonalStats = {};
        flowDistance = diagCost = transferCost = 0;
        correctionFlips = transportMoves = transportFlips = 0;
        transportGain = 0;
        snapshot();
        if (!frame && pure::enabled) colors(1);
        double before = colors(0), ad = before;
        int passes = 0, extra = 0, kept = 0;
        double expandedLoss = 0;
        if (frame) {
            if (!velocity::direct::enabled && !in.read((char *)flow.data(), flow.size() * sizeof(flow[0])))
                throw std::runtime_error("flow");
            std::vector<Forecast> batch;
            velocity::source = true;
            if (!velocity::direct::enabled && velocity::active &&
                !in.read((char *)velocity::backward.data(), flow.size() * sizeof(flow[0])))
                throw std::runtime_error("reverse flow");
            if (!velocity::direct::enabled) velocity::prepareHistory();
            auditFrame = splitAudit::frame = frame;
            torn.clear();
            velocity::fitSource();
            if ((params.nodeSplit || std::getenv("VIDEO_LAYER_SCORE")) && velocity::points && !velocity::direct::enabled)
                for (auto t:com->ts)
                    velocity::assign(&t->a,velocity::fit(current(&t->a)));
            if (velocity::coherence)
                colors(0);
            if (params.refract >= 6)
                batch = temporal::prepare(params.expansion, params.nodeSplit);
            else if (params.refract)
                batch = prepareRefract(params.refract, params.expansion, sharedBudget);
            if (freeNodes) target += int(batch.size());
            if (params.expansion)
                extra = int(batch.size());
            splitAudit::observe("before");
            advect();
            splitAudit::observe("transport");
            velocity::source = false;
            if (velocity::direct::enabled) velocity::direct::prepare();
            check(extra);
            if (!batch.empty()) {
                colors(0);
                expandedLoss = velocity::imageLoss();
                measureRefract(frame, batch, births, extra);
                if (extra) {
                    kept = int(newborn.size());
                    check();
                }
            }
            if (useTransport || extraGradient) {
                if (batch.empty())
                    colors(0);
                double initial = loss();
                if (params.correction >= 3)
                    sliced::run(frame, params.correction, vectors, slicedLog);
                else if (useTransport)
                    for (auto &proposal : videoTransport::plan()) {
                        auto n = proposal.node;
                        auto p = pos(n);
                        bool accepted = tryStep(n, proposal.offset, transportFlips);
                        auto d = accepted ? pos(n) - p : proposal.offset;
                        vectors << frame << "," << p.x << "," << H - p.y << "," << d.x << "," << -d.y << ","
                                << accepted << "\n";
                        transportMoves += accepted;
                    }
                else
                    correct(1.5);
                transportGain = initial - loss();
                if (transportGain < -1e-6)
                    throw std::runtime_error("transport increased loss");
                check();
            }
            double predicted = loss();
            if (velocity::coherence)
                ad = velocity::imageLoss();
            double measuredAd = colors(retention ? 0 : .64);
            if (!velocity::coherence)
                ad = measuredAd;
            if ((extra || useTransport || extraGradient) && std::abs(predicted - measuredAd) > 1e-5)
                throw std::runtime_error("post-transport mismatch");
            if (frame == 1 && std::getenv("VERIFY_GRADIENT"))
                verifyGradient();
            for (int i = 0; i < 3; i++) {
                double prev = loss();
                correct(1.65 / (1 + i), velocity::active);
                if (!i) {
                    if (retention)
                        colors(1, true);
                    diagonals(params.motionOnly, params.motionFloor);
                    if (!freeNodes) recycle(frame, births, params.refract == 0,
                            params.expansion && !sharedBudget ? 0 :
                                (params.expansion ? pairs : (pairs + params.density - 1) / params.density),
                            params.refract);
                }
                double predicted = loss();
                double measured = colors(.68);
                if (std::abs(predicted - measured) > 1e-5)
                    throw std::runtime_error("patch mismatch");
                if (!i && !interior::mode.empty()) interior::insert(frame,temporal::remaining,births);
                ++passes;
                if ((prev - loss()) < .015 * prev)
                    break;
            }
        }
        splitAudit::phase = "hygiene";
        int merged=0;
        if (frame && std::getenv("VIDEO_LAYER_SCORE") && !std::getenv("VIDEO_SKIP_HYGIENE") &&
            (!std::getenv("VIDEO_ELK_BRANCH") || frame > 230)) {
            merged=hygiene::sweep(frame,births);
            if (!decimation::mode.empty())
                merged=decimation::sweep(frame,merged,births);
        }
        if (merged) {
            colors(0);
            if (nullspace::enabled) {
                for (auto t : com->ts) {
                    auto f = current(&t->a);
                    nullspace::refine(f);
                    f.commit();
                }
            }
        }
        if (frame && velocity::active)
            velocity::record(field, frame);
        if (velocity::coherence) {
            if (frame) {
                image.swap(velocity::original);
                colors(0);
            }
        }
        if (velocity::active)
            velocity::previousError = residual;
        save(frame);
        if (kineticLog.is_open()) kineticLog << frame << "," << kinetic::chains << "," << kinetic::contacts << "," << kinetic::inactive << std::endl;
        if (populationStudy) {
            populations << target << std::endl;
            splitAudit::measure();
        }
        splitAudit::observe("final");
        splitAudit::phase = "budget";
        std::cout << frame << "," << flowDistance << "," << shortened << "," << crossings << "," << moves
                  << "," << diags << "," << pairs << "," << passes << "," << rmse(before) << "," << rmse(ad)
                  << "," << rmse(loss()) << "," << rmse(diagCost) << "," << rmse(transferCost) << ","
                  << std::chrono::duration<double>(Clock::now() - start).count();
        reportColors(std::cout);
        std::cout << "," << extra << "," << kept << ",";
        if (extra)
            std::cout << rmse(expandedLoss);
        double rgb = 0, light = 0;
        for (auto &v : residual) {
            rgb += metric::norm2(v);
            light += std::pow(metric::luma(v), 2);
        }
        std::cout << "," << rmse(rgb) << "," << rmse(3 * light) << "," << correctionFlips << ","
                  << transportMoves << "," << transportFlips << "," << transportGain << ",";
        if (!velocity::valid.empty()) {
            double change = 0;
            for (int id : velocity::valid)
                for (int k = 0; k < 3; ++k) {
                    double diff = residual[id][k] - velocity::tracked[id][k];
                    change += diff * diff;
                }
            std::cout << 255 * std::sqrt(change / (3. * velocity::valid.size()));
        }
        std::cout << "," << double(velocity::valid.size()) / (W * H) << ","
                  << diagonalStats.tested << "," << diagonalStats.enabled << ","
                  << diagonalStats.imageWorse << "," << diagonalStats.vetoed << std::endl;
    }
    return 0;
}
