#include "common.h"
#include "common/color.h"
#include "util.h"
#include <cmath>
#include <algorithm>

Col::ColorSpace Col::active_space = Col::OklabSphere;
Col::ColorMetric Col::color_metric = Col::FollowMix;

const Col Col::Red(1,0,0), Col::Yellow(1,1,0), Col::Green(0,1,0), Col::Cyan(0,1,1), Col::Blue(0,0,1), Col::Magenta(1,0,1), Col::White(1,1,1),  Col::Black(0,0,0);
const Col Col::Orange(1,0.5,0);
const Col Col::Gray(0.5,0.5,0.5);

Col::Col(Uint32 c) {
	r = (double)GET_R(c)/255.0;
	g = (double)GET_G(c)/255.0;
	b = (double)GET_B(c)/255.0;
	a = (double)GET_A(c)/255.0;
}

Uint32 Col::to32() const {
	auto ch = [](double v) -> int {
		if (v <= 0.0) return 0;
		if (v >= 1.0) return 255;
		return (int)(v * 255.0 + 0.5);
	};
	return PUT_RGBA(ch(r), ch(g), ch(b), ch(a));
}

namespace {

constexpr int SRGB_LUT_N = 512;
constexpr int CBRT_LUT_N = 1024;
float g_srgb_to_lin_lut[SRGB_LUT_N + 1];
float g_lin_to_srgb_lut[SRGB_LUT_N + 1]; // indexed by sqrt(c) for smoothness near 0
float g_cbrt_lut[CBRT_LUT_N + 1];        // indexed by sqrt(x) for x in [0, 1] (4 KB, L1-resident)
bool g_srgb_lut_ready = false;

inline void ensure_srgb_luts() {
    if (g_srgb_lut_ready) return;
    for (int i = 0; i <= SRGB_LUT_N; ++i) {
        double x = (double)i / (double)SRGB_LUT_N;
        g_srgb_to_lin_lut[i] = (float)((x <= 0.04045) ? (x / 12.92) : std::pow((x + 0.055) / 1.055, 2.4));
        double c = x * x; // linear value corresponding to sqrt index x
        g_lin_to_srgb_lut[i] = (float)((c <= 0.0031308) ? (12.92 * c) : (1.055 * std::pow(c, 1.0 / 2.4) - 0.055));
    }
    for (int i = 0; i <= CBRT_LUT_N; ++i) {
        double u = (double)i / (double)CBRT_LUT_N;
        g_cbrt_lut[i] = (float)std::cbrt(u * u); // u = sqrt(x) => cbrt(x) = u^(2/3)
    }
    g_srgb_lut_ready = true;
}

// Fast division-free cbrt for x in [0, 1] (~1e-6 error, 4 KB L1-resident LUT)
inline double fast_cbrt(double x) {
    if (x <= 0.0) return 0.0;
    if (x > 1.0) return std::cbrt(x);
    double f = std::sqrt(x) * (double)CBRT_LUT_N;
    int i = (int)f;
    if (i >= CBRT_LUT_N) return 1.0;
    double t = f - (double)i;
    double y0 = (double)g_cbrt_lut[i];
    return y0 + ((double)g_cbrt_lut[i + 1] - y0) * t;
}

inline double srgb_to_linear(double c) {
    if (c <= 0.0) return 0.0;
    if (c >= 1.0) return 1.0;
    if (c <= 0.04045) return c * (1.0 / 12.92);
    double f = c * (double)SRGB_LUT_N;
    int i = (int)f;
    if (i >= SRGB_LUT_N) return 1.0;
    double t = f - (double)i;
    double y0 = (double)g_srgb_to_lin_lut[i];
    return y0 + ((double)g_srgb_to_lin_lut[i + 1] - y0) * t;
}

inline double lab_f(double t) {
    constexpr double EPS = 216.0 / 24389.0;    // (6/29)^3
    constexpr double KAPPA = 841.0 / 108.0;    // 1 / (3 * (6/29)^2)
    constexpr double OFFSET = 4.0 / 29.0;
    return (t > EPS) ? fast_cbrt(t) : (KAPPA * t + OFFSET);
}

inline void rgb_to_lab(double r, double g, double b, double& L, double& A, double& B) {
    double rl = srgb_to_linear(r);
    double gl = srgb_to_linear(g);
    double bl = srgb_to_linear(b);

    // Linear sRGB -> CIE XYZ (D65, 2 deg observer) normalized by reference white (Xn, Yn, Zn)
    double xr = (0.4124564 * rl + 0.3575761 * gl + 0.1804375 * bl) / 0.95047;
    double yr = (0.2126729 * rl + 0.7151522 * gl + 0.0721750 * bl);
    double zr = (0.0193339 * rl + 0.1191920 * gl + 0.9503041 * bl) / 1.08883;

    double fx = lab_f(xr);
    double fy = lab_f(yr);
    double fz = lab_f(zr);

    L = 116.0 * fy - 16.0;
    A = 500.0 * (fx - fy);
    B = 200.0 * (fy - fz);
}

inline double lab_finv(double f) {
    constexpr double DELTA = 6.0 / 29.0;
    constexpr double INV_KAPPA = 108.0 / 841.0; // 3 * (6/29)^2
    constexpr double OFFSET = 4.0 / 29.0;
    return (f > DELTA) ? (f * f * f) : (INV_KAPPA * (f - OFFSET));
}

inline double linear_to_srgb(double c) {
    if (c <= 0.0) return 0.0;
    if (c >= 1.0) return 1.0;
    if (c <= 0.0031308) return 12.92 * c;
    double f = std::sqrt(c) * (double)SRGB_LUT_N;
    int i = (int)f;
    if (i >= SRGB_LUT_N) return 1.0;
    double t = f - (double)i;
    double y0 = (double)g_lin_to_srgb_lut[i];
    return y0 + ((double)g_lin_to_srgb_lut[i + 1] - y0) * t;
}

inline void lab_to_linear_rgb(double L, double A, double B, double& rl, double& gl, double& bl) {
    double fy = (L + 16.0) / 116.0;
    double fx = fy + A / 500.0;
    double fz = fy - B / 200.0;

    double X = 0.95047 * lab_finv(fx);
    double Y = 1.00000 * lab_finv(fy);
    double Z = 1.08883 * lab_finv(fz);

    rl =  3.2404542 * X - 1.5371385 * Y - 0.4985314 * Z;
    gl = -0.9692660 * X + 1.8760108 * Y + 0.0415560 * Z;
    bl =  0.0556434 * X - 0.2040259 * Y + 1.0572252 * Z;
}

inline bool in_unit_gamut(double r, double g, double b) {
    return r >= 0.0 && r <= 1.0 && g >= 0.0 && g <= 1.0 && b >= 0.0 && b <= 1.0;
}

// --- Oklab (Bjorn Ottosson, 2020) and radial sRGB-gamut -> unit sphere B^3 bijection ---

constexpr double OKLAB_L_CENTER = 0.5;
constexpr double OKLAB_CHROMA_SCALE = 1.6; // balances a,b radius with L in [-0.5, 0.5]

inline void rgb_to_oklab(double r, double g, double b, double& L, double& A, double& B) {
    double rl = srgb_to_linear(r);
    double gl = srgb_to_linear(g);
    double bl = srgb_to_linear(b);

    double l = 0.4122214708 * rl + 0.5363325363 * gl + 0.0514459929 * bl;
    double m = 0.2119034982 * rl + 0.6806995451 * gl + 0.1073969566 * bl;
    double s = 0.0883024619 * rl + 0.2817188376 * gl + 0.6299787005 * bl;

    double l_ = fast_cbrt(l);
    double m_ = fast_cbrt(m);
    double s_ = fast_cbrt(s);

    L = 0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_;
    A = 1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_;
    B = 0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_;
}

inline void oklab_to_linear_rgb(double L, double A, double B, double& rl, double& gl, double& bl) {
    double l_ = L + 0.3963377774 * A + 0.2158037573 * B;
    double m_ = L - 0.1055613458 * A - 0.0638541728 * B;
    double s_ = L - 0.0894841775 * A - 1.2914855480 * B;

    double l = l_ * l_ * l_;
    double m = m_ * m_ * m_;
    double s = s_ * s_ * s_;

    rl = +4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
    gl = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
    bl = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
}

// Exact bisection used once to populate the octahedral gamut LUT.
inline double oklab_gamut_radius_exact(double dx, double dy, double dz) {
    constexpr double INV_CS = 1.0 / OKLAB_CHROMA_SCALE;
    double hi = 0.65;
    double adx = std::fabs(dx);
    if (adx > 1e-6) {
        double hiL = 0.5 / adx;
        if (hiL < hi) hi = hiL;
    }
    double d_ab = std::sqrt(dy * dy + dz * dz);
    if (d_ab > 1e-6) {
        double hiAB = (0.36 * OKLAB_CHROMA_SCALE) / d_ab;
        if (hiAB < hi) hi = hiAB;
    }
    double lo = 0.0;
    for (int iter = 0; iter < 22; ++iter) {
        double mid = 0.5 * (lo + hi);
        double L = OKLAB_L_CENTER + mid * dx;
        double A = mid * dy * INV_CS;
        double B = mid * dz * INV_CS;
        double rl, gl, bl;
        oklab_to_linear_rgb(L, A, B, rl, gl, bl);
        if (in_unit_gamut(rl, gl, bl)) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return lo;
}

constexpr int GAMUT_OCT_N = 65; // 65x65 float (~16 KB, fits completely inside L1 cache)
float g_gamut_oct_lut[GAMUT_OCT_N * GAMUT_OCT_N];
bool g_gamut_oct_ready = false;

constexpr double LAB_L_CENTER = 50.0;
constexpr double LAB_WALK_NORM = 50.0; // matches OklabSphere's 50 ΔE per unit radius
float g_lab_gamut_oct_lut[GAMUT_OCT_N * GAMUT_OCT_N];
bool g_lab_gamut_oct_ready = false;

// Exact bisection used once to populate the CIELAB sRGB octahedral gamut LUT around (50, 0, 0).
inline double lab_gamut_radius_exact(double dx, double dy, double dz) {
    double hi = 145.0;
    double adx = std::fabs(dx);
    if (adx > 1e-6) {
        double hiL = 50.0 / adx;
        if (hiL < hi) hi = hiL;
    }
    double lo = 0.0;
    for (int iter = 0; iter < 24; ++iter) {
        double mid = 0.5 * (lo + hi);
        double rl, gl, bl;
        lab_to_linear_rgb(LAB_L_CENTER + mid * dx, mid * dy, mid * dz, rl, gl, bl);
        if (in_unit_gamut(rl, gl, bl)) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return lo;
}

inline void ensure_gamut_oct_lut() {
    if (g_gamut_oct_ready && g_lab_gamut_oct_ready) return;
    const double inv_nm1 = 1.0 / (double)(GAMUT_OCT_N - 1);
    for (int j = 0; j < GAMUT_OCT_N; ++j) {
        double oy = 2.0 * (double)j * inv_nm1 - 1.0;
        for (int i = 0; i < GAMUT_OCT_N; ++i) {
            double ox = 2.0 * (double)i * inv_nm1 - 1.0;
            double dx = ox;
            double dy = oy;
            double dz = 1.0 - std::fabs(ox) - std::fabs(oy);
            if (dz < 0.0) {
                double tx = (1.0 - std::fabs(dy)) * (dx >= 0.0 ? 1.0 : -1.0);
                double ty = (1.0 - std::fabs(dx)) * (dy >= 0.0 ? 1.0 : -1.0);
                dx = tx;
                dy = ty;
            }
            double len = std::sqrt(dx * dx + dy * dy + dz * dz);
            double inv_len = len > 1e-12 ? (1.0 / len) : 1.0;
            double ux = dx * inv_len;
            double uy = dy * inv_len;
            double uz = dz * inv_len;
            if (!g_gamut_oct_ready) {
                g_gamut_oct_lut[j * GAMUT_OCT_N + i] = (float)oklab_gamut_radius_exact(ux, uy, uz);
            }
            if (!g_lab_gamut_oct_ready) {
                g_lab_gamut_oct_lut[j * GAMUT_OCT_N + i] = (float)lab_gamut_radius_exact(ux, uy, uz);
            }
        }
    }
    g_gamut_oct_ready = true;
    g_lab_gamut_oct_ready = true;
}

struct ColorLutInitializer {
    ColorLutInitializer() {
        ensure_srgb_luts();
        ensure_gamut_oct_lut();
    }
};
static ColorLutInitializer g_color_lut_initializer;

template<class Sample>
inline double polish_radius(Sample sample, double r_lut, double min_radius, double max_radius, bool fast) {
    auto ray_in_gamut = [&](double rad) -> bool {
        double rl, gl, bl;
        sample(rad, rl, gl, bl);
        return in_unit_gamut(rl, gl, bl);
    };

    if (fast) {
        // Estimate the nearest sRGB face from two samples around the LUT
        // radius. Accept only a *verified* inside/outside pair on the
        // original 10-bit bisection grid. At corners or grazing angles
        // the estimate can miss, so retain the full search below.
        double r, g, b, r1, g1, b1;
        sample(r_lut, r, g, b);
        bool inside = in_unit_gamut(r, g, b);
        double lo = inside ? r_lut : r_lut * 0.94;
        double hi = inside ? r_lut * 1.03 : r_lut;
        double bin = (hi - lo) / 1024.0;
        sample(r_lut + bin, r1, g1, b1);
        auto crossing = [](double x, double y) {
            if (y == x) return 1e30; // Parallel to this face.
            return (y > x ? 1.0 - x : -x) / (y - x);
        };
        double offset = std::min({crossing(r, r1), crossing(g, g1), crossing(b, b1)});
        double index = std::floor(offset) + (inside ? 0.0 : 1024.0);
        if (index >= 0.0 && index < 1024.0) {
            double candidate = lo + bin * index;
            if (ray_in_gamut(candidate) && !ray_in_gamut(candidate + bin)) return candidate;
        }
    }

    double lo, hi;
    if (ray_in_gamut(r_lut)) {
        lo = r_lut;
        hi = r_lut * 1.03;
        while (hi < max_radius && ray_in_gamut(hi)) {
            lo = hi;
            hi *= 1.06;
        }
    } else {
        hi = r_lut;
        lo = r_lut * 0.94;
        while (lo > min_radius && !ray_in_gamut(lo)) {
            hi = lo;
            lo *= 0.85;
        }
    }
    for (int iter = 0; iter < 10; ++iter) {
        double mid = 0.5 * (lo + hi);
        if (ray_in_gamut(mid)) lo = mid;
        else hi = mid;
    }
    return lo;
}

// Fast O(1) bilinear lookup on the octahedral sphere map for the distance from neutral gray
// (L=0.5, 0, 0) along unit ray (dx, dy, dz) in scaled Oklab coords to the sRGB gamut boundary.
inline double oklab_gamut_radius(double dx, double dy, double dz, bool fast) {
    double inv_l1 = 1.0 / (std::fabs(dx) + std::fabs(dy) + std::fabs(dz));
    double ox = dx * inv_l1;
    double oy = dy * inv_l1;
    if (dz < 0.0) {
        double tx = (1.0 - std::fabs(oy)) * (ox >= 0.0 ? 1.0 : -1.0);
        double ty = (1.0 - std::fabs(ox)) * (oy >= 0.0 ? 1.0 : -1.0);
        ox = tx;
        oy = ty;
    }
    double fx = (ox * 0.5 + 0.5) * (double)(GAMUT_OCT_N - 1);
    double fy = (oy * 0.5 + 0.5) * (double)(GAMUT_OCT_N - 1);
    int ix = (int)fx;
    int iy = (int)fy;
    if (ix < 0) { ix = 0; fx = 0.0; }
    else if (ix >= GAMUT_OCT_N - 1) { ix = GAMUT_OCT_N - 2; fx = (double)(GAMUT_OCT_N - 1); }
    if (iy < 0) { iy = 0; fy = 0.0; }
    else if (iy >= GAMUT_OCT_N - 1) { iy = GAMUT_OCT_N - 2; fy = (double)(GAMUT_OCT_N - 1); }
    double tx = fx - (double)ix;
    double ty = fy - (double)iy;
    int row0 = iy * GAMUT_OCT_N + ix;
    int row1 = row0 + GAMUT_OCT_N;
    double r00 = (double)g_gamut_oct_lut[row0];
    double r10 = (double)g_gamut_oct_lut[row0 + 1];
    double r01 = (double)g_gamut_oct_lut[row1];
    double r11 = (double)g_gamut_oct_lut[row1 + 1];
    double r0 = r00 + (r10 - r00) * tx;
    double r1 = r01 + (r11 - r01) * tx;
    double r_lut = r0 + (r1 - r0) * ty;

    // Polish r_lut onto the exact sRGB gamut boundary along ray (dx, dy, dz) so we never
    // overshoot into channel-clamping in linear_to_srgb() (which would strip chroma and create
    // an artificial drift toward the black/white poles) and so r == 1.0 stays exact on S^2.
    constexpr double INV_CS = 1.0 / OKLAB_CHROMA_SCALE;
    double ay = dy * INV_CS;
    double az = dz * INV_CS;
    double dl = dx + 0.3963377774 * ay + 0.2158037573 * az;
    double dm = dx - 0.1055613458 * ay - 0.0638541728 * az;
    double ds = dx - 0.0894841775 * ay - 1.2914855480 * az;

    auto sample = [&](double rad, double& rl, double& gl, double& bl) {
        double l_ = OKLAB_L_CENTER + rad * dl;
        double m_ = OKLAB_L_CENTER + rad * dm;
        double s_ = OKLAB_L_CENTER + rad * ds;
        double l = l_ * l_ * l_;
        double m = m_ * m_ * m_;
        double s = s_ * s_ * s_;
        rl = +4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
        gl = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
        bl = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
    };
    return polish_radius(sample, r_lut, 1e-6, 0.75, fast);
}

// Fast O(1) bilinear lookup + polish on the octahedral sphere map for the CIELAB distance from
// neutral mid-gray (L*=50, a*=0, b*=0) along unit ray (dx, dy, dz) to the sRGB gamut boundary.
inline double lab_gamut_radius(double dx, double dy, double dz, bool fast) {
    double inv_l1 = 1.0 / (std::fabs(dx) + std::fabs(dy) + std::fabs(dz));
    double ox = dx * inv_l1;
    double oy = dy * inv_l1;
    if (dz < 0.0) {
        double tx = (1.0 - std::fabs(oy)) * (ox >= 0.0 ? 1.0 : -1.0);
        double ty = (1.0 - std::fabs(ox)) * (oy >= 0.0 ? 1.0 : -1.0);
        ox = tx;
        oy = ty;
    }
    double fx = (ox * 0.5 + 0.5) * (double)(GAMUT_OCT_N - 1);
    double fy = (oy * 0.5 + 0.5) * (double)(GAMUT_OCT_N - 1);
    int ix = (int)fx;
    int iy = (int)fy;
    if (ix < 0) { ix = 0; fx = 0.0; }
    else if (ix >= GAMUT_OCT_N - 1) { ix = GAMUT_OCT_N - 2; fx = (double)(GAMUT_OCT_N - 1); }
    if (iy < 0) { iy = 0; fy = 0.0; }
    else if (iy >= GAMUT_OCT_N - 1) { iy = GAMUT_OCT_N - 2; fy = (double)(GAMUT_OCT_N - 1); }
    double tx = fx - (double)ix;
    double ty = fy - (double)iy;
    int row0 = iy * GAMUT_OCT_N + ix;
    int row1 = row0 + GAMUT_OCT_N;
    double r00 = (double)g_lab_gamut_oct_lut[row0];
    double r10 = (double)g_lab_gamut_oct_lut[row0 + 1];
    double r01 = (double)g_lab_gamut_oct_lut[row1];
    double r11 = (double)g_lab_gamut_oct_lut[row1 + 1];
    double r0 = r00 + (r10 - r00) * tx;
    double r1 = r01 + (r11 - r01) * tx;
    double r_lut = r0 + (r1 - r0) * ty;

    auto sample = [&](double rad, double& rl, double& gl, double& bl) {
        lab_to_linear_rgb(LAB_L_CENTER + rad * dx, rad * dy, rad * dz, rl, gl, bl);
    };
    return polish_radius(sample, r_lut, 1e-4, 150.0, fast);
}

} // namespace

void Col::to_lab(double& L, double& A, double& B) const {
    rgb_to_lab(r * a, g * a, b * a, L, A, B);
}

void Col::to_oklab_sphere(double& x, double& y, double& z, bool fast) const {
    double L, A, B;
    rgb_to_oklab(r * a, g * a, b * a, L, A, B);
    double vx = L - OKLAB_L_CENTER;
    double vy = A * OKLAB_CHROMA_SCALE;
    double vz = B * OKLAB_CHROMA_SCALE;
    double len = std::sqrt(vx * vx + vy * vy + vz * vz);
    if (len < 1e-12) {
        x = y = z = 0.0;
        return;
    }
    double inv_len = 1.0 / len;
    double dx = vx * inv_len;
    double dy = vy * inv_len;
    double dz = vz * inv_len;
    double R = oklab_gamut_radius(dx, dy, dz, fast);
    if (R < 1e-9) {
        x = y = z = 0.0;
        return;
    }
    double u_len = len / R;
    if (u_len > 1.0) u_len = 1.0;
    x = dx * u_len;
    y = dy * u_len;
    z = dz * u_len;
}

// Mulberry32 gives a reproducible [0, 1) sample for every uint32 seed, including zero.
double SphereWalk::uniform() {
    uint32_t z = (state += 0x6d2b79f5u);
    z = (z ^ (z >> 15)) * (z | 1u);
    z ^= z + ((z ^ (z >> 7)) * (z | 61u));
    return (z ^ (z >> 14)) * 0x1p-32;
}

// A radial bijection from the sRGB cube to the unit ball. Keep the
// direction from neutral gray and map every cube face to radius one.
// This sacrifices perceptual spacing but needs no gamut boundary search.
static void rgb_sphere(Col const& col, double& x, double& y, double& z) {
    double u = 2.0 * col.r * col.a - 1.0;
    double v = 2.0 * col.g * col.a - 1.0;
    double w = 2.0 * col.b * col.a - 1.0;
    double radius = std::max({std::fabs(u), std::fabs(v), std::fabs(w)});
    double factor = radius > 0.0 ? radius / std::sqrt(u * u + v * v + w * w) : 0.0;
    x = u * factor;
    y = v * factor;
    z = w * factor;
}

// Both spheres share the projection and tangential walk. Only the
// conversion between a point in the ball and displayed RGB differs.
static Col from_sphere(double x, double y, double z, double alpha, SphereWalk* walk,
                       SphereWalkGuide const* guide, bool fast_gamut, bool rgb) {
    double ca = alpha < 0.0 ? 0.0 : (alpha > 1.0 ? 1.0 : alpha);
    double r = std::sqrt(x * x + y * y + z * z);
    if (r < 1e-12) {
        if (rgb) return Col(0.5, 0.5, 0.5, ca);
        double rl, gl, bl;
        oklab_to_linear_rgb(OKLAB_L_CENTER, 0.0, 0.0, rl, gl, bl);
        return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    }

    double dx = x / r;
    double dy = y / r;
    double dz = z / r;
    double overshoot = 0.0;
    if (r > 1.0) {
        overshoot = r - 1.0;
        r = 1.0;
    }

    // Proportional tangent random drift along the sphere surface when clamped (r > 1.0):
    // angular drift scales with overshoot = (r - 1.0) * sigma.
    // When a SphereWalkGuide is provided, project its shared 3D unit vector onto the local tangent
    // plane (coordinate-free, strictly isotropic on S^2) so all wedges in the same sector drift together.
    if (guide && guide->sigma > 0.0 && overshoot > 0.0) {
        double dot_wd = guide->wx * dx + guide->wy * dy + guide->wz * dz;
        double tx = guide->wx - dot_wd * dx;
        double ty = guide->wy - dot_wd * dy;
        double tz = guide->wz - dot_wd * dz;
        double tl = std::sqrt(tx * tx + ty * ty + tz * tz);
        if (tl > 1e-9) {
            tx /= tl; ty /= tl; tz /= tl;
            double ang = overshoot * guide->sigma * guide->step_mul;
            if (ang > M_PI) ang = M_PI;
            double ca_ang = std::cos(ang);
            double sa_ang = std::sin(ang);
            double nx = dx * ca_ang + tx * sa_ang;
            double ny = dy * ca_ang + ty * sa_ang;
            double nz = dz * ca_ang + tz * sa_ang;
            double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-12) {
                dx = nx / nl;
                dy = ny / nl;
                dz = nz / nl;
            }
        }
    } else if (walk && walk->sigma > 0.0 && overshoot > 0.0) {
        // Build orthonormal tangent basis (e1, e2) perpendicular to d = (dx, dy, dz)
        double ax = (std::fabs(dx) < 0.9) ? 1.0 : 0.0;
        double ay = (std::fabs(dx) < 0.9) ? 0.0 : 1.0;
        double az = 0.0;
        // e1 = normalize(d x a)
        double e1x = dy * az - dz * ay;
        double e1y = dz * ax - dx * az;
        double e1z = dx * ay - dy * ax;
        double e1l = std::sqrt(e1x * e1x + e1y * e1y + e1z * e1z);
        if (e1l > 1e-12) {
            e1x /= e1l; e1y /= e1l; e1z /= e1l;
            // e2 = d x e1
            double e2x = dy * e1z - dz * e1y;
            double e2y = dz * e1x - dx * e1z;
            double e2z = dx * e1y - dy * e1x;

            double theta = walk->uniform() * (2.0 * M_PI);
            double ct = std::cos(theta);
            double st = std::sin(theta);
            double tx = e1x * ct + e2x * st;
            double ty = e1y * ct + e2y * st;
            double tz = e1z * ct + e2z * st;

            double ang = overshoot * walk->sigma * (0.5 + walk->uniform());
            if (ang > M_PI) ang = M_PI;
            double ca_ang = std::cos(ang);
            double sa_ang = std::sin(ang);

            double nx = dx * ca_ang + tx * sa_ang;
            double ny = dy * ca_ang + ty * sa_ang;
            double nz = dz * ca_ang + tz * sa_ang;
            double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-12) {
                dx = nx / nl;
                dy = ny / nl;
                dz = nz / nl;
            }
        }
    }

