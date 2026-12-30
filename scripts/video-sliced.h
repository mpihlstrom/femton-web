#pragma once
// Included by video-track.cpp after its motion and full-image scoring helpers.
namespace sliced {
double light(Edge *e) { return metric::luma({e->c.r, e->c.g, e->c.b}); }
struct Weight {
    Node *n;
    int bin;
    double mass;
};
struct Histogram {
    Vec2 axis;
    std::vector<double> src, dst;
    std::vector<Weight> weights;
    double origin;
    Histogram(Vec2 dir)
        : axis(dir), src(W + H + 4), dst(src.size()),
          origin(1 - std::min(0., W * dir.x) - std::min(0., H * dir.y)) {}
    double project(Vec2 p) const { return origin + (p & axis); }
    void add(Node *n, int b, double m) {
        if (m <= 0)
            return;
        src[b] += m;
        weights.push_back({n, b, m});
    }
    // Project |linear jump| times each endpoint basis function. Split at
    // the zero of the jump, then integrate quadratic polynomials exactly.
    void edge(Edge *e) {
        auto j = e->j;
        Vec2 p = pos(e->n), q = pos(j->n);
        double x = project(p), y = project(q), len = length(q - p);
        double a = light(e) - light(j->nxt), b = light(e->nxt) - light(j);
        if (!a && !b)
            return;
        auto piece = [&](double l, double h) {
            double mid = (l + h) * .5, r = (h - l) * .5, u = mid - r / std::sqrt(3.),
                   v = mid + r / std::sqrt(3.);
            double m = std::abs(a + (b - a) * u) * r * len, n = std::abs(a + (b - a) * v) * r * len;
            int bin = int(x + (y - x) * mid);
            add(e->n, bin, m * (1 - u) + n * (1 - v));
            add(j->n, bin, m * u + n * v);
        };
        double root = a * b < 0 ? a / (a - b) : -1;
        double t = 0;
        auto until = [&](double end) {
            if (t < root && root < end) {
                piece(t, root);
                t = root;
            }
            if (end > t)
                piece(t, end);
            t = end;
        };
        if (y > x)
            for (double s = std::floor(x) + 1; s < y; s++)
                until((s - x) / (y - x));
        if (y < x)
            for (double s = std::ceil(x) - 1; s > y; s--)
                until((s - x) / (y - x));
        until(1);
    }
    // Cumulative barycentric moments of a triangle clipped by a line.
    // The part on the isolated vertex side is a similar wedge with
    // area fraction u*v. Its centroid gives all three first moments.
    void triangle(Tri *t) {
        Edge *e = &t->a;
        Vec2 a = pos(e->n), b = pos(e->nxt->n), c = pos(e->prv->n);
        Vec2 g = normal(a - c) * (light(e->nxt) - light(e)) + normal(b - a) * (light(e->prv) - light(e));
        double mass = .5 * length(g);
        if (!mass)
            return;
        struct Vertex {
            double s;
            Node *n;
        };
        Vertex v[3] = {{project(a), e->n}, {project(b), e->nxt->n}, {project(c), e->prv->n}};
        std::sort(v, v + 3, [](auto x, auto y) { return x.s < y.s; });
        double x = v[0].s, y = v[1].s, z = v[2].s;
        RGB prev{};
        for (int i = int(x); i <= int(z); i++) {
            double s = i + 1.;
            RGB m{1., 1., 1.}; // units of one third of the triangle
            if (s < y) {
                double u = (s - x) / (y - x), w = (s - x) / (z - x);
                m = {u * w * (3 - u - w), u * w * u, u * w * w};
            } else if (s < z) {
                double u = (z - s) / (z - y), w = (z - s) / (z - x);
                m = {1 - u * w * w, 1 - u * w * u, 1 - u * w * (3 - u - w)};
            }
            for (int k = 0; k < 3; k++)
                add(v[k].n, i, mass * (m[k] - prev[k]) / 3);
            prev = m;
        }
    }
    // Quantile coupling with mass splitting, followed by barycentric
    // projection of each source bin's destinations.
    std::vector<double> displacement() const {
        double a = 0, b = 0;
        for (double m : src)
            a += m;
        for (double m : dst)
            b += m;
        std::vector<double> d(src.size());
        if (a < 1e-10 || b < 1e-10)
            return d;
        size_t j = 0;
        double left = dst[0] / b;
        for (size_t i = 0; i < src.size(); i++) {
            if (!src[i])
                continue;
            double m = src[i] / a, remaining = m;
            while (remaining > 0 && j < dst.size()) {
                if (left <= 0) {
                    if (++j == dst.size())
                        break;
                    left = dst[j] / b;
                }
                double take = std::min(left, remaining);
                d[i] += take * (double(j) - double(i)) / m;
                remaining -= take;
                left -= take;
            }
        }
        return d;
    }
};

struct Raster {
    struct Sample {
        Vec2 p;
        double mass;
    };
    std::vector<Sample> samples;
    Raster() {
        std::vector<double> y(W * H);
        for (int i = 0; i < W * H; i++)
            y[i] = metric::luma(image[i]);
        for (int j = 0; j < H; j++)
            for (int i = 0; i < W; i++) {
                int k = j * W + i;
                double dx = (y[k + (i + 1 < W)] - y[k - (i > 0)]) / (i > 0 && i + 1 < W ? 2. : 1.);
                double dy = (y[k + W * (j + 1 < H)] - y[k - W * (j > 0)]) / (j > 0 && j + 1 < H ? 2. : 1.);
                double m = std::hypot(dx, dy);
                if (m > 0)
                    samples.push_back({Vec2(i + .5, j + .5), m});
            }
    }
    void project(Histogram &h) const {
        for (auto &s : samples) {
            double x = h.project(s.p) - .5;
            int i = int(x);
            h.dst[i] += s.mass * (1 - (x - i));
            h.dst[i + 1] += s.mass * (x - i);
        }
    }
};

// Only transversal flips and moves are allowed in a trial. No allocation,
// erasure or change of list order. Save the exact state modified by Consec,
// including padding twins, so rejection never round-trips through .qua.
struct State {
    struct Vertex {
        Node *n;
        Vec2i cp, pp;
        Edge *entry;
        bool dirty;
    };
    struct Half {
        Edge *e;
        Node *n;
        Edge *j;
        Col c;
        Vec2 motion;
        double w;
        int8_t sx, sy;
    };
    struct Triangle {
        Tri *t;
        Tri::Type type;
        Col c;
    };
    std::vector<Vertex> nodes;
    std::vector<Half> edges;
    std::vector<Triangle> triangles;
    State() {
        for (auto n : com->nodes)
            nodes.push_back({n, n->cp, n->pp, n->entry(), n->contours_dirty});
        for (auto t : com->trigons) {
            triangles.push_back({t, t->type, t->color});
            for (auto e : *t)
                edges.push_back({e, e->n, e->j, e->c, e->motion, e->w, e->sx, e->sy});
        }
    }
    void restore() const {
        for (auto &v : nodes) {
            v.n->cp = v.cp;
            v.n->pp = v.pp;
            v.n->setentry(v.entry);
            v.n->contours_dirty = v.dirty;
        }
        for (auto &h : edges) {
            h.e->n = h.n;
            h.e->j = h.j;
            h.e->c = h.c;
            h.e->motion = h.motion;
            h.e->w = h.w;
            h.e->sx = h.sx;
            h.e->sy = h.sy;
        }
        for (auto &t : triangles) {
            t.t->color = t.c;
            t.t->type = t.type;
        }
    }
};
struct Field {
    struct Pull {
        Vec2 d{0, 0};
        double mass = 0;
    };
    std::unordered_map<Node *, Pull> byNode;
    void accumulate(Histogram &h) {
        for (auto t : com->ts) {
            h.triangle(t);
            for (auto e : *t)
                if (e->first_half() && !jpadding(e))
                    h.edge(e);
        }
        auto d = h.displacement();
        for (auto &w : h.weights) {
            auto &p = byNode[w.n];
            p.d += h.axis * (w.mass * d[w.bin]);
            p.mass += w.mass;
        }
    }
    int apply(double scale) const {
        struct Move {
            Node *n;
            Vec2 p, d;
        };
        std::vector<Move> moves;
        int steps = 1, flips = 0;
        for (auto n : com->ns)
            if (n->type_() == Node::Floating && activity::star(n)) {
                auto it = byNode.find(n);
                if (it == byNode.end())
                    continue;
                auto &v = it->second;
                Vec2 d = v.d * (scale / v.mass);
                steps = std::max(steps, int(std::ceil(length(d) / 1.5)));
                moves.push_back({n, pos(n), d});
            }
        for (int i = 1; i <= steps; i++)
            for (auto &m : moves) {
                Vec2 d = m.p + m.d * (double(i) / steps) - pos(m.n);
                if (length(d) > 1.5)
                    d *= 1.5 / length(d);
                for (int k = 0; k < 7; k++, d *= .5) {
                    Vec2i dest = grid(pos(m.n) + d);
                    if (dest == m.n->cp)
                        break;
                    int events;
                    if (!admissible(m.n, pixel(dest), events) || (events && !allowCrossing))
                        continue;
                    if (com->move_consec(*m.n, dest) != (events ? Core::Flipped : Core::NoFlip))
                        throw std::runtime_error("sliced transport crossing");
                    flips += events;
                    break;
                }
            }
        return flips;
    }
};

// Nonnegative coordinate descent on one scalar per whole projection.
// The quadratic model uses the same positive diagonal as the position
// gradient step, and includes interactions between projection fields.
Field combine(const std::vector<Field> &directions) {
    std::unordered_map<Node *, Force> forces;
    gradient(forces);
    std::vector<Node *> nodes;
    for (auto n : com->ns)
        if (n->type_() == Node::Floating)
            nodes.push_back(n);
    int count = int(directions.size());
    std::vector<std::vector<Vec2>> offsets(count, std::vector<Vec2>(nodes.size(), Vec2(0, 0)));
    for (int k = 0; k < count; k++)
        for (size_t i = 0; i < nodes.size(); i++) {
            auto &pulls = directions[k].byNode;
            auto it = pulls.find(nodes[i]);
            if (it != pulls.end())
                offsets[k][i] = it->second.d / it->second.mass;
        }
    std::vector<double> coeff(count);
    std::vector<Vec2> total(nodes.size(), Vec2(0, 0));
    for (int pass = 0; pass < 8; pass++)
        for (int k = 0; k < count; k++) {
            double deriv = 0, curvature = 0;
            for (size_t i = 0; i < nodes.size(); i++) {
                auto &f = forces[nodes[i]];
                auto d = offsets[k][i];
                double weight = f.scale + .015;
                deriv += (f.grad + total[i] * weight) & d;
                curvature += weight * d.dot();
            }
            if (curvature < 1e-10)
                continue;
            double next = std::clamp(coeff[k] - deriv / curvature, 0., 1.);
            for (size_t i = 0; i < nodes.size(); i++)
                total[i] += offsets[k][i] * (next - coeff[k]);
            coeff[k] = next;
        }
    Field result;
    for (size_t i = 0; i < nodes.size(); i++)
        result.byNode[nodes[i]] = {total[i], 1.};
    return result;
}

// Optional experiment snapshots of the predicted pixel averages. Read
// the full residual before recoloring, without touching live mesh state.
void preview(int frame, const char *stage) {
    if (!std::getenv("VIDEO_SLICED_PREVIEW"))
        return;
    std::ostringstream path;
    path << stage << "-" << std::setw(4) << std::setfill('0') << frame << ".ppm";
    std::ofstream out(path.str(), std::ios::binary);
    out << "P6\n" << W << " " << H << "\n255\n";
    for (int y = H - 1; y >= 0; y--)
        for (int x = 0; x < W; x++) {
            int id = y * W + x;
            for (int k = 0; k < 3; k++)
                out.put(char(std::lround(255 * std::clamp(image[id][k] + residual[id][k], 0., 1.))));
        }
    if (!out)
        throw std::runtime_error("sliced preview write failed");
}

void run(int frame, int mode, std::ostream &vectors, std::ostream &log) {
    constexpr int count = 16;
    bool sequential = mode == 4, weighted = mode == 5;
    Raster raster;
    std::vector<Field> directions;
    std::vector<Histogram> projections;
    Field simultaneous;
    for (int k = 0; k < count; k++) {
        // Even coverage, with successive directions nearly perpendicular.
        double angle = std::acos(-1.) * ((7 * k) % count + .37) / count;
        projections.emplace_back(Vec2(std::cos(angle), std::sin(angle)));
        auto &h = projections.back();
        raster.project(h);
        if (weighted) {
            directions.emplace_back();
            directions.back().accumulate(h);
        } else if (!sequential)
            simultaneous.accumulate(h);
    }
    if (weighted)
        simultaneous = combine(directions);
    State before;
    double initial = loss();
    preview(frame, "before");
    for (double scale : {1., .25, .0625, .015625}) {
        int flips = 0;
        if (sequential) {
            for (auto &base : projections) {
                Histogram h(base.axis);
                h.dst = base.dst;
                Field f;
                f.accumulate(h);
                flips += f.apply(2 * scale / count);
            }
        } else
            flips = simultaneous.apply((weighted ? 1. : 2.) * scale);
        check();
        double trial = colors(0);
        if (scale == 1.)
            preview(frame, "proposal");
        bool accept = trial + 1e-6 < initial;
        log << frame << "," << scale << "," << rmse(initial) << "," << rmse(trial) << "," << flips << ","
            << accept << "\n";
        if (!accept && scale == 1.) {
            for (auto &v : before.nodes)
                if (v.n->type_() == Node::Floating && !(v.n->cp == v.cp)) {
                    auto p = pixel(v.cp), d = pos(v.n) - p;
                    vectors << frame << "," << p.x << "," << H - p.y << "," << d.x << "," << -d.y << ",0\n";
                }
        }
        if (accept) {
            transportFlips = flips;
            for (auto &v : before.nodes)
                if (v.n->type_() == Node::Floating && !(v.n->cp == v.cp)) {
                    auto p = pixel(v.cp), d = pos(v.n) - p;
                    vectors << frame << "," << p.x << "," << H - p.y << "," << d.x << "," << -d.y << ",1\n";
                    ++transportMoves;
                }
            return;
        }
        before.restore();
    }
    check();
    if (std::abs(colors(0) - initial) > 1e-6)
        throw std::runtime_error("sliced rollback");
}
} // namespace sliced
