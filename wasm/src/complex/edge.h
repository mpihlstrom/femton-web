#pragma once
#include <cmath>
#include <list>
#include "common/vector.h"
#include "common/color.h"
#include <vector>

struct Tri;
struct Node;
struct Contour;

// A mesh uses either translations or powers of two about the origin.
// In either group composition is addition and reversing an edge negates it.
struct Period {
    Vec2i offset;
    int level;
    Period(Vec2i offset = {}, int level = 0) : offset(offset), level(level) {}
    Period operator+(Period b) const { return {offset + b.offset, level + b.level}; }
    Period operator-(Period b) const { return {offset - b.offset, level - b.level}; }
    Period operator*(int k) const { return {offset * k, level * k}; }
    bool is_zero() const { return !level && offset.is_zero(); }
    Vec2 apply(Vec2 p) const {
        return level ? p * std::ldexp(1.0, level) : p + Vec2(offset);
    }
    Vec2i apply(Vec2i p) const {
        return level ? Vec2i(apply(Vec2(p)).round()) : p + offset;
    }
};

struct Edge {
	Edge();
	Edge(Edge const& e);
    Edge(Node* en, Edge* ej, Edge* nxt, Edge* prv, Tri* t);

	Edge* snxt() const { return prv->j; }
    Edge* sprv() const { return j->nxt; }
    Period shift;
    bool firstHalf() const;
    Vec2i endPoint() const;
    Vec2i thirdPoint() const;
    Vec2i oppositePoint() const;
    Vec2i delta() const;
    void setShift(Period translation);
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

    mutable double o1;
    mutable double o2;
    mutable double cost;

    Contour *cntr;
    int cntr_index;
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
