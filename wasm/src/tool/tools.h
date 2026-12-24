#pragma once
#include "common/entity.h"
#include "camera.h"
#include "complex/node.h"

struct Tool {
    Tool() { radius = 0.008; }
    virtual ~Tool() {}
    virtual void reset() {}
    virtual void timer_update() {}
    virtual void right_down(Vec2) {}
    virtual void motion(Vec2) {}
    virtual void left_down(Vec2) {}
    virtual void left_up(Vec2) {}
    virtual void right_up(Vec2) {}
    virtual void wheel_rot(double) {}

public:
    static bool left;
    static bool right;
    double radius;
};

struct Brush : Tool {
    static constexpr double default_brush_radius = 0.23;
    static constexpr double min_split_len_factor = 3;
    double blend_q = 30.0;
    double blend_dist_th = 0.0;
    double mix_intensity = 0.12; // 1 - q: blend each half-edge e with star's area-weighted mean color
    double mix_contour = 0.365;  // [0, 1]: when e is a contour, also blend e->c toward e->nxt->c
    double smooth_scale = 0.12;  // scale factor [0, 1] for unnormalized mean contour-vector smoothing
    double rule_scale = 0.90;    // displacement scale factor for chaos flow rule brush
    double strength_gamma = 1.0; // gamma exponent in [0, 10]: w(u) = (1 - u)^gamma (0 = flat 1x, 1 = linear)

    double falloff_gamma() const;
    double falloff_weight(double u) const;

    enum Actions {
        Drop = 1<<1,
        Split_line = 1<<2,
        Push = 1<<3,
        Rub = 1<<4,
        Contrast = 1<<5,
        Blur = 1<<6,
        Repelpinch = 1<<7,
        Smooth = 1<<8,
        Blend = 1<<9,
        Timer = 1<<10,
        Mix = 1<<11,
        Rule = 1<<12
    };

    Brush() : actions(0), perturb(false) { radius = default_brush_radius; }
    Brush(int64_t actions) : actions(actions), perturb(false) { radius = default_brush_radius; }
    virtual void timer_update();
    virtual void right_down(Vec2) { action(); }
    virtual void motion(Vec2);
    virtual void left_down(Vec2);
    virtual void left_up(Vec2) {}
    virtual void right_up(Vec2) {}
    virtual void wheel_rot(double);
    virtual void action(Vec2 const* scr_v = nullptr);
    void toggle(Actions a) { actions ^= (int64_t)a; }
    int64_t get_actions() const { return actions; }
    void set_actions(int64_t a) { actions = a; }

    void split_radius();
    void split_line(Vec2 rel);
    void rub(Vec2 rel);
    void blend();
    void mix();
    void change_contrast();
    void change_blur();
    void push();
    void rule();
    void smooth();

    void treat_canvas();

private:
    int64_t actions;
    bool perturb;
};

struct Cameratool : Tool {
    Cameratool() {}
    void motion(Vec2 rel);
    void left_down(Vec2 p);
    void left_up(Vec2 p);
    void right_down(Vec2 p);
    void right_up(Vec2 p);
    void wheel_rot(double delta);
    Vec2 o_mouse;
    Vec2 mouse;
    Vec2 o_zrotz;
};

struct Selecttool : Tool  {
    Selecttool() : selected(nullptr) {}
    void motion(Vec2 rel);
    void left_down(Vec2 p);
    void right_down(Vec2 p);
    void wheel_rot(double delta);
    int id() const { return selected ? (int)selected->id : 0; }
    Class* selected_() const { return selected; }
    void reset() { selected = nullptr; }
private:
    Class* selected;
};

struct Colorpicker : Tool {
    Colorpicker() {}
    void left_down(Vec2 p_scr);
    void right_down(Vec2 p_scr);
    void motion(Vec2 v_scr);
    void pick(Vec2i p_scr);
    Col o_color;
};
