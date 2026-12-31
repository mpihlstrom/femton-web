#pragma once
// Fit of an opaque sRGB image to Femton's planar half-edge surface.
#include "globals.h"
#include "complex/image_mesh.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace {
using RGB = std::array<double, 3>;
using Points = std::array<Vec2, 3>;
int W, H;
std::vector<RGB> image;
double unit;
double areaWeight = 0;
constexpr double unbounded = std::numeric_limits<double>::infinity();
Vec2 pos(Node *n) { return Vec2(n->cp) / unit + Vec2(W * .5, H * .5); }
Points corners(Tri *t) { return {pos(t->a.n), pos(t->b.n), pos(t->c.n)}; }
double cross(const Points &p) { return (p[1] - p[0]) ^ (p[2] - p[0]); }
Vec2 normal(Vec2 d) { return Vec2(d.y, -d.x); }

// Split a convex polygon by an axis-aligned line. Triangle clipped to a
// rectangle has at most seven corners. Keep coordinates in pixel units.
struct Poly {
    Vec2 p[12];
    int n = 0;
    template <bool X> void cut(double limit, bool below) {
        if (!n)
            return;
        Vec2 out[12], a = p[n - 1];
        int m = 0;
        double u = (X ? a.x : a.y) - limit;
        for (int i = 0; i < n; ++i) {
            Vec2 b = p[i];
            double v = (X ? b.x : b.y) - limit;
            if ((u < 0 && v > 0) || (v < 0 && u > 0))
                out[m++] = a + (b - a) * (u / (u - v));
            if (below ? v <= 0 : v >= 0)
                out[m++] = b;
            a = b;
            u = v;
        }
        n = m;
        std::copy_n(out, m, p);
    }
};

// Integrate constants and first moments exactly over each triangle/pixel
// intersection. Integral of an affine function = area times centroid value.
template <class F> void pixels(const Points &p, F consume) {
    int y0 = std::max(0, (int)std::floor(std::min({p[0].y, p[1].y, p[2].y})));
    int y1 = std::min(H, (int)std::ceil(std::max({p[0].y, p[1].y, p[2].y})));
    for (int y = y0; y < y1; ++y) {
        Poly row{{p[0], p[1], p[2]}, 3};
        row.cut<false>(y, false);
        row.cut<false>(y + 1, true);
        double lo = W, hi = 0;
        for (int k = 0; k < row.n; k++) {
            lo = std::min(lo, row.p[k].x);
            hi = std::max(hi, row.p[k].x);
        }
        for (int x = std::max(0, (int)std::floor(lo)); x < std::min(hi, double(W)); ++x) {
            Poly q = row;
            q.cut<true>(x, false);
            q.cut<true>(x + 1, true);
            double sum = 0;
            Vec2 v(0, 0);
            for (int i = 2; i < q.n; i++) {
                double d = (q.p[i - 1] - q.p[0]) ^ (q.p[i] - q.p[0]);
                v += (q.p[0] + q.p[i - 1] + q.p[i]) * d;
                sum += d;
            }
            if (sum > 1e-14)
                consume(y * W + x, sum * .5, v / (3 * sum));
        }
    }
}

struct Fit {
    double loss = 0;
    RGB c[3]{};
    Points grad{};
};

// Mass matrix = area/12 * (identity + all-ones). The box-constrained
// solution satisfies c_i = clamp(b_i - sum(c), 0, 1).
RGB solve(RGB b) {
    double s = (b[0] + b[1] + b[2]) * .25;
    if (*std::min_element(b.begin(), b.end()) < s || *std::max_element(b.begin(), b.end()) > s + 1) {
        double lo = 0, hi = 3;
        for (int i = 0; i < 42; ++i) {
            s = (lo + hi) * .5;
            double sum = 0;
            for (double x : b)
                sum += std::clamp(x - s, 0., 1.);
            if (sum > s)
                lo = s;
            else
                hi = s;
        }
    }
    for (double &x : b)
        x = std::clamp(x - s, 0., 1.);
    return b;
}

