#pragma once

#include "common/common.h"
#include "vector3.h"

#include <cmath>
#include <iostream>

// Deterministic mesh-local PRNG stream (Mulberry32) used by automata sphere walk and procedural meshes.
struct SphereWalk {
    double sigma = 1.0;
    uint32_t state = 0;
    double uniform();
};

// Optional pre-sampled 3D unit direction + step multiplier shared across a coherent star sector
// so all wedges on the same smooth side of a contour drift together along S^2 without tearing.
struct SphereWalkGuide {
    double sigma = 0.0;
    double wx = 0.0, wy = 0.0, wz = 1.0;
    double step_mul = 1.0;
};

struct Col : Vec3 {

    enum ColorSpace {
        CieLab = 0,
        OklabSphere = 1,
        CieLabRel = 2,
        RgbSphere = 3,
        RgbWall = 4,
        OklabWall = 5,
        CieLabSphere = 6,
        CieLabSphereRel = 7,
        CieLabTorus = 8,
        CieLabCylTorus = 9
    };

    // Mixing includes contrast, interpolation, gamut projection and walk.
    // The metric measures the resulting colors and never changes the walk.
    enum ColorMetric { FollowMix, LabMetric, OklabMetric, OklabSphereMetric, RgbSphereMetric, RgbMetric, LabSphereMetric };
    static ColorSpace active_space;
    static ColorMetric color_metric;
    static bool periodic() {
        return active_space == CieLabTorus || active_space == CieLabCylTorus;
    }
    static uint8_t active_phase_id() {
        return active_space == CieLabTorus ? 1 : (active_space == CieLabCylTorus ? 2 : 0);
    }
    static ColorMetric mix_metric() {
        if (active_space == OklabSphere) return OklabSphereMetric;
        if (active_space == OklabWall) return OklabMetric;
        if (active_space == RgbSphere) return RgbSphereMetric;
        if (active_space == RgbWall) return RgbMetric;
        if (active_space == CieLabSphere || active_space == CieLabSphereRel) return LabSphereMetric;
        return LabMetric; // CIELAB wall and torus modes use visible CIE76 ΔE.
    }
    static ColorMetric metric() { return color_metric == FollowMix ? mix_metric() : color_metric; }
    static bool shared_coordinates() {
        if (periodic()) return false;
        return color_metric == FollowMix || color_metric == mix_metric();
    }
    static double metric_scale() {
        auto m = metric();
        if (m == RgbMetric) return 100.0 / std::sqrt(3.0); // Black to white = 100.
        return m == OklabSphereMetric || m == RgbSphereMetric || m == LabSphereMetric ? 50.0 : 1.0;
    }
    void to_metric(double& x, double& y, double& z, bool fast_gamut = false) const;
    static bool spherical() {
        return active_space == OklabSphere || active_space == RgbSphere ||
               active_space == CieLabSphere || active_space == CieLabSphereRel;
    }
    static inline double wrap_interval(double x, double lo, double period) {
        double t = std::fmod(x - lo, period);
        if (t < 0.0) t += period;
        return lo + t;
    }
    static inline double wrap_diff(double d, double period) {
        double half = 0.5 * period;
        double t = std::fmod(d + half, period);
        if (t < 0.0) t += period;
        return t - half;
    }
    static inline void space_diff(double a0, double a1, double a2,
                                  double b0, double b1, double b2,
                                  double& d0, double& d1, double& d2) {
        d0 = b0 - a0;
        d1 = b1 - a1;
        d2 = b2 - a2;
        if (active_space == CieLabTorus) {
            d0 = wrap_diff(d0, 4.0);
            d1 = wrap_diff(d1, 4.0);
            d2 = wrap_diff(d2, 4.0);
        } else if (active_space == CieLabCylTorus) {
            d0 = wrap_diff(d0, 4.0);
            d1 = wrap_diff(d1, 2.0);
            d2 = wrap_diff(d2, 4.0);
        }
    }
    static inline void space_wrap(double& c0, double& c1, double& c2) {
        if (active_space == CieLabTorus) {
            c0 = wrap_interval(c0, -2.0, 4.0);
            c1 = wrap_interval(c1, -2.0, 4.0);
            c2 = wrap_interval(c2, -2.0, 4.0);
        } else if (active_space == CieLabCylTorus) {
            c0 = wrap_interval(c0, -2.0, 4.0);
            c1 = wrap_interval(c1, 0.0, 2.0);
            c2 = wrap_interval(c2, 0.0, 4.0);
        }
    }

