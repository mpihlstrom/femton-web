#include "camera.h"
#include "common/common.h"
#include "complex/complex.h"
#include "globals.h"
#include <algorithm>
#include <cmath>

Camera::Camera(Vec2 pos) : pos(pos), zrotzoom(Vec2(1,0)) {}
Camera::Camera() {
    reset();
}

void Camera::reset() {
    zrotzoom = Vec2(1,0);
    pos = Vec2();
}

double Camera::rotz() const {
    return deg(atan2(zrotzoom.y, zrotzoom.x));
}

static void viewport_half_canvas(double& halfW, double& halfH) {
    double cx = (double)com->_canvas.x;
    double cy = (double)com->_canvas.y;
    double aspect = (scr_sz.h > 0) ? ((double)scr_sz.w / (double)scr_sz.h) : 1.0;
    if (aspect <= 1e-6) aspect = 1.0;
    halfW = std::max(cx, cy * aspect);
    halfH = halfW / aspect;
}

Vec2 Camera::uni_can_v(Vec2 v) {
    double halfW, halfH;
    viewport_half_canvas(halfW, halfH);
    Vec2 c(v.x * halfW, v.y * halfH);
    return c.scalerotate_inv(zrotzoom);
}

Vec2 Camera::scr_can_v(Vec2 v) {
    return uni_can_v(scr_uni_v(v));
}

Vec2 Camera::scr_uni_v(Vec2 v) {
    return Vec2((v.x / (double)scr_sz.w), -(v.y / (double)scr_sz.h)) * 2.0;
}

Vec2 Camera::scr_uni_p(Vec2 p) {
    return Vec2(p.x/(double)scr_sz.w - 0.5, (1.0 - p.y/(double)scr_sz.h) - 0.5) * 2.0;
}

Vec2 Camera::uni_scr(Vec2 p) {
    return Vec2((1.0 + p.x)*0.5 * (double)scr_sz.w, (1.0 - p.y)*0.5 * (double)scr_sz.h);
}

Vec2 Camera::scr_can_p(Vec2 p) {
    Vec2 u = scr_uni_p(p);
    double halfW, halfH;
    viewport_half_canvas(halfW, halfH);
    Vec2 c(u.x * halfW, u.y * halfH);
    return c.scalerotate_inv(zrotzoom) - pos;
}

Vec2 Camera::can_scr_p(Vec2 p) {
    Vec2 r = (p + pos).scalerotate(zrotzoom);
    double halfW, halfH;
    viewport_half_canvas(halfW, halfH);
    Vec2 u(r.x / halfW, r.y / halfH);
    return uni_scr(u);
}

double Camera::uni_can_s(double s) {
    double m = std::max((double)com->_canvas.x, (double)com->_canvas.y);
    return s * m / std::max(zoom(), 1e-6);
}

Vec2 Camera::brush_can_p(Vec2 p) {
    Vec2 u = scr_uni_p(p);
    double cx = (double)com->_canvas.x;
    double cy = (double)com->_canvas.y;
    if (com->torus_mode && tile_torus && cx > 0.0 && cy > 0.0) {
        double min_dim = std::max(1.0, std::min((double)scr_sz.w, (double)scr_sz.h));
        Vec2 aspect_p(u.x * ((double)scr_sz.w / min_dim), u.y * ((double)scr_sz.h / min_dim));
        double z = std::max(zoom(), 0.001);
        double rad = atan2(zrotzoom.y, zrotzoom.x);
        double cr = cos(rad);
        double sr = sin(rad);
        Vec2 sp(aspect_p.x / z, aspect_p.y / z);
        Vec2 q(cr * sp.x + sr * sp.y - pos.x / cx, -sr * sp.x + cr * sp.y - pos.y / cy);

        double n = (double)std::max(1, std::min(16, tile_n));
        double uv_x, uv_y;
        if (tile_rhombus) {
            double off = 0.5 * fmod(n, 2.0);
            uv_x = 0.5 * n * (q.x + q.y) + off;
            uv_y = 0.5 * n * (-q.x + q.y) + off;
        } else {
            uv_x = 0.5 * n * (q.x + 1.0);
            uv_y = 0.5 * n * (q.y + 1.0);
        }
        double uw = uv_x - floor(uv_x);
        double vw = uv_y - floor(uv_y);
        return Vec2((2.0 * uw - 1.0) * cx, (2.0 * vw - 1.0) * cy);
    }

    Vec2 cp = scr_can_p(p);
    if (com->torus_mode && com->period_x > 0 && com->period_y > 0) {
        double px = (double)com->period_x;
        double py = (double)com->period_y;
        cp.x -= floor((cp.x + cx) / px) * px;
        cp.y -= floor((cp.y + cy) / py) * py;
    }
    return cp;
}