    if (rgb) {
        double largest = std::max({std::fabs(dx), std::fabs(dy), std::fabs(dz)});
        auto channel = [=](double d) { return 0.5 + 0.5 * r * (d / largest); };
        return Col(channel(dx), channel(dy), channel(dz), ca);
    }

    double R = oklab_gamut_radius(dx, dy, dz, fast_gamut);
    double rad = r * R;
    double L = OKLAB_L_CENTER + rad * dx;
    double A = rad * dy / OKLAB_CHROMA_SCALE;
    double B = rad * dz / OKLAB_CHROMA_SCALE;
    double rl, gl, bl;
    oklab_to_linear_rgb(L, A, B, rl, gl, bl);
    return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
}

static Col from_oklab_wall(double L100, double A100, double B100, double alpha,
                           SphereWalk* walk, SphereWalkGuide const* guide, bool fast_gamut) {
    double ca = alpha < 0.0 ? 0.0 : (alpha > 1.0 ? 1.0 : alpha);
    double L = L100 * 0.01;
    double A = A100 * 0.01;
    double B = B100 * 0.01;

    double rl, gl, bl;
    oklab_to_linear_rgb(L, A, B, rl, gl, bl);
    constexpr double EPS = 1e-6;
    if (rl >= -EPS && rl <= 1.0 + EPS && gl >= -EPS && gl <= 1.0 + EPS && bl >= -EPS && bl <= 1.0 + EPS) {
        return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    }

    double vx = L - OKLAB_L_CENTER;
    double vy = A * OKLAB_CHROMA_SCALE;
    double vz = B * OKLAB_CHROMA_SCALE;
    double r = std::sqrt(vx * vx + vy * vy + vz * vz);
    if (r < 1e-12) {
        oklab_to_linear_rgb(OKLAB_L_CENTER, 0.0, 0.0, rl, gl, bl);
        return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    }

    double dx = vx / r;
    double dy = vy / r;
    double dz = vz / r;
    double R = oklab_gamut_radius(dx, dy, dz, fast_gamut);
    double overshoot = (r > R) ? ((r - R) / std::max(1e-6, R)) : 0.0;

    if (guide && guide->sigma > 0.0 && overshoot > 0.0) {
        double dot_wd = guide->wx * dx + guide->wy * dy + guide->wz * dz;
        double tx = guide->wx - dot_wd * dx;
        double ty = guide->wy - dot_wd * dy;
        double tz = guide->wz - dot_wd * dz;
        double tl = std::sqrt(tx * tx + ty * ty + tz * tz);
        if (tl > 1e-9) {
            tx /= tl; ty /= tl; tz /= tl;
            double ang = overshoot * guide->sigma * guide->step_mul;
            if (ang > M_PI) ang = M_PI;
            double ca_ang = std::cos(ang);
            double sa_ang = std::sin(ang);
            double nx = dx * ca_ang + tx * sa_ang;
            double ny = dy * ca_ang + ty * sa_ang;
            double nz = dz * ca_ang + tz * sa_ang;
            double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-12) {
                dx = nx / nl;
                dy = ny / nl;
                dz = nz / nl;
                R = oklab_gamut_radius(dx, dy, dz, fast_gamut);
            }
        }
    } else if (walk && walk->sigma > 0.0 && overshoot > 0.0) {
        double ax = (std::fabs(dx) < 0.9) ? 1.0 : 0.0;
        double ay = (std::fabs(dx) < 0.9) ? 0.0 : 1.0;
        double az = 0.0;
        double e1x = dy * az - dz * ay;
        double e1y = dz * ax - dx * az;
        double e1z = dx * ay - dy * ax;
        double e1l = std::sqrt(e1x * e1x + e1y * e1y + e1z * e1z);
        if (e1l > 1e-12) {
            e1x /= e1l; e1y /= e1l; e1z /= e1l;
            double e2x = dy * e1z - dz * e1y;
            double e2y = dz * e1x - dx * e1z;
            double e2z = dx * e1y - dy * e1x;

            double theta = walk->uniform() * (2.0 * M_PI);
            double ct = std::cos(theta);
            double st = std::sin(theta);
            double tx = e1x * ct + e2x * st;
            double ty = e1y * ct + e2y * st;
            double tz = e1z * ct + e2z * st;

            double ang = overshoot * walk->sigma * (0.5 + walk->uniform());
            if (ang > M_PI) ang = M_PI;
            double ca_ang = std::cos(ang);
            double sa_ang = std::sin(ang);

            double nx = dx * ca_ang + tx * sa_ang;
            double ny = dy * ca_ang + ty * sa_ang;
            double nz = dz * ca_ang + tz * sa_ang;
            double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-12) {
                dx = nx / nl;
                dy = ny / nl;
                dz = nz / nl;
                R = oklab_gamut_radius(dx, dy, dz, fast_gamut);
            }
        }
    }

    oklab_to_linear_rgb(OKLAB_L_CENTER + R * dx, R * dy / OKLAB_CHROMA_SCALE, R * dz / OKLAB_CHROMA_SCALE, rl, gl, bl);
    return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
}

