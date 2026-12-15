#include "flip.h"
#include "common/vector.h"
#include "complex/edge.h"
#include "complex/node.h"
#include "complex/trigon.h"
#include "complex/complex.h"

#include <algorithm>
#include <cmath>
#include <iostream>

#include "globals.h"

void Complex::move_nodes_consec()
{
    for(auto n : mv_nodes) {
        move_consec(*n, n->np);
    }
    mv_nodes.clear();
}

Core::Result Complex::move_consec(Node& n, Vec2i p) {
    if(n.invalid()) return Core::None;
    if(n.type == Node::Corner) return Core::None;

    if(n.type == Node::Border) {
        Vec2i nxtp(n.border()->nxt->n->cp);
        //I don't understand what I did here (line below). Todo: maybe remove.
        if(nxtp == n.cp) return Core::None;
        Vec2 b = nxtp - n.cp;
        //move p as projected onto the border
        p = n.cp + Vec2i((b*b.dot(Vec2(p - n.cp))/b.dot(b)));
    }

    if (!torus_mode) {
        clip(_canvas, p);
    }

    n.pp = n.cp;
    n.cp = p;

    //if(!do_rectify) return Core::None;

    auto ret = core.rectify(n);
    n.pp = n.cp;
    if (torus_mode && !n.invalid()) {
        wrap_node(n);
    }
    return ret;
}

Core::Result Core::rectify(Node& n) {
    ri = NoFlip;
    flip_cursor = flip_buf;
    pp.clear();

    if(prime(n)) {
        rectify_primed();
        if(ri != EqPos)
            ri = Flipped;
    }

    return ri;
}

int e_count(Node* n)
{
    int c = 0;
    auto i = n->entry();
    do
    {
        ++c;
        i = i->snxt();
    } while(i != n->entry());
    //for(Node::iterator i = n->begin(); i != n->begin(); ++i, ++c);
    return c;
}

//Removes a pair of trigons sharing the edge e. The node e->n will be preserved
//while e->nxt->n is made Dead. Affected node entries are adjusted accordingly.
void Core::inherit_collapse_color(Edge* e, Node* moving, Node* target) {
    Edge* j = e->j;
    if (!j || !moving || !target) return;
    Tri* et = e->t;
    Tri* jt = j->t;

    // 1. Check that the moving node's regular star is color-continuous (no contour through moving)
    double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.0;
    int cnt = 0;
    for (auto i = moving->begin(); i != moving->begin(); ++i) {
        Edge* ne = *i;
        if (!ne->t || ne->t->invalid()) continue;
        sr += ne->c.r; sg += ne->c.g; sb += ne->c.b; sa += ne->c.a;
        ++cnt;
    }
    if (cnt < 2) return;
    double inv = 1.0 / (double)cnt;
    Col avg(sr * inv, sg * inv, sb * inv, sa * inv);
    double th = com ? std::max(com->color_dist_th, com->merge_color_dist_th) : 3.0;
    for (auto i = moving->begin(); i != moving->begin(); ++i) {
        Edge* ne = *i;
        if (!ne->t || ne->t->invalid()) continue;
        if (ne->c.dist(avg) > th) return;
    }

    // 2. Determine target endpoint half-edge colors on the two sides of the collapsing edge e
    Edge* t_e1 = (e->n == target) ? e : e->nxt;
    Edge* t_e2 = (j->n == target) ? j : j->nxt;
    bool e_pad = epadding(e);
    bool j_pad = jpadding(e);
    if (e_pad && j_pad) return;

    Col target_col;
    if (e_pad) {
        target_col = t_e2->c;
    } else if (j_pad) {
        target_col = t_e1->c;
    } else {
        // Only inherit across a non-contour collapsing edge at target
        if (t_e1->c.dist(t_e2->c) > th) return;
        target_col = Col::lerp(t_e1->c, t_e2->c, 0.5);
    }

    for (auto i = moving->begin(); i != moving->begin(); ++i) {
        Edge* ne = *i;
        if (ne->t == et || ne->t == jt || !ne->t || ne->t->invalid()) continue;
        ne->c = target_col;
    }
}

