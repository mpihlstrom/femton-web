#include "complex/image_fit.h"
#include "state.h"
#include <fstream>
#include <iostream>

namespace {
std::vector<RGB> preview;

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
    FitSession session{loss};
    for (int i = 0; i < iters; i++) {
        int split = recycle ? 0 : (extra + iters - i - 1) / (iters - i);
        session.step(i, iters, cell, split, extra, recycle, mode != "fixed", recycle || mode == "kinetic");
        if (recycle && extra > 0)
            std::cout << "pairs " << session.swaps.count << " gain " << session.swaps.gain << std::endl;
        std::cout << i + 1 << " triangles " << faces().size() << " loss " << session.loss << " moved "
                  << session.moves << " flips " << session.swapped << " crossings " << session.crossings << std::endl;
        extra -= split;
    }
    save(prefix);
    delete com;
    delete view;
    Root::clear_mpzs();
}
