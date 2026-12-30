#pragma once
#include "complex/image_observations.h"

// RGB predictions stay in the same encoded space as Femton's renderer.
// Mean squared error = (1-p)*mean(dRGB²) + p*(Y' error)².
// Normalization preserves both the scale and the cost of neutral errors.
namespace videoMetric {
constexpr RGB y{.2126, .7152, .0722};
double mix = 0;
inline double luma(const RGB &v) { return v[0] * y[0] + v[1] * y[1] + v[2] * y[2]; }
inline double norm2(const RGB &v) { return v[0] * v[0] + v[1] * v[1] + v[2] * v[2]; }
inline double energy(const RGB &v) {
    double l = luma(v);
    return (1 - mix) * norm2(v) + 3 * mix * l * l;
}
inline double component(const RGB &v, int k) { return (1 - mix) * v[k] + 3 * mix * y[k] * luma(v); }
inline double diagonal(int k) { return (1 - mix) + 3 * mix * y[k] * y[k]; }

// RGB box-constrained block solve. Grad stores the unweighted gradient,
// so updating one channel also changes the luma gradient of the other two.
inline void optimize(observations::Face &f) {
    if (!mix) {
        f.optimize();
        return;
    }
    double gram[3][3]{};
    RGB grad[3]{};
    for (auto &r : f.rows)
        for (int i = 0; i < 3; i++)
            for (int k = 0; k < 3; k++) {
                gram[i][k] += r.w[i] * r.w[k];
                grad[i][k] += r.w[i] * observations::residual[r.id][k];
            }
    f.apply(-1);
    for (int pass = 0; pass < 24; pass++) {
        double largest = 0;
        for (int i = 0; i < 3; i++) {
            if (gram[i][i] < 1e-18)
                continue;
            for (int k = 0; k < 3; k++) {
                auto &c = f.color[i][k];
                double delta = std::clamp(c - component(grad[i], k) / (gram[i][i] * diagonal(k)), 0., 1.) - c;
                c += delta;
                largest = std::max(largest, std::abs(delta));
                for (int j = 0; j < 3; j++)
                    grad[j][k] += gram[j][i] * delta;
            }
        }
        if (largest < 1e-9)
            break;
    }
    f.apply(1);
}
} // namespace videoMetric