Vec2 Camera::brush_can_v(Vec2 v) {
    Vec2 dv_u = scr_uni_v(v);
    double cx = (double)com->_canvas.x;
    double cy = (double)com->_canvas.y;
    if (com->torus_mode && tile_torus && cx > 0.0 && cy > 0.0) {
        double min_dim = std::max(1.0, std::min((double)scr_sz.w, (double)scr_sz.h));
        Vec2 aspect_dv(dv_u.x * ((double)scr_sz.w / min_dim), dv_u.y * ((double)scr_sz.h / min_dim));
        double z = std::max(zoom(), 0.001);
        double rad = atan2(zrotzoom.y, zrotzoom.x);
        double cr = cos(rad);
        double sr = sin(rad);
        Vec2 dsp(aspect_dv.x / z, aspect_dv.y / z);
        Vec2 dq(cr * dsp.x + sr * dsp.y, -sr * dsp.x + cr * dsp.y);

        double n = (double)std::max(1, std::min(16, tile_n));
        if (tile_rhombus) {
            return Vec2(n * (dq.x + dq.y) * cx, n * (-dq.x + dq.y) * cy);
        }
        return Vec2(n * dq.x * cx, n * dq.y * cy);
    }
    return uni_can_v(dv_u);
}

double Camera::brush_can_r(double s) {
    double base = uni_can_s(s);
    if (com->torus_mode && tile_torus) {
        double n = (double)std::max(1, std::min(16, tile_n));
        base *= n;
        if (tile_rhombus) {
            base *= 1.4142135623730950488;
        }
    }
    return base;
}


void Cameratool::left_up(Vec2 p) {
    mouse = o_mouse = p;
    o_zrotz = view->zrotzoom;
    request_redraw();
}

void Cameratool::left_down(Vec2 p) {
    mouse = o_mouse = p;
    o_zrotz = view->zrotzoom;
    request_redraw();
}

void Cameratool::right_down(Vec2 p) {
    mouse = o_mouse = p;
    o_zrotz = view->zrotzoom;
    request_redraw();
}

void Cameratool::right_up(Vec2) {
    request_redraw();
}

void Cameratool::motion(Vec2 rel) {
    if (left && right) {
        double o_len = view->scr_uni_p(o_mouse).length();
        if (o_len > 1e-6)
            view->zrotzoom = o_zrotz * view->scr_uni_p(cursor).length() / o_len;
    }
    else if(right) {
        Vec2 om = view->scr_uni_p(o_mouse);
        if (om.dot() > 1e-9)
            view->zrotzoom = Vec2(o_zrotz).scalerotate(view->scr_uni_p(cursor).scalerotate_inv(om));
    }
    else if(left)
        view->pos += view->scr_can_v(rel);
    if(view->zrotzoom.length() < 0.01) view->zrotzoom = view->zrotzoom.unit() * 0.01;
    request_redraw();
}

void Cameratool::wheel_rot(double delta) {
    auto o = view->scr_can_p(cursor);
    view->zrotzoom *= pow(1.001, delta);
    if(view->zrotzoom.length() < 0.01) view->zrotzoom = view->zrotzoom.unit() * 0.01;
    view->pos += view->scr_can_p(cursor) - o;
    request_redraw();
}
