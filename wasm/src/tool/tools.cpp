#include "globals.h"
#include <cmath>
#include <algorithm>
#include <vector>

namespace {

inline Vec2 brush_torus_delta(Vec2 const& from, Vec2 const& to) {
    Vec2 d = to - from;
    if (com && com->torus_mode) {
        if (com->period_x > 0) {
            double px = (double)com->period_x;
            d.x -= std::round(d.x / px) * px;
        }
        if (com->period_y > 0) {
            double py = (double)com->period_y;
            d.y -= std::round(d.y / py) * py;
        }
    }
    return d;
}

void dispatch_brush_moves(std::vector<std::pair<Node*, Vec2i>> const& moves) {
    if (moves.empty() || !com) return;
    if (com->move_mode == Complex::Consec) {
        for (auto const& mv : moves) {
            if (mv.first && !mv.first->invalid()) {
                com->move_consec(*mv.first, mv.second);
            }
        }
    } else {
        for (auto const& mv : moves) {
            if (mv.first && !mv.first->invalid()) {
                com->move(*mv.first, mv.second);
            }
        }
        com->move_nodes();
    }
}

void treat_brush_region(Vec2 const& center, double r_can) {
    if (!com) return;
    Complex::AutomataScope prev = com->automata_scope;
    com->automata_scope.active = true;
    com->automata_scope.center = center;
    com->automata_scope.radius_sq = r_can * r_can;

    com->color_to_line();
    if (com->do_decimate) {
        for (auto it = com->nodes.begin(); it != com->nodes.end(); ++it) {
            Node* n = *it;
            if (n->invalid()) continue;
            if (!com->automata_scope.contains(*com, n)) continue;
            com->minlengthmerge(*n);
            com->decimate(*n);
        }
        com->color_to_line();
    }
    if (com->do_refracture) {
        for (auto it = com->nodes.begin(); it != com->nodes.end(); ++it) {
            Node* n = *it;
            if (n->invalid()) continue;
            if (!com->automata_scope.contains(*com, n)) continue;
            com->refracture(*n);
        }
        com->color_to_line();
    }
    if (com->delaunay_mode != 2) {
        com->delaunify_in_scope(com->delaunay_mode == 1);
        com->color_to_line();
    }
    com->waste();
    com->automata_scope = prev;
}

} // namespace

void Brush::left_down(Vec2 rel) {
    if (actions & Drop) {
        split_radius();
        treat_canvas();
    }
    if (actions & Split_line) split_line(rel);
    action();
    request_redraw();
}

void Brush::timer_update() {
    if (actions & Timer) action();
}

void Brush::action(Vec2 const* scr_v)
{
    if (!left && !right)
        return;

    if (actions & Blend)
        blend();
    if (actions & Mix)
        mix();
    if (actions & Contrast) change_contrast();
    if (actions & Blur) change_blur();

    bool did_kin = false;
    if (actions & Push) {
        push();
        did_kin = true;
    }

    perturb = right;
    if (scr_v != nullptr && (actions & Rub)) {
        rub(*scr_v);
        did_kin = true;
    }

    if (actions & Smooth) {
        smooth();
        did_kin = true;
    }

    if (actions & Split_line) {
        split_line(scr_v == nullptr ? Vec2() : *scr_v);
        did_kin = true;
    }

    if (actions & Rule) {
        rule();
        request_redraw();
    } else if (did_kin) {
        treat_brush_region(view->brush_can_p(cursor), view->brush_can_r(radius));
        request_redraw();
    } else if (actions & (Blend | Mix | Contrast | Blur)) {
        treat_canvas();
    }
}

void Brush::motion(Vec2 v_scr)
{
    if (!left && !right)
        return;
    action(&v_scr);
}

void Brush::treat_canvas()
{
    com->color_to_line();
    if (com->delaunay_mode != 2) {
        com->delaunify(com->delaunay_mode == 1);
    }
    com->waste();
    com->color_to_line();
    request_redraw();
}

double Brush::falloff_gamma() const {
    return std::max(0.0, std::min(10.0, strength_gamma));
}

double Brush::falloff_weight(double u) const {
    if (u <= 0.0) return 1.0;
    if (u >= 1.0) return 0.0;
    double g = falloff_gamma();
    if (g <= 0.0) return 1.0;
    return std::pow(1.0 - u, g);
}

