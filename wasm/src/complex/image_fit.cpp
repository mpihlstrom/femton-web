#include "complex/image_fit.h"
#include "complex/image_observations.h"
#include <emscripten/emscripten.h>

namespace {
// Only used in a dedicated worker with its own Femton instance.
FitSession session{0, 0, 0};
int iteration, iterations, pairLimit;
double spacing, peak;
int added, removed, moves, swaps;
// Propagated cuts may be prerequisites for a later refinement. Keep their
// support intact until the last face passes the upper error limit.
std::unordered_set<Node *> protectedNodes;
constexpr int maxNodes = 320000;

// Supply representative colors for Node and Tri views as well.
void updateViews() {
    for (auto t : com->ts)
        t->color = (t->a.c + t->b.c + t->c.c) / 3.;
    for (auto n : com->ns) {
        Vec3 sum(0.);
        int count = 0;
        for (auto e : *n) {
            if (e->t->type == Tri::Regular) {
                sum += e->c;
                ++count;
            }
        }
        if (count)
            n->color = sum / double(count);
    }
}
} // namespace

extern "C" EMSCRIPTEN_KEEPALIVE
int femton_fit_begin(const uint8_t *rgba, int width, int height, int cell, int steps, int alignPixels,
                     double alpha) {
    if (!rgba || width < 1 || height < 1 || width > 4096 || height > 4096 || width * height > 4194304 ||
        cell < 1 || cell > 256 || steps < 0 || steps > 2000 || !(alpha >= 0 && alpha <= 1))
        return 0;
    observations::model = 0;
    observations::residual.clear();
    observations::owners.clear();
    areaWeight = alpha;
    W = width;
    H = height;
    int cols = std::max(1, (W + cell / 2) / cell);
    int rows = std::max(1, (H + cell / 2) / cell);
    if ((cols + 1) * (rows + 1) > maxNodes)
        return 0;
    image.resize(W * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            for (int k = 0; k < 3; ++k)
                image[y * W + x][k] = rgba[4 * ((H - 1 - y) * W + x) + k] / 255.;
    std::vector<uint8_t> blank(cols * rows * 4, 255);
    auto grid = image_mesh::build_khalimsky_pixel_mesh(blank.data(), cols, rows, image_mesh::PixelQuads, W, H, alignPixels != 0);
    if (!grid)
        return 0;
    delete com;
    com = grid;
    unit = 2. * com->canvas().x / W;
    iteration = 0;
    protectedNodes.clear();
    added = removed = moves = swaps = 0;
    iterations = steps;
    spacing = cell;
    pairLimit = std::max(1, cols * rows / 12);
    session = FitSession{refit(0, &peak)};
    if (!iterations) updateViews();
    return 2 * cols * rows;
}

extern "C" EMSCRIPTEN_KEEPALIVE
double femton_fit_step() {
    if (iteration >= iterations)
        return -1;
    session.step(iteration++, iterations, spacing, 0, pairLimit, true, true, true, &peak);
    if (iteration == iterations) updateViews();
    return session.loss;
}

namespace {
bool sampled() {
    return observations::model == observations::Center || observations::model == observations::Average;
}

double triangleError(Tri *t) {
    if (sampled()) return observations::error(observations::current(&t->a));
    auto p = corners(t);
    return localError(fit(p).loss, p);
}

// Keep a one-ring buffer around unresolved faces. Otherwise a move in
// a neighboring face can continually redirect longest-edge propagation
// into ever thinner triangles. Release this buffer after each sweep.
std::unordered_set<Node *> refinementFront(double threshold) {
    std::unordered_set<Node *> front;
    for (auto t : com->ts) {
        if (triangleError(t) > threshold)
            for (auto e : *t)
                for (auto h : *e->n)
                    front.insert(h->nxt->n);
    }
    return front;
}

// Prefer long edges with balanced splits at a pixel line. Propagate
// through the twin until the cut is suitable for both faces. This keeps
// right isosceles grid cells self-similar under midpoint bisection and
// avoids chasing the same high-error sliver across successive neighbors.
struct Cut {
    Edge *edge = nullptr;
    double f = 0, score = 0, error = 0;
};

Cut bestCut(Tri *t) {
    Cut best;
    for (auto e : *t) {
        Vec2 a = pos(e->n), b = pos(e->nxt->n);
        double lengthSq = (a - b).dot();
        for (int k = 0; k < 2; ++k) {
            double x = k ? a.y : a.x, y = k ? b.y : b.x;
            double lo = std::floor(std::min(x, y)) + 1;
            double hi = std::ceil(std::max(x, y)) - 1;
            if (lo > hi)
                continue;
            double f = (std::clamp(std::round((x + y) / 2), lo, hi) - y) / (x - y);
            double score = lengthSq * f * (1 - f);
            if (score > best.score)
                best = {e, f, score};
        }
    }
    return best;
}

int refine(int limit, double threshold, bool protect) {
    std::vector<Cut> cuts;
    for (auto t : com->ts) {
        double error = triangleError(t);
        if (error <= threshold)
            continue;
        Cut cut = bestCut(t);
        if (!cut.edge)
            continue;
        while (!jpadding(cut.edge)) {
            Cut next = bestCut(cut.edge->j->t);
            if (next.score <= cut.score + 1e-10)
                break;
            cut = next;
        }
        cut.error = error;
        cuts.push_back(cut);
    }
    std::stable_sort(cuts.begin(), cuts.end(), [](auto a, auto b) { return a.error > b.error; });
    // Decide conflicts before any split rewires a twin to a new face.
    std::unordered_set<Tri *> used;
    std::vector<Cut> selected;
    for (auto cut : cuts) {
        if (int(selected.size()) == limit)
            break;
        Tri *a = cut.edge->t, *b = cut.edge->j->t;
        if (used.count(a) || used.count(b))
            continue;
        used.insert(a);
        used.insert(b);
        selected.push_back(cut);
    }
    int count = 0;
    for (auto cut : selected)
        if (auto n = com->split_edge(cut.edge, cut.f)) {
            if (protect) {
                protectedNodes.insert(n);
                for (auto e : *n)
                    protectedNodes.insert(e->nxt->n);
            }
            ++count;
        }
    return count;
}

int grow(int limit) {
    int count = 0;
    for (auto b : scoreBirths(.36, sampled() ? &observations::patches : nullptr)) {
        // Zero-gain splits can still satisfy an explicit node budget.
        if (b.gain < -1e-8 || count == limit)
            break;
        if (sampled() ? observations::edit(nullptr, b.t, unbounded, 1e-8) : com->split(*b.t, Vec3(1. / 3)) != nullptr)
            ++count;
    }
    return count;
}

int shrink(int limit, double tolerance) {
    int count = 0;
    std::unordered_set<Node *> used;
    for (auto r : scoreRemovals(true, tolerance, protectedNodes, sampled() ? &observations::patches : nullptr)) {
        if (count == limit)
            break;
        if (!r.edge || used.count(r.source))
            continue;
        bool overlap = false;
        for (auto e : *r.source)
            if (used.count(e->nxt->n))
                overlap = true;
        if (overlap)
            continue;
        used.insert(r.source);
        for (auto e : *r.source)
            if (!e->nxt->n->invalid())
                used.insert(e->nxt->n);
        if (sampled()) {
            if (!observations::edit(r.edge, nullptr, tolerance, unbounded)) continue;
        } else if (!com->merge_edge(r.edge))
            throw std::runtime_error("collapse failed");
        ++count;
    }
    com->waste();
    return count;
}
} // namespace

// Mode 0 redistributes nodes, 1 approaches a node target, 2 refines,
// 3 decimates and 4 uses separate refinement and collapse thresholds.
extern "C" EMSCRIPTEN_KEEPALIVE
int femton_fit_adapt(int mode, int target, double threshold, int batch, int relax, double tolerance) {
    if (iteration >= iterations || batch < 1 || mode < 0 || mode > 4 ||
        target < 4 || target > maxNodes || !(threshold >= 0 && std::isfinite(threshold)) ||
        (mode == 4 && !(tolerance >= 0 && tolerance <= threshold)))
        return -1;
    added = removed = moves = swaps = 0;
    if (mode == 0 && relax && !sampled()) {
        session.step(iteration++, iterations, spacing, 0, batch, true, true, true, &peak);
        added = removed = session.swaps.count;
        moves = session.moves;
        swaps = session.swapped + session.crossings;
        return added;
    }
    const int before = int(com->nodes.size()) - 4; // four padding nodes
    if (mode == 3 && peak > threshold + 1e-6)
        return -2;
    if (mode == 1) {
        if (target > before)
            added = grow(std::min(batch, target - before));
        else if (target < before)
            removed = shrink(std::min(batch, before - target), unbounded);
    } else if (mode == 0) {
        added = removed = redistribute(batch, sampled() ? &observations::patches : nullptr).count;
    } else {
        const bool needsRefinement = mode != 3 && peak > threshold;
        // Reserve room for both operations. With one edit, prioritize
        // refinement unless the node cap requires freeing space first.
        if (!needsRefinement)
            protectedNodes.clear();
        if (needsRefinement && before < maxNodes) {
            int budget = mode == 4 ? batch - batch / 2 : batch;
            budget = std::min(budget, maxNodes - before);
            // Give propagated splits time to reach the offending face
            // before a position or diagonal change can redirect the cut.
            const int passes = relax ? 4 : 1;
            for (int pass = 0; pass < passes && added < budget; ++pass) {
                int count = refine(budget - added, threshold, mode == 4);
                if (!count)
                    break;
                added += count;
                if (sampled()) observations::solveColors(5);
            }
        }
        if (sampled()) observations::indexPixels();
        if (mode == 3 || (mode == 4 && added < batch))
            removed = shrink(batch - added, mode == 3 ? threshold : tolerance);
    }
    if (relax) {
        double bound = mode < 2 ? unbounded : threshold;
        std::unordered_set<Node *> front;
        if ((mode == 2 || mode == 4) && peak > threshold)
            front = refinementFront(threshold);
        bool flip = mode != 1 || iteration % 3 == 0 || added || removed;
        double radius = std::max(.08, spacing * .24 * std::pow(.025, double(iteration) / iterations));
        if (sampled()) {
            if (flip) swaps = observations::diagonals(bound, front);
            moves = observations::positions(iteration, radius, bound, front);
        } else {
            if (flip) swaps = flips(bound, front);
            int crossings = 0;
            moves = descend(radius, true, crossings, bound, front);
            swaps += crossings;
        }
    }
    ++iteration;
    bool wasWithin = peak <= threshold;
    if (sampled()) {
        // Bounded edits already solve their patch. A further unconstrained
        // sweep here could push a neighboring triangle above its limit.
        double next = observations::solveColors(mode >= 2 ? 0 : 3);
        if (mode == 0 && next > session.loss + 1e-5) return -3;
        session.loss = next;
        peak = observations::peakError();
    } else session.loss = refit(0, &peak);
    if (int(com->nodes.size()) != before + 4 + added - removed ||
        (mode >= 2 && wasWithin && peak > threshold + 1e-6))
        return -3;
    return mode == 0 ? added : added + removed;
}

extern "C" EMSCRIPTEN_KEEPALIVE
void femton_fit_edits(int *out) {
    out[0] = added;
    out[1] = removed;
    out[2] = moves;
    out[3] = swaps;
}

extern "C" EMSCRIPTEN_KEEPALIVE
double femton_fit_peak() { return peak; }

extern "C" EMSCRIPTEN_KEEPALIVE
double femton_fit_rmse() { return 255 * std::sqrt(std::max(0., session.loss) / (3. * W * H)); }

extern "C" EMSCRIPTEN_KEEPALIVE
void femton_fit_finish() { updateViews(); }

// Integrate the affine colors over the pixel footprint. Return a top-down
// image and independent triangle coordinates for the optional mesh overlay.
extern "C" EMSCRIPTEN_KEEPALIVE
void femton_fit_render(uint8_t *rgba, float *xy, uint8_t *cornerRGB) {
    std::vector<std::array<float, 3>> preview(W * H);
    for (auto t : com->ts) {
        auto p = corners(t);
        double det = cross(p);
        RGB c[3];
        int i = 0;
        for (auto e : *t) {
            *xy++ = p[i].x;
            *xy++ = H - p[i].y;
            for (int k = 0; k < 3; k++) {
                c[i][k] = std::round(255 * e->c[k]);
                if (cornerRGB)
                    *cornerRGB++ = static_cast<uint8_t>(c[i][k]);
            }
            ++i;
        }
        pixels(p, [&](int id, double a, Vec2 q) {
            double u = ((q - p[0]) ^ (p[2] - p[0])) / det, v = ((p[1] - p[0]) ^ (q - p[0])) / det;
            for (int k = 0; k < 3; k++)
                preview[id][k] += a * ((1 - u - v) * c[0][k] + u * c[1][k] + v * c[2][k]);
        });
    }
    for (int y = H - 1; y >= 0; --y)
        for (int x = 0; x < W; ++x) {
            for (auto channel : preview[y * W + x])
                *rgba++ = std::clamp(std::round(channel), 0.f, 255.f);
            *rgba++ = 255;
        }
}

// First call selects the objective for subsequent fit_adapt calls.
// Repeated calls optimize the original grid without births or removals.
// Geometry: 0 locked, 1 positions and flips, 2 flips only.
extern "C" EMSCRIPTEN_KEEPALIVE int femton_fit_observations(int model, int relax) {
    if (model < 1 || model > 3 || !com || relax < 0 || relax > 2)
        return 0;
    if (!observations::model) {
        observations::model = model;
        if (sampled()) {
            session.loss = observations::solveColors(12);
            peak = observations::peakError();
        }
        return 1;
    }
    if (observations::model != model || iteration >= iterations)
        return 0;
    moves = swaps = 0;
    if (relax) {
        if (relax == 2 || iteration % 3 == 0)
            swaps = observations::diagonals();
        double h = std::max(.04, spacing * .18 * std::pow(.025, double(iteration) / iterations));
        if (relax == 1)
            moves = observations::positions(iteration, h);
    }
    ++iteration;
    double next = sampled() ? observations::solveColors(3) : refit(0, &peak);
    if (next > session.loss + 1e-6)
        return 0;
    session.loss = next;
    if (sampled())
        peak = observations::peakError();
    return 1;
}
