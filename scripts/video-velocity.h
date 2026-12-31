// Constant or affine velocity, fitted independently on either side of every
// edge. Use either pixel coverage or point samples at pixel centers.
namespace velocity {
bool active = false;
bool points = false;
double voteWeight = .15;
bool veto = false;
double weight = .15;
std::vector<std::array<float, 2>> backward;
bool source = true;
double coherence = 0;
int density = 1;
std::vector<RGB> previousError, original, tracked;
std::vector<int> valid;

double imageLoss() {
    if (!coherence)
        return loss();
    double total = 0;
    for (int id = 0; id < W * H; ++id) {
        RGB r = residual[id];
        for (int k = 0; k < 3; ++k)
            r[k] += image[id][k] - original[id][k];
        total += metric::energy(r);
    }
    return total;
}

// The previous fit lives on the current source frame. Trace target
// pixels back to that frame. Reject out-of-view and inconsistent tracks.
void prepareHistory() {
    if (!active)
        return;
    tracked.resize(W * H);
    valid.clear();
    if (coherence)
        original = image;
    for (int id = 0; id < W * H; ++id) {
        auto &b = backward[id];
        double x = id % W - b[0], y = id / W - b[1];
        if (x < 0 || x >= W - 1 || y < 0 || y >= H - 1)
            continue;
        int i = int(x), j = int(y);
        Vec2 forward(0, 0);
        RGB error{};
        for (int r = j; r <= j + 1; ++r)
            for (int c = i; c <= i + 1; ++c) {
                double a = (1 - std::abs(x - c)) * (1 - std::abs(y - r));
                int k = r * W + c;
                forward += Vec2(flow[k][0], flow[k][1]) * a;
                for (int ch = 0; ch < 3; ++ch)
                    error[ch] += previousError[k][ch] * a;
            }
        Vec2 observed(b[0], b[1]);
        if ((forward - observed).dot() > 1.)
            continue;
        valid.push_back(id);
        tracked[id] = error;
        // Penalize changes in the reconstruction error along tracks.
        // Shift the RGB target, keeping the total RGB weight constant.
        if (coherence)
            for (int ch = 0; ch < 3; ++ch)
                image[id][ch] += coherence * error[ch];
    }
}
Vec2 sourceVelocity(int id) {
    return Vec2(flow[id][0], flow[id][1]);
}
Vec2 sample(int id) {
    if (source)
        return sourceVelocity(id);
    auto v = backward[id];
    return Vec2(v[0], v[1]);
}
struct Attribute {
    Vec2 mean{0, 0};
    double error = 0;
    std::array<Vec2, 3> corner{Vec2(0,0), Vec2(0,0), Vec2(0,0)};
};
#include "video-direct.h"

// Center the regression on the samples, independent of vertex positions.
// Integer offsets make rank detection exact for collinear pixel centers.
Attribute pointFit(const Face &f) {
    Attribute a;
    int count = 0;
    Vec2 origin(0, 0), direction(0, 0), sum(0, 0), xv(0, 0), yv(0, 0);
    double xx = 0, yy = 0, xy = 0, vv = 0;
    bool plane = false;
    for (const auto &row : f.rows) {
        if (!observations::ownsCenter(f.p, row.id))
            continue;
        Vec2 q(row.id % W + .5, row.id / W + .5), v = sample(row.id);
        if (count == 0) origin = q;
        Vec2 d = q - origin;
        if (count == 1) direction = d;
        plane |= (direction ^ d) != 0;
        ++count;
        sum += d;
        a.mean += v;
        vv += v.dot();
        xx += d.x * d.x;
        xy += d.x * d.y;
        yy += d.y * d.y;
        xv += v * d.x;
        yv += v * d.y;
    }
    if (!count) return a;
    a.mean /= count;
    xx -= sum.x * sum.x / count;
    yy -= sum.y * sum.y / count;
    xy -= sum.x * sum.y / count;
    xv -= a.mean * sum.x;
    yv -= a.mean * sum.y;
    Vec2 dx(0, 0), dy(0, 0);
    if (unified && plane) {
        double det = xx * yy - xy * xy;
        dx = (xv * yy - yv * xy) / det;
        dy = (yv * xx - xv * xy) / det;
    } else if (unified && count > 1) {
        // Minimum-norm slope along the observed line.
        dx = xv / (xx + yy);
        dy = yv / (xx + yy);
    }
    a.error = std::max(0., vv - count * a.mean.dot() - (dx & xv) - (dy & yv));
    for (int i = 0; i < 3; ++i) {
        Vec2 d = f.p[i] - origin - sum / count;
        a.corner[i] = a.mean + dx * d.x + dy * d.y;
    }
    return a;
}
Attribute fit(const Face &f) {
    if (direct::enabled) return direct::fit(f);
    if (points) return pointFit(f);
    double area = 0, moment = 0;
    Vec2 sum(0, 0);
    Vec2 rhs[3] = {Vec2(0,0), Vec2(0,0), Vec2(0,0)};
    for (auto &row : f.rows) {
        double a = row.w[0] + row.w[1] + row.w[2];
        Vec2 v = sample(row.id);
        area += a;
        sum += v * a;
        moment += v.dot() * a;
        if (unified)
            for (int i=0; i<3; ++i)
                rhs[i] += v * row.w[i];
    }
    if (area <= 0)
        return {};
    Attribute a;
    a.mean = sum / area;
    if (!unified) {
        a.error = std::max(0., moment - sum.dot() / area);
        return a;
    }
    // Inverse of the triangular P1 mass matrix: 12/A (I - 11^T/4).
    // rhs is integrated over actual pixel/triangle intersections.
    for (int i=0; i<3; ++i) {
        a.corner[i] = (rhs[i] - sum * .25) * (12. / area);
        moment -= a.corner[i] & rhs[i];
    }
    a.error = std::max(0., moment);
    return a;
}
void assign(Edge *e, const Attribute &a) {
    for (int i=0; i<3; ++i,e=e->nxt)
        e->motion = a.corner[i];
}
void fitSource() {
    if (direct::enabled) {
        direct::prepare();
        for (auto t : com->ts) {
            auto f = current(&t->a);
            auto a = fit(f);
            assign(&t->a, a);
            direct::raster(f, a);
        }
    } else if (unified && !points)
        for (auto t : com->ts)
            assign(&t->a, fit(current(&t->a)));
}
double change(const Patch &old, const Patch &trial) {
    if (!active)
        return 0;
    double delta = 0;
    for (auto &f : trial)
        delta += weight * fit(f).error;
    for (auto &f : old)
        delta -= weight * fit(f).error;
    return delta;
}

// Refit after topology changes. Coordinates and velocities in top-down
// pixel units allow the field to be read independently of .qua ordering.
void record(std::ostream &out, int frame) {
    for (auto t : com->ts) {
        auto f = current(&t->a);
        auto a = fit(f);
        out << frame;
        for (auto p : f.p)
            out << ',' << p.x << ',' << H - p.y;
        out << ',' << a.mean.x << ',' << -a.mean.y << ',' << a.error;
        if (unified) {
            assign(&t->a, a);
            for (auto v : a.corner)
                out << ',' << v.x << ',' << -v.y;
        }
        out << '\n';
    }
}
} // namespace velocity