// Radial bijection from the CIELAB sRGB gamut (centered at mid-gray L*=50, a*=0, b*=0)
// onto the unit ball B^3. Supports both relative (/R: overshoot = r - 1) and
// Delta-E (/50: overshoot = (r - 1) * R / 50) tangent walk scaling.
static void cielab_sphere(Col const& col, double& x, double& y, double& z, bool fast) {
    double L, A, B;
    rgb_to_lab(col.r * col.a, col.g * col.a, col.b * col.a, L, A, B);
    double vx = L - LAB_L_CENTER;
    double vy = A;
    double vz = B;
    double len = std::sqrt(vx * vx + vy * vy + vz * vz);
    if (len < 1e-9) {
        x = y = z = 0.0;
        return;
    }
    double inv_len = 1.0 / len;
    double dx = vx * inv_len;
    double dy = vy * inv_len;
    double dz = vz * inv_len;
    double R = lab_gamut_radius(dx, dy, dz, fast);
    if (R < 1e-9) {
        x = y = z = 0.0;
        return;
    }
    double u = len / R;
    if (u > 1.0) u = 1.0;
    x = u * dx;
    y = u * dy;
    z = u * dz;
}

static Col from_cielab_sphere(double x, double y, double z, double alpha, SphereWalk* walk,
                              SphereWalkGuide const* guide, bool fast_gamut, bool relative_overshoot) {
    double ca = alpha < 0.0 ? 0.0 : (alpha > 1.0 ? 1.0 : alpha);
    double r = std::sqrt(x * x + y * y + z * z);
    if (r < 1e-12) {
        double rl, gl, bl;
        lab_to_linear_rgb(LAB_L_CENTER, 0.0, 0.0, rl, gl, bl);
        return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    }

    double dx = x / r;
    double dy = y / r;
    double dz = z / r;
    double r_excess = 0.0;
    if (r > 1.0) {
        r_excess = r - 1.0;
        r = 1.0;
    }

    double R = 0.0;
    bool has_R = false;
    double overshoot = 0.0;
    if (r_excess > 0.0) {
        if (relative_overshoot) {
            overshoot = r_excess;
        } else {
            R = lab_gamut_radius(dx, dy, dz, fast_gamut);
            has_R = true;
            overshoot = r_excess * (R / LAB_WALK_NORM);
        }
    }

    if (guide && guide->sigma > 0.0 && overshoot > 0.0) {
        double dot_wd = guide->wx * dx + guide->wy * dy + guide->wz * dz;
        double tx = guide->wx - dot_wd * dx;
        double ty = guide->wy - dot_wd * dy;
        double tz = guide->wz - dot_wd * dz;
        double tl = std::sqrt(tx * tx + ty * ty + tz * tz);
        if (tl > 1e-9) {
            tx /= tl; ty /= tl; tz /= tl;
            double ang = overshoot * guide->sigma * guide->step_mul;
            if (ang > M_PI) ang = M_PI;
            double ca_ang = std::cos(ang);
            double sa_ang = std::sin(ang);
            double nx = dx * ca_ang + tx * sa_ang;
            double ny = dy * ca_ang + ty * sa_ang;
            double nz = dz * ca_ang + tz * sa_ang;
            double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-12) {
                dx = nx / nl;
                dy = ny / nl;
                dz = nz / nl;
                has_R = false;
            }
        }
    } else if (walk && walk->sigma > 0.0 && overshoot > 0.0) {
        double ax = (std::fabs(dx) < 0.9) ? 1.0 : 0.0;
        double ay = (std::fabs(dx) < 0.9) ? 0.0 : 1.0;
        double az = 0.0;
        double e1x = dy * az - dz * ay;
        double e1y = dz * ax - dx * az;
        double e1z = dx * ay - dy * ax;
        double e1l = std::sqrt(e1x * e1x + e1y * e1y + e1z * e1z);
        if (e1l > 1e-12) {
            e1x /= e1l; e1y /= e1l; e1z /= e1l;
            double e2x = dy * e1z - dz * e1y;
            double e2y = dz * e1x - dx * e1z;
            double e2z = dx * e1y - dy * e1x;

            double theta = walk->uniform() * (2.0 * M_PI);
            double ct = std::cos(theta);
            double st = std::sin(theta);
            double tx = e1x * ct + e2x * st;
            double ty = e1y * ct + e2y * st;
            double tz = e1z * ct + e2z * st;

            double ang = overshoot * walk->sigma * (0.5 + walk->uniform());
            if (ang > M_PI) ang = M_PI;
            double ca_ang = std::cos(ang);
            double sa_ang = std::sin(ang);

            double nx = dx * ca_ang + tx * sa_ang;
            double ny = dy * ca_ang + ty * sa_ang;
            double nz = dz * ca_ang + tz * sa_ang;
            double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-12) {
                dx = nx / nl;
                dy = ny / nl;
                dz = nz / nl;
                has_R = false;
            }
        }
    }

    if (!has_R) {
        R = lab_gamut_radius(dx, dy, dz, fast_gamut);
    }
    double rad = r * R;
    double rl, gl, bl;
    lab_to_linear_rgb(LAB_L_CENTER + rad * dx, rad * dy, rad * dz, rl, gl, bl);
    return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
}