Fit fit(const Points &p, bool gradients = false, RGB *normalizedRhs = nullptr) {
    double det = cross(p);
    if (!(det > 0))
        throw std::runtime_error("inverted triangle");
    double mass = det / 24;
    Points g;
    for (int i = 0; i < 3; i++)
        g[i] = normal(p[(i + 1) % 3] - p[(i + 2) % 3]) / det;
    RGB rhs[3]{};
    Fit f;
    pixels(p, [&](int pixel, double a, Vec2 q) {
        double u = ((q - p[0]) & g[1]) * a, v = ((q - p[0]) & g[2]) * a;
        for (int k = 0; k < 3; k++) {
            double t = image[pixel][k];
            f.loss += a * t * t;
            rhs[k][0] += (a - u - v) * t;
            rhs[k][1] += u * t;
            rhs[k][2] += v * t;
        }
    });
    for (int k = 0; k < 3; k++) {
        RGB b = rhs[k];
        for (double &x : b)
            x /= mass;
        if (normalizedRhs) normalizedRhs[k] = b;
        RGB c = solve(b);
        double sum = c[0] + c[1] + c[2];
        Vec2 dc = g[0] * c[0] + g[1] * c[1] + g[2] * c[2];
        for (int i = 0; i < 3; i++) {
            f.c[i][k] = c[i];
            double mc = mass * (c[i] + sum);
            f.loss += c[i] * (mc - 2 * rhs[k][i]);
            f.grad[i] -= dc * (2 * (mc - rhs[k][i]));
        }
    }
    if (!gradients)
        return f;

    // Shape derivative: outward flux of squared residual per triangle.
    // Split at grid crossings. Two Gauss samples integrate the cubic
    // (linear corner weight times quadratic residual) on each segment.
    for (int i = 0; i < 3; i++) {
        int j = (i + 1) % 3;
        Vec2 d = p[j] - p[i], n = normal(d);
        auto first = [](double a, double b) {
            if (b == 0)
                return 2.;
            return ((b > 0 ? std::floor(a) + 1 : std::ceil(a) - 1) - a) / b;
        };
        double tx = first(p[i].x, d.x), ty = first(p[i].y, d.y);
        double t = 0;
        while (t < 1) {
            double end = std::min({tx, ty, 1.});
            double mid = (t + end) * .5, h = (end - t) * .5;
            Vec2 q = p[i] + d * mid;
            auto &target = image[std::clamp((int)q.y, 0, H - 1) * W + std::clamp((int)q.x, 0, W - 1)];
            for (double s : {mid - h / std::sqrt(3.), mid + h / std::sqrt(3.)}) {
                double e = 0;
                for (int k = 0; k < 3; k++) {
                    double r = (1 - s) * f.c[i][k] + s * f.c[j][k] - target[k];
                    e += r * r;
                }
                f.grad[i] += n * (h * e * (1 - s));
                f.grad[j] += n * (h * e * s);
            }
            t = end;
            if (tx <= t)
                tx += 1 / std::abs(d.x);
            if (ty <= t)
                ty += 1 / std::abs(d.y);
        }
    }
    return f;
}

// Local channel RMSE times area^(alpha/2), with area in resized pixels.
// At alpha=1 this is the root of the integrated loss per channel.
// Suppress cancellation noise on exact fits before scaling.
double localError(double loss, const Points &p) {
    double mse = loss / (1.5 * cross(p));
    if (mse < 1e-12)
        return 0;
    if (areaWeight == 1)
        return 255 * std::sqrt(loss / 3.);
    if (areaWeight != 0)
        mse *= std::pow(cross(p) * .5, areaWeight);
    return 255 * std::sqrt(mse);
}

// An accepted patch must improve the integral AND fit every new face.
// Include both sides when Consec crosses into an adjacent triangle.
bool addLoss(const Points &p, double bound, double &total) {
    double loss = fit(p).loss;
    total += loss;
    return bound == unbounded || localError(loss, p) <= bound;
}

using Faces = std::vector<Tri *>;
Faces faces() {
    Faces v;
    for (auto t : com->ts)
        v.push_back(t);
    return v;
}
struct Step {
    Node *n;
    Vec2i dest;
    Tri *across = nullptr;
};

