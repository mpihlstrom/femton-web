// Standalone numerical regression for the harmonic color spaces.
// Build command in HANDOVER_OPTIMIZATION.md.
#include "common/color.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

static int test_cielab() {
    Col::active_space = Col::CieLabRel;
    constexpr int intervals = 2000000;
    constexpr double golden_angle = 2.399963229728653;
    double worst = 0.0;
    for (int i = 0; i <= intervals; ++i) {
        // Equal-area spiral including the two neutral poles. Radius 200
        // puts every target outside sRGB so each call exercises projection.
        double x = 2.0 * i / intervals - 1.0;
        double radius = 200.0 * std::sqrt(1.0 - x * x);
        double L = 50.0 + 200.0 * x;
        double A = radius * std::cos(i * golden_angle);
        double B = radius * std::sin(i * golden_angle);
        Col ref = Col::from_lab(L, A, B);
        Col fast = Col::from_lab(L, A, B, 1.0, nullptr, nullptr, true);
        double error = std::max({std::abs(fast.r - ref.r), std::abs(fast.g - ref.g),
                                 std::abs(fast.b - ref.b)});
        if (!(fast.r >= 0 && fast.r <= 1 && fast.g >= 0 && fast.g <= 1 &&
              fast.b >= 0 && fast.b <= 1 && fast.a == 1 && error <= 1e-10) ||
            ((i == 0 || i == intervals) && error != 0)) {
            std::fprintf(stderr, "CIELAB projection mismatch at ray %d (error %.12g)\n", i, error);
            return 1;
        }
        worst = std::max(worst, error);
    }
    std::printf("%d rays, identical poles, max sRGB channel difference %.12g\n", intervals + 1, worst);
    return 0;
}

static double difference(Col const& a, Col const& b) {
    return std::max({std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b)});
}

static bool test_oklab() {
    Col::active_space = Col::OklabSphere;
    constexpr int n = 1000000;
    double worst_rgb = 0.0, worst_xyz = 0.0;
    for (int i = 0; i <= n; ++i) {
        double x = 2.0 * i / n - 1.0;
        double r = std::sqrt(1.0 - x * x);
        double y = r * std::cos(i * 2.399963229728653);
        double z = r * std::sin(i * 2.399963229728653);
        Col ref = Col::from_space(x, y, z);
        Col fast = Col::from_space(x, y, z, 1, nullptr, nullptr, true);
        double rgb = difference(ref, fast);
        double a, b, c, u, v, w;
        ref.to_space(a, b, c);
        ref.to_space(u, v, w, true);
        double xyz = std::max({std::abs(a - u), std::abs(b - v), std::abs(c - w)});
        if (!(rgb <= 1e-10 && xyz <= 1e-10) || ((i == 0 || i == n) && rgb != 0)) {
            std::fprintf(stderr, "Oklab mismatch at %d (sRGB %.12g, sphere %.12g)\n", i, rgb, xyz);
            return false;
        }
        worst_rgb = std::max(worst_rgb, rgb);
        worst_xyz = std::max(worst_xyz, xyz);
    }
    std::printf("Oklab %d rays, max sRGB %.12g, sphere %.12g\n", n + 1, worst_rgb, worst_xyz);
    return true;
}

static bool test_rgb() {
    Col::active_space = Col::RgbSphere;
    for (int r = 0; r <= 32; ++r)
    for (int g = 0; g <= 32; ++g)
    for (int b = 0; b <= 32; ++b) {
        for (double alpha : {1.0, 0.4, 0.0}) {
            Col col(r / 32.0, g / 32.0, b / 32.0, alpha);
            double x, y, z;
            col.to_space(x, y, z);
            Col expected(col.r * alpha, col.g * alpha, col.b * alpha);
            double radius = 2 * difference(expected, Col(0.5, 0.5, 0.5));
            Col out = Col::from_space(x, y, z, alpha);
            if (!(std::abs(std::sqrt(x * x + y * y + z * z) - radius) < 1e-12 &&
                  difference(expected, out) < 1e-12 && out.a == alpha)) return false;
        }
    }
    SphereWalkGuide guide;
    guide.sigma = 0.3;
    Col red(1, 0, 0);
    Col drift = Col::from_space(1, -1, -1, 1, nullptr, &guide);
    if (!(drift.r == 1 && drift.g == 0 && drift.b > 0 && drift.b < 1 &&
          difference(red, Col::from_space(1, -1, -1)) == 0 &&
          std::abs(red.dist(Col(0, 1, 1)) - 100) < 1e-12)) return false;
    std::puts("RGB sphere grid, premultiplied alpha, distance and corner drift passed");
    return true;
}

