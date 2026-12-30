#pragma once
#include "video-metric.h"

// Sparse unbalanced Sinkhorn on local luma-contrast measures. Cells keep
// subpixel centroids and signed gradient direction. No color is written.
namespace videoTransport {
struct Cell {
    Vec2 p{0, 0}, normal{0, 0}, offset{0, 0};
    double mass = 0, scale = 1, sum = 0;
    void add(double m, Vec2 point, Vec2 g) {
        p += point * m;
        normal += g;
        mass += m;
    }
    void finish() {
        if (mass > 0) {
            p /= mass;
            normal /= mass;
        }
    }
};
struct Link {
    int src, dst;
    double kernel;
};
struct Pull {
    Vec2 offset{0, 0};
    double mass = 0;
};
struct Proposal {
    Node *node;
    Vec2 offset;
    double rank;
};

inline std::vector<Proposal> plan() {
    constexpr int side = 4, radius = 12;
    int nx = (W + side - 1) / side, ny = (H + side - 1) / side;
    std::vector<Cell> src(nx * ny), dst(nx * ny);
    std::vector<double> target(W * H), render(W * H), mass(W * H);
    for (int id = 0; id < W * H; id++) {
        target[id] = videoMetric::luma(image[id]);
        render[id] = target[id] + videoMetric::luma(observations::residual[id]);
    }
    auto cell = [&](int x, int y) { return (y / side) * nx + x / side; };
    for (int y = 1; y < H - 1; y++)
        for (int x = 1; x < W - 1; x++) {
            int id = y * W + x, bin = cell(x, y);
            auto add = [&](const std::vector<double> &l, Cell &c) {
                Vec2 g((l[id + 1] - l[id - 1]) * .5, (l[id + W] - l[id - W]) * .5);
                double m = std::sqrt(g.dot());
                if (m < .015)
                    return 0.;
                c.add(m, Vec2(x + .5, y + .5), g);
                return m;
            };
            mass[id] = add(render, src[bin]);
            add(target, dst[bin]);
        }
    for (auto &c : src)
        c.finish();
    for (auto &c : dst)
        c.finish();
    std::vector<Link> links;
    const int reach = radius / side;
    constexpr double entropy = 4., relax = 25. / (25. + entropy);
    for (int i = 0; i < nx * ny; i++) {
        if (!src[i].mass)
            continue;
        int cx = i % nx, cy = i / nx;
        for (int y = std::max(cy - reach, 0); y <= std::min(ny - 1, cy + reach); y++)
            for (int x = std::max(cx - reach, 0); x <= std::min(nx - 1, cx + reach); x++) {
                int j = y * nx + x;
                if (!dst[j].mass)
                    continue;
                double d2 = (src[i].p - dst[j].p).dot();
                if (d2 > radius * radius)
                    continue;
                double cost = d2 + 12 * (src[i].normal - dst[j].normal).dot();
                links.push_back({i, j, std::exp(-cost / entropy)});
            }
    }
    auto update = [](Cell &c) {
        c.scale = c.sum > 0 ? std::pow(c.mass / c.sum, relax) : 0;
        c.sum = 0;
    };
    for (int pass = 0; pass < 20; pass++) {
        for (auto &l : links)
            src[l.src].sum += l.kernel * dst[l.dst].scale;
        for (auto &c : src)
            update(c);
        for (auto &l : links)
            dst[l.dst].sum += l.kernel * src[l.src].scale;
        for (auto &c : dst)
            update(c);
    }
    for (auto &l : links) {
        auto &a = src[l.src], &b = dst[l.dst];
        double w = a.scale * l.kernel * b.scale;
        a.offset += (b.p - a.p) * w;
        a.sum += w;
    }
    // Project the matched fraction of each pixel through exactly the
    // integrated barycentric basis used to compute the rendered pixel.
    std::unordered_map<Node *, Pull> field;
    for (auto t : com->ts) {
        auto f = observations::current(&t->a);
        Pull *pull[3] = {&field[t->a.n], &field[t->a.nxt->n], &field[t->a.prv->n]};
        for (auto &r : f.rows) {
            if (!mass[r.id])
                continue;
            auto &a = src[cell(r.id % W, r.id / W)];
            if (!a.sum)
                continue;
            for (int i = 0; i < 3; i++) {
                double w = r.w[i] * mass[r.id] / a.mass;
                pull[i]->offset += a.offset * w;
                pull[i]->mass += a.sum * w;
            }
        }
    }
    std::vector<Proposal> out;
    for (auto n : com->ns)
        if (n->type_() == Node::Floating) {
            auto &p = field[n];
            Vec2 d = p.offset / (p.mass + .15);
            double length = std::sqrt(d.dot());
            if (length < .04)
                continue;
            if (length > 1.5)
                d *= 1.5 / length;
            out.push_back({n, d, p.mass * length});
        }
    std::stable_sort(out.begin(), out.end(), [](auto &a, auto &b) { return a.rank > b.rank; });
    if (out.size() > 130)
        out.resize(130);
    return out;
}
} // namespace videoTransport