void Core::remove(Edge* e) {
    Node* n = e->n;
    Node* s = e->nxt->n;
    Edge* j = e->j;
    int8_t esx = e->sx, esy = e->sy;

    inherit_collapse_color(e, n, s);

    // Update torus shifts on s's entire star (except retired j: s->n) before reassigning s -> n
    if (esx != 0 || esy != 0) {
        for (Node::iterator i = s->begin(); i != s->begin(); ++i) {
            Edge* se = *i;
            if (se == j) continue;
            se->sx = (int8_t)(se->sx + esx);
            se->sy = (int8_t)(se->sy + esy);
            if (se->j) {
                se->j->sx = (int8_t)(se->j->sx - esx);
                se->j->sy = (int8_t)(se->j->sy - esy);
            }
        }
    }

    //N.B. we iterate through the entire star.
    for(Node::iterator i = s->begin(); i != s->begin(); ++i) {
        (*i)->n = n;
    }

    //Set n->entry to m->entry, unless m->entry points to some edge which is deleted.
    //This maneuver ensures entry-edge == null-edge for m if n is a Border node.
    if(s->entry() == e->j || s->entry() == e->nxt) n->setentry(e->snxt());
    else n->setentry(s->entry());

    //Change entry nodes if they are pointing to trigons to be deleted.
    if(e->prv->n->entry() == e->prv) --*e->prv->n;
    if(j->prv->n->entry() == j->prv) ++*j->prv->n;

    e->nxt->j->link(e->prv->j);
    j->nxt->j->link(j->prv->j);

    e->t->retire();
    j->t->retire();
    if (!com || !com->torus_mode) n->type = s->type;
    n->color = s->color;
    s->status = Node::Dead;

    //myDebug() << "node removed.";
}

//Checks for node overlapping and amends if such is the case.
inline bool Core::eqpos_prv(Edge** pe) {
    Edge* e = *pe;
    Vec2i prv_p = com ? com->lifted_prv_cp(e) : e->prv->n->cp;
    if(e->n->cp != prv_p) return false;
    *pe = e->snxt()->snxt();
    remove(e->snxt());
    ri = EqPos;
    return true;
}

//Checks for node overlapping and amends if such is the case.
inline bool Core::eqpos_nxt(Edge** pe) {
    Edge* e = *pe;
    Vec2i nxt_p = com ? com->lifted_nxt_cp(e) : e->nxt->n->cp;
    if(e->n->cp != nxt_p) return false;
    *pe = e->snxt();
    remove(e);
    ri = EqPos;
    return true;
}

double Core::crossing_lambda(Edge const* e_DE, Node const* C, int8_t c_sx, int8_t c_sy, double tau) {
    Node const* D = e_DE->n;
    Node const* E = e_DE->nxt->n;
    Vec2 shE(com ? (double)e_DE->sx * com->period_x : 0.0, com ? (double)e_DE->sy * com->period_y : 0.0);
    Vec2 shC(com ? (double)c_sx * com->period_x : 0.0,     com ? (double)c_sy * com->period_y : 0.0);
    if (tau < 0.0) {
        Vec2 d0 = D->pp, d1 = D->cp;
        Vec2 e0 = Vec2(E->pp) + shE, e1 = Vec2(E->cp) + shE;
        Vec2 c0 = Vec2(C->pp) + shC, c1 = Vec2(C->cp) + shC;
        double a0 = (e0 - d0) ^ (c0 - d0);
        double a1 = (e1 - d1) ^ (c1 - d1);
        double denom = a0 - a1;
        if (std::fabs(denom) > 1e-12) {
            tau = a0 / denom;
            if (tau < 0.0) tau = 0.0;
            if (tau > 1.0) tau = 1.0;
        } else {
            tau = 1.0;
        }
    }
    Vec2 ptD = D->ppcp(tau);
    Vec2 ptE = E->ppcp(tau) + shE;
    Vec2 ptC = C->ppcp(tau) + shC;
    Vec2 de = ptE - ptD;
    double len2 = de & de;
    if (len2 < 1e-12) return 0.5;
    double lam = ((ptC - ptD) & de) / len2;
    if (lam < 0.0) lam = 0.0;
    if (lam > 1.0) lam = 1.0;
    return lam;
}

