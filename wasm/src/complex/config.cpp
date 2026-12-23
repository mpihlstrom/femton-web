#include "complex.h"
#include "common/common.h"
#include "globals.h"
#include "util.h"

#include <iostream>
#include <string>

Complex::Move Complex::str_to_move(std::string str) {
    if (str == "Concur" || str == "concur") return Concur;
    if (str == "Pseudo" || str == "pseudo") return Pseudo;
    if (str == "Consec" || str == "consec") return Consec;
    return Consec;
}

Complex::Complex(bool configure) :
    Units(1024*256), // 262,144 half-canvas (524,288 units across -> ~512 subpixel units/px at 1024px)
    color_dist_th(3.0),
    ev_quant(0.0025 * Units),
    ar_quant(ev_quant*ev_quant * 1),
    purge_cos_thresh(-0.99995),
    merge_cos_thresh(0.996),
    merge_color_dist_th(3.0),
    automata_scale(0.90),
    diffuse_rate(0.35),
    norm_smooth(false),
    reverse_flow(false),
    units_per_pixel(0.0025 * Units * 5.0),
    ev_quant_scale(1.0),
    color_z_q(5.0),
    refract_q(10.0),
    line_normal(false),
    norm_split(false),
    refract_cos_thresh(0.90),
    min_edge_q(0.5),
    mix_q(30.0),
    mix_guard(1),
    min_edge_length_sq((0.5 * 0.0025 * Units) * (0.5 * 0.0025 * Units)),
    refract_split_area_min(0),
    automata_ngh(4),
    automata_ngh2(40),
    automata_bfs_exact_m(false),
    automata_v3_1(2.2),
    automata_v3_2(2.2),
    automata_v3_3(2.2),
    automata_v0_scale(1.0),
    automata_damp(0.6),
    automata_radial_push(0.0),
    automata_radial_field(0),
    automata_radial_mode(0),
    automata_radial_falloff(0.0),
    automata_drift_x(0.0),
    automata_drift_y(0.0),
    do_refracture(true),
    do_decimate(true),
    delaunay_mode(1),
    do_sederberg(false),
    do_color_mix(true),
    do_harmonic_color(true),
    mix_intensity(0.12),
    mix_contour(0.365),
    smooth_scale(0.12),
    line_blend_1(-0.10),
    line_blend_2(0.10),
    line_blend_3(0.10),
    nonline_blend_1(0.0),
    nonline_blend_2(0.0),
    nonline_blend_3(0.0),
    line_blend_split(2),
    line_blend_split_2(3),
    harmonic_contrast(-0.05),
    harmonic_contrast_len(0.0),
    harmonic_contrast_len_mode(0),
    harmonic_star_weld(0.20),
    harmonic_laplace(0.15),
    harmonic_laplace_inner(0.0),
    harmonic_laplace_mask(5),
    harmonic_laplace_weight(0),
    harmonic_weight_mode(0),
    harmonic_contrast_mode(0),
    sphere_walk{1.0, 0},
    tip_mode(TipFree),
    automata_line_pred(0),
    boids_mode(false),
    boids_m(7),
    boids_speed(4.0),
    boids_align(1.0),
    boids_cohesion(0.8),
    boids_separation(1.5),
    boids_sep_r(0.7),
    boids_nbr_mode(2),
    boids_tie_mode(0),
    boids_bfs(false),
    boids_bfs_weight(1.0),
    boids_bfs_vel(false),
    boids_vel_balance(0.0),
    boids_vel_bal_mode(0),
    boids_zero_mean(false),
    boids_vel_initialized(false),
    iteration_count(0),
    ns(&nodes),
    ts(&trigons),
    move_mode(Consec),
    cross_counter(0),
    curt(1),
    _canvas(Units, Units),
    torus_mode(false),
    period_x(0),
    period_y(0) {

    if(!configure)
        return;

    Node *a = new Node(Vec2i(-_canvas.x, -_canvas.y), Node::Corner, Col::random()),
         *b = new Node(Vec2i(_canvas.x,  -_canvas.y), Node::Corner, Col::random()),
         *c = new Node(Vec2i(-_canvas.x,  _canvas.y), Node::Corner, Col::random()),
         *d = new Node(Vec2i(_canvas.x,   _canvas.y), Node::Corner, Col::random()),
         *ab = new Node(Vec2i(0, -_canvas.y*3), Node::Padding, Col::random()),
         *bd = new Node(Vec2i(_canvas.x*3,  0), Node::Padding, Col::random()),
         *dc = new Node(Vec2i(0,  _canvas.y*3), Node::Padding, Col::random()),
         *ca = new Node(Vec2i(-_canvas.x*3, 0), Node::Padding, Col::random());

    Tri *t = new Tri(a, b, c, Tri::Regular, Col::random()),
        *u = new Tri(d, nullptr, c, &t->b, b, nullptr, Tri::Regular, Col::random()),
        *ab_t = new Tri(b, &t->a, a, nullptr, ab, nullptr, Tri::Padding),
        *bd_t = new Tri(d, &u->c, b, nullptr, bd, nullptr, Tri::Padding),
        *dc_t = new Tri(c, &u->a, d, nullptr, dc, nullptr, Tri::Padding),
        *ca_t = new Tri(a, &t->c, c, nullptr, ca, nullptr, Tri::Padding),
        *x = new Tri(ab, nullptr, bd, &bd_t->b, b, &ab_t->c, Tri::Padding),
        *y = new Tri(bd, nullptr, dc, &dc_t->b, d, &bd_t->c, Tri::Padding),
        *z = new Tri(dc, nullptr, ca, &ca_t->b, c, &dc_t->c, Tri::Padding),
        *w = new Tri(ca, nullptr, ab, &ab_t->b, a, &ca_t->c, Tri::Padding);

    a->setentry(&t->a); b->setentry(&u->c); c->setentry(&t->c); d->setentry(&u->a);
    ab->setentry(&x->a); bd->setentry(&y->a); dc->setentry(&z->a); ca->setentry(&w->a);

    t->a.c = Col(1,0,0);
    t->b.c = Col(0,1,0);
    t->c.c = Col(0,0,1);
    u->a.c = Col(1,1,0);
    u->b.c = Col(0,1,1);
    u->c.c = Col(1,0,1);

    ab_t->set_color(Col(0,0,0));
    bd_t->set_color(Col(0,0,0));
    dc_t->set_color(Col(0,0,0));
    ca_t->set_color(Col(0,0,0));
    x->set_color(Col(0,0,0));
    y->set_color(Col(0,0,0));
    z->set_color(Col(0,0,0));
    w->set_color(Col(0,0,0));

    t->b.w = 1;
    u->b.w = 1;
    a->w_ = b->w_ = c->w_ = d->w_ = 0;
    a->contrast = b->contrast = c->contrast = d->contrast = ab->contrast = bd->contrast = dc->contrast = ca->contrast = 1;

    c->contrast = 1;
    Col init_col = Col::random();
    u->set_color(init_col);
    t->set_color(init_col);

    nodes.push_back(a); nodes.push_back(b); nodes.push_back(c); nodes.push_back(d);
    nodes.push_back(ab); nodes.push_back(bd); nodes.push_back(dc); nodes.push_back(ca);
    trigons.push_back(t); trigons.push_back(u);
    trigons.push_back(ab_t); trigons.push_back(bd_t); trigons.push_back(dc_t); trigons.push_back(ca_t);
    trigons.push_back(x); trigons.push_back(y); trigons.push_back(z); trigons.push_back(w);

    delaunify();
    randomize();

}
