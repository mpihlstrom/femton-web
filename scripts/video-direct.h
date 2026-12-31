// Included in namespace velocity. Linearized RGB constraints on point samples.
// Positive velocity always means forward motion, even on the target mesh.
namespace direct {
bool enabled = false, search = false, neighbors = false;
std::vector<RGB> previous;
struct Equation {
    double xx = 0, xy = 0, yy = 0, x = 0, y = 0, constant = 0;
};
std::vector<Equation> rows;

// Coarse linearization point only. Search a single shift per triangle using
// up to 32 samples, favoring no motion for ambiguous or uniform patches.
int shift(const Face &f, const std::vector<RGB> &a, const std::vector<RGB> &b) {
    if (!search || f.rows.empty())
        return 0;
    int offset = 0;
    double best = 1e30;
    int stride = (int(f.rows.size()) + 31) / 32;
    for (int dy = -5; dy <= 5; ++dy)
        for (int dx = -5; dx <= 5; ++dx) {
            double cost = 0;
            for (int j = 0; j < int(f.rows.size()); j += stride) {
                int id = f.rows[j].id;
                int x = id % W + dx, y = id / W + dy;
                double e = .12;
                if (x >= 0 && x < W && y >= 0 && y < H) {
                    e = 0;
                    for (int k = 0; k < 3; ++k) {
                        double d = a[id][k] - b[id + dx + dy * W][k];
                        e += d * d;
                    }
                }
                cost += std::min(e, .12) + .0001 * (dx * dx + dy * dy);
                if (cost >= best)
                    break;
            }
            if (cost < best) {
                best = cost;
                offset = dx + dy * W;
            }
        }
    return offset;
}

void prepare() {
    const auto &a = source ? previous : image;
    const auto &b = source ? image : previous;
    const int sign = source ? 1 : -1;
    rows.assign(W * H, {});
    std::unordered_map<Tri *, int> shifts;
    if (search)
        for (auto t : com->ts)
            shifts[t] = shift(current(&t->a), a, b);
    // Freeze the linearization for the whole pass so competing triangulations
    // see identical equations, even after moving a sample to a new face.
    for (auto t : com->ts) {
        auto f = current(&t->a);
        int own = search ? shifts.at(t) : 0;
        std::array<int, 4> options{};
        int count = 1;
        if (neighbors)
            for (auto e : *t)
                if (!jpadding(e))
                    options[count++] = shifts.at(e->j->t);
        for (auto &r : f.rows) {
            int id = r.id, offset = own;
            if (neighbors) {
                auto cost = [&](int candidate) {
                    int dy = int(std::round(double(candidate) / W)), dx = candidate - dy * W;
                    if (id % W + dx < 0 || id % W + dx >= W || id / W + dy < 0 || id / W + dy >= H)
                        return 4.;
                    double e = candidate == own ? 0. : .003;
                    for (int k = 0; k < 3; ++k) {
                        double d = a[id][k] - b[id + candidate][k];
                        e += d * d;
                    }
                    return e;
                };
                double best = cost(own);
                for (int j = 0; j < count; ++j) {
                    if (options[j] == own)
                        continue;
                    double e = cost(options[j]);
                    if (e < best) {
                        best = e;
                        offset = options[j];
                    }
                }
            }
            int q = id + offset;
            int dy = int(std::round(double(offset) / W)), dx = offset - dy * W;
            int x = id % W + dx, y = id / W + dy;
            if (x < 1 || x >= W - 1 || y < 1 || y >= H - 1)
                continue;
            auto &o = rows[id];
            for (int k = 0; k < 3; ++k) {
                double gx = (b[q + 1][k] - b[q - 1][k]) * .5;
                double gy = (b[q + W][k] - b[q - W][k]) * .5;
                double d = sign * (a[id][k] - b[q][k] + gx * dx + gy * dy);
                o.xx += gx * gx;
                o.xy += gx * gy;
                o.yy += gy * gy;
                o.x += gx * d;
                o.y += gy * d;
                o.constant += d * d;
            }
            double w = 1 / (.003 + o.xx + o.yy);
            o.xx *= w;
            o.xy *= w;
            o.yy *= w;
            o.x *= w;
            o.y *= w;
            o.constant *= w;
        }
    }
}

// One coupled six-parameter least-squares fit. A small ridge toward rest
// makes underdetermined tangential velocities and empty corners deterministic.
Attribute fit(const Face &f) {
    double g[6][6]{}, rhs[6]{}, u[6]{};
    double energy = 0;
    for (const auto &r : f.rows) {
        auto &o = rows[r.id];
        energy += o.constant;
        for (int i = 0; i < 3; ++i) {
            rhs[2 * i] += r.w[i] * o.x;
            rhs[2 * i + 1] += r.w[i] * o.y;
            for (int j = 0; j <= i; ++j) {
                double m = r.w[i] * r.w[j];
                g[2 * i][2 * j] += m * o.xx;
                g[2 * i + 1][2 * j] += m * o.xy;
                if (i != j)
                    g[2 * i][2 * j + 1] += m * o.xy;
                g[2 * i + 1][2 * j + 1] += m * o.yy;
            }
        }
    }
    for (int i = 0; i < 6; ++i) {
        g[i][i] += .001 * (1 + f.rows.size() / 3.);
        for (int j = 0; j <= i; ++j) {
            double z = g[i][j];
            for (int k = 0; k < j; ++k)
                z -= g[i][k] * g[j][k];
            g[i][j] = i == j ? std::sqrt(z) : z / g[j][j];
        }
        double v = rhs[i];
        for (int j = 0; j < i; ++j)
            v -= g[i][j] * u[j];
        u[i] = v / g[i][i];
    }
    for (int i = 5; i >= 0; --i) {
        for (int j = i + 1; j < 6; ++j)
            u[i] -= g[j][i] * u[j];
        u[i] /= g[i][i];
        energy -= rhs[i] * u[i];
    }
    if (!std::isfinite(energy) || energy < -1e-6)
        throw std::runtime_error("direct regression");
    Attribute a;
    a.error = std::max(0., energy);
    for (int i = 0; i < 3; ++i) {
        a.corner[i] = Vec2(u[2 * i], u[2 * i + 1]);
        a.mean += a.corner[i] / 3.;
    }
    return a;
}

// The existing temporal split heuristic samples the fitted source surface.
void raster(const Face &f, const Attribute &a) {
    for (auto &r : f.rows) {
        Vec2 v(0, 0);
        for (int i = 0; i < 3; ++i)
            v += a.corner[i] * r.w[i];
        flow[r.id] = {float(v.x), float(v.y)};
    }
}
} // namespace direct