// Proposals within each batch have disjoint triangle stars. Commit serially
// through Consec after checking actual integer positions and objective.
int descend(double radius, bool kinetic, int &crossings, double bound = unbounded,
            const std::unordered_set<Node *> &front = {}) {
    std::unordered_map<Node *, int> group;
    std::vector<std::vector<Step>> batches;
    for (auto n : com->ns) {
        if (n->type_() != Node::Floating || front.count(n))
            continue;
        std::vector<bool> used(batches.size() + 1);
        for (auto e : *n) {
            auto it = group.find(e->nxt->n);
            if (it != group.end())
                used[it->second] = true;
        }
        int k = std::find(used.begin(), used.end(), false) - used.begin();
        group[n] = k;
        if (k == (int)batches.size())
            batches.emplace_back();
        batches[k].push_back({n, n->cp});
    }
    int moved = 0;
    for (auto &batch : batches) {
#pragma omp parallel for schedule(dynamic, 8)
        for (int i = 0; i < (int)batch.size(); i++) {
            Node *n = batch[i].n;
            double loss = 0;
            Vec2 grad(0, 0);
            std::vector<Points> star;
            std::vector<Edge *> opposite;
            for (auto e : *n) {
                opposite.push_back(e->nxt->j);
                Points p{pos(n), pos(e->nxt->n), pos(e->prv->n)};
                star.push_back(p);
                auto f = fit(p, true);
                loss += f.loss;
                grad += f.grad[0];
            }
            double len = std::hypot(grad.x, grad.y);
            if (len < 1e-10)
                continue;
            for (double h = radius; h >= radius / 32; h *= .5) {
                Vec2i dest = n->cp - Vec2i((grad * (unit * h / len)).round());
                Vec2 q = Vec2(dest) / unit + Vec2(W * .5, H * .5);
                // A single transverse crossing of the opposite edge BC
                // replaces ABC, CBD with BDQ, DCQ. Compare on the union of
                // both patches, refitting colors on each side of the event.
                double change = -loss;
                Tri *across = nullptr;
                bool valid = true;
                for (size_t k = 0; k < star.size(); k++) {
                    Points p = star[k];
                    Vec2 a = p[0], b = p[1], c = p[2];
                    p[0] = q;
                    if (cross(p) >= .12) {
                        if (!addLoss(p, bound, change)) {
                            valid = false;
                            break;
                        }
                        continue;
                    }
                    Edge *other = opposite[k];
                    if (!kinetic || across || !other || other->t->invalid() || cross(p) >= 0 ||
                        cross({a, b, q}) <= 1e-8 || cross({a, q, c}) <= 1e-8) {
                        valid = false;
                        break;
                    }
                    if (front.count(other->prv->n)) {
                        valid = false;
                        break;
                    }
                    Vec2 d = pos(other->prv->n);
                    if (cross({b, d, q}) < .12 || cross({d, c, q}) < .12) {
                        valid = false;
                        break;
                    }
                    across = other->t;
                    double replacement = 0;
                    if (!addLoss({b, d, q}, bound, replacement) || !addLoss({d, c, q}, bound, replacement)) {
                        valid = false;
                        break;
                    }
                    change += replacement - fit({c, b, d}).loss;
                }
                if (valid && change < -1e-10) {
                    batch[i].dest = dest;
                    batch[i].across = across;
                    break;
                }
            }
        }
        // A kinetic flip can reach beyond a star. Defer any conflicting
        // proposal to the next iteration, when its gradient is fresh.
        std::unordered_set<Tri *> changed;
        for (auto s : batch)
            if (s.dest != s.n->cp) {
                bool conflict = s.across && changed.count(s.across);
                for (auto e : *s.n)
                    if (changed.count(e->t))
                        conflict = true;
                if (conflict)
                    continue;
                for (auto e : *s.n)
                    changed.insert(e->t);
                if (s.across)
                    changed.insert(s.across);
                auto result = com->move_consec(*s.n, s.dest);
                if (result != (s.across ? Core::Flipped : Core::NoFlip))
                    throw std::runtime_error("unexpected Consec event");
                if (s.across)
                    ++crossings;
                moved++;
            }
    }
    return moved;
}

// Compare both diagonals after fitting each alternative. Skip overlapping
// changes within a sweep. Positive areas on both sides imply convexity.
int flips(double bound = unbounded, const std::unordered_set<Node *> &front = {}) {
    struct Swap {
        Edge *e;
        double gain = 0;
    };
    std::vector<Swap> candidates;
    for (auto t : com->ts)
        for (auto e : *t)
            if (e->j && !e->j->t->invalid() && e->first_half())
                candidates.push_back({e});
#pragma omp parallel for schedule(dynamic, 16)
    for (int i = 0; i < (int)candidates.size(); i++) {
        auto e = candidates[i].e;
        if (front.count(e->n) || front.count(e->nxt->n) ||
            front.count(e->prv->n) || front.count(e->j->prv->n))
            continue;
        Vec2 a = pos(e->n), b = pos(e->nxt->n), c = pos(e->prv->n), d = pos(e->j->prv->n);
        if (cross({a, d, c}) < .12 || cross({b, c, d}) < .12)
            continue;
        double left = 0, right = 0;
        if (addLoss({a, d, c}, bound, left) && addLoss({b, c, d}, bound, right))
            candidates[i].gain = fit({a, b, c}).loss + fit({b, a, d}).loss - left - right;
    }
    std::stable_sort(candidates.begin(), candidates.end(), [](auto a, auto b) { return a.gain > b.gain; });
    std::unordered_map<Tri *, bool> used;
    int count = 0;
    for (auto s : candidates) {
        if (s.gain < 1e-8)
            break;
        Edge *e = s.e;
        if (used[e->t] || used[e->j->t])
            continue;
        used[e->t] = used[e->j->t] = true;
        Core::dflip(e);
        count++;
    }
    return count;
}