void Brush::wheel_rot(double delta) {
    radius *= pow(1.0005, delta);
    if (radius < 0.005) radius = 0.005;
    if (radius > 1.0) radius = 1.0;
    request_redraw();
}

void Brush::blend()
{
    if (g_blend_rgba.empty() || g_blend_w <= 0 || g_blend_h <= 0)
        return;

    auto r = Rect(g_blend_w, g_blend_h);
    double r_can = view->uni_can_s(radius);
    auto m_can = view->scr_can_p(cursor);

    std::vector<Node*> touched;
    for (auto n : com->ns) {
        if ((n->p() - m_can).l2() > r_can)
            continue;
        touched.push_back(n);
        for (auto e : *n) {
            auto t = e->t;
            if (t->invalid())
                continue;
            Vec2i p_scr = view->can_scr_p(e->n->p());
            if (!r.contains(p_scr))
                continue;

            double q = 0.01;
            n->contrast = n->contrast * (1.0 - q) + blend_dist_th * q;
            n->w_ = 1.0 - n->contrast;

            // WebGL readPixels has row 0 at bottom, matching (r.h - 1 - p_scr.y)
            int idx = ((r.h - 1 - (int)p_scr.y) * r.w + (int)p_scr.x) * 4;
            if (idx < 0 || idx + 3 >= (int)g_blend_rgba.size())
                continue;

            Col col(
                g_blend_rgba[idx + 0] / 255.0,
                g_blend_rgba[idx + 1] / 255.0,
                g_blend_rgba[idx + 2] / 255.0,
                g_blend_rgba[idx + 3] / 255.0
            );

            if (col.dist(e->c) >= blend_dist_th * 259.0) {
                double a = e->c.a;
                e->c = col;
                e->c.a = a;
            }
        }
    }
    // Splitting edges adds nodes. Process only the original brush footprint.
    for (auto n : touched) com->blend(*n, blend_q);
}

void Brush::mix()
{
    double s = std::max(-1.0, std::min(1.0, mix_intensity)); // 1 - q (negative extrapolates in active space)
    double c_mix = std::max(-1.0, std::min(1.0, mix_contour));

    double r_can = view->uni_can_s(radius);
    auto m_can = view->scr_can_p(cursor);

    if (s != 0.0) {
        struct StarSample { Edge* e; double c0, c1, c2, alpha; };
        std::vector<StarSample> star_edges;

        for (auto n : com->ns) {
            if ((n->p() - m_can).l2() > r_can)
                continue;

            star_edges.clear();
            double w_sum = 0.0;
            double s0 = 0.0, s1 = 0.0, s2 = 0.0, sa = 0.0;

            for (auto e : *n) {
                if (!e->t || e->t->invalid())
                    continue;

                double a_next = (double)e->t->area();
                if (a_next <= 0.0) continue;

                Edge* sp = e->sprv();
                double a_prev = (sp && sp->t && !sp->t->invalid()) ? (double)sp->t->area() : 0.0;
                if (a_prev < 0.0) a_prev = 0.0;

                double w_e = a_next + a_prev;
                if (w_e <= 0.0) continue;

                double c0, c1, c2;
                e->c.to_space(c0, c1, c2);
                star_edges.push_back({ e, c0, c1, c2, e->c.a });
                w_sum += w_e;
                if (Col::periodic()) {
                    double df0, df1, df2;
                    Col::space_diff(star_edges[0].c0, star_edges[0].c1, star_edges[0].c2, c0, c1, c2, df0, df1, df2);
                    s0 += df0 * w_e;
                    s1 += df1 * w_e;
                    s2 += df2 * w_e;
                } else {
                    s0 += c0 * w_e;
                    s1 += c1 * w_e;
                    s2 += c2 * w_e;
                }
                sa += e->c.a * w_e;
            }

            if (star_edges.empty() || w_sum <= 1e-12)
                continue;

            double inv_w = 1.0 / w_sum;
            double m0 = (Col::periodic() ? star_edges[0].c0 : 0.0) + s0 * inv_w;
            double m1 = (Col::periodic() ? star_edges[0].c1 : 0.0) + s1 * inv_w;
            double m2 = (Col::periodic() ? star_edges[0].c2 : 0.0) + s2 * inv_w;
            double ma = sa * inv_w;
            if (Col::periodic()) Col::space_wrap(m0, m1, m2);
            double q = 1.0 - s;

            for (auto const& st : star_edges) {
                if (Col::periodic()) {
                    double df0, df1, df2;
                    Col::space_diff(st.c0, st.c1, st.c2, m0, m1, m2, df0, df1, df2);
                    st.e->c = Col::from_space(
                        st.c0 + df0 * s,
                        st.c1 + df1 * s,
                        st.c2 + df2 * s,
                        st.alpha * q + ma * s
                    );
                } else {
                    st.e->c = Col::from_space(
                        st.c0 * q + m0 * s,
                        st.c1 * q + m1 * s,
                        st.c2 * q + m2 * s,
                        st.alpha * q + ma * s
                    );
                }
            }
        }
    }

    // Contour-tangential mixing in active color space: if e is a contour edge, blend/extrapolate e->c toward/away from e->nxt->c
    if (c_mix != 0.0) {
        std::vector<std::pair<Edge*, Col>> updates;
        for (auto n : com->ns) {
            if ((n->p() - m_can).l2() > r_can)
                continue;
            for (auto e : *n) {
                if (!e->t || e->t->invalid())
                    continue;
                if (!e->line())
                    continue;
                if (!e->nxt || e->nxt->n->type == Node::Padding)
                    continue;
                updates.emplace_back(e, Col::lerp_space(e->c, e->nxt->c, c_mix));
            }
        }
        for (auto& u : updates) {
            u.first->c = u.second;
        }
    }
}