/*
    d                d
   /#\              /|\
  /###\            j#|#\
 /#####\          /##|##\
a---e-->c  --->  a###|###c
 `i   .´         |`i#|#e´|
q  `b´  r        q--`b´--r
    ^                ^
    |                |
    |                |

Flipping a trigon pair, method 1 (Principle of Visual Retention on half-edge colors).
Preserved triangle DEF = e->t = (D=a, E=c, F=d); crossing vertex C = j->prv->n = b.
Resulting triangles: e->t = (C, E, F) and j->t = (F, D, C). */
void Core::iflip(Edge* i) { //in-flip ("new flip")
    Edge *e = i->snxt(), *j = e->j;

    double acw = e->w, caw = e->j->w, daw = e->prv->w, bcw = j->prv->w;
    int8_t s_ef_x = e->nxt->sx, s_ef_y = e->nxt->sy;
    int8_t s_fd_x = e->prv->sx, s_fd_y = e->prv->sy;
    int8_t s_dc_x = j->nxt->sx, s_dc_y = j->nxt->sy;
    int8_t s_ce_x = j->prv->sx, s_ce_y = j->prv->sy;

    // Principle of Visual Retention: sample Color_C on edge DE of preserved triangle e->t
    Node const* nodeC = j->prv->n;
    Col col_D = e->c;
    Col col_E = e->nxt->c;
    Col col_F = e->prv->c;
    double lam = crossing_lambda(e, nodeC, s_dc_x, s_dc_y, -1.0);
    Col col_C = Col::lerp(col_D, col_E, lam);

    e->j->t->type = e->t->type;
    j->t->color = e->t->color;

    if(e->n->entry() == e) --*e->n;
    e->n = j->prv->n;
    if(j->n->entry() == j) --*j->n;
    j->n = e->prv->n;
    e->link(j->prv->j);
    j->link(e->prv->j);
    e->prv->link(j->prv);

    // Update exact torus shifts: e->t = (C, E, F), j->t = (F, D, C)
    int8_t s_cf_x = (int8_t)(s_ce_x + s_ef_x);
    int8_t s_cf_y = (int8_t)(s_ce_y + s_ef_y);
    e->sx = s_ce_x;                  e->sy = s_ce_y;
    e->nxt->sx = s_ef_x;             e->nxt->sy = s_ef_y;
    e->prv->sx = (int8_t)(-s_cf_x);  e->prv->sy = (int8_t)(-s_cf_y);
    j->sx = s_fd_x;                  j->sy = s_fd_y;
    j->nxt->sx = s_dc_x;             j->nxt->sy = s_dc_y;
    j->prv->sx = s_cf_x;             j->prv->sy = s_cf_y;

    // Assign half-edge colors: e->t = (C, E, F), j->t = (F, D, C)
    e->c = col_C;
    e->nxt->c = col_E;
    e->prv->c = col_F;

    j->c = col_F;
    j->nxt->c = col_D;
    j->prv->c = col_C;

    *i |= acw;
    *e |= bcw;
    *i->j |= caw;
    *e->j |= caw;
    j->w = daw;
    i->nxt->w = e->prv->w = 0;

    //myDebug() << "iflip";
}


