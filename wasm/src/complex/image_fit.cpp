#include "complex/image_fit.h"
#include <emscripten/emscripten.h>

namespace {
// Only used in a dedicated worker with its own Femton instance.
FitSession session{0, 0, 0};
int iteration, iterations, pairLimit;
double spacing, peak;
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
int femton_fit_begin(const uint8_t *rgba, int width, int height, int cell, int steps, int alignPixels) {
    if (!rgba || width < 1 || height < 1 || width > 4096 || height > 4096 || width * height > 4194304 ||
        cell < 1 || cell > 256 || steps < 0 || steps > 2000)
        return 0;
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

int refine(int limit, double threshold) {
    std::vector<Cut> cuts;
    for (auto t : com->ts) {
        auto p = corners(t);
        double error = localError(fit(p).loss, p);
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
        if (com->split_edge(cut.edge, cut.f))
            ++count;
    return count;
}

int grow(int limit) {
    int count = 0;
    for (auto b : scoreBirths(.36)) {
        // Zero-gain splits can still satisfy an explicit node budget.
        if (b.gain < -1e-8 || count == limit)
            break;
        if (com->split(*b.t, Vec3(1. / 3)))
            ++count;
    }
    return count;
}

int shrink(int limit, double tolerance) {
    int count = 0;
    std::unordered_set<Node *> used;
    for (auto r : scoreRemovals(true, tolerance)) {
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
        if (!com->merge_edge(r.edge))
            throw std::runtime_error("collapse failed");
        ++count;
    }
    com->waste();
    return count;
}
} // namespace

// Mode 0 keeps the original fixed budget, 1 approaches a node target,
// 2 refines above a local error threshold, 3 collapses within tolerance.
extern "C" EMSCRIPTEN_KEEPALIVE
int femton_fit_adapt(int mode, int target, double threshold, int batch, int relax) {
    if (iteration >= iterations || batch < 1 || mode < 0 || mode > 3 ||
        target < 4 || target > maxNodes || !(threshold >= 0 && threshold <= 255))
        return -1;
    if (mode == 0 && relax) {
        session.step(iteration++, iterations, spacing, 0, batch, true, true, true, &peak);
        return session.swaps.count;
    }
    const int before = int(com->nodes.size()) - 4; // four padding nodes
    if (mode == 3 && peak > threshold)
        return -2;
    int delta = 0;
    if (mode == 1) {
        if (target > before)
            delta = grow(std::min(batch, target - before));
        else if (target < before)
            delta = -shrink(std::min(batch, before - target), 255);
    } else if (mode == 2) {
        delta = refine(std::min(batch, maxNodes - before), threshold);
    } else if (mode == 3) {
        delta = -shrink(batch, threshold);
    } else {
        session.swaps = redistribute(batch);
    }
    // A lower global loss can violate a local bound. In tolerance mode
    // change only patches for which every new face passed the test.
    if (relax && mode == 1) {
        if (iteration % 3 == 0 || delta)
            flips();
        int crossings = 0;
        double radius = std::max(.08, spacing * .24 * std::pow(.025, double(iteration) / iterations));
        descend(radius, true, crossings);
    }
    ++iteration;
    session.loss = refit(0, &peak);
    if (int(com->nodes.size()) != before + 4 + delta || (mode == 3 && peak > threshold + 1e-6))
        return -3;
    return mode == 0 ? session.swaps.count : std::abs(delta);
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
void femton_fit_render(uint8_t *rgba, float *xy) {
    std::vector<std::array<float, 3>> preview(W * H);
    for (auto t : com->ts) {
        auto p = corners(t);
        double det = cross(p);
        RGB c[3];
        int i = 0;
        for (auto e : *t) {
            *xy++ = p[i].x;
            *xy++ = H - p[i].y;
            for (int k = 0; k < 3; k++)
                c[i][k] = std::round(255 * e->c[k]);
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