static bool test_rgb_wall() {
    Col::active_space = Col::RgbWall;
    SphereWalk walk{1.0, 42};
    SphereWalkGuide guide{1.0, 0.6, 0.8, 0.0, 1.0};
    Col a(1, 0.2, 0.3), b(0.7, 0.5, 0.9);
    if (difference(Col::lerp(a, b, 0.25), Col::lerp_space(a, b, 0.25, &walk)) != 0 ||
        std::abs(Col::Black.dist(Col::White) - 100) > 1e-12) return false;

    double worst = 0;
    int boundary = 0;
    for (int i = 0; i <= 32; ++i)
    for (int j = 0; j <= 32; ++j)
    for (int k = 0; k <= 32; ++k) {
        Col c(i / 32.0, j / 32.0, k / 32.0);
        double x, y, z;
        c.to_space(x, y, z);
        if (Col::space_out_of_gamut(x, y, z) ||
            difference(c, Col::from_space(x, y, z, 1, &walk)) != 0 || walk.state != 42) return false;
        if (i && i < 32 && j && j < 32 && k && k < 32) continue;
        ++boundary;
        // Approach all six faces, twelve edges and eight corners from outside.
        for (double eps : {1e-3, 1e-6, 1e-9, 1e-12}) {
            auto extend = [eps](double v) { return v + (2 * v - 1) * eps; };
            x = extend(c.r); y = extend(c.g); z = extend(c.b);
            if (!Col::space_out_of_gamut(x, y, z)) return false;
            Col projected = Col::from_space(x, y, z);
            if (difference(c, projected) > 1e-14) return false;
            Col out = Col::from_space(x, y, z, 0.7, nullptr, &guide);
            if (!(out.r >= 0 && out.r <= 1 && out.g >= 0 && out.g <= 1 && out.b >= 0 &&
                  out.b <= 1 && out.a == 0.7 && difference(c, out) < 6 * eps)) return false;
            worst = std::max(worst, difference(c, out) / eps);
        }
    }
    Col drift = Col::from_space(1.05, 0, 0, 1, &walk);
    if (walk.state == 42 || difference(drift, Col::Red) < 1e-3) return false;
    std::printf("RGB wall: %d boundary points, max channel change / excess %.6g\n", boundary, worst);
    return true;
}

