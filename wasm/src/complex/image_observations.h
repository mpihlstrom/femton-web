#pragma once
#include "complex/image_fit.h"

// Pixel models in Mesh Studio. Each observation is one RGB
// residual, even if its footprint intersects several independently shaded faces.
namespace observations {
enum Model { Center = 1, Average, Surface };
int model;
std::vector<RGB> residual; // prediction minus target, including all other faces

struct Row {
    int id;
    RGB w; // integral of each barycentric basis function, or its point value
};

// Shared pixel centers belong to exactly one face. Compute the cross
// product from the same endpoint on both twins, including near ties.
inline bool ownsCenter(const Points &p, int id) {
    Vec2 q(id % W + .5, id / W + .5);
    for (int i = 0; i < 3; ++i) {
        Vec2 a = p[i], b = p[(i + 1) % 3], d = b - a;
        bool forward = d.y > 0 || (d.y == 0 && d.x > 0);
        double side = d ^ (q - (forward ? a : b));
        if (side < 0 || (side == 0 && !forward))
            return false;
    }
    return true;
}

struct Face {
    Edge *edge;
    Points p;
    std::array<RGB, 3> color;
    std::vector<Row> rows;
    double loss = 0;

    Face(Edge *e, Points points, bool existing) : edge(e), p(points) {
        if (existing) {
            for (auto &c : color) {
                c = {e->c.r, e->c.g, e->c.b};
                e = e->nxt;
            }
        }
        // The surface solution supplies a deterministic starting value even
        // for triangles with no samples or a rank-deficient design matrix.
        if (!existing || model == Surface) {
            auto f = fit(p);
            loss = f.loss;
            std::copy_n(f.c, 3, color.begin());
        }
        if (model == Surface)
            return;
        const double det = cross(p);
        pixels(p, [&](int id, double area, Vec2 q) {
            if (model == Center) {
                if (!ownsCenter(p, id))
                    return;
                q = Vec2(id % W + .5, id / W + .5);
                area = 1;
            }
            RGB w;
            for (int i = 0; i < 3; ++i) {
                Vec2 a = p[(i + 1) % 3], b = p[(i + 2) % 3];
                w[i] = area * ((b - a) ^ (q - a)) / det;
            }
            rows.push_back({id, w});
        });
    }

    void commit() const {
        Edge *e = edge;
        for (auto c : color) {
            e->c = Col(c[0], c[1], c[2]);
            e = e->nxt;
        }
    }

    // Add/remove the entire face and return the change in global squared error.
    double apply(int sign) const {
        if (model == Surface)
            return sign * loss;
        double change = 0;
        for (auto &r : rows) {
            auto &v = residual[r.id];
            for (int k = 0; k < 3; ++k) {
                double d = sign * (r.w[0] * color[0][k] + r.w[1] * color[1][k] + r.w[2] * color[2][k]);
                change += d * (2 * v[k] + d);
                v[k] += d;
            }
        }
        return change;
    }