/*
    |                |
    |                |
    V                V
q  .d.  r        q--.d.--r
 .´   `.         |.´#|#j.|
a---e-->c  --->  a###|###c
|\#####/|        |\##|##/|
| \###/ |        | e#|#/ |
|  \#/  |        |  \|/  |
t---b---s        t---b---s

Flipping a trigon pair, method 2 (Principle of Visual Retention on half-edge colors).
Preserved triangle DEF = j->t = (D=c, E=a, F=b); crossing vertex C = e->prv->n = d.
Resulting triangles: e->t = (E, F, C) and j->t = (D, C, F). */
void Core::oflip(Edge* e, double tau) { //out-flip ("old flip")
    Edge* j = e->j;

    double acw = e->w, caw = j->w, abw = j->nxt->w, cdw = e->nxt->w;
    int8_t s_bc_x = e->nxt->sx, s_bc_y = e->nxt->sy;
    int8_t s_ca_x = e->prv->sx, s_ca_y = e->prv->sy;
    int8_t s_af_x = j->nxt->sx, s_af_y = j->nxt->sy;
    int8_t s_fb_x = j->prv->sx, s_fb_y = j->prv->sy;

    // Principle of Visual Retention: sample Color_C on edge DE of preserved triangle j->t
    Node const* nodeC = e->prv->n;
    Col col_D = j->c;
    Col col_E = j->nxt->c;
    Col col_F = j->prv->c;
    double lam = crossing_lambda(j, nodeC, s_bc_x, s_bc_y, tau);
    Col col_C = Col::lerp(col_D, col_E, lam);

    e->t->type = j->t->type;
    e->t->color = j->t->color;

    if(j->n->entry() == e->nxt) ++*j->n;
    e->nxt->n = j->prv->n;
    if(e->n->entry() == j->nxt) ++*e->n;
    j->nxt->n = e->prv->n;
    e->link(j->nxt->j);
    j->link(e->nxt->j);
    e->nxt->link(j->nxt);

    // Update exact torus shifts: e->t = (A, F, C), j->t = (B, C, F)
    int8_t s_cf_x = (int8_t)(s_ca_x + s_af_x);
    int8_t s_cf_y = (int8_t)(s_ca_y + s_af_y);
    e->sx = s_af_x;                  e->sy = s_af_y;
    e->nxt->sx = (int8_t)(-s_cf_x);  e->nxt->sy = (int8_t)(-s_cf_y);
    e->prv->sx = s_ca_x;             e->prv->sy = s_ca_y;
    j->sx = s_bc_x;                  j->sy = s_bc_y;
    j->nxt->sx = s_cf_x;             j->nxt->sy = s_cf_y;
    j->prv->sx = s_fb_x;             j->prv->sy = s_fb_y;

    // Assign half-edge colors: e->t = (E, F, C), j->t = (D, C, F)
    e->c = col_E;
    e->nxt->c = col_F;
    e->prv->c = col_C;

    j->c = col_D;
    j->nxt->c = col_C;
    j->prv->c = col_F;

    *e->prv->j |= acw;
    *j->j |= acw;
    *j |= cdw;
    *e->prv |= caw;
    e->w = abw;
    e->nxt->w = j->nxt->w = 0;

    //myDebug() << "oflip";
}

// Convex-quad diagonal swap for Delaunay flips (preserves corner half-edge colors).
void Core::dflip(Edge* e, bool keep_larger, double tau) {
    Edge* j = e->j;

    double acw = e->w, caw = j->w, abw = j->nxt->w, cdw = e->nxt->w;
    int8_t s_ab_x = e->sx,      s_ab_y = e->sy;
    int8_t s_bc_x = e->nxt->sx, s_bc_y = e->nxt->sy;
    int8_t s_ca_x = e->prv->sx, s_ca_y = e->prv->sy;
    int8_t s_af_x = j->nxt->sx, s_af_y = j->nxt->sy;
    int8_t s_fb_x = j->prv->sx, s_fb_y = j->prv->sy;

    Col col_A1 = e->c,      col_B1 = e->nxt->c, col_C = e->prv->c;
    Col col_B2 = j->c,      col_A2 = j->nxt->c, col_F = j->prv->c;

    Col col_A, col_B;
    if (keep_larger) {
        double px = com ? (double)com->period_x : 0.0;
        double py = com ? (double)com->period_y : 0.0;
        Vec2 pA = e->n->ppcp(tau);
        Vec2 pB = e->nxt->n->ppcp(tau) + Vec2(s_ab_x * px, s_ab_y * py);
        Vec2 pC = e->prv->n->ppcp(tau) - Vec2(s_ca_x * px, s_ca_y * py);
        Vec2 pF = j->prv->n->ppcp(tau) + Vec2(s_af_x * px, s_af_y * py);
        double a1 = std::fabs((pB - pA) ^ (pC - pA));
        double a2 = std::fabs((pA - pB) ^ (pF - pB));
        col_A = (a1 >= a2) ? col_A1 : col_A2;
        col_B = (a1 >= a2) ? col_B1 : col_B2;
    } else {
        col_A = Col::lerp(col_A1, col_A2, 0.5);
        col_B = Col::lerp(col_B1, col_B2, 0.5);
    }

    e->t->type = j->t->type;
    e->t->color = j->t->color;

    if(j->n->entry() == e->nxt) ++*j->n;
    e->nxt->n = j->prv->n;
    if(e->n->entry() == j->nxt) ++*e->n;
    j->nxt->n = e->prv->n;
    e->link(j->nxt->j);
    j->link(e->nxt->j);
    e->nxt->link(j->nxt);

    // Update exact torus shifts: e->t = (A, F, C), j->t = (B, C, F)
    int8_t s_cf_x = (int8_t)(s_ca_x + s_af_x);
    int8_t s_cf_y = (int8_t)(s_ca_y + s_af_y);
    e->sx = s_af_x;                  e->sy = s_af_y;
    e->nxt->sx = (int8_t)(-s_cf_x);  e->nxt->sy = (int8_t)(-s_cf_y);
    e->prv->sx = s_ca_x;             e->prv->sy = s_ca_y;
    j->sx = s_bc_x;                  j->sy = s_bc_y;
    j->nxt->sx = s_cf_x;             j->nxt->sy = s_cf_y;
    j->prv->sx = s_fb_x;             j->prv->sy = s_fb_y;

    // After swap: e->t = (A, F, C), j->t = (B, C, F)
    e->c = col_A;
    e->nxt->c = col_F;
    e->prv->c = col_C;

    j->c = col_B;
    j->nxt->c = col_C;
    j->prv->c = col_F;

    *e->prv->j |= acw;
    *j->j |= acw;
    *j |= cdw;
    *e->prv |= caw;
    e->w = abw;
    e->nxt->w = j->nxt->w = 0;
}