void Brush::rub(Vec2 scr_v)
{
    Vec2 mp_can = view->brush_can_p(cursor);
    double r_can = view->brush_can_r(radius);
    if (r_can <= 1e-6) return;
    Vec2 base_v = view->brush_can_v(scr_v);
    if (base_v.dot() <= 1e-12) return;
    double pert_intensity = 0.15;

    std::vector<std::pair<Node*, Vec2i>> moves;
    for (auto n : com->ns) {
        if (n->invalid() || n->type_() != Node::Floating) continue;
        Vec2 d = brush_torus_delta(mp_can, n->p());
        double diff = d.length();
        double u = diff / r_can;
        if (u < 1.0) {
            Vec2 v = base_v * falloff_weight(u);
            if (perturb) {
                double ang = M_PI * rand_pn1() * pert_intensity;
                double len = 1.0 + rand_pn1() * 0.1;
                v = v.scalerotate(Vec2(cos(ang), sin(ang)) * len);
            }
            Vec2 d_new = d + v;
            double q = d_new.l2() / r_can;
            if (q > 1.0) {
                d_new = d_new / q;
            }
            Vec2i target = (n->p() + (d_new - d)).round();
            if (target != n->cp) {
                moves.emplace_back(n, target);
            }
        }
    }

    dispatch_brush_moves(moves);
}

void Brush::push()
{
    const double intensity = 0.1;
    Vec2 m = view->brush_can_p(cursor);
    double r = view->brush_can_r(radius);
    if (r <= 1e-6) return;

    std::vector<std::pair<Node*, Vec2i>> moves;
    for (auto n : com->ns) {
        if (n->invalid() || n->type == Node::Corner || n->type == Node::Padding) continue;
        Vec2 v = brush_torus_delta(m, n->p());
        double vl = v.l2();
        if (vl < r && vl > 1e-6) {
            double w = falloff_weight(vl / r);
            Vec2 dir = left
                ? (v.unit() * (r * intensity * w))
                : (v * (-intensity * w));
            Vec2i target = (n->p() + dir).round();
            if (target != n->cp) {
                moves.emplace_back(n, target);
            }
        }
    }

    dispatch_brush_moves(moves);
}

void Brush::rule()
{
    Vec2 m = view->brush_can_p(cursor);
    double r = view->brush_can_r(radius);
    if (r <= 1e-6) return;
    com->automata_in_radius(m, r, falloff_gamma());
}