double refit(int splits = 0, double *peak = nullptr) {
    auto tris = faces();
    std::vector<double> error(tris.size());
#pragma omp parallel for schedule(dynamic, 32)
    for (int i = 0; i < (int)tris.size(); i++) {
        auto t = tris[i];
        Fit f = fit(corners(t));
        error[i] = f.loss;
        int j = 0;
        for (auto e : *t) {
            auto c = f.c[j++];
            e->c = Col(c[0], c[1], c[2]);
        }
    }
    if (peak) {
        *peak = 0;
        for (size_t i = 0; i < tris.size(); ++i)
            *peak = std::max(*peak, localError(error[i], corners(tris[i])));
    }
    if (splits) {
        std::vector<int> order(tris.size());
        std::iota(order.begin(), order.end(), 0);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return error[a] > error[b]; });
        for (int i : order) {
            if (cross(corners(tris[i])) < 1)
                continue;
            if (com->split(*tris[i], Vec3(1. / 3)) && --splits == 0)
                break;
        }
    }
    return std::accumulate(error.begin(), error.end(), 0.);
}

// Predict both halves of a budget-neutral change using the same fitted
// integral as the line search. No mesh mutations during scoring.
struct Birth {
    Tri *t;
    double gain = -1;
};
struct Removal {
    Node *source;
    Edge *edge = nullptr;
    double cost = 0;
};
struct Transfers {
    int count = 0;
    double gain = 0;
};

// Shared structural proposal rules. Pixel observations may couple faces, so
// their callback evaluates and rechecks an entire patch against a live residual.
struct PatchModel {
    double (*birth)(Tri *);
    double (*collapse)(Edge *, double);
    bool (*transfer)(Edge *, Tri *, double);
};

std::vector<Birth> scoreBirths(double minCross = 1, const PatchModel *model = nullptr) {
    std::vector<Birth> births;
    for (auto t : com->ts)
        births.push_back({t});
#pragma omp parallel for schedule(dynamic, 32) if(!model)
    for (int i = 0; i < (int)births.size(); i++) {
        Tri *t = births[i].t;
        Points p = corners(t);
        if (cross(p) < minCross)
            continue;
        if (model) {
            births[i].gain = model->birth(t);
            continue;
        }
        // Match the rounded centroid produced by Complex::split.
        Vec2 m = (Vec2(t->a.n->cp) / 3. + Vec2(t->b.n->cp) / 3. + Vec2(t->c.n->cp) / 3.).round() / unit +
                 Vec2(W * .5, H * .5);
        double gain = fit(p).loss;
        for (int k = 0; k < 3; k++) {
            Points sub{p[k], p[(k + 1) % 3], m};
            if (cross(sub) < .12) {
                gain = -1;
                break;
            }
            gain -= fit(sub).loss;
        }
        births[i].gain = gain;
    }

    std::stable_sort(births.begin(), births.end(), [](auto a, auto b) { return a.gain > b.gain; });
    return births;
}