inline void Core::pushflip(Flip* f) {
    fh.push_back(f);
    push_heap(fh.begin(), fh.end(), &Flip::comp);
}

inline Flip* Core::popflip() {
    Flip* f = fh.front();
    pop_heap(fh.begin(), fh.end(), &Flip::comp);
    fh.pop_back();
    return f;
}

inline void Core::pushflip(Flip* f, int i, int g) {
    f->i = i;
    f->g = g;
    pushflip(f);
}

//To be treated as "= new Flip(e)"
inline Flip* Core::newflip(Edge* e) {
    ++flip_cursor;
    if(flip_cursor - flip_buf >= MAX_FLIPS) throw "bad max flips";
    flip_cursor->e = e;
    return flip_cursor;
}

inline bool Core::antimid() {
    for(unsigned int i = 0; i < pp.size(); ++i) {
        if(Flip::cross(pp[i]) == Flip::AntiMid) return true;
    }
    return false;
}

//Scans the edges of the node star in one revolution populating the flip heap
//with flip cases and identifying the AntiMid edge which is used as a starting point
//for the flip case index count.
bool Core::prime(Node& n) {
    Edge* h = n.entry();
    unsigned int s = 0;
    int i = 0;
    bool anti = false;

    if(!eqpos_prv(&h)) eqpos_nxt(&h);

    Flip* f = newflip(h);
    do {
        if(f->ndc()) { //flip-case?
            if(eqpos_prv(&f->e)) continue;

            //If this is the first non-positive trigon then /now/ we search the
            //positives for the Antimid case. This is an optimization shortcut
            //so that the Antimid calculations are not done unnecessarily when
            //there are no flip-cases.
            if(fh.empty()) anti = antimid();

            //If the AntiMid case hasn't been found yet, these Flip-indices will
            //be set later on anyway.
            if(anti) {
                f->i = i;
                i++;
            }

            //This assignment should not be necessary, but at the moment of writing
            //it is not the time to test this hypothesis.
            f->g = 0;

            fh.push_back(f);
            f = newflip(f->e);
        }
        else {
            if(fh.empty()) pp.push_back(f->e);
            else if(!anti && Flip::cross(f->e) == Flip::AntiMid) {
                s = (unsigned int)fh.size();
                anti = true;
            }
        }

        f->e = f->e->snxt();
    } while(f->e != h);

    if(fh.empty()) return false;

    //Retroactively setting the priority index on all entries that were added
    //before the Antimid edge was identified.
    for(unsigned int j = 0; j < s; ++j, ++i) {
        fh[j]->i = i;
    }

    make_heap(fh.begin(), fh.end(), &Flip::comp);

    return true;
}

void Core::rectify_primed() {
    Node const* n = fh.front()->e->n;
    int g = 0;

    while(!fh.empty()) {

        Flip* f = popflip();

        //A flip-case may become irrelevant and ostracized from the star by some other flip.
        if(f->e->n != n) continue;

        switch(f->c) {
        case Flip::Right:
            oflip(f->e);
            if(f->ndc()) pushflip(f);
            break;

        case Flip::Left:
            iflip(f->e);
            if(f->ndc()) pushflip(f);
            break;

        case Flip::Mid:
            {
                if((!com || !com->torus_mode) && jpadding(f->e->nxt)) f->e->n->type = Node::Border;

                oflip(f->e->nxt);
                //A Mid-flip results in an addition to the star that we need to
                //check for vertex overlap.
                if(eqpos_prv(&f->e)) break;

                ++g;
                Flip* h = newflip(f->e->snxt());
                if(h->ndc()) pushflip(h, f->i, g);
                if(f->ndc()) pushflip(f, f->i, g);
                break;
            }
        default: break; //Does not happen.
        }
    }
}