void Brush::split_line(Vec2 scr_v)
{
    const double split_radius = radius;
    const double min_split_length = com->ev_quant * min_split_len_factor;
    const double radius_canvas = (view->uni_can_s(split_radius) + view->scr_can_v(scr_v).l2() * 2.1);

    Vec2 mp = view->scr_can_p(cursor);
    double r = radius_canvas;
    Node* new_n = nullptr;

    auto candidates = com->trigons;
    for (auto t : Eutris(&candidates)) {
        for (auto e : *t) {
            if (!e->line())
                continue;

            if (com->flip_delaunay(e)) {
                candidates.push_back(e->t);
                candidates.push_back(e->j->t);
            }

            Vec2 em = mp - e->n->p();
            double eml = em.length();
            Vec2 ev = e->v();
            double evl = ev.length();
            if (evl < 1e-6 || eml < 1e-6) continue;

            double b = fabs((ev ^ em) / evl);
            if (b < r) {
                double a2 = r * r - b * b;
                double d = (ev & em) / evl;
                double f = (eml < r) ? d + sqrt(a2) : d - sqrt(a2);

                double orto = 1.0 - fabs(d / eml);
                if (f > orto * min_split_length && evl - f > orto * min_split_length) {
                    double w = 1.0 - f / evl;
                    if (0 < w && w < 1) {
                        if ((new_n = com->split_edge(e, w)) != nullptr)
                            for (auto i : *new_n)
                                candidates.push_back(i->t);
                    }
                }
            }

            if (eml > r || (mp - e->nxt->n->p()).l2() > r || evl < min_split_length * 2)
                continue;
            if ((new_n = com->split_edge(e, 0.5)) != nullptr)
                for (auto i : *new_n)
                    candidates.push_back(i->t);
        }
    }
}

void Brush::split_radius()
{
    double r = view->uni_can_s(radius);
    int g = (int)((2 * M_PI * r) / (com->ev_quant * 10));
    if (g < 6) g = 6;
    if (g > 128) g = 128;

    Vec2 mp = view->scr_can_p(cursor);
    std::vector<Vec2> ps;
    ps.reserve(g);

    for (int i = 0; i < g; ++i) {
        ps.push_back((mp + Vec2(cos(((double)i * 2.0 * M_PI) / (double)g), sin((double)i * 2.0 * M_PI / (double)g)) * r).round());
    }

    Tri* t = nullptr;
    int start = 0;
    for (; start < g; ++start) {
        t = com->inside(ps[start]);
        if (t != nullptr) break;
    }
    if (t == nullptr) return;

    Node* n = com->split(*t, t->p2u(ps[start]));
    if (n == nullptr) return;

    for (int i = start; i < start + g && n != nullptr; ++i) {
        n = com->line_split_node(n, ps[i % g]);
    }

    for (auto tri : com->ts) {
        auto p = tri->centroid();
        int h = 0;
        for (size_t i = 0; i < ps.size(); ++i) {
            auto p0 = ps[i];
            auto p1 = ps[(i + 1) % ps.size()];
            auto ysgn = sgn(p1.y - p0.y);
            if (ysgn * (p.y - p0.y) >= 0 && ysgn * (p1.y - p.y) > 0) {
                h += sgn((p1 - p0) ^ (p - p0));
            }
        }
        if (h > 0) {
            tri->set_color(brush_color);
        }
    }
}

void Brush::change_contrast()
{
    const double can_radius = view->uni_can_s(radius);
    const double fid = 0.01;
    auto can_cur = view->scr_can_p(::cursor);

    for (auto t : com->ts) {
        for (auto e : *t) {
            if ((e->n->p() - can_cur).length() > can_radius)
                continue;
            if (left)  e->n->contrast = e->n->contrast <= 1.0 ? std::min(1.0, e->n->contrast + fid) : 1.0;
            if (right) e->n->contrast = e->n->contrast >= 0.0 ? std::max(0.0, e->n->contrast - fid) : 0.0;

            if (e->line()) {
                double al = 0.5;
                e->n->contrast = e->n->contrast * al + e->nxt->n->contrast * (1.0 - al);
            }
        }
    }
}

void Brush::change_blur()
{
    const double can_radius = view->uni_can_s(radius);
    const double fid = 0.01;
    auto p = view->scr_can_p(::cursor);

    for (auto t : com->ts) {
        for (auto e : *t) {
            if ((e->n->p() - p).length() > can_radius)
                continue;
            if (left)  e->n->w_ = e->n->w_ <= 1.0 ? std::min(1.0, e->n->w_ + fid) : 1.0;
            if (right) e->n->w_ = e->n->w_ >= 0.0 ? std::max(0.0, e->n->w_ - fid) : 0.0;

            if (e->line()) {
                double al = 0.5;
                e->n->w_ = e->n->w_ * al + e->nxt->n->w_ * (1.0 - al);
            }
        }
    }
    request_redraw();
}