    static const Col Red, Yellow, Green, Cyan, Blue, Magenta, Black, White, Orange, Gray;

    Col() : a(1.0) {}
    Col(Vec3 const& v) : Vec3(v), a(1.0) {}
    Col(double r, double g, double b, double a) : Vec3(r, g, b), a(a) {}
    Col(double r, double g, double b) : Vec3(r, g, b), a(1.0) {}
    Col(double i);
    Col(Uint32 c);

    Col const& operator=(Col const& s) {
        r = s.r; g = s.g; b = s.b; a = s.a;
        p0 = s.p0; p1 = s.p1; p2 = s.p2; phase_space = s.phase_space;
        return *this;
    }

    Col h120() const;
    Col inv() const;
    Col semi() const;
    Col mono() const;
    double dist(Col const& b) const;
    double dist_2015(Col const& b) const;
    void to_lab(double& L, double& A, double& B) const;
    static Col from_lab(double L, double A, double B, double alpha = 1.0, SphereWalk* walk = nullptr, SphereWalkGuide const* guide = nullptr, bool fast_gamut = false);
    static Col lerp_lab(Col const& c0, Col const& c1, double t);
    void to_oklab_sphere(double& x, double& y, double& z, bool fast_gamut = false) const;
    static Col from_oklab_sphere(double x, double y, double z, double alpha = 1.0, SphereWalk* walk = nullptr, SphereWalkGuide const* guide = nullptr, bool fast_gamut = false);
    void to_space(double& c0, double& c1, double& c2, bool fast_gamut = false) const;
    static Col from_space(double c0, double c1, double c2, double alpha = 1.0, SphereWalk* walk = nullptr, SphereWalkGuide const* guide = nullptr, bool fast_gamut = false);
    static bool try_from_space_in_gamut(double c0, double c1, double c2, double alpha, Col& out, bool fast_gamut = false);
    static bool space_out_of_gamut(double c0, double c1, double c2);
    static Col lerp_space(Col const& a, Col const& b, double t, SphereWalk* walk = nullptr);
    Uint32 to32() const;
    double intensity() const;
    double intensity_2015() const;
	double i() const;
	double dist() const;
	
    Col& blend(Col const& s, double q);
    Col& alpha_over(Col const& s) ;
	void setalpha(double a);

	void delta(double d);

	void clamp();
    Col mod();

    bool operator==(Col const& b) const;
    friend std::ostream& operator<<(std::ostream &out, Col &c);

    static void blend(Col &t, Col &s, double w, double f = 1.0);
    static double dist(Col const& f, Col const& s);
    static Col lerp(Col const& c0, Col const& c1, double t) {
        if (periodic()) {
            uint8_t pid = active_phase_id();
            if (c0.phase_space == pid || c1.phase_space == pid)
                return lerp_space(c0, c1, t, nullptr);
        }
        double s = 1.0 - t;
        return Col(
            c0.r * s + c1.r * t,
            c0.g * s + c1.g * t,
            c0.b * s + c1.b * t,
            c0.a * s + c1.a * t
        );
    }
    static Col random();
    static Col random_a();

    double a;
    double p0 = 0.0, p1 = 0.0, p2 = 0.0;
    uint8_t phase_space = 0; // 0 = none, 1 = CieLabTorus, 2 = CieLabCylTorus
};

