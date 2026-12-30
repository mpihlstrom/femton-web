#pragma once
#include <list>
#include "common/vector.h"
#include "common/color.h"
#include <vector>

struct Tri;
struct Node;
struct Contour;

struct Edge {
	Edge();
	Edge(Edge const& e);
    Edge(Node* en, Edge* ej, Edge* nxt, Edge* prv, Tri* t);

	Edge* snxt() const { return prv->j; }
    Edge* sprv() const { return j->nxt; }
    bool first_half() const;
    Vec2 v() const;
    inline bool line() const { return w > 0.0; }                             // Directed half-edge line: w > 0
    inline bool half_line() const { bool a = w > 0.0, b = j && j->w > 0.0; return a != b; }
    inline bool quasi_line() const { return w > 0.0 || (j && j->w > 0.0); }  // Full-edge quasi-line: line() OR j->line()
    inline bool full_line() const { return w > 0.0 && j && j->w > 0.0; }     // Full-edge full-line:  line() AND j->line()

	void link(Edge* e);
    void operator^=(double w);
    void operator|=(double w);
    Edge* relcntr(int i);

	Node* n;
	Edge* j; //adjacent (side-to-side) edge.
	Edge* nxt,* prv;
	Tri* t;

    //Vec3 p2u(Vec2 const& p) const;

    double ang() const;
    double cos() const;
    double sin() const;

    mutable double w; //weight

    mutable Col c;

#ifndef __EMSCRIPTEN__
    // Video Studio fits an independent velocity at each face corner.
    // Lives only for a frame pair. Keep the browser's mesh layout unchanged.
    Vec2 motion{0, 0};
#endif

    // Contours and harmonic mixing use raw active-space coordinates.
    // Lawson overwrites o, invalidating the Oklab cache.
    mutable double o[3];
    double oklab_rgb[3] = {}; // Exact premultiplied input that produced o.

    Contour *cntr;
    int cntr_index;
    int8_t sx = 0; // Torus lattice shift from e->n to e->nxt->n in X (-1, 0, +1)
    int8_t sy = 0; // Torus lattice shift from e->n to e->nxt->n in Y (-1, 0, +1)
    bool contour_space_valid = false;
    bool oklab_valid = false;
    bool delaunay_dirty = false; // Only used within one delaunify() call.
    mutable int scratch_stamp = 0;
    mutable int scratch_idx = -1;
};


struct Edge_iterator {
    inline Edge_iterator() : first(true), e(0) {}
    inline Edge_iterator(Edge_iterator const& i) : first(i.first), e(i.e) {}
    inline Edge_iterator(Edge* e) : first(true), e(e) {}
    inline bool operator!=(Edge_iterator const& i) const { return e != i.e || first == i.first; }
    inline bool operator==(Edge_iterator const& i) const { return e == i.e && first != i.first; }
    inline Edge* operator*() const { return e; }
protected:
    bool first;
    Edge* e;
};

struct Node_iterator : Edge_iterator {
    inline Node_iterator() {}
    inline Node_iterator(Edge_iterator const& i) : Edge_iterator(i) {}
    inline Node_iterator(Edge* e) : Edge_iterator(e) {}
    inline Node_iterator const& operator++() { e = e->prv->j; first = false; return *this; }
    inline Node_iterator const& operator--() { e = e->j->nxt; first = false; return *this; }
};

struct Trigon_iterator : Edge_iterator {
    inline Trigon_iterator() {}
    inline Trigon_iterator(Edge_iterator const& i) : Edge_iterator(i) {}
    inline Trigon_iterator(Edge* e) : Edge_iterator(e) {}
    inline Trigon_iterator const& operator++() { e = e->nxt; first = false; return *this; }
    inline Trigon_iterator const& operator--() { e = e->prv; first = false; return *this; }
};
