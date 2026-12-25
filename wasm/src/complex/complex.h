#pragma once
#include "node.h"
#include "trigon.h"
#include "flip.h"
#include <vector>
#include <list>
#include <iostream>
#include <unordered_map>

#define epadding(e) (e->t->type == Tri::Padding)
#define jpadding(e) (epadding(e->j))
#define ejpadding(e) (epadding((e)) || epadding((e)->j))
// Directed half-edge color discontinuity at start node A = e->n across the edge:
// Edge AB (e: A->B) is adjacent to DE (j: D->E) with A == E and B == D.
// Compares e->c with e->sprv()->c == j->nxt->c in CIELAB (CIE76 Delta E).
inline double half_edge_color_dist(Edge const* e) {
    if (!e || !e->j || epadding(e) || jpadding(e)) return 0.0;
    return e->c.dist(e->j->nxt->c);
}

// Symmetric full-edge color discontinuity: max(d_ae, d_bd) where
// d_ae = half_edge_color_dist(e) and d_bd = half_edge_color_dist(e->j).
inline double edge_color_dist(Edge const* e) {
    if (!e || !e->j || epadding(e) || jpadding(e)) return 0.0;
    double d_ae = half_edge_color_dist(e);
    double d_bd = half_edge_color_dist(e->j);
    return d_ae > d_bd ? d_ae : d_bd;
}
#define contour(e) (edge_color_dist(e) > ContourColorDist)

template<typename S> struct Euiterator {
    typedef std::list<S*> Eumetries;
    Euiterator(Eumetries* s, typename Eumetries::iterator const& a) : s(s), i(a) {} //potentially empty list
    bool operator!=(Euiterator const& a) const { return a.i != i; }
    bool operator==(Euiterator const& a) const { return a.i == i; }
    S* operator*() { while((static_cast<Eumetry*>(*i))->invalid()) ++i; return *i; } //first obj could be invalid
    Euiterator const& operator++() { do { ++i; } while(i != s->end() && (static_cast<Eumetry*>(*i))->invalid()); return *this; }
    Eumetries* s;
    typename Eumetries::iterator i;
};

template<typename S> struct Eulist {
    typedef std::list<S*> Eumetries;
    Eulist(Eumetries* s) : s(s) {}
    Euiterator<S> begin() { return Euiterator<S>(s, s->begin()); }
    Euiterator<S> end() { return Euiterator<S>(s, s->end()); }
    Eumetries* s;
};

typedef Eulist<Node> Eunodes;
typedef Eulist<Tri> Eutris;

struct AutomataProfile;

struct Complex {
    enum Move {
        Concur = 0,
        Pseudo = 1,
        Consec = 2
    };

    enum TipMode {
        TipFree = 0,
        TipPin = 1,
        TipGrow = 2,
        TipRetract = 3
    };

    const int Units;
    double color_dist_th;
    double ev_quant;
    double ar_quant;
    const double purge_cos_thresh;
    double merge_cos_thresh;
    double merge_color_dist_th;
    double automata_scale;
    double diffuse_rate;
    bool norm_smooth;
    bool reverse_flow;

