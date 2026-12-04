#include "camera.h"
#include "common/common.h"
#include "complex/complex.h"
#include "globals.h"
#include <algorithm>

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

Vec2 Camera::uni_can_v(Vec2 v) {
    Vec2 c(v.x * (double)com->_canvas.x, v.y * (double)com->_canvas.y);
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
    Vec2 c(u.x * (double)com->_canvas.x, u.y * (double)com->_canvas.y);
    return c.scalerotate_inv(zrotzoom) - pos;
}

Vec2 Camera::can_scr_p(Vec2 p) {
    Vec2 r = (p + pos).scalerotate(zrotzoom);
    Vec2 u(r.x / (double)com->_canvas.x, r.y / (double)com->_canvas.y);
    return uni_scr(u);
}

double Camera::uni_can_s(double s) {
    double m = std::max((double)com->_canvas.x, (double)com->_canvas.y);
    return s * m / zoom();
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
    view->zrotzoom *= pow(1.001, -delta);
    if(view->zrotzoom.length() < 0.01) view->zrotzoom = view->zrotzoom.unit() * 0.01;
    view->pos += view->scr_can_p(cursor) - o;
    request_redraw();
}
