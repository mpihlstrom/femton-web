// Initial grid reduction is offline. Use the separable surface loss for the
// expensive collapse search, then switch to the exact pixel-average objective.
#include "complex/image_observations.h"
#include "state.h"
#include "video-params.h"
#include <fstream>
#include <iostream>

int main() {
    srand(42);
    Root::init_mpzs();
    view = new Camera();
    VideoParams params;
    W = params.width;
    H = params.height;
    size_t target = params.nodes + 4;
    std::ifstream in("frames.bin", std::ios::binary);
    image.resize(W * H);
    for (auto &pixel : image)
        for (auto &c : pixel)
            c = in.get() / 255.;
    if (!in)
        throw std::runtime_error("missing first frame");
    double density = std::sqrt(std::min(params.nodes * 8.192, 40000.) / (W * H));
    int cols = std::clamp(int(std::round(W * density)), 2, W);
    int rows = std::clamp(int(std::round(H * density)), 2, H);
    std::vector<uint8_t> blank(cols * rows * 4, 255);
    com = image_mesh::build_khalimsky_pixel_mesh(blank.data(), cols, rows, image_mesh::PixelQuads, W, H);
    unit = 2. * com->canvas().x / W;
    refit();
    int pass = 0;
    while (com->nodes.size() > target) {
        auto candidates = scoreRemovals(true);
        std::unordered_set<Node *> used;
        int taken = 0, limit = com->nodes.size() - target;
        for (auto r : candidates) {
            if (!r.edge || used.count(r.source))
                continue;
            bool conflict = false;
            for (auto e : *r.source)
                if (used.count(e->nxt->n))
                    conflict = true;
            if (conflict)
                continue;
            used.insert(r.source);
            for (auto e : *r.source)
                if (!e->nxt->n->invalid())
                    used.insert(e->nxt->n);
            if (!com->merge_edge(r.edge))
                throw std::runtime_error("collapse");
            if (++taken >= limit)
                break;
        }
        if (!taken)
            throw std::runtime_error("stalled");
        com->waste();
        if (++pass % 3 == 0)
            flips();
        std::cout << pass << " grid " << com->nodes.size() - 4 << std::endl;
    }
    FitSession session{refit()};
    for (int i = 0; i < 16; ++i) {
        session.step(i, 16, 16, 0, 12, true, true, true);
        std::cout << i << " initial " << 255 * std::sqrt(session.loss / (3 * W * H)) << std::endl;
    }
    observations::model = observations::Average;
    observations::solveColors(5);
    for (int i = 0; i < 3; i++) {
        observations::diagonals();
        observations::positions(i, 1.2 / (1 + i));
        std::cout << "B " << 255 * std::sqrt(observations::solveColors(3) / (3 * W * H)) << std::endl;
    }
    if (!State::export_to(*com, "initial.qua"))
        throw std::runtime_error("export");
}