    // Bounded coordinate descent on the three corner colors. Accumulate
    // the 3x3 Gram matrix once, then update the shared residual in one pass.
    double optimize() {
        if (rows.empty())
            return 0;
        double gram[3][3]{}, grad[3][3]{};
        for (auto &r : rows)
            for (int i = 0; i < 3; ++i)
                for (int k = 0; k < 3; ++k) {
                    gram[i][k] += r.w[i] * r.w[k];
                    grad[i][k] += r.w[i] * residual[r.id][k];
                }
        auto before = color;
        for (int pass = 0; pass < 12; ++pass) {
            double largest = 0;
            for (int i = 0; i < 3; ++i) {
                if (gram[i][i] < 1e-18)
                    continue;
                for (int k = 0; k < 3; ++k) {
                    double &c = color[i][k];
                    double d = std::clamp(c - grad[i][k] / gram[i][i], 0., 1.) - c;
                    c += d;
                    largest = std::max(largest, std::abs(d));
                    for (int j = 0; j < 3; ++j)
                        grad[j][k] += gram[j][i] * d;
                }
            }
            if (largest < 1e-9)
                break;
        }
        double change = 0;
        for (auto &r : rows) {
            auto &v = residual[r.id];
            for (int k = 0; k < 3; ++k) {
                double d = 0;
                for (int i = 0; i < 3; ++i)
                    d += r.w[i] * (color[i][k] - before[i][k]);
                change += d * (2 * v[k] + d);
                v[k] += d;
            }
        }
        return change;
    }
};

using Patch = std::vector<Face>;
Face current(Edge *e) { return Face(e, {pos(e->n), pos(e->nxt->n), pos(e->prv->n)}, true); }

// Allocate a shared pixel's squared residual to faces by coverage. In A
// a sample belongs to one face, so normalize by count instead of area.
double error(const Face &f) {
    double sum = 0;
    for (auto &row : f.rows) {
        double a = row.w[0] + row.w[1] + row.w[2];
        for (double v : residual[row.id])
            sum += a * v * v;
    }
    if (model == Center) {
        if (f.rows.empty() || sum < 3e-12 * f.rows.size())
            return 0;
        return 255 * std::sqrt(sum / (3 * f.rows.size()) * std::pow(.5 * cross(f.p), areaWeight));
    }
    return localError(sum, f.p);
}

double peakError() {
    double peak = 0;
    for (auto t : com->ts)
        peak = std::max(peak, error(current(&t->a)));
    return peak;
}

// Only needed for bounded B edits. An outside face sharing even one
// pixel can exceed tolerance although its own geometry did not change.
std::unordered_map<int, std::vector<Tri *>> owners;
void indexFace(const Face &f, bool add) {
    for (auto &r : f.rows) {
        if (r.w[0] + r.w[1] + r.w[2] >= 1. - 1e-12)
            continue;
        auto &v = owners[r.id];
        if (add)
            v.push_back(f.edge->t);
        else
            v.erase(std::remove(v.begin(), v.end(), f.edge->t), v.end());
    }
}

void indexPixels() {
    owners.clear();
    if (model == Average)
        for (auto t : com->ts)
            indexFace(current(&t->a), true);
}

bool within(const Patch &old, const Patch &trial, double bound) {
    if (bound == unbounded)
        return true;
    for (auto &f : trial)
        if (error(f) > bound + 1e-8)
            return false;
    if (model != Average)
        return true;
    std::unordered_set<Tri *> seen;
    for (auto &f : old)
        seen.insert(f.edge->t);
    for (auto &f : old)
        for (auto &r : f.rows) {
            auto it = owners.find(r.id);
            if (it == owners.end())
                continue;
            for (auto t : it->second)
                if (seen.insert(t).second && error(current(&t->a)) > bound + 1e-8)
                    return false;
        }
    return true;
}

// Trial edits include the predictions of unchanged faces via residual.
// Scores are provisional: re-evaluate at commit, since disjoint stars
// can still touch the same pixel. Restore rejected and score-only trials.
double evaluate(const Patch &old, Patch &trial, double bound, bool commit, double maxDelta) {
    double delta = 0;
    for (auto &f : old)
        delta += f.apply(-1);
    for (auto &f : trial)
        delta += f.apply(1);
    for (int pass = 0; pass < (model == Average ? 3 : 1); ++pass)
        for (auto &f : trial)
            delta += f.optimize();
    if (delta > maxDelta || !within(old, trial, bound))
        delta = unbounded;
    if (commit && std::isfinite(delta)) {
        if (model == Average && bound != unbounded) {
            for (auto &f : old)
                indexFace(f, false);
            for (auto &f : trial)
                indexFace(f, true);
        }
        return delta;
    }
    for (auto &f : trial)
        f.apply(-1);
    for (auto &f : old)
        f.apply(1);
    return delta;
}

bool accept(const Patch &old, Patch &trial, double bound) {
    return std::isfinite(evaluate(old, trial, bound, true, -1e-10));
}

void collapsePatch(Edge *e, Patch &old, Patch &trial) {
    auto dst = e->nxt->n;
    for (auto h : *e->n) {
        if (epadding(h))
            continue;
        old.push_back(current(h));
        if (h->nxt->n != dst && h->prv->n != dst)
            trial.emplace_back(h, Points{pos(dst), pos(h->nxt->n), pos(h->prv->n)}, false);
    }
}

bool birthPatch(Tri *t, Patch &old, Patch &trial) {
    old.push_back(current(&t->a));
    auto &parent = old.back();
    auto &p = parent.p;
    Vec2 q = (Vec2(t->a.n->cp) / 3. + Vec2(t->b.n->cp) / 3. + Vec2(t->c.n->cp) / 3.).round() / unit +
             Vec2(W * .5, H * .5);
    // Start from the old plane at the rounded split point. Even a
    // rank-deficient child can reproduce the parent exactly.
    double u = ((q - p[0]) ^ (p[2] - p[0])) / cross(p), v = ((p[1] - p[0]) ^ (q - p[0])) / cross(p);
    RGB mid;
    for (int k = 0; k < 3; ++k)
        mid[k] = (1 - u - v) * parent.color[0][k] + u * parent.color[1][k] + v * parent.color[2][k];
    for (int i = 0; i < 3; ++i) {
        int j = (i + 1) % 3;
        Points sub{p[i], p[j], q};
        if (cross(sub) < .12)
            return false;
        trial.emplace_back(nullptr, sub, false);
        trial.back().color = {parent.color[i], parent.color[j], mid};
    }
    return true;
}

double birthGain(Tri *t) {
    Patch old, trial;
    if (!birthPatch(t, old, trial))
        return -1;
    return -evaluate(old, trial, unbounded, false, unbounded);
}
double collapseCost(Edge *e, double tolerance) {
    Patch old, trial;
    collapsePatch(e, old, trial);
    return evaluate(old, trial, tolerance, false, unbounded);
}

bool edit(Edge *e, Tri *t, double bound, double maxDelta) {
    Patch old, trial;
    if (e)
        collapsePatch(e, old, trial);
    if (t && !birthPatch(t, old, trial))
        return false;
    if (!std::isfinite(evaluate(old, trial, bound, true, maxDelta)))
        return false;
    if (e && !com->merge_edge(e))
        throw std::runtime_error("collapse failed");
    if (t) {
        if (!com->split(*t, Vec3(1. / 3)))
            throw std::runtime_error("split failed");
        // Complex::split stores (a,b,m), (b,c,m), (c,a,m).
        auto first = trial.end() - 3;
        first[0].edge = &t->a;
        first[1].edge = t->b.j->nxt;
        first[2].edge = t->c.j->prv;
    }
    for (auto &f : trial)
        f.commit();
    return true;
}
bool transfer(Edge *e, Tri *t, double maxDelta) { return edit(e, t, unbounded, maxDelta); }
const PatchModel patches{birthGain, collapseCost, transfer};

int diagonals(double bound = unbounded, const std::unordered_set<Node *> &front = {}) {
    int count = 0;
    std::unordered_set<Tri *> used;
    for (auto t : com->ts) {
        for (auto e : *t) {
            if (used.count(t))
                break;
            auto j = e->j;
            if (!j || j->t->invalid() || used.count(j->t) || !e->first_half())
                continue;
            if (front.count(e->n) || front.count(j->n) || front.count(e->prv->n) || front.count(j->prv->n))
                continue;
            Vec2 a = pos(e->n), b = pos(j->n), c = pos(e->prv->n), d = pos(j->prv->n);
            Points left{a, d, c}, right{b, c, d};
            if (cross(left) < .12 || cross(right) < .12)
                continue;
            Patch old, trial;
            old.push_back(current(e));
            old.push_back(current(j));
            trial.emplace_back(e, left, false);
            trial.emplace_back(j, right, false);
            if (!accept(old, trial, bound))
                continue;
            used.insert(t);
            used.insert(j->t);
            Core::dflip(e);
            for (auto &f : trial)
                f.commit();
            ++count;
            break;
        }
    }
    return count;
}

// Center ownership changes discontinuously. Poll the same rotating directions
// for all three models instead of differentiating through those events.
int positions(int step, double radius, double bound = unbounded,
              const std::unordered_set<Node *> &front = {}) {
    int count = 0;
    double angle = (step % 4) * std::acos(-1.) / 4;
    Vec2i shift = (Vec2(std::cos(angle), std::sin(angle)) * (radius * unit)).round();
    for (auto n : com->ns) {
        if (n->type_() != Node::Floating || front.count(n))
            continue;
        Patch old;
        for (auto e : *n)
            old.push_back(current(e));
        for (int sign : {1, -1}) {
            Vec2i dest = sign == 1 ? n->cp + shift : n->cp - shift;
            Vec2 q = Vec2(dest) / unit + Vec2(W * .5, H * .5);
            Patch trial;
            for (auto &f : old) {
                Points p{q, f.p[1], f.p[2]};
                if (cross(p) < .12)
                    break;
                trial.emplace_back(f.edge, p, false);
            }
            if (trial.size() != old.size() || !accept(old, trial, bound))
                continue;
            if (com->move_consec(*n, dest) != Core::NoFlip)
                throw std::runtime_error("unexpected observation fit crossing");
            for (auto &f : trial)
                f.commit();
            ++count;
            break;
        }
    }
    return count;
}

double solveColors(int passes) {
    residual.resize(image.size());
    for (size_t i = 0; i < image.size(); ++i)
        for (int k = 0; k < 3; ++k)
            residual[i][k] = -image[i][k];
    for (auto t : com->ts)
        current(&t->a).apply(1);
    for (int i = 0; i < passes; ++i) {
        double change = 0;
        for (auto t : com->ts) {
            auto f = current(&t->a);
            change += f.optimize();
            f.commit();
        }
        if (change > -1e-12 * W * H)
            break;
    }
    double loss = 0;
    for (auto &v : residual)
        for (double x : v)
            loss += x * x;
    return loss;
}
} // namespace observations