static bool test_oklab_wall() {
    Col::active_space = Col::OklabWall;
    Col::color_metric = Col::FollowMix;
    SphereWalk walk{1.0, 42};
    SphereWalkGuide guide{1.0, 0.6, 0.8, 0.0, 1.0};
    if (!Col::shared_coordinates() || Col::metric() != Col::OklabMetric) return false;
    if (std::abs(Col::Black.dist(Col::White) - 100.0) > 0.01) return false;

    for (int i = 0; i <= 16; ++i)
    for (int j = 0; j <= 16; ++j)
    for (int k = 0; k <= 16; ++k) {
        Col c(i / 16.0, j / 16.0, k / 16.0);
        double x, y, z;
        c.to_space(x, y, z);
        if (Col::space_out_of_gamut(x, y, z)) return false;
        Col out = Col::from_space(x, y, z, 1, &walk);
        if (walk.state != 42 || difference(c, out) > 1e-4) return false;
    }

    // Out-of-gamut overshoot near pure red projects back to gamut and walks when enabled.
    double rx, ry, rz;
    Col::Red.to_space(rx, ry, rz);
    double ox = 50.0 + 1.05 * (rx - 50.0), oy = 1.05 * ry, oz = 1.05 * rz;
    if (!Col::space_out_of_gamut(ox, oy, oz)) return false;
    Col proj = Col::from_space(ox, oy, oz, 1, nullptr, nullptr, true);
    Col ref_proj = Col::from_space(ox, oy, oz, 1, nullptr, nullptr, false);
    if (difference(proj, Col::Red) > 1e-3 || difference(proj, ref_proj) > 1e-10) return false;
    Col guided = Col::from_space(ox, oy, oz, 0.7, nullptr, &guide, true);
    if (!(guided.r >= 0 && guided.r <= 1 && guided.g >= 0 && guided.g <= 1 &&
          guided.b >= 0 && guided.b <= 1 && guided.a == 0.7 && difference(guided, Col::Red) > 1e-3)) return false;
    Col drifted = Col::from_space(ox, oy, oz, 1, &walk, nullptr, true);
    if (walk.state == 42 || difference(drifted, Col::Red) < 1e-3) return false;
    std::puts("Oklab wall: in-gamut pass-through, projection, fast parity and drift passed");
    return true;
}

static bool test_cielab_sphere() {
    Col::color_metric = Col::FollowMix;
    SphereWalkGuide guide{0.5, 0.2, 0.9, 0.3, 1.0};
    // Both CIELAB sphere modes share exact coordinates and distance (Black <-> White = 100).
    for (Col::ColorSpace sp : {Col::CieLabSphere, Col::CieLabSphereRel}) {
        Col::active_space = sp;
        if (!Col::spherical() || !Col::shared_coordinates() || Col::metric() != Col::LabSphereMetric) {
            std::fprintf(stderr, "CIELAB sphere metadata check failed\n");
            return false;
        }
        double bw = Col::Black.dist(Col::White);
        if (std::abs(bw - 100.0) > 0.01) {
            std::fprintf(stderr, "CIELAB sphere BW dist %.6f\n", bw);
            return false;
        }
        double worst_rt = 0.0;
        for (int i = 0; i <= 12; ++i)
        for (int j = 0; j <= 12; ++j)
        for (int k = 0; k <= 12; ++k) {
            Col c(i / 12.0, j / 12.0, k / 12.0);
            double x, y, z, fx, fy, fz;
            c.to_space(x, y, z, false);
            c.to_space(fx, fy, fz, true);
            double fdiff = std::max({std::abs(x - fx), std::abs(y - fy), std::abs(z - fz)});
            if (fdiff > 1e-10) {
                std::fprintf(stderr, "CIELAB sphere fast to_space diff %.6g at (%d,%d,%d)\n", fdiff, i, j, k);
                return false;
            }
            Col out = Col::from_space(x, y, z, 1, nullptr, nullptr, true);
            Col ref = Col::from_space(x, y, z, 1, nullptr, nullptr, false);
            double rdiff = difference(out, ref);
            double rt = difference(c, out);
            worst_rt = std::max(worst_rt, rt);
            if (rt > 2e-3 || rdiff > 1e-10) {
                std::fprintf(stderr, "CIELAB sphere roundtrip %.6g / fast diff %.6g at (%d,%d,%d)\n", rt, rdiff, i, j, k);
                return false;
            }
        }
    }
    // On a chromatic corner where R > 50 (pure red has R ~ 104), /50 must walk farther than /R.
    Col::active_space = Col::CieLabSphereRel;
    double rx, ry, rz;
    Col::Red.to_space(rx, ry, rz);
    Col drift_rel = Col::from_space(rx * 1.1, ry * 1.1, rz * 1.1, 1, nullptr, &guide, true);
    Col::active_space = Col::CieLabSphere;
    Col drift_50 = Col::from_space(rx * 1.1, ry * 1.1, rz * 1.1, 1, nullptr, &guide, true);
    if (!(difference(drift_rel, Col::Red) > 1e-3 && difference(drift_50, Col::Red) > difference(drift_rel, Col::Red))) {
        std::fprintf(stderr, "CIELAB sphere drift check failed: rel=%.6g, /50=%.6g\n",
                     difference(drift_rel, Col::Red), difference(drift_50, Col::Red));
        return false;
    }
    std::puts("CIELAB sphere (/50 and /R): grid roundtrip, fast parity, distance and overshoot scaling passed");
    return true;
}

