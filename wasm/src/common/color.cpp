#include "common.h"
#include "common/color.h"
#include "util.h"
#include <cmath>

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
	return PUT_RGBA(r*255.0, g*255.0, b*255.0, a*255.0);
}

namespace {

inline double srgb_to_linear(double c) {
    if (c <= 0.0) return 0.0;
    if (c >= 1.0) return 1.0;
    return (c <= 0.04045) ? (c / 12.92) : std::pow((c + 0.055) / 1.055, 2.4);
}

inline double lab_f(double t) {
    constexpr double EPS = 216.0 / 24389.0;    // (6/29)^3
    constexpr double KAPPA = 841.0 / 108.0;    // 1 / (3 * (6/29)^2)
    constexpr double OFFSET = 4.0 / 29.0;
    return (t > EPS) ? std::cbrt(t) : (KAPPA * t + OFFSET);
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

} // namespace

void Col::to_lab(double& L, double& A, double& B) const {
    rgb_to_lab(r * a, g * a, b * a, L, A, B);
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

// Perceptually uniform CIELAB Lightness L* normalized to [0, 1]
double Col::intensity() const {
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

// CIE76 (Delta E 1976) perceptual color distance in CIELAB (~0..259 for sRGB)
double Col::dist(Col const& s) const {
    double r1 = r * a, g1 = g * a, b1 = b * a;
    double r2 = s.r * s.a, g2 = s.g * s.a, b2 = s.b * s.a;
    if (r1 == r2 && g1 == g2 && b1 == b2)
        return 0.0;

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