    // Resolution & automata parameters (all lengths expressed in ev_quant multiples `q`)
    double units_per_pixel;
    double ev_quant_scale;
    double color_z_q; // color height scale in ev_quant units q for 3-channel normals (collapse, planar Delaunay, Sederberg, line normal)
    double refract_q;
    bool line_normal; // combine edge_normal_crease(e) into e->line()
    bool norm_split;  // split normal-creased support edges at Mix len with sector area-mean color
    double refract_cos_thresh;
    double min_edge_q;
    double mix_q;
    int mix_guard; // bitmask: 1 = length split (mix_q), 2 = merge_color_dist_th clamp (0=none, 3=both)
    double min_edge_length_sq;
    int64_t refract_split_area_min;
    int automata_ngh;
    int automata_ngh2;
    bool automata_bfs_exact_m; // if true: expand BFS without depth cap until M=ngh2 neighbors (matching Boids)
    double automata_v3_1;
    double automata_v3_2;
    double automata_v3_3;
    double automata_v0_scale;
    double automata_damp;
    double automata_radial_push;
    int automata_radial_field;    // 0 = 2D point (center), 1 = 1D wave (Y, cos), 2 = 1D ring (Y, sin)
    int automata_radial_mode;     // 0 = exponential (e^-kr), 1 = gravity (1/(1+(kr)^2))
    double automata_radial_falloff; // k >= 0 (0 = pure cosine dome; r0 = 1/k in gravity mode)
    double automata_drift_x;      // constant horizontal torus drift per step in ev_quant units q
    double automata_drift_y;      // constant vertical torus drift per step in ev_quant units q
    bool do_refracture;
    bool do_decimate;
    bool fast_automata = false;
    int delaunay_mode; // 0 = unconstrained, 1 = constrained (coplanar), 2 = none
    bool do_sederberg;
    bool do_color_mix;
    bool do_harmonic_color;
    double mix_intensity;
    double mix_contour;
    double smooth_scale;
    double line_blend_1;
    double line_blend_2;
    double line_blend_3;
    double nonline_blend_1;
    double nonline_blend_2;
    double nonline_blend_3;
    int line_blend_split;
    int line_blend_split_2;
    double harmonic_contrast;     // [-1, 1] negative = contrast push across e->line() (Contour ΔE)
    double harmonic_contrast_len; // [0, 2]  sector interior-edge length scaling for Contour contrast (0 = off)
    int harmonic_contrast_len_mode; // 0 = Linear (per sector), 1 = Linear (sym), 2 = Power (per sector), 3 = Power (sym)
    double harmonic_star_weld;// [0, 1]  angle/area-weighted convex smoothing across !e->line() star wedges
    double harmonic_laplace;       // [0, 1]  1-ring Laplace diffusion (along contour & free nodes)
    double harmonic_laplace_inner; // [0, 1]  inner -> contour Laplace diffusion along !e->line() support edges
    int harmonic_laplace_mask;     // bitmask: 1=along contour, 4=free nodes, 8=contrast sectors (default 5)
    int harmonic_laplace_weight; // 0 = Mean Value (Floater), 1 = Cotangent (2D), 2 = Beltrami 5D, 3 = Area
    int harmonic_weight_mode; // 0 = Angle, 1 = Area
    int harmonic_contrast_mode; // 0 = Sector (uniform), 1 = cos(Δφ) (90° cutoff), 2 = cos(Δφ/2) (180° cutoff)
    SphereWalk sphere_walk;
    TipMode tip_mode;
    int automata_line_pred; // 0 = directed line(), 1 = quasi_line, 2 = full_line
    bool boids_mode;
    int boids_m;
    double boids_speed;
    double boids_align;
    double boids_cohesion;
    double boids_separation;
    double boids_sep_r;
    int boids_nbr_mode; // 0 = all mesh edges, 1 = directed e->line(), 2 = directed !e->line()
    int boids_tie_mode; // 0 = FOV along n->v, 1 = consensus with mean candidate direction, 2 = shortest Euclidean distance
    bool boids_bfs;
    double boids_bfs_weight; // [0, 10] scaling factor for BFS kinetic contribution in Boids mode
    bool boids_bfs_vel;      // slowly blend n->v toward the node's BFS displacement (keeps direction field alive)
    double boids_vel_balance; // [0, 1] subtract beta * mean(n->v) from boids' n->v (damps global polarization)
    int boids_vel_bal_mode;   // 0 = Active (m > 0 in Neighbors graph), 1 = Moving (|v| > 0)
    bool boids_zero_mean;
    bool boids_vel_initialized;
    int iteration_count;

    friend struct State;
    Complex(bool configure = false);
    //Complex(string filename);
	~Complex();

    Eunodes ns;
    Eutris ts;

	void load_config();
    static Move str_to_move(std::string str);

    Node* split_label_edge(Edge* e, double q, Edge*& e1, Edge*& e2);
    Node* split(Tri& t, Vec3 u);
    Node* split(Tri& t, Vec2 coord);
    Node* split_edge(Tri& t, Vec2 coord);
    Node* split_edge(Edge const* e, double q, int64_t ma = 0);

    Node* line_split_node(Node* n, Vec2 p1);

    void move_nodes();

    double area() { return 2*_canvas.x * 2*_canvas.y; }

    void move_nodes_concur();
    bool move(Node &n, Vec2i np);
    void set_node_type();
    bool cross_case(Tri* t, Tri::Cross* c = nullptr);
    void flip(Edge* e, double tau = -1.0);
    bool merge(Edge* e);
    Node* remove(Cross* c);
    static bool remove_self_folded_tri(Edge* e);
    static bool remove_double_linked_tri(Edge* e);
    Cross* pop_cross();
    void push_cross(Cross* c);
    void detach(Cross* c);

    Core::Result move_consec(Node& n, Vec2i p);
    void move_nodes_consec();

    struct AutomataScope {
        bool active = false;
        Vec2 center;
        double radius = 0.0;
        double radius_sq = 0.0;
        double falloff_gamma = 0.0; // <= 0: flat 1.0; > 0: (1 - d/R)^falloff_gamma
        bool contains(Complex const& c, Node const* n) const;
        double weight(Complex const& c, Node const* n) const;
    };
    AutomataScope automata_scope;

    void refract(int iter = 1);
    void refract_to_saturation();
    bool automata(double* phase_ms = nullptr);
    bool automata_in_radius(Vec2 center, double radius, double falloff_gamma = 0.0);