static bool test_cielab_torus() {
    Col::color_metric = Col::FollowMix;
    // 1) Mirror 3-Torus: roundtrip on RGB grid, fast parity, phase preservation, mirror continuity.
    Col::active_space = Col::CieLabTorus;
    if (!Col::periodic() || Col::shared_coordinates() || Col::metric() != Col::LabMetric) {
        std::fprintf(stderr, "CieLabTorus metadata check failed\n");
        return false;
    }
    for (int i = 0; i <= 10; ++i)
    for (int j = 0; j <= 10; ++j)
    for (int k = 0; k <= 10; ++k) {
        Col c(i / 10.0, j / 10.0, k / 10.0);
        double p0, p1, p2, fp0, fp1, fp2;
        c.to_space(p0, p1, p2, false);
        c.to_space(fp0, fp1, fp2, true);
        if (std::max({std::abs(p0 - fp0), std::abs(p1 - fp1), std::abs(p2 - fp2)}) > 1e-10) {
            std::fprintf(stderr, "CieLabTorus fast to_space diff at (%d,%d,%d)\n", i, j, k);
            return false;
        }
        Col out = Col::from_space(p0, p1, p2, 1.0, nullptr, nullptr, true);
        Col ref = Col::from_space(p0, p1, p2, 1.0, nullptr, nullptr, false);
        if (difference(c, out) > 2e-3 || difference(out, ref) > 1e-10) {
            std::fprintf(stderr, "CieLabTorus roundtrip %.6g / fast %.6g at (%d,%d,%d)\n",
                         difference(c, out), difference(out, ref), i, j, k);
            return false;
        }
    }
    // Mirror fold continuity: 0.99 and 1.01 must produce the same RGB while preserving distinct phase!
    Col m_lo = Col::from_space(0.99, 0.4, -0.3, 1.0, nullptr, nullptr, true);
    Col m_hi = Col::from_space(1.01, 0.4, -0.3, 1.0, nullptr, nullptr, true);
    if (difference(m_lo, m_hi) > 1e-12) {
        std::fprintf(stderr, "CieLabTorus mirror continuity failed: %.6g\n", difference(m_lo, m_hi));
        return false;
    }
    double mp0, mp1, mp2;
    m_hi.to_space(mp0, mp1, mp2, true);
    if (std::abs(mp0 - 1.01) > 1e-12) {
        std::fprintf(stderr, "CieLabTorus phase lost: %.6g\n", mp0);
        return false;
    }
    // Wrap seam continuity: 1.99 and -1.99 must be within tiny distance across +-2.
    Col w_pos = Col::from_space(1.99, 0.2, -0.2, 1.0, nullptr, nullptr, true);
    Col w_neg = Col::from_space(-1.99, 0.2, -0.2, 1.0, nullptr, nullptr, true);
    if (difference(w_pos, w_neg) > 0.03) {
        std::fprintf(stderr, "CieLabTorus wrap continuity failed: %.6g\n", difference(w_pos, w_neg));
        return false;
    }

    // 2) Cylindrical Torus: roundtrip, mirror continuity in L & C, free 360° Hue wrap across 0 / 4.
    Col::active_space = Col::CieLabCylTorus;
    if (!Col::periodic() || Col::shared_coordinates() || Col::metric() != Col::LabMetric) {
        std::fprintf(stderr, "CieLabCylTorus metadata check failed\n");
        return false;
    }
    for (int i = 0; i <= 10; ++i)
    for (int j = 0; j <= 10; ++j)
    for (int k = 0; k <= 10; ++k) {
        Col c(i / 10.0, j / 10.0, k / 10.0);
        double p0, p1, p2, fp0, fp1, fp2;
        c.to_space(p0, p1, p2, false);
        c.to_space(fp0, fp1, fp2, true);
        if (std::max({std::abs(p0 - fp0), std::abs(p1 - fp1), std::abs(p2 - fp2)}) > 1e-10) {
            std::fprintf(stderr, "CieLabCylTorus fast to_space diff at (%d,%d,%d)\n", i, j, k);
            return false;
        }
        Col out = Col::from_space(p0, p1, p2, 1.0, nullptr, nullptr, true);
        Col ref = Col::from_space(p0, p1, p2, 1.0, nullptr, nullptr, false);
        if (difference(c, out) > 2e-3 || difference(out, ref) > 1e-10) {
            std::fprintf(stderr, "CieLabCylTorus roundtrip %.6g / fast %.6g at (%d,%d,%d)\n",
                         difference(c, out), difference(out, ref), i, j, k);
            return false;
        }
    }
    // Hue periodic wrap across 0 / 4 (0° == 360°) and geodesic lerp across seam:
    Col h_a = Col::from_space(0.1, 0.7, 3.9, 1.0, nullptr, nullptr, true);
    Col h_b = Col::from_space(0.1, 0.7, 0.1, 1.0, nullptr, nullptr, true);
    Col h_mid = Col::lerp(h_a, h_b, 0.5);
    double hp0, hp1, hp2;
    h_mid.to_space(hp0, hp1, hp2, true);
    if (std::min(hp2, 4.0 - hp2) > 1e-9) {
        std::fprintf(stderr, "CieLabCylTorus hue lerp across 0/4 seam failed: hp2=%.6g\n", hp2);
        return false;
    }
    // Chroma mirror fold continuity at C=1 (0.98 and 1.02 produce identical RGB, distinct phase):
    Col c_lo = Col::from_space(0.2, 0.98, 1.3, 1.0, nullptr, nullptr, true);
    Col c_hi = Col::from_space(0.2, 1.02, 1.3, 1.0, nullptr, nullptr, true);
    if (difference(c_lo, c_hi) > 1e-12) {
        std::fprintf(stderr, "CieLabCylTorus chroma mirror continuity failed: %.6g\n", difference(c_lo, c_hi));
        return false;
    }
    c_hi.to_space(hp0, hp1, hp2, true);
    if (std::abs(hp1 - 1.02) > 1e-12) {
        std::fprintf(stderr, "CieLabCylTorus chroma phase lost: %.6g\n", hp1);
        return false;
    }
    std::puts("CIELAB Mirror Torus & Cylindrical Torus: roundtrip, continuity, phase & hue seam lerp passed");
    return true;
}

static bool test_metrics() {
    Col::active_space = Col::RgbSphere;
    Col a(0.9, 0.25, 0.7), b(0.1, 0.72, 0.45);
    double L, A, B, l, u, v;
    a.to_lab(L, A, B);
    b.to_lab(l, u, v);
    Col::color_metric = Col::LabMetric;
    if (std::abs(a.dist(b) - std::hypot(L - l, A - u, B - v)) > 1e-10) return false;
    Col::color_metric = Col::OklabMetric;
    if (std::abs(Col::Black.dist(Col::White) - 100.0) > 0.01) return false;
    Col::color_metric = Col::FollowMix;
    return Col::shared_coordinates() && Col::metric() == Col::RgbSphereMetric;
}

int main() {
    return test_cielab() == 0 && test_cielab_sphere() && test_cielab_torus() && test_oklab() && test_oklab_wall() && test_rgb() && test_rgb_wall() && test_metrics() ? 0 : 1;
}
