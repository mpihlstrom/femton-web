#include "complex/image_fit.h"
#include <emscripten/emscripten.h>

namespace {
// Only used in a dedicated worker with its own Femton instance.
FitSession session{0, 0, 0};
int iteration, iterations, pairLimit;
double spacing;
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
int femton_fit_begin(const uint8_t *rgba, int width, int height, int cell, int steps) {
    if (!rgba || width < 1 || height < 1 || width > 1024 || height > 1024 ||
        cell < 2 || cell > 64 || steps < 0 || steps > 64)
        return 0;
    W = width;
    H = height;
    int cols = std::max(1, (W + cell / 2) / cell);
    int rows = std::max(1, (H + cell / 2) / cell);
    if (cols * rows > 65536)
        return 0;
    image.resize(W * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            for (int k = 0; k < 3; ++k)
                image[y * W + x][k] = rgba[4 * ((H - 1 - y) * W + x) + k] / 255.;
    std::vector<uint8_t> blank(cols * rows * 4, 255);
    auto grid = image_mesh::build_khalimsky_pixel_mesh(blank.data(), cols, rows, image_mesh::PixelQuads, W, H);
    if (!grid)
        return 0;
    delete com;
    com = grid;
    unit = 2. * com->canvas().x / W;
    iteration = 0;
    iterations = steps;
    spacing = cell;
    pairLimit = std::max(1, cols * rows / 12);
    session = FitSession{refit()};
    if (!iterations) updateViews();
    return 2 * cols * rows;
}

extern "C" EMSCRIPTEN_KEEPALIVE
double femton_fit_step() {
    if (iteration >= iterations)
        return -1;
    session.step(iteration++, iterations, spacing, 0, pairLimit, true, true, true);
    if (iteration == iterations) updateViews();
    return session.loss;
}
