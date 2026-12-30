// Refine a DIS prior independently at each pixel. RGB and flows use
// bottom-up mesh coordinates. Backward vectors are stored with reversed sign.
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <vector>

using RGB = std::array<unsigned char, 3>;
using Flow = std::array<float, 2>;

template<class T> bool read(std::vector<T> &a) {
    return bool(std::cin.read(reinterpret_cast<char *>(a.data()), a.size()*sizeof(T)));
}
template<class T> void write(const std::vector<T> &a) {
    std::cout.write(reinterpret_cast<const char *>(a.data()), a.size()*sizeof(T));
}

int main(int argc, char **argv) {
    if (argc != 3) return 1;
    const int w = std::stoi(argv[1]), h = std::stoi(argv[2]);
    std::vector<RGB> prev(w*h), now(w*h);
    std::vector<Flow> flow(w*h);
    if (!read(prev)) return 2;
    write(prev);
    while (read(now)) {
        write(now);
        for (int sign : {1, -1}) {
            if (!read(flow)) return 3;
            auto &a = sign == 1 ? prev : now;
            auto &b = sign == 1 ? now : prev;
#pragma omp parallel for
            for (int i = 0; i < w*h; ++i) {
                float px = i%w + sign*flow[i][0], py = i/w + sign*flow[i][1];
                float bx = px, by = py, best = 1e30f;
                auto test = [&](float x, float y) {
                    if (x<0 || y<0 || x>w-1 || y>h-1) return;
                    int u = std::min(int(x), w-2), v = std::min(int(y), h-2);
                    float dx = x-u, dy = y-v;
                    float cost = 192*((x-px)*(x-px)+(y-py)*(y-py));
                    auto *p = &b[v*w+u];
                    for (int k = 0; k < 3; ++k) {
                        float diff = (1-dy)*((1-dx)*p[0][k]+dx*p[1][k])
                                   + dy*((1-dx)*p[w][k]+dx*p[w+1][k]) - a[i][k];
                        cost += diff*diff;
                    }
                    if (cost < best) { best = cost; bx = x; by = y; }
                };
                if (px<0 || py<0 || px>w-1 || py>h-1) continue;
                test(px,py);
                for (int dy=-2; dy<=2; ++dy)
                    for (int dx=-2; dx<=2; ++dx)
                        test(std::round(px)+dx,std::round(py)+dy);
                flow[i] = {sign*(bx-i%w),sign*(by-i/w)};
            }
            write(flow);
        }
        prev.swap(now);
    }
    return std::cin.gcount() || !std::cout ? 4 : 0;
}