void Brush::smooth() {
    double scale = std::max(0.0, std::min(1.0, smooth_scale));
    if (scale <= 0.0) return;

    double canvas_radius = view->brush_can_r(radius);
    if (canvas_radius <= 1e-6) return;
    Vec2 cur_can = view->brush_can_p(cursor);

    std::vector<std::pair<Node*, Vec2i>> moves;
    for (auto n : com->ns) {
        if (n->invalid() || n->type == Node::Corner || n->type == Node::Padding)
            continue;
        double dist = brush_torus_delta(cur_can, n->p()).length();
        if (dist >= canvas_radius)
            continue;

        Vec2 v;
        int count = 0;

        for (auto e : *n) {
            if (e->nxt->n->type == Node::Padding)
                continue;
            if (!e->line())
                continue;
            v += Vec2(com->edge_vec_i(e));
            ++count;
        }
        if (count <= 0)
            continue;

        v = (v / (double)count) * (scale * falloff_weight(dist / canvas_radius));
        Vec2i target = (Vec2(n->cp) + v).round();
        if (target != n->cp) {
            moves.emplace_back(n, target);
        }
    }

    dispatch_brush_moves(moves);
}

void Colorpicker::left_down(Vec2 p_scr) {
    o_color = brush_color;
    pick(p_scr);
}

void Colorpicker::right_down(Vec2) {
    if (left) {
        brush_color = o_color;
    }
}

void Colorpicker::motion(Vec2) {
    if (!left || right)
        return;
    pick(cursor);
}

void Colorpicker::pick(Vec2i) {
    brush_color = g_pick_color;
    request_redraw();
}

void Selecttool::wheel_rot(double) {}

void Selecttool::left_down(Vec2) {
    uint32_t id = g_pick_id;
    if (selectable.find(id) == selectable.end()) {
        selected = nullptr;
        return;
    }
    selected = const_cast<Class*>(selectable[id]);
    Class::Name class_name = selected->name();

    switch (class_name) {
    case Class::Class_trigon: {
        Tri& t = *(Tri*)selected;
        Node* n = com->split(t, g_pick_coord);
        selected = n;
        break;
    }
    case Class::Class_node:
    case Class::Class_void:
        break;
    default:
        return;
    }
    request_redraw();
}

void Selecttool::right_down(Vec2) {
    uint32_t id = g_pick_id;
    if (selectable.find(id) == selectable.end()) {
        selected = nullptr;
        return;
    }
    selected = const_cast<Class*>(selectable[id]);
    Class::Name class_name = selected->name();

    switch (class_name) {
    case Class::Class_trigon: {
        Tri& t = *(Tri*)selected;
        Node* n = com->split_edge(t, g_pick_coord);
        selected = n;
        break;
    }
    case Class::Class_node:
    case Class::Class_void:
        break;
    default:
        return;
    }
    request_redraw();
}

void Selecttool::motion(Vec2 rel) {
    if (!selected) {
        cameratool.motion(rel);
        return;
    }
    if (left) {
        Class::Name sname = selected->name();
        switch (sname) {
        case Class::Class_node: {
            Node& n = *(Node*)selected;
            Vec2 mv = view->scr_can_v(rel);
            com->move(n, (Vec2(n.cp) + mv).round());
            com->move_nodes();
            break;
        }
        case Class::Class_trigon:
        case Class::Class_void:
            cameratool.motion(rel);
            break;
        default:
            return;
        }
    } else if (right) {
        Class::Name sname = selected->name();
        switch (sname) {
        case Class::Class_node: {
            Node& n = *(Node*)selected;
            Vec2 mv = view->scr_can_v(rel);
            com->move(n, (Vec2(n.cp) + mv).round());
            com->clip(com->_canvas, n.cp);
            break;
        }
        case Class::Class_trigon:
        case Class::Class_void:
            cameratool.motion(rel);
            break;
        default:
            return;
        }
    }
    request_redraw();
}
