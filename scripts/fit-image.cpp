// Offline fit of an opaque sRGB image to Femton's planar half-edge surface.
#include "globals.h"
#include "state.h"
#include "complex/image_mesh.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <unordered_map>
#include <unordered_set>
#include <numeric>
#include <stdexcept>
#include <omp.h>

namespace {
using RGB = std::array<double, 3>;
using Points = std::array<Vec2, 3>;
int W, H;
std::vector<RGB> image, preview;
double unit;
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

Fit fit(const Points &p, bool gradients = false) {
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
int descend(double radius, bool kinetic, int &crossings) {
    std::unordered_map<Node *, int> group;
    std::vector<std::vector<Step>> batches;
    for (auto n : com->ns) {
        if (n->type_() != Node::Floating)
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
                        change += fit(p).loss;
                        continue;
                    }
                    Edge *other = opposite[k];
                    if (!kinetic || across || !other || other->t->invalid() || cross(p) >= 0 ||
                        cross({a, b, q}) <= 1e-8 || cross({a, q, c}) <= 1e-8) {
                        valid = false;
                        break;
                    }
                    Vec2 d = pos(other->prv->n);
                    if (cross({b, d, q}) < .12 || cross({d, c, q}) < .12) {
                        valid = false;
                        break;
                    }
                    across = other->t;
                    change += fit({b, d, q}).loss + fit({d, c, q}).loss - fit({c, b, d}).loss;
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
int flips() {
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
        Vec2 a = pos(e->n), b = pos(e->nxt->n), c = pos(e->prv->n), d = pos(e->j->prv->n);
        if (cross({a, d, c}) < .12 || cross({b, c, d}) < .12)
            continue;
        candidates[i].gain =
            fit({a, b, c}).loss + fit({b, a, d}).loss - fit({a, d, c}).loss - fit({b, c, d}).loss;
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

double refit(int splits = 0) {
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
    double gain = 0;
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

Transfers redistribute(int limit) {
    std::vector<Birth> births;
    std::vector<Removal> removals;
    for (auto t : com->ts)
        births.push_back({t});
    for (auto n : com->ns)
        if (n->type_() == Node::Floating)
            removals.push_back({n});

#pragma omp parallel for schedule(dynamic, 32)
    for (int i = 0; i < (int)births.size(); i++) {
        Tri *t = births[i].t;
        Points p = corners(t);
        if (cross(p) < 1)
            continue;
        // Match the rounded centroid produced by Complex::split.
        Vec2 m = (Vec2(t->a.n->cp) / 3. + Vec2(t->b.n->cp) / 3. + Vec2(t->c.n->cp) / 3.).round() / unit +
                 Vec2(W * .5, H * .5);
        double gain = fit(p).loss;
        for (int k = 0; k < 3; k++) {
            Points sub{p[k], p[(k + 1) % 3], m};
            if (cross(sub) < .12) {
                gain = 0;
                break;
            }
            gain -= fit(sub).loss;
        }
        births[i].gain = gain;
    }

#pragma omp parallel for schedule(dynamic, 8)
    for (int i = 0; i < (int)removals.size(); i++) {
        auto &r = removals[i];
        double original = 0;
        for (auto e : *r.source)
            original += fit(corners(e->t)).loss;
        for (auto e : *r.source) {
            Node *dst = e->nxt->n;
            if (dst->type_() != Node::Floating)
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
                if (v == dst || h->prv->n == dst)
                    continue;
                Points q{pos(dst), pos(v), pos(h->prv->n)};
                if (cross(q) < .12) {
                    valid = false;
                    break;
                }
                after += fit(q).loss;
            }
            if (valid && (!r.edge || after - original < r.cost)) {
                r.edge = e;
                r.cost = after - original;
            }
        }
    }
    std::stable_sort(births.begin(), births.end(), [](auto a, auto b) { return a.gain > b.gain; });
    std::stable_sort(removals.begin(), removals.end(), [](auto a, auto b) { return a.cost < b.cost; });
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
        if (!com->merge_edge(r.edge) || !com->split(*b.t, Vec3(1. / 3)))
            throw std::runtime_error("transfer failed");
        ++index;
        result.gain += b.gain - r.cost;
        if (++result.count >= limit)
            break;
    }
    com->waste();
    return result;
}

void save(std::string path) {
    com->color_to_line();
    if (!State::export_to(*com, path + ".qua"))
        throw std::runtime_error("export");
    preview.assign(W * H, RGB{});
    double area = 0;
    for (auto t : com->ts) {
        auto p = corners(t);
        double det = cross(p);
        if (!(det > 0))
            throw std::runtime_error("invalid area");
        area += det * .5;
        RGB c[3];
        int i = 0;
        for (auto e : *t) {
            if (!e->j || e->j->j != e)
                throw std::runtime_error("twin");
            for (int k = 0; k < 3; k++)
                c[i][k] = std::round(255 * e->c[k]) / 255;
            i++;
        }
        pixels(p, [&](int id, double a, Vec2 q) {
            double u = ((q - p[0]) ^ (p[2] - p[0])) / det, v = ((p[1] - p[0]) ^ (q - p[0])) / det;
            for (int k = 0; k < 3; k++)
                preview[id][k] += a * ((1 - u - v) * c[0][k] + u * c[1][k] + v * c[2][k]);
        });
    }
    if (std::abs(area - W * H) > 1e-4)
        throw std::runtime_error("coverage");
    std::ofstream out(path + ".ppm", std::ios::binary);
    out << "P6\n" << W << " " << H << "\n255\n";
    double err = 0;
    for (int y = H - 1; y >= 0; y--)
        for (int x = 0; x < W; x++)
            for (int k = 0; k < 3; k++) {
                int i = y * W + x;
                double v = std::clamp(std::round(255 * preview[i][k]), 0., 255.);
                out.put(char(int(v)));
                err += std::pow(v - 255 * image[i][k], 2);
            }
    out.close();
    if (!out)
        throw std::runtime_error("preview");
    std::cout << path << " pixel PSNR " << 10 * std::log10(255. * 255 * 3 * W * H / err) << std::endl;
}

// Move the center of a 4x4 test mesh across a vertical edge at its midpoint.
// The target has a diagonal step along the *new* edge. The transferred field
// has to match the old affine field at contact, but re-fitting the newly
// independent triangle colors can immediately lower the optimum.
void check_event() {
    auto original = std::move(image);
    int w = W, h = H;
    W = H = 64;
    image.resize(W * H);
    std::vector<uint8_t> blank(4 * 4 * 4, 255);
    com = image_mesh::build_khalimsky_pixel_mesh(blank.data(), 4, 4);
    unit = 2. * com->canvas().x / W;
    Node *n = nullptr;
    for (auto v : com->ns)
        if (v->cp == Vec2i(0, 0))
            n = v;
    if (!n)
        throw std::runtime_error("missing test center");
    Edge *edge = nullptr;
    for (auto e : *n)
        if (pos(e->nxt->n) == Vec2(48, 32) && pos(e->prv->n) == Vec2(48, 48))
            edge = e->nxt;
    if (!edge)
        throw std::runtime_error("missing test edge");
    Edge *j = edge->j;
    Vec2 a = pos(j->n), b = pos(j->nxt->n), d = pos(j->prv->n), m = (a + b) * .5;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double v = ((d - m) ^ (Vec2(x + .5, y + .5) - m)) > 0 ? 1 : 0;
            image[y * W + x] = {v, v, v};
        }
    Fit old = fit({a, b, d});
    auto col = [&](int i) { return Col(old.c[i][0], old.c[i][1], old.c[i][2]); };
    j->c = col(0);
    j->nxt->c = col(1);
    j->prv->c = col(2);
    Tri *first = edge->t;
    Tri *second = j->t;
    Vec2i mid = (edge->n->cp + edge->nxt->n->cp) / 2;
    if (com->move_consec(*n, mid - Vec2i(1, 0)) != Core::NoFlip ||
        com->move_consec(*n, mid + Vec2i(1, 0)) != Core::Flipped)
        throw std::runtime_error("expected one crossing");
    double worst = 0;
    for (auto t : {first, second})
        for (auto e : *t) {
            Vec2 p = e->n == n ? m : pos(e->n);
            double v = ((p - a) ^ (d - a)) / cross({a, b, d}), u = ((b - a) ^ (p - a)) / cross({a, b, d});
            for (int k = 0; k < 3; k++) {
                double affine = (1 - v - u) * old.c[0][k] + v * old.c[1][k] + u * old.c[2][k];
                worst = std::max(worst, std::abs(affine - e->c[k]));
            }
        }
    double after = fit({a, m, d}).loss + fit({m, b, d}).loss;
    std::cout << "Consec contact: transfer error " << worst << ", optimal loss " << old.loss << " -> "
              << after << std::endl;
    if (worst > 1e-10 || !(after < old.loss))
        throw std::runtime_error("flip retention");
    delete com;
    com = nullptr;
    image = std::move(original);
    W = w;
    H = h;
}

void check_gradient() {
    Points p{Vec2(2.17, 3.43), Vec2(W * .31 + .17, H * .22 + .37), Vec2(W * .15 + .31, H * .51 + .33)};
    auto f = fit(p, true);
    double worst = 0;
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 2; k++) {
            auto a = p, b = p;
            double h = .0001;
            (k ? a[i].y : a[i].x) += h;
            (k ? b[i].y : b[i].x) -= h;
            double numeric = (fit(a).loss - fit(b).loss) / (2 * h);
            worst = std::max(worst,
                             std::abs(numeric - (k ? f.grad[i].y : f.grad[i].x)) / (1 + std::abs(numeric)));
        }
    std::cout << "gradient check " << worst << std::endl;
    if (!(worst < .0005))
        throw std::runtime_error("gradient");
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 7) {
        std::cerr
            << "fit-image input.ppm output-prefix grid-cell-pixels iterations extra-nodes-or-transfer-limit "
               "fixed|diagonal|kinetic|redistribute\n";
        return 1;
    }
    std::string mode = argv[6];
    const bool recycle = mode == "redistribute";
    if (!recycle && mode != "fixed" && mode != "diagonal" && mode != "kinetic")
        throw std::runtime_error("unknown mode");
    std::ifstream in(argv[1], std::ios::binary);
    std::string magic;
    int maxval;
    in >> magic >> W >> H >> maxval;
    in.get();
    int cell = std::stoi(argv[3]), iters = std::stoi(argv[4]), extra = std::stoi(argv[5]);
    if (!in || magic != "P6" || maxval != 255 || W < 16 || H < 16 || W > 8192 || H > 8192 || cell < 1 ||
        W % cell || H % cell || iters < 1 || extra < 0)
        throw std::runtime_error("input or grid");
    image.resize(W * H);
    for (int y = H - 1; y >= 0; y--)
        for (int x = 0; x < W; x++)
            for (double &c : image[y * W + x])
                c = in.get() / 255.;
    if (!in)
        throw std::runtime_error("truncated image");
    check_gradient();
    srand(42);
    Root::init_mpzs();
    view = new Camera();
    check_event();
    std::vector<uint8_t> blank(W / cell * (H / cell) * 4, 255);
    com = image_mesh::build_khalimsky_pixel_mesh(blank.data(), W / cell, H / cell);
    unit = 2. * com->canvas().x / W;
    std::string prefix = argv[2];
    double loss = refit();
    std::cout << "initial " << faces().size() << " triangles, loss " << loss << std::endl;
    save(prefix + "-grid");
    const auto nodeCount = com->nodes.size(), triangleCount = com->trigons.size();
    for (int i = 0; i < iters; i++) {
        int split = recycle ? 0 : (extra + iters - i - 1) / (iters - i);
        if (split) {
            refit(split);
            extra -= split;
        }
        if (recycle && extra > 0) {
            auto swaps = redistribute(extra);
            double measured = loss - refit();
            if (std::abs(measured - swaps.gain) > 1e-5)
                throw std::runtime_error("transfer gain mismatch");
            std::cout << "pairs " << swaps.count << " gain " << measured << std::endl;
        }
        int swapped = mode != "fixed" && (i % 3 == 0 || split) ? flips() : 0;
        double h = std::max(.08, cell * .24 * std::pow(.025, double(i) / iters));
        int crossings = 0;
        int moves = descend(h, recycle || mode == "kinetic", crossings);
        if (recycle && (com->nodes.size() != nodeCount || com->trigons.size() != triangleCount))
            throw std::runtime_error("mesh budget changed");
        double next = refit();
        std::cout << i + 1 << " triangles " << faces().size() << " loss " << next << " moved " << moves
                  << " flips " << swapped << " crossings " << crossings << std::endl;
        if (next > loss + 1e-5)
            throw std::runtime_error("loss increased");
        loss = next;
    }
    save(prefix);
    delete com;
    delete view;
    Root::clear_mpzs();
}
