#include "edge.h"
#include "node.h"
#include "trigon.h"

Edge::Edge() : n(nullptr), j(nullptr), nxt(nullptr), prv(nullptr), t(nullptr), w(0) {}
Edge::Edge(Edge const& e) : n(e.n), j(e.j), nxt(e.nxt), prv(e.prv), t(nullptr), w(0), shift(e.shift) {}

Edge::Edge(Node* en, Edge* ej, Edge* nxt, Edge* prv, Tri* t)
    : n(en), j(ej), nxt(nxt), prv(prv), t(t), w(0) {
	if(j) j->j = this; //This is always true and the operation must always be done.
    c = Col(1,1,1,1);
}

void Edge::link(Edge*e) {
	j = e;
	if(j) j->j = this;
}

// Choose a side by creation order. Heap addresses vary after reloading a mesh
// and would change which flips run first in an in-place Lawson pass.
bool Edge::firstHalf() const { return j && t->id < j->t->id; }

Vec2i Edge::endPoint() const { return shift.apply(nxt->n->cp); }
Vec2i Edge::thirdPoint() const { return (prv->shift * -1).apply(prv->n->cp); }
Vec2i Edge::oppositePoint() const { return j->nxt->shift.apply(j->prv->n->cp); }
Vec2i Edge::delta() const { return endPoint() - n->cp; }
void Edge::setShift(Period translation) {
    shift = translation;
    if (j) j->shift = translation * -1;
}

Vec2 Edge::v() const {
    return Vec2(delta());
}

double Edge::ang() const {
    Vec2 a(delta()),
             b(thirdPoint()-n->cp);
    return asin(a.unit()^b.unit()) / (2*M_PI);
}

double Edge::cos() const {
    Vec2 a(delta()),
             b(thirdPoint()-n->cp);
    return a.unit().dot(b.unit());
}

double Edge::sin() const {
    Vec2 a(delta()),
         b(thirdPoint()-n->cp);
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






