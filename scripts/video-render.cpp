// Re-open every exported mesh with Femton before rasterizing it. No source
// pixels participate in either render. Write supersampled RGB and XY pairs.
#include "globals.h"
#include "state.h"
#include "video-params.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

int main(int argc, char **argv) {
    if (argc != 2 && argc != 3)
        return 1;
    Tri::Cross::Root::init_mpzs();
    view = new Camera();
    VideoParams params;
    const int width = params.width * 4, height = params.height * 4;
    std::vector<uint8_t> rgb(width * height * 3);
    std::vector<float> xy;
    std::ifstream counts;
    if (argc == 3) counts.open(argv[2]);
    for (int i = 0; i < std::stoi(argv[1]); ++i) {
        std::ostringstream key;
        key << "qua/" << std::setw(4) << std::setfill('0') << i << ".qua";
        com = State::load_from(key.str());
        int expected = params.nodes;
        if (argc == 3 && (!(counts >> expected) || expected < 4))
            throw std::runtime_error("missing node count");
        if (!com || com->nodes.size() != size_t(expected + 4))
            throw std::runtime_error("invalid export");
        std::fill(rgb.begin(), rgb.end(), 0);
        xy.clear();
        int64_t total = 0;
        for (auto t : com->ts) {
            auto area = Vec2i::area(t->a.n->cp, t->b.n->cp, t->c.n->cp);
            if (area <= 0)
                throw std::runtime_error("inversion");
            total += area;
            double x[3], y[3], col[3][3];
            int j = 0;
            for (auto e : *t) {
                if (!e->j || e->j->j != e || e->j->n != e->nxt->n)
                    throw std::runtime_error("bad twin");
                x[j] = (1 + double(e->n->cp.x) / com->canvas().x) * width / 2;
                y[j] = (1 - double(e->n->cp.y) / com->canvas().y) * height / 2;
                xy.push_back(x[j]);
                xy.push_back(y[j]);
                for (int k = 0; k < 3; ++k)
                    col[j][k] = 255 * e->c[k];
                j++;
            }
            auto [xl, xh] = std::minmax_element(x, x + 3);
            auto [yl, yh] = std::minmax_element(y, y + 3);
            if (*xl < 0 || *yl < 0 || *xh > width || *yh > height)
                throw std::runtime_error("bounds");
            double b = x[1] - x[0], c = y[1] - y[0], d = x[2] - x[0], e = y[2] - y[0], det = b * e - c * d;
            for (int v = int(*yl); v < *yh; v++)
                for (int u = int(*xl); u < *xh; u++) {
                    double X = u + .5 - x[0], Y = v + .5 - y[0];
                    double l = (X * e - Y * d) / det, m = (Y * b - X * c) / det, w = 1 - l - m;
                    if (std::min({l, m, w}) < -1.e-10)
                        continue;
                    for (int k = 0; k < 3; k++)
                        rgb[(v * width + u) * 3 + k] =
                            uint8_t(w * col[0][k] + l * col[1][k] + m * col[2][k] + .5);
                }
        }
        if (total != 8LL * com->canvas().x * com->canvas().y)
            throw std::runtime_error("coverage");
        int count = xy.size();
        std::cout.write((char *)&count, sizeof(count));
        std::cout.write((char *)xy.data(), count * sizeof(float));
        std::cout.write((char *)rgb.data(), rgb.size());
        delete com;
    }
}