Col Col::from_oklab_sphere(double x, double y, double z, double alpha, SphereWalk* walk, SphereWalkGuide const* guide, bool fast_gamut) {
    return from_sphere(x, y, z, alpha, walk, guide, fast_gamut, false);
}

// Triangle-wave mirror folds for continuous periodic CIELAB torus mappings:
// fold4: period 4, identity on [-1, 1], continuous across +-1 and +-2.
// fold2: period 2, identity on [0, 1], continuous across 0 and 1.
static inline double fold4(double p) {
    p = Col::wrap_interval(p, -2.0, 4.0);
    if (p > 1.0) return 2.0 - p;
    if (p < -1.0) return -2.0 - p;
    return p;
}

static inline double fold2(double p) {
    p = Col::wrap_interval(p, 0.0, 2.0);
    return (p > 1.0) ? (2.0 - p) : p;
}

// CIELAB Mirror 3-Torus: phase (p0, p1, p2) in [-2, 2)^3 (period 4 on all 3 axes)
// folded via triangle wave onto [-1, 1]^3 and radially mapped onto the exact CIELAB sRGB gamut.
static void to_cielab_torus(Col const& col, double& p0, double& p1, double& p2, bool fast) {
    if (col.phase_space == 1) {
        p0 = col.p0; p1 = col.p1; p2 = col.p2;
        return;
    }
    double ux, uy, uz;
    cielab_sphere(col, ux, uy, uz, fast);
    double r = std::sqrt(ux * ux + uy * uy + uz * uz);
    double m = std::max({std::fabs(ux), std::fabs(uy), std::fabs(uz)});
    if (m < 1e-12) {
        p0 = p1 = p2 = 0.0;
        return;
    }
    double s = r / m;
    p0 = std::clamp(ux * s, -1.0, 1.0);
    p1 = std::clamp(uy * s, -1.0, 1.0);
    p2 = std::clamp(uz * s, -1.0, 1.0);
}

