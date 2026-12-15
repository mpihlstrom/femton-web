#include "edge.h"
#include "node.h"
#include "trigon.h"
#include "complex.h"
#include "globals.h"

Edge::Edge() : n(nullptr), j(nullptr), nxt(nullptr), prv(nullptr), t(nullptr), w(0), sx(0), sy(0) {}
Edge::Edge(Edge const& e) : n(e.n), j(e.j), nxt(e.nxt), prv(e.prv), t(nullptr), w(0), sx(e.sx), sy(e.sy) {}

Edge::Edge(Node* en, Edge* ej, Edge* nxt, Edge* prv, Tri* t)
    : n(en), j(ej), nxt(nxt), prv(prv), t(t), w(0), sx(0), sy(0) {
	if(j) j->j = this; //This is always true and the operation must always be done.
    c = Col(1,1,1,1);
}

void Edge::link(Edge*e) {
	j = e;
	if(j) j->j = this;
}

// Choose a canonical half-edge by triangle creation order (not heap address)
// so in-place Lawson / Sederberg sweeps are 100% deterministic across reloads.
bool Edge::first_half() const {
    return j && t && j->t && t->id < j->t->id;
}

Vec2 Edge::v() const {
    Vec2i d = nxt->n->cp - n->cp;
    if (com && (sx || sy)) {
        d.x += (int64_t)sx * com->period_x;
        d.y += (int64_t)sy * com->period_y;
    }
    return Vec2(d);
}

double Edge::ang() const {
    Vec2 a(nxt->n->p_()-n->p_()),
             b(prv->n->p_()-n->p_());
    return asin(a.unit()^b.unit()) / (2*M_PI);
}

double Edge::cos() const {
    Vec2 a(nxt->n->p_()-n->p_()),
             b(prv->n->p_()-n->p_());
    return a.unit().dot(b.unit());
}

double Edge::sin() const {
    Vec2 a(nxt->n->p_()-n->p_()),
         b(prv->n->p_()-n->p_());
    return a.unit()^b.unit();
}

/*Vec3 Edge::p2u(Vec2 const& q) const {
    double ar_pbc = (prv->n->p_() - nxt->n->p_()) ^(q - nxt->n->p_()),
           ar_apc = (n->p_() - prv->n->p_())^(q - prv->n->p_()),
           ar_abp = (nxt->n->p_() - n->p_())^(q - n->p_()),
           ar_abc = (nxt->n->p_() - n->p_())^(prv->n->p_() - n->p_());
    return Vec3(ar_pbc,ar_apc,ar_abp)/ar_abc;
}*/

void Edge::operator^=(double bw) {
    if(this->w < 1 && this->w < bw) this->w = bw;
    else if(this->w > 0 && bw > 0) this->w = 0;
}

void Edge::operator|=(double bw) {
    if(this->w > 0 || bw > 0) this->w = 1;
    //else if(this->w > 0 && bw > 0) this->w = 0;
}