// A border node may only slide into the next node on its own side.
// The padding ring participates in the link check but has no image area.
std::vector<Removal> scoreRemovals(bool includeBorder, double tolerance = unbounded,
                                   const std::unordered_set<Node *> &protectedNodes = {}, const PatchModel *model = nullptr) {
    std::vector<Removal> removals;
    for (auto n : com->ns)
        if ((n->type_() == Node::Floating || (includeBorder && n->type_() == Node::Border)) &&
            !protectedNodes.count(n))
            removals.push_back({n});
#pragma omp parallel for schedule(dynamic, 8) if(!model)
    for (int i = 0; i < (int)removals.size(); i++) {
        auto &r = removals[i];
        double original = 0;
        for (auto e : *r.source)
            if (!model && !epadding(e))
                original += fit(corners(e->t)).loss;
        for (auto e : *r.source) {
            Node *dst = e->nxt->n;
            if (r.source->type_() == Node::Border && e != r.source->border())
                continue;
            if (dst->invalid() || (!includeBorder && dst->type_() != Node::Floating) || protectedNodes.count(dst))
                continue;
            // Link condition: only the two opposite vertices may be
            // common neighbors. Keep every surviving face positive.
            bool valid = true;
            double after = 0;
            for (auto h : *r.source) {
                Node *v = h->nxt->n;
                if (v != e->prv->n && v != e->j->prv->n) {
                    for (auto j : *dst)
                        if (j->nxt->n == v)
                            valid = false;
                }
                if (!valid)
                    break;
                if (epadding(h) || v == dst || h->prv->n == dst)
                    continue;
                Points q{pos(dst), pos(v), pos(h->prv->n)};
                if (cross(q) < .12) {
                    valid = false;
                    break;
                }
                if (model) continue;
                double loss = fit(q).loss;
                if (tolerance != unbounded && localError(loss, q) > tolerance) {
                    valid = false;
                    break;
                }
                after += loss;
            }
            if (valid && model) {
                after = model->collapse(e, tolerance);
                valid = std::isfinite(after);
            }
            if (valid && (!r.edge || after - original < r.cost)) {
                r.edge = e;
                r.cost = after - original;
            }
        }
    }
    std::stable_sort(removals.begin(), removals.end(), [](auto a, auto b) { return a.cost < b.cost; });
    return removals;
}

Transfers redistribute(int limit, const PatchModel *model = nullptr) {
    auto births = scoreBirths(1, model);
    auto removals = scoreRemovals(false, unbounded, {}, model);
    std::unordered_set<Node *> used;
    Transfers result;
    size_t index = 0;
    for (auto r : removals) {
        if (!r.edge || used.count(r.source))
            continue;
        bool conflict = false;
        for (auto e : *r.source)
            if (used.count(e->nxt->n))
                conflict = true;
        if (conflict)
            continue;
        while (index < births.size()) {
            Tri *t = births[index].t;
            if (!used.count(t->a.n) && !used.count(t->b.n) && !used.count(t->c.n))
                break;
            ++index;
        }
        if (index == births.size())
            break;
        auto b = births[index];
        if (b.gain <= std::max(0., r.cost) + 1e-8)
            break;
        for (auto e : *r.source)
            for (auto j : *b.t)
                if (j->n == e->nxt->n || j->n == r.source)
                    conflict = true;
        if (conflict)
            continue;
        used.insert(r.source);
        for (auto e : *r.source)
            used.insert(e->nxt->n);
        for (auto e : *b.t)
            used.insert(e->n);
        if (model && !model->transfer(r.edge, b.t, -1e-10))
            continue;
        if (!model && (!com->merge_edge(r.edge) || !com->split(*b.t, Vec3(1. / 3))))
            throw std::runtime_error("transfer failed");
        ++index;
        result.gain += b.gain - r.cost;
        if (++result.count >= limit)
            break;
    }
    com->waste();
    return result;
}

struct FitSession {
    double loss;
    size_t nodeCount = com->nodes.size(), triangleCount = com->trigons.size();

    Transfers swaps{};
    int swapped = 0, crossings = 0, moves = 0;

    void step(int i, int iters, double cell, int split, int limit, bool recycle, bool allowFlips, bool kinetic,
              double *peak = nullptr) {
        if (split)
            refit(split);
        if (recycle && limit > 0) {
            swaps = redistribute(limit);
            double measured = loss - refit();
            if (std::abs(measured - swaps.gain) > 1e-5)
                throw std::runtime_error("transfer gain mismatch");
        }
        swapped = allowFlips && (i % 3 == 0 || split) ? flips() : 0;
        double h = std::max(.08, cell * .24 * std::pow(.025, double(i) / iters));
        crossings = 0;
        moves = descend(h, kinetic, crossings);
        if (recycle && (com->nodes.size() != nodeCount || com->trigons.size() != triangleCount))
            throw std::runtime_error("mesh budget changed");
        double next = refit(0, peak);
        if (next > loss + 1e-5)
            throw std::runtime_error("loss increased");
        loss = next;
    }
};

} // namespace