static Col from_cielab_torus(double p0, double p1, double p2, double alpha, bool fast) {
    double ca = alpha < 0.0 ? 0.0 : (alpha > 1.0 ? 1.0 : alpha);
    p0 = Col::wrap_interval(p0, -2.0, 4.0);
    p1 = Col::wrap_interval(p1, -2.0, 4.0);
    p2 = Col::wrap_interval(p2, -2.0, 4.0);
    double x = fold4(p0);
    double y = fold4(p1);
    double z = fold4(p2);
    double r_cube = std::max({std::fabs(x), std::fabs(y), std::fabs(z)});
    double len = std::sqrt(x * x + y * y + z * z);
    Col out;
    if (len < 1e-12 || r_cube < 1e-12) {
        double rl, gl, bl;
        lab_to_linear_rgb(LAB_L_CENTER, 0.0, 0.0, rl, gl, bl);
        out = Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    } else {
        double inv = 1.0 / len;
        double dx = x * inv, dy = y * inv, dz = z * inv;
        double R = lab_gamut_radius(dx, dy, dz, fast);
        double rad = r_cube * R;
        double rl, gl, bl;
        lab_to_linear_rgb(LAB_L_CENTER + rad * dx, rad * dy, rad * dz, rl, gl, bl);
        out = Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    }
    out.p0 = p0;
    out.p1 = p1;
    out.p2 = p2;
    out.phase_space = 1;
    return out;
}

