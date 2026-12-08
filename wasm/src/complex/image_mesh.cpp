#include "image_mesh.h"
#include "common/common.h"
#include "globals.h"

#include <algorithm>
#include <vector>

namespace image_mesh {

namespace {

struct CellEdges {
    Edge* S = nullptr; // bl -> br
    Edge* E = nullptr; // br -> tr
    Edge* N = nullptr; // tr -> tl
    Edge* W = nullptr; // tl -> bl
};

inline Col sample_rgba(const uint8_t* rgba, int W, int H, int px, int py_bottom_up) {
    int sx = std::max(0, std::min(W - 1, px));
    int sy_b = std::max(0, std::min(H - 1, py_bottom_up));
    int img_y = H - 1 - sy_b;
    size_t idx = ((size_t)img_y * (size_t)W + (size_t)sx) * 4;
    return Col(
        rgba[idx + 0] / 255.0,
        rgba[idx + 1] / 255.0,
        rgba[idx + 2] / 255.0,
        1.0
    );
}

} // namespace

// Vertex-centered Khalimsky triangulation matching 2018 Complex::reconstruct (image.cpp):
//   - A W x H pixel image produces (W + 1) x (H + 1) cells and (W + 2) x (H + 2) nodes.
//   - Interior nodes (1..W, 1..H) sit directly at pixel centers with Node::color = pixel(gx-1, gy-1).
//   - Perimeter nodes clamp to the nearest edge pixel (Border / Corner).
//   - Each cell's 2 triangles carry Tri::color = pixel(min(cx, W-1), min(cy, H-1)) under the hood,
//     and each half-edge e->c is initialized to its origin node's color e->n->color under the hood.
Complex* build_khalimsky_pixel_mesh(const uint8_t* rgba, int W, int H) {
    if (!rgba || W < 1 || H < 1) return nullptr;

    Complex* c = new Complex(false);

    // Exact 2015-07-16 HEAD complex.conf units:
    //   "Units per pixel": 333, "Min edge length": 1, "Min refraction area": 50
    const int64_t cell = 333;
    c->units_per_pixel = (double)cell;
    c->min_edge_length_sq = 1.0; // HEAD complex.conf: "Min edge length" : 1
    c->refract_split_area_min = 50;

    const int CW = W + 1;
    const int CH = H + 1;
    const int GW = CW + 1; // W + 2
    const int GH = CH + 1; // H + 2

    int64_t span_w = (int64_t)CW * cell;
    int64_t span_h = (int64_t)CH * cell;
    int64_t min_x = -(span_w / 2);
    int64_t min_y = -(span_h / 2);
    int64_t half_w = (span_w + 1) / 2;
    int64_t half_h = (span_h + 1) / 2;
    c->_canvas = Vec2i(half_w, half_h);

    // 1. Create (W + 2) x (H + 2) nodes in exact 2015 image.cpp traversal order:
    //    column-major (gx: 0..CW), top-to-bottom (j: 0..CH => gy: CH..0 in Y-up).
    //    Because Consec sweeps c->nodes sequentially, matching this order reproduces 2015's
    //    exact directional sweep behavior.
    std::vector<Node*> grid((size_t)GW * (size_t)GH, nullptr);
    for (int gx = 0; gx < GW; ++gx) {
        int64_t px = min_x + (int64_t)gx * cell;
        for (int gy_top = 0; gy_top < GH; ++gy_top) {
            int gy = CH - gy_top;
            int64_t py = min_y + (int64_t)gy * cell;
            bool on_x = (gx == 0 || gx == CW);
            bool on_y = (gy == 0 || gy == CH);
            Node::Type nt = Node::Floating;
            if (on_x && on_y) nt = Node::Corner;
            else if (on_x || on_y) nt = Node::Border;

            Col ncol = sample_rgba(rgba, W, H, gx - 1, gy - 1);

            Node* n = new Node(Vec2i(px, py), nt, ncol);
            n->w_ = 0.0;
            n->contrast = 1.0;
            grid[(size_t)gy * (size_t)GW + (size_t)gx] = n;
            c->nodes.push_back(n);
        }
    }

    auto grid_node = [&](int gx, int gy) -> Node* {
        return grid[(size_t)gy * (size_t)GW + (size_t)gx];
    };

    // 2. Create 2 triangles per cell with alternating Khalimsky diagonals.
    //    Tri::color follows HEAD 2015-07-16 image.cpp:58-63:
    //      - Interior cells (cx < W, cy >= 1) take pixel(cx, cy - 1) [2015 pixel(i, j) where j=0 is top].
    //      - Rightmost (cx == CW - 1) and bottommost (cy == 0) cell strips get Color::random()
    //        (invisible in Node::color rendering, but active in Tri::color chaos flow!).
    //    Edge::c follows corner Node::color under the hood.
    std::vector<CellEdges> cells((size_t)CW * (size_t)CH);
    auto cell_at = [&](int cx, int cy) -> CellEdges& {
        return cells[(size_t)cy * (size_t)CW + (size_t)cx];
    };

    uint32_t col_rng = 0x20150719u;
    auto rand_col = [&]() -> Col {
        auto next_u = [&]() -> double {
            col_rng ^= col_rng << 13;
            col_rng ^= col_rng >> 17;
            col_rng ^= col_rng << 5;
            return (double)(col_rng % 1000u) / 1000.0;
        };
        return Col(next_u(), next_u(), next_u(), 1.0);
    };

    for (int cy = 0; cy < CH; ++cy) {
        for (int cx = 0; cx < CW; ++cx) {
            Col tcol = (cx == CW - 1 || cy == 0)
                ? rand_col()
                : sample_rgba(rgba, W, H, cx, cy - 1);

            Node* bl = grid_node(cx,     cy);
            Node* br = grid_node(cx + 1, cy);
            Node* tl = grid_node(cx,     cy + 1);
            Node* tr = grid_node(cx + 1, cy + 1);

            CellEdges& ce = cell_at(cx, cy);
            Tri* t0 = nullptr;
            Tri* t1 = nullptr;

            if (((cx + cy) & 1) == 0) {
                // Diagonal bl -- tr
                t0 = new Tri(bl, br, tr, Tri::Regular, tcol);
                t1 = new Tri(bl, tr, tl, Tri::Regular, tcol);
                t0->c.link(&t1->a);
                ce.S = &t0->a; // bl -> br
                ce.E = &t0->b; // br -> tr
                ce.N = &t1->b; // tr -> tl
                ce.W = &t1->c; // tl -> bl
            } else {
                // Diagonal tl -- br
                t0 = new Tri(bl, br, tl, Tri::Regular, tcol);
                t1 = new Tri(br, tr, tl, Tri::Regular, tcol);
                t0->b.link(&t1->c);
                ce.S = &t0->a; // bl -> br
                ce.E = &t1->a; // br -> tr
                ce.N = &t1->b; // tr -> tl
                ce.W = &t0->c; // tl -> bl
            }

            // Maintain Edge::c under the hood matching corner node colors
            t0->a.c = t0->a.n->color;
            t0->b.c = t0->b.n->color;
            t0->c.c = t0->c.n->color;
            t1->a.c = t1->a.n->color;
            t1->b.c = t1->b.n->color;
            t1->c.c = t1->c.n->color;

            c->trigons.push_back(t0);
            c->trigons.push_back(t1);
        }
    }

    // 3. Link interior edges between neighboring cells
    for (int cy = 0; cy < CH; ++cy) {
        for (int cx = 0; cx < CW; ++cx) {
            CellEdges& ce = cell_at(cx, cy);
            if (cx + 1 < CW) {
                ce.E->link(cell_at(cx + 1, cy).W);
            }
            if (cy + 1 < CH) {
                ce.N->link(cell_at(cx, cy + 1).S);
            }
        }
    }

    // 4. Create outer Padding ring (4 padding nodes + border strips + 4 corner tris)
    int64_t pad_dist = std::max(half_w, half_h) * 3;
    Node* pS = new Node(Vec2i(0, -pad_dist), Node::Padding, Col::Black);
    Node* pE = new Node(Vec2i(pad_dist, 0),  Node::Padding, Col::Black);
    Node* pN = new Node(Vec2i(0, pad_dist),  Node::Padding, Col::Black);
    Node* pW = new Node(Vec2i(-pad_dist, 0), Node::Padding, Col::Black);
    pS->contrast = pE->contrast = pN->contrast = pW->contrast = 1.0;
    c->nodes.push_back(pS);
    c->nodes.push_back(pE);
    c->nodes.push_back(pN);
    c->nodes.push_back(pW);

    std::vector<Tri*> ptS(CW), ptN(CW), ptE(CH), ptW(CH);

    // South padding strip
    for (int cx = 0; cx < CW; ++cx) {
        Node* bl = grid_node(cx, 0);
        Node* br = grid_node(cx + 1, 0);
        Tri* pt = new Tri(br, bl, pS, Tri::Padding, Col::Black);
        pt->a.link(cell_at(cx, 0).S);
        ptS[cx] = pt;
        c->trigons.push_back(pt);
    }
    for (int cx = 0; cx + 1 < CW; ++cx) {
        ptS[cx]->c.link(&ptS[cx + 1]->b);
    }

    // East padding strip
    for (int cy = 0; cy < CH; ++cy) {
        Node* br = grid_node(CW, cy);
        Node* tr = grid_node(CW, cy + 1);
        Tri* pt = new Tri(tr, br, pE, Tri::Padding, Col::Black);
        pt->a.link(cell_at(CW - 1, cy).E);
        ptE[cy] = pt;
        c->trigons.push_back(pt);
    }
    for (int cy = 0; cy + 1 < CH; ++cy) {
        ptE[cy]->c.link(&ptE[cy + 1]->b);
    }

    // North padding strip
    for (int cx = 0; cx < CW; ++cx) {
        Node* tl = grid_node(cx, CH);
        Node* tr = grid_node(cx + 1, CH);
        Tri* pt = new Tri(tl, tr, pN, Tri::Padding, Col::Black);
        pt->a.link(cell_at(cx, CH - 1).N);
        ptN[cx] = pt;
        c->trigons.push_back(pt);
    }
    for (int cx = 0; cx + 1 < CW; ++cx) {
        ptN[cx]->b.link(&ptN[cx + 1]->c);
    }

    // West padding strip
    for (int cy = 0; cy < CH; ++cy) {
        Node* bl = grid_node(0, cy);
        Node* tl = grid_node(0, cy + 1);
        Tri* pt = new Tri(bl, tl, pW, Tri::Padding, Col::Black);
        pt->a.link(cell_at(0, cy).W);
        ptW[cy] = pt;
        c->trigons.push_back(pt);
    }
    for (int cy = 0; cy + 1 < CH; ++cy) {
        ptW[cy]->b.link(&ptW[cy + 1]->c);
    }

    // 4 corner padding triangles closing the ring
    Node* cSW = grid_node(0, 0);
    Node* cSE = grid_node(CW, 0);
    Node* cNE = grid_node(CW, CH);
    Node* cNW = grid_node(0, CH);

    Tri* ptSE = new Tri(pS, pE, cSE, Tri::Padding, Col::Black);
    ptSE->b.link(&ptE[0]->b);
    ptSE->c.link(&ptS[CW - 1]->c);

    Tri* ptNE = new Tri(pE, pN, cNE, Tri::Padding, Col::Black);
    ptNE->b.link(&ptN[CW - 1]->b);
    ptNE->c.link(&ptE[CH - 1]->c);

    Tri* ptNW = new Tri(pN, pW, cNW, Tri::Padding, Col::Black);
    ptNW->b.link(&ptW[CH - 1]->b);
    ptNW->c.link(&ptN[0]->c);

    Tri* ptSW = new Tri(pW, pS, cSW, Tri::Padding, Col::Black);
    ptSW->b.link(&ptS[0]->b);
    ptSW->c.link(&ptW[0]->c);

    c->trigons.push_back(ptSE);
    c->trigons.push_back(ptNE);
    c->trigons.push_back(ptNW);
    c->trigons.push_back(ptSW);

    // 5. Assign valid entry half-edges for all nodes
    for (auto t : c->trigons) {
        if (t->type != Tri::Regular) continue;
        if (!t->a.n->entry()) t->a.n->setentry(&t->a);
        if (!t->b.n->entry()) t->b.n->setentry(&t->b);
        if (!t->c.n->entry()) t->c.n->setentry(&t->c);
    }
    // Ensure border/corner nodes have their entry pointing along the canvas boundary
    for (int cx = 0; cx < CW; ++cx) {
        grid_node(cx, 0)->setentry(cell_at(cx, 0).S);
        grid_node(cx + 1, CH)->setentry(cell_at(cx, CH - 1).N);
    }
    for (int cy = 0; cy < CH; ++cy) {
        grid_node(CW, cy)->setentry(cell_at(CW - 1, cy).E);
        grid_node(0, cy + 1)->setentry(cell_at(0, cy).W);
    }
    pS->setentry(&ptSE->a);
    pE->setentry(&ptNE->a);
    pN->setentry(&ptNW->a);
    pW->setentry(&ptSW->a);

    // Match 2018 input.cpp: randomize entry half-edges to eliminate directional star bias
    c->randomize_entries();
    c->color_to_line();
    return c;
}

} // namespace image_mesh