//Biggest first.
bool Flip::comp(Flip* f, Flip* s) {
    // Exact 128-bit quotient comparison to prevent overflow at 334 units/pixel scale.
    __int128 qd = (__int128)f->n * (__int128)s->d - (__int128)s->n * (__int128)f->d;
    if(qd != 0) return qd < 0;

    //This is the second time I've derived these tests of degenerate cases.
    //I believe they are needed [*]. Evidently a bad heap structure can cause
    //problems; otherwise I see no reason why these tests could not be skipped.
    if((f->d == 0 && f->n == 0) && !(s->d == 0 && s->n == 0)) return true;
    else if((s->d == 0 && s->n == 0) && !(f->d == 0 && f->n == 0)) return false;
    //

    if(f->c != s->c) return f->c > s->c;
    if(f->i == s->i) return f->g > s->g;
    if(f->c == Left) return f->i < s->i;
    return f->i > s->i;
}

/*
[*] A degenerate case occurs when the node has traveled through a vertex
such that the following Right-flip case A first causes another
Right-flip case B to become ostracized and then remains a Right-flip case such
that the flip results in a hull edge precisely parallel with the travel line.
Let C be the Mid-flip case following the vertex crossing. Between B and C we get by the
n/d-test that B < C; between A and B we get by i-test (since the n/d-test fails)
that A < B; and between A and C we get by c-test (n/d-test fails again) that C < A.
Thus we end up with a scenario where A < B < C < A, that is, an invalid heap.

--- Old version. I think I was wrong here. --
A degenerate predicate case occurs when the node has traveled through a vertex
such that the Right-flip following on the inclined edge A first causes another
Right-flip edge B to become ostracized and then triggers another Right-flip on A
such that its hull edge is precisely parallel with the travel line. Let C be
the Mid-flip edge following the vertex crossing. If by cross time B < C,
we end up with a scenario where A < B < C < A.
*/

Flip::Cross Flip::cross(Edge* e) {
    Vec2i h1 = com ? com->lifted_nxt_cp(e) : e->nxt->n->cp;
    Vec2i h2 = com ? com->lifted_prv_cp(e) : e->prv->n->cp;
    Vec2i h1p0(e->n->pp - h1);
    Vec2i h1p1(e->n->cp - h1);
    Vec2i h2p0(e->n->pp - h2);
    Vec2i h2p1(e->n->cp - h2);

    //return (Cross)(((h1p1^h1p0) >= 0) || ((h2p0^h2p1) >  0) << 1);
    if((h1p1^h1p0) >= 0) return ((h2p0^h2p1) > 0)? Mid : Right;
    else return ((h2p0^h2p1) > 0)? Left : AntiMid;
}

bool Flip::ndc() {
    Vec2i h1 = com ? com->lifted_nxt_cp(e) : e->nxt->n->cp;
    Vec2i h2 = com ? com->lifted_prv_cp(e) : e->prv->n->cp;
    Vec2i h1h2(h2 - h1);
    Vec2i h1p1(e->n->cp - h1);
    n = h1h2^h1p1;

    if(n > 0) { //Positive area, we are done.
        e->t->_area = n; //Saving this calculation, though it is further irrelevant for this algorithm.
        return false;
    }

    Vec2i p0p1(e->n->cp - e->n->pp);
    d = h1h2^p0p1;

    if(d == 0 && n == 0) {
        //This is the special case when the node has traveled through a hull vertex resulting in a hull edge becoming parallel with the travel line after a flip.
        //This can occur after a mid-flip and after a right-flip. Both occurrences happen to be covered by the below test.
        c = (h1p1.dot() < h1h2.dot())? Mid : Right;
    } else {
        //Standard case. We could use cross() but we will shortcut a determinant calculation here (AntiMid can never occur).
        Vec2i h1p0(e->n->pp - h1);
        if((h1p1^h1p0) >= 0) {
            Vec2i h2p1(e->n->cp - h2);
            Vec2i h2p0(e->n->pp - h2);
            c = ((h2p0^h2p1) > 0)? Mid : Right;
        }
        else c = Left;
    }

    return true;
}