// CIELAB Cylindrical Torus:
//   p0 in [-2, 2) (period 4) -> mirror-folded lightness L_norm in [-1, 1]
//   p1 in [0, 2)  (period 2) -> mirror-folded chroma C_norm in [0, 1]
//   p2 in [0, 4)  (period 4) -> free hue angle h = p2 * (pi / 2) in [0, 2*pi)
// Radially maps (L_norm, C_norm, h) onto the exact CIELAB sRGB gamut with zero clipping.
static void to_cielab_cyl_torus(Col const& col, double& p0, double& p1, double& p2, bool fast) {
    if (col.phase_space == 2) {
        p0 = col.p0; p1 = col.p1; p2 = col.p2;
        return;
    }
    double ux, uy, uz;
    cielab_sphere(col, ux, uy, uz, fast);
    double uL = ux;
    double uC = std::sqrt(uy * uy + uz * uz);
    double rho = std::sqrt(uL * uL + uC * uC);
    double m = std::max(std::fabs(uL), uC);
    if (m < 1e-12) {
        p0 = p1 = p2 = 0.0;
        return;
    }
    double s = rho / m;
    p0 = std::clamp(uL * s, -1.0, 1.0);
    p1 = std::clamp(uC * s, 0.0, 1.0);
    double h = (uC > 1e-12) ? std::atan2(uz, uy) : 0.0;
    if (h < 0.0) h += 2.0 * M_PI;
    p2 = Col::wrap_interval(h * (2.0 / M_PI), 0.0, 4.0);
}

static Col from_cielab_cyl_torus(double p0, double p1, double p2, double alpha, bool fast) {
    double ca = alpha < 0.0 ? 0.0 : (alpha > 1.0 ? 1.0 : alpha);
    p0 = Col::wrap_interval(p0, -2.0, 4.0);
    p1 = Col::wrap_interval(p1, 0.0, 2.0);
    p2 = Col::wrap_interval(p2, 0.0, 4.0);
    double L_norm = fold4(p0);
    double C_norm = fold2(p1);
    double h = p2 * (0.5 * M_PI);
    double rho = std::max(std::fabs(L_norm), C_norm);
    double len = std::sqrt(L_norm * L_norm + C_norm * C_norm);
    Col out;
    if (len < 1e-12 || rho < 1e-12) {
        double rl, gl, bl;
        lab_to_linear_rgb(LAB_L_CENTER, 0.0, 0.0, rl, gl, bl);
        out = Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    } else {
        double inv = 1.0 / len;
        double dL = L_norm * inv;
        double dC = C_norm * inv;
        double dx = dL;
        double dy = dC * std::cos(h);
        double dz = dC * std::sin(h);
        double R = lab_gamut_radius(dx, dy, dz, fast);
        double rad = rho * R;
        double rl, gl, bl;
        lab_to_linear_rgb(LAB_L_CENTER + rad * dx, rad * dy, rad * dz, rl, gl, bl);
        out = Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    }
    out.p0 = p0;
    out.p1 = p1;
    out.p2 = p2;
    out.phase_space = 2;
    return out;
}

void Col::to_space(double& c0, double& c1, double& c2, bool fast_gamut) const {
    if (active_space == CieLabTorus) {
        to_cielab_torus(*this, c0, c1, c2, fast_gamut);
    } else if (active_space == CieLabCylTorus) {
        to_cielab_cyl_torus(*this, c0, c1, c2, fast_gamut);
    } else if (active_space == OklabSphere) {
        to_oklab_sphere(c0, c1, c2, fast_gamut);
    } else if (active_space == CieLabSphere || active_space == CieLabSphereRel) {
        cielab_sphere(*this, c0, c1, c2, fast_gamut);
    } else if (active_space == OklabWall) {
        rgb_to_oklab(r * a, g * a, b * a, c0, c1, c2);
        c0 *= 100.0;
        c1 *= 100.0;
        c2 *= 100.0;
    } else if (active_space == RgbWall) {
        c0 = r * a;
        c1 = g * a;
        c2 = b * a;
    } else if (active_space == RgbSphere) {
        rgb_sphere(*this, c0, c1, c2);
    } else {
        to_lab(c0, c1, c2);
    }
}

void Col::to_metric(double& x, double& y, double& z, bool fast_gamut) const {
    switch (metric()) {
    case OklabSphereMetric:
        to_oklab_sphere(x, y, z, fast_gamut);
        break;
    case LabSphereMetric:
        cielab_sphere(*this, x, y, z, fast_gamut);
        break;
    case RgbMetric:
        x = r * a;
        y = g * a;
        z = b * a;
        break;
    case RgbSphereMetric:
        rgb_sphere(*this, x, y, z);
        break;
    case OklabMetric:
        // Keep the black-to-white span near 100 in the threshold controls.
        rgb_to_oklab(r * a, g * a, b * a, x, y, z);
        x *= 100.0;
        y *= 100.0;
        z *= 100.0;
        break;
    default:
        to_lab(x, y, z);
    }
}