    // Half-edge Edge::c chaos flow + process() pipeline (Tri::color only in edger_flat / Brush::rule)
    bool half_edge_line(Edge const* e) const; // d_ae > color_dist_th
    bool half_line(Edge const* e) const;      // d_ae > th XOR d_bd > th
    bool quasi_line(Edge const* e) const;     // d_ae > th OR  d_bd > th
    bool full_line(Edge const* e) const;      // d_ae > th AND d_bd > th
    bool contour_edge(Edge const* e) const;   // alias for quasi_line(e)
    bool quad_is_planar(Edge const* e) const;
    bool edge_normal_crease(Edge const* e) const;
    bool merge_edge(Edge* e);
    void process();
    void process(Node& n);
    void blend(Node& n, double blend_q);
    void mix_global();
    void refracture(Node& n);
    void split_normal_creases();
    void minlengthmerge(Node& n);
    void decimate(Node& n, bool check_contours = false);
    bool redelaunay_tri(Edge* e, int depth = 0);
    void delaunay_tri(Node& n);
    double ddt_flip(Edge* e, bool naive = false);
    int lawson_simple(bool naive = false);
    int lawson(bool naive = false, double slack = 0.001, int max_passes = 32);
    void randomize_entries();

    void create_contours();
    void create_edge_contours();
    inline bool is_contour_edge(Edge const* e, bool require_symmetric = false) const {
        if (!e || !e->j || !e->t || !e->j->t || e->t->type == Tri::Padding || e->j->t->type == Tri::Padding) return false;
        if (automata_line_pred == 2) return e->full_line();
        if (automata_line_pred == 1 || require_symmetric) return e->quasi_line();
        return e->line();
    }
    void recompute_resolution();
    void automata_contour_bfs(AutomataProfile& profile);
    void init_boids_velocities();
    void automata_boids(AutomataProfile& profile);
    void apply_line_color_rule();
    void apply_harmonic_star_color_rule(bool reuse_contours = false, bool fast = false);
    void apply_radial_push();
    void apply_torus_drift();

    void waste();
    Tri* inside(Vec2i const& p) const;
    Vec2 canvas() const { return _canvas; }

	void delaunay(Node& n);
    void delaunify_bounded(bool constrained);
    void delaunify(bool constrained = true);
    void delaunify_in_scope(bool constrained = true);
	void unconstr_delaunify();
    void color_to_line(bool dirty_only = false);

    void purge();
    bool can_merge_star(Node* n, bool check_contours = false) const;
    void purge_nonlines();
    void purge_small_trigons();
    void purge_stars();
    void purge_straight_lines();
    void purge_spikes();

    void randomize();

    static bool clip(Vec2i& c, Vec2i& p);
    static void clipd(Vec2i c, Vec2& p);

	bool constrained(Edge* e);
	bool redelaunay(Edge* e);
    bool flip_delaunay(Edge* e, bool constrained = true);
    //bool flip_worse(Edge* e);

    bool do_rectify;

    Trigons trigons;
    Nodes nodes;

    Nodes mv_nodes;

    Move move_mode;

    Col cola, colb, colc;

private:
	bool jt_inside_circumcircle(Edge* e);
public:
    Core core;

    std::vector<Tri::Cross*> mv_tris;
    int cross_counter;
    double curt;
    Vec2i _canvas;
    bool torus_mode;
    int64_t period_x;
    int64_t period_y;

    inline Vec2i edge_vec_i(Edge const* e) const {
        Vec2i d = e->nxt->n->cp - e->n->cp;
        if (e->sx) d.x += (int64_t)e->sx * period_x;
        if (e->sy) d.y += (int64_t)e->sy * period_y;
        return d;
    }
    inline Vec2i edge_vec_pp_i(Edge const* e) const {
        Vec2i d = e->nxt->n->pp - e->n->pp;
        if (e->sx) d.x += (int64_t)e->sx * period_x;
        if (e->sy) d.y += (int64_t)e->sy * period_y;
        return d;
    }
    inline Vec2i lifted_nxt_cp(Edge const* e) const {
        Vec2i p = e->nxt->n->cp;
        if (e->sx) p.x += (int64_t)e->sx * period_x;
        if (e->sy) p.y += (int64_t)e->sy * period_y;
        return p;
    }
    inline Vec2i lifted_prv_cp(Edge const* e) const {
        Vec2i p = e->prv->n->cp;
        if (e->prv->sx) p.x -= (int64_t)e->prv->sx * period_x;
        if (e->prv->sy) p.y -= (int64_t)e->prv->sy * period_y;
        return p;
    }
    void wrap_node(Node& n);
    bool can_collapse_torus(Edge const* e) const;
    bool can_flip_torus(Edge const* e) const;
    bool stitch_to_torus();
    static Complex* create_octave_torus(double octaves, int cols, uint32_t seed = 0, double color_std = -1.0);
    static Complex* create_khalimsky_torus(int target_count, uint32_t seed = 0, double color_std = -1.0);
    static Complex* create_bw_quad_torus();
    static Complex* create_bw_hourglass_torus();
    static Complex* create_black_grid_torus(int grid_n);
    void populate_boids_random(int target_count, uint32_t seed, double color_std = -1.0);

    std::vector<Concomp*> ccs;
    std::vector<Contour*> cntrs;

    int count;
    int last_delaunay_flips = 0;
    int last_collinear_flips = 0;
    int total_delaunay_flips = 0;
    int total_collinear_flips = 0;
};

