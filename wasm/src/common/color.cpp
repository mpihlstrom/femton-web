#include "common.h"
#include "common/color.h"
#include "util.h"
#include <cmath>

Col::ColorSpace Col::active_space = Col::OklabSphere;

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

// Fast O(1) bilinear lookup on the octahedral sphere map for the distance from neutral gray
// (L=0.5, 0, 0) along unit ray (dx, dy, dz) in scaled Oklab coords to the sRGB gamut boundary.
inline double oklab_gamut_radius(double dx, double dy, double dz) {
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

    auto ray_in_gamut = [&](double rad) -> bool {
        double l_ = OKLAB_L_CENTER + rad * dl;
        double m_ = OKLAB_L_CENTER + rad * dm;
        double s_ = OKLAB_L_CENTER + rad * ds;
        double l = l_ * l_ * l_;
        double m = m_ * m_ * m_;
        double s = s_ * s_ * s_;
        double rl = +4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
        double gl = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
        double bl = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
        return in_unit_gamut(rl, gl, bl);
    };

    double lo, hi;
    if (ray_in_gamut(r_lut)) {
        lo = r_lut;
        hi = r_lut * 1.03;
        while (hi < 0.75 && ray_in_gamut(hi)) {
            lo = hi;
            hi *= 1.06;
        }
    } else {
        hi = r_lut;
        lo = r_lut * 0.94;
        while (lo > 1e-6 && !ray_in_gamut(lo)) {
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

// Fast O(1) bilinear lookup + polish on the octahedral sphere map for the CIELAB distance from
// neutral mid-gray (L*=50, a*=0, b*=0) along unit ray (dx, dy, dz) to the sRGB gamut boundary.
inline double lab_gamut_radius(double dx, double dy, double dz) {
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

    auto ray_in_gamut = [&](double rad) -> bool {
        double rl, gl, bl;
        lab_to_linear_rgb(LAB_L_CENTER + rad * dx, rad * dy, rad * dz, rl, gl, bl);
        return in_unit_gamut(rl, gl, bl);
    };

    double lo, hi;
    if (ray_in_gamut(r_lut)) {
        lo = r_lut;
        hi = r_lut * 1.03;
        while (hi < 150.0 && ray_in_gamut(hi)) {
            lo = hi;
            hi *= 1.06;
        }
    } else {
        hi = r_lut;
        lo = r_lut * 0.94;
        while (lo > 1e-4 && !ray_in_gamut(lo)) {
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

} // namespace

void Col::to_lab(double& L, double& A, double& B) const {
    rgb_to_lab(r * a, g * a, b * a, L, A, B);
}

void Col::to_oklab_sphere(double& x, double& y, double& z) const {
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
    double R = oklab_gamut_radius(dx, dy, dz);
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

Col Col::from_oklab_sphere(double x, double y, double z, double alpha, SphereWalk* walk, SphereWalkGuide const* guide) {
    double ca = alpha < 0.0 ? 0.0 : (alpha > 1.0 ? 1.0 : alpha);
    double r = std::sqrt(x * x + y * y + z * z);
    if (r < 1e-12) {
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

    double R = oklab_gamut_radius(dx, dy, dz);
    double rad = r * R;
    double L = OKLAB_L_CENTER + rad * dx;
    double A = rad * dy / OKLAB_CHROMA_SCALE;
    double B = rad * dz / OKLAB_CHROMA_SCALE;
    double rl, gl, bl;
    oklab_to_linear_rgb(L, A, B, rl, gl, bl);
    return Col(linear_to_srgb(rl), linear_to_srgb(gl), linear_to_srgb(bl), ca);
}

void Col::to_space(double& c0, double& c1, double& c2) const {
    if (active_space == OklabSphere) {
        to_oklab_sphere(c0, c1, c2);
    } else {
        to_lab(c0, c1, c2);
    }
}

Col Col::from_space(double c0, double c1, double c2, double alpha, SphereWalk* walk, SphereWalkGuide const* guide) {
    if (active_space == OklabSphere) {
        return from_oklab_sphere(c0, c1, c2, alpha, walk, guide);
    }
    return from_lab(c0, c1, c2, alpha, walk, guide);
}

bool Col::space_out_of_gamut(double c0, double c1, double c2) {
    if (active_space == OklabSphere) {
        return (c0 * c0 + c1 * c1 + c2 * c2) > 1.0;
    }
    double rl, gl, bl;
    lab_to_linear_rgb(c0, c1, c2, rl, gl, bl);
    constexpr double EPS = 1e-6;
    return rl < -EPS || rl > 1.0 + EPS || gl < -EPS || gl > 1.0 + EPS || bl < -EPS || bl > 1.0 + EPS;
}

Col Col::lerp_space(Col const& c0, Col const& c1, double t, SphereWalk* walk) {
    double a0, a1, a2, b0, b1, b2;
    c0.to_space(a0, a1, a2);
    c1.to_space(b0, b1, b2);
    double s = 1.0 - t;
    double ta = (t < 0.0) ? 0.0 : (t > 1.0 ? 1.0 : t);
    return from_space(
        a0 * s + b0 * t,
        a1 * s + b1 * t,
        a2 * s + b2 * t,
        c0.a * (1.0 - ta) + c1.a * ta,
        walk
    );
}

Col Col::from_lab(double L, double A, double B, double alpha, SphereWalk* walk, SphereWalkGuide const* guide) {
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
    double R = lab_gamut_radius(dx, dy, dz);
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
                R = lab_gamut_radius(dx, dy, dz);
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
                R = lab_gamut_radius(dx, dy, dz);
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

// Perceptually uniform lightness normalized to [0, 1] (matches active_space)
double Col::intensity() const {
    if (active_space == OklabSphere) {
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

// Perceptual color distance matching active_space:
//  - OklabSphere: Euclidean distance in unit sphere B^3 scaled by 50 (diameter = 100.0, isotropic!)
//  - CieLab:      CIE76 Delta E in CIELAB (~0..259 for sRGB)
double Col::dist(Col const& s) const {
    double r1 = r * a, g1 = g * a, b1 = b * a;
    double r2 = s.r * s.a, g2 = s.g * s.a, b2 = s.b * s.a;
    if (r1 == r2 && g1 == g2 && b1 == b2)
        return 0.0;

    if (active_space == OklabSphere) {
        double x1, y1, z1, x2, y2, z2;
        to_oklab_sphere(x1, y1, z1);
        s.to_oklab_sphere(x2, y2, z2);
        double dx = x2 - x1;
        double dy = y2 - y1;
        double dz = z2 - z1;
        return 50.0 * std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    double L1, A1, B1, L2, A2, B2;
    rgb_to_lab(r1, g1, b1, L1, A1, B1);
    rgb_to_lab(r2, g2, b2, L2, A2, B2);

    double dL = L2 - L1;
    double dA = A2 - A1;
    double dB = B2 - B1;
    return std::sqrt(dL * dL + dA * dA + dB * dB);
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