Col Col::from_space(double c0, double c1, double c2, double alpha, SphereWalk* walk, SphereWalkGuide const* guide, bool fast_gamut) {
    if (active_space == CieLabTorus) {
        return from_cielab_torus(c0, c1, c2, alpha, fast_gamut);
    }
    if (active_space == CieLabCylTorus) {
        return from_cielab_cyl_torus(c0, c1, c2, alpha, fast_gamut);
    }
    if (active_space == CieLabSphere || active_space == CieLabSphereRel) {
        return from_cielab_sphere(c0, c1, c2, alpha, walk, guide, fast_gamut, active_space == CieLabSphereRel);
    }
    if (spherical()) {
        return from_sphere(c0, c1, c2, alpha, walk, guide, fast_gamut, active_space == RgbSphere);
    }
    if (active_space == OklabWall) {
        return from_oklab_wall(c0, c1, c2, alpha, walk, guide, fast_gamut);
    }
    if (active_space == RgbWall) {
        // Preserve ordinary sRGB interpolation exactly, including cube faces.
        // Extend the radial map past the wall without clipping channels first.
        // Its radius is 1 + twice the largest channel excess, so the walk
        // angle vanishes continuously at contact, including edges and corners.
        if (!space_out_of_gamut(c0, c1, c2))
            return Col(c0, c1, c2, std::clamp(alpha, 0.0, 1.0));
        double x, y, z;
        rgb_sphere(Col(c0, c1, c2), x, y, z);
        return from_sphere(x, y, z, alpha, walk, guide, fast_gamut, true);
    }
    return from_lab(c0, c1, c2, alpha, walk, guide, fast_gamut);
}

bool Col::try_from_space_in_gamut(double c0, double c1, double c2, double alpha, Col& out, bool fast_gamut) {
    if (active_space == CieLabTorus) {
        out = from_cielab_torus(c0, c1, c2, alpha, fast_gamut);
        return true;
    }
    if (active_space == CieLabCylTorus) {
        out = from_cielab_cyl_torus(c0, c1, c2, alpha, fast_gamut);
        return true;
    }
    double ca = alpha < 0.0 ? 0.0 : (alpha > 1.0 ? 1.0 : alpha);
    if (active_space == RgbWall) {
        if (c0 < 0.0 || c0 > 1.0 || c1 < 0.0 || c1 > 1.0 || c2 < 0.0 || c2 > 1.0) return false;
        out = Col(c0, c1, c2, ca);
        return true;
    }
    if (spherical()) {
        if ((c0 * c0 + c1 * c1 + c2 * c2) > 1.0) return false;
        if (active_space == CieLabSphere || active_space == CieLabSphereRel) {
            out = from_cielab_sphere(c0, c1, c2, ca, nullptr, nullptr, fast_gamut, active_space == CieLabSphereRel);
        } else {
            out = from_sphere(c0, c1, c2, ca, nullptr, nullptr, fast_gamut, active_space == RgbSphere);
        }
        return true;
    }
    double rl, gl, bl;
    if (active_space == OklabWall) {
        oklab_to_linear_rgb(c0 * 0.01, c1 * 0.01, c2 * 0.01, rl, gl, bl);
    } else {
        lab_to_linear_rgb(c0, c1, c2, rl, gl, bl);
    }
    constexpr double EPS = 1e-6;
    if (rl < -EPS || rl > 1.0 + EPS || gl < -EPS || gl > 1.0 + EPS || bl < -EPS || bl > 1.0 + EPS) {
        return false;
    }
    out = Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    return true;
}

bool Col::space_out_of_gamut(double c0, double c1, double c2) {
    if (periodic()) return false;
    if (active_space == RgbWall)
        return c0 < 0 || c0 > 1 || c1 < 0 || c1 > 1 || c2 < 0 || c2 > 1;
    if (spherical()) {
        return (c0 * c0 + c1 * c1 + c2 * c2) > 1.0;
    }
    double rl, gl, bl;
    if (active_space == OklabWall) {
        oklab_to_linear_rgb(c0 * 0.01, c1 * 0.01, c2 * 0.01, rl, gl, bl);
    } else {
        lab_to_linear_rgb(c0, c1, c2, rl, gl, bl);
    }
    constexpr double EPS = 1e-6;
    return rl < -EPS || rl > 1.0 + EPS || gl < -EPS || gl > 1.0 + EPS || bl < -EPS || bl > 1.0 + EPS;
}

Col Col::lerp_space(Col const& c0, Col const& c1, double t, SphereWalk* walk) {
    double a0, a1, a2, b0, b1, b2;
    c0.to_space(a0, a1, a2);
    c1.to_space(b0, b1, b2);
    double ta = (t < 0.0) ? 0.0 : (t > 1.0 ? 1.0 : t);
    if (periodic()) {
        double d0, d1, d2;
        space_diff(a0, a1, a2, b0, b1, b2, d0, d1, d2);
        return from_space(
            a0 + d0 * t,
            a1 + d1 * t,
            a2 + d2 * t,
            c0.a * (1.0 - ta) + c1.a * ta,
            walk
        );
    }
    double s = 1.0 - t;
    return from_space(
        a0 * s + b0 * t,
        a1 * s + b1 * t,
        a2 * s + b2 * t,
        c0.a * (1.0 - ta) + c1.a * ta,
        walk
    );
}

Col Col::from_lab(double L, double A, double B, double alpha, SphereWalk* walk, SphereWalkGuide const* guide, bool fast_gamut) {
    double ca = alpha < 0.0 ? 0.0 : (alpha > 1.0 ? 1.0 : alpha);

    double rl, gl, bl;
    lab_to_linear_rgb(L, A, B, rl, gl, bl);
    constexpr double EPS = 1e-6;
    if (rl >= -EPS && rl <= 1.0 + EPS && gl >= -EPS && gl <= 1.0 + EPS && bl >= -EPS && bl <= 1.0 + EPS) {
        return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    }

    // Out of sRGB gamut in CIELAB: project along the star-shaped ray from mid-gray (50, 0, 0).
    // When gamut-wall walk is active (guide or walk with sigma > 0), rotate the ray direction
    // tangentially proportional to overshoot = (r - R) / 50 so colors glide off the poles
    // (Black/White) and sharp chromatic corners instead of getting trapped in sinks.
    double vx = L - LAB_L_CENTER;
    double vy = A;
    double vz = B;
    double r = std::sqrt(vx * vx + vy * vy + vz * vz);
    if (r < 1e-12) {
        lab_to_linear_rgb(LAB_L_CENTER, 0.0, 0.0, rl, gl, bl);
        return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
    }

    double dx = vx / r;
    double dy = vy / r;
    double dz = vz / r;
    double R = lab_gamut_radius(dx, dy, dz, fast_gamut);
    double denom = (active_space == CieLabRel) ? std::max(1.0, R) : LAB_WALK_NORM;
    double overshoot = (r > R) ? ((r - R) / denom) : 0.0;

    if (guide && guide->sigma > 0.0 && overshoot > 0.0) {
        double dot_wd = guide->wx * dx + guide->wy * dy + guide->wz * dz;
        double tx = guide->wx - dot_wd * dx;
        double ty = guide->wy - dot_wd * dy;
        double tz = guide->wz - dot_wd * dz;
        double tl = std::sqrt(tx * tx + ty * ty + tz * tz);
        if (tl > 1e-9) {
            tx /= tl; ty /= tl; tz /= tl;
            double ang = overshoot * guide->sigma * guide->step_mul;
            if (ang > M_PI) ang = M_PI;
            double ca_ang = std::cos(ang);
            double sa_ang = std::sin(ang);
            double nx = dx * ca_ang + tx * sa_ang;
            double ny = dy * ca_ang + ty * sa_ang;
            double nz = dz * ca_ang + tz * sa_ang;
            double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-12) {
                dx = nx / nl;
                dy = ny / nl;
                dz = nz / nl;
                R = lab_gamut_radius(dx, dy, dz, fast_gamut);
            }
        }
    } else if (walk && walk->sigma > 0.0 && overshoot > 0.0) {
        double ax = (std::fabs(dx) < 0.9) ? 1.0 : 0.0;
        double ay = (std::fabs(dx) < 0.9) ? 0.0 : 1.0;
        double az = 0.0;
        double e1x = dy * az - dz * ay;
        double e1y = dz * ax - dx * az;
        double e1z = dx * ay - dy * ax;
        double e1l = std::sqrt(e1x * e1x + e1y * e1y + e1z * e1z);
        if (e1l > 1e-12) {
            e1x /= e1l; e1y /= e1l; e1z /= e1l;
            double e2x = dy * e1z - dz * e1y;
            double e2y = dz * e1x - dx * e1z;
            double e2z = dx * e1y - dy * e1x;

            double theta = walk->uniform() * (2.0 * M_PI);
            double ct = std::cos(theta);
            double st = std::sin(theta);
            double tx = e1x * ct + e2x * st;
            double ty = e1y * ct + e2y * st;
            double tz = e1z * ct + e2z * st;

            double ang = overshoot * walk->sigma * (0.5 + walk->uniform());
            if (ang > M_PI) ang = M_PI;
            double ca_ang = std::cos(ang);
            double sa_ang = std::sin(ang);

            double nx = dx * ca_ang + tx * sa_ang;
            double ny = dy * ca_ang + ty * sa_ang;
            double nz = dz * ca_ang + tz * sa_ang;
            double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-12) {
                dx = nx / nl;
                dy = ny / nl;
                dz = nz / nl;
                R = lab_gamut_radius(dx, dy, dz, fast_gamut);
            }
        }
    }

    lab_to_linear_rgb(LAB_L_CENTER + R * dx, R * dy, R * dz, rl, gl, bl);
    return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
}

Col Col::lerp_lab(Col const& c0, Col const& c1, double t) {
    double L0, A0, B0, L1, A1, B1;
    c0.to_lab(L0, A0, B0);
    c1.to_lab(L1, A1, B1);
    double s = 1.0 - t;
    return Col::from_lab(
        L0 * s + L1 * t,
        A0 * s + A1 * t,
        B0 * s + B1 * t,
        c0.a * s + c1.a * t
    );
}

double Col::i() const {
	return intensity();
}

// 2015 linear-weighted RGB intensity (src/common/color.cpp)
double Col::intensity_2015() const {
    return 0.21267 * r + 0.71516 * g + 0.07217 * b;
}

// 2015 linear-weighted RGB Euclidean color distance (src/common/color.cpp: Color::dist())
double Col::dist_2015(Col const& s) const {
    double dr = r - s.r;
    double dg = g - s.g;
    double db = b - s.b;
    return std::sqrt(
        0.21267 * 0.21267 * dr * dr +
        0.71516 * 0.71516 * dg * dg +
        0.07217 * 0.07217 * db * db
    );
}

// Lightness in [0, 1]. RGB Sphere uses a weighted sRGB estimate.
double Col::intensity() const {
    if (metric() == RgbSphereMetric || metric() == RgbMetric) return a * intensity_2015();
    if (metric() == OklabSphereMetric || metric() == OklabMetric) {
        double L, A, B;
        rgb_to_oklab(r * a, g * a, b * a, L, A, B);
        return L < 0.0 ? 0.0 : (L > 1.0 ? 1.0 : L);
    }
    double rl = srgb_to_linear(r * a);
    double gl = srgb_to_linear(g * a);
    double bl = srgb_to_linear(b * a);
    double yr = 0.2126729 * rl + 0.7151522 * gl + 0.0721750 * bl;
    double L = 116.0 * lab_f(yr) - 16.0;
    return L * 0.01;
}

void Col::delta(double d) {
	r = r + d;
	g = g + d;
	b = b + d;
//	clamp();
}



double Col::dist() const {
    return dist(Col::Black);
}

bool Col::operator==(Col const& b) const {
    return dist(b) < 0.0001;
}

// Keep thresholds in the same units as color_to_line and the merge tests.
double Col::dist(Col const& s) const {
    if (r * a == s.r * s.a && g * a == s.g * s.a && b * a == s.b * s.a)
        return 0.0;
    double x1, y1, z1, x2, y2, z2;
    to_metric(x1, y1, z1);
    s.to_metric(x2, y2, z2);
    double dx = x2 - x1, dy = y2 - y1, dz = z2 - z1;
    return metric_scale() * std::sqrt(dx * dx + dy * dy + dz * dz);
}

Col Col::h120() const {
	return Col(b, r, g, a);
}

Col Col::inv() const {
	return Col(1.0 - r, 1.0 - g, 1.0 - b, a);
}

Col Col::semi() const {
	return Col((double)(Uint8)(128.0 + 255.0*r)/255.0, (double)(Uint8)(128.0 + 255.0*g)/255.0, (double)(Uint8)(128.0 + 255.0*b)/255.0, a);
}

Col Col::random() {
    return Col(rand_uni(), rand_uni(), rand_uni(), 1.0);
}

Col Col::random_a() {
    return Col(rand_uni(), rand_uni(), rand_uni(), rand_uni());
}

Col Col::mod() {
	r = fmod(r, 1.0);
	g = fmod(g, 1.0);
	b = fmod(b, 1.0);
	return *this;
}

void Col::clamp() {
    if(r > 1.0)      r = 1.0;
    else if(r < 0.0) r = 0.0;
    if(g > 1.0)      g = 1.0;
    else if(g < 0.0) g = 0.0;
    if(b > 1.0)      b = 1.0;
    else if(b < 0.0) b = 0.0;
    if(a > 1.0)      a = 1.0;
    else if(a < 0.0) a = 0.0;
}

Col& Col::alpha_over(Col const& s) {
	//alpha compositing
	double oa = 1.0 - (1.0 - s.a)*(1.0 - a);
	double q = s.a/oa;
	double cq = 1.0 - s.a/oa;
	r = s.r*q + r*cq;
	g = s.g*q + g*cq;
	b = s.b*q + b*cq;
	a = oa;
	return *this;
}

Col& Col::blend(Col const& s, double q) {
	double cq = 1.0 - q;
	r = s.r*q + r*cq;
	g = s.g*q + g*cq;
	b = s.b*q + b*cq;
	a = s.a*q + a*cq;
	return *this;
}

std::ostream& operator<<(std::ostream &out, Col &c) {
	out << "(" << c.r << ", " << c.g << ", " << c.b << ")";
	return out;
}


Col::Col(double i) : Vec3(i, i, i), a(1.0) {
	clamp();
}



/*
void Color::operator/=(double s) {
    *this = *this / s;
}

void Color::operator*=(double s) {
    *this = *this * s;
}
*/

/*
double Color::dist(Color const& f, Color const& s) {
    return (s.r-f.r)*(s.r-f.r) + (s.g-f.g)*(s.g-f.g) + (s.b-f.b)*(s.b-f.b) + (s.a-f.a)*(s.a-f.a);
}*/

/*
Color Color::operator*(double q) const {
    return Color(r*q, g*q, b*q, a*q);
}

Color Color::operator/(double d) const {
    return Color(r/d, g/d, b/d, a/d);
}

Color Color::operator-(Color const& s) const {
    return Color(r - s.r, g - s.g, b - s.b, a - s.a);
}

Color Color::operator+(Color const& s) const {
    return Color(r + s.r, g + s.g, b + s.b, a + s.a);
}

Color Color::operator-(int c) const {
    return Color(r - c, g - c, b - c, a - c);
}

Color Color::operator+(int c) const {
    return Color(r + c, g + c, b + c, a + c);
}
*/
