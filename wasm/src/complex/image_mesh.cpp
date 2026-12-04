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

} // namespace

Complex* build_khalimsky_pixel_mesh(const uint8_t* rgba, int W, int H) {
    if (!rgba || W < 1 || H < 1) return nullptr;

    Complex* c = new Complex(false);

    // Choose an even integer cell size so the larger dimension spans ~2 * Units (8192),
    // keeping coordinates in the same numeric range as default femton canvases.
    int max_dim = std::max(W, H);
    int64_t cell = (2LL * (int64_t)c->Units) / (int64_t)max_dim;
    cell = (cell / 2) * 2; // make even so half_w, half_h are exact integers
    if (cell < 8) cell = 8;

    int64_t half_w = ((int64_t)W * cell) / 2;
    int64_t half_h = ((int64_t)H * cell) / 2;
    c->_canvas = Vec2i(half_w, half_h);

    const int GW = W + 1;
    const int GH = H + 1;

    // 1. Create (W + 1) x (H + 1) corner nodes for the pixel grid
    std::vector<Node*> grid((size_t)GW * (size_t)GH, nullptr);
    for (int gy = 0; gy < GH; ++gy) {
        int64_t py = -half_h + (int64_t)gy * cell;
        for (int gx = 0; gx < GW; ++gx) {
            int64_t px = -half_w + (int64_t)gx * cell;
            bool on_x = (gx == 0 || gx == W);
            bool on_y = (gy == 0 || gy == H);
            Node::Type nt = Node::Floating;
            if (on_x && on_y) nt = Node::Corner;
            else if (on_x || on_y) nt = Node::Border;

            // Sample nearest pixel color as fallback node color
            int sx = std::min(gx, W - 1);
            int sy = H - 1 - std::min(gy, H - 1);
            size_t pix = ((size_t)sy * (size_t)W + (size_t)sx) * 4;
            Col ncol(
                rgba[pix + 0] / 255.0,
                rgba[pix + 1] / 255.0,
                rgba[pix + 2] / 255.0,
                1.0
            );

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

    // 2. Create 2 triangles per pixel quad with alternating Khalimsky diagonals.
    //    All 6 half-edges inside a pixel quad carry that pixel's color.
    std::vector<CellEdges> cells((size_t)W * (size_t)H);
    auto cell_at = [&](int px, int py) -> CellEdges& {
        return cells[(size_t)py * (size_t)W + (size_t)px];
    };

    for (int py = 0; py < H; ++py) {
        int img_y = H - 1 - py;
        for (int px = 0; px < W; ++px) {
            size_t pix = ((size_t)img_y * (size_t)W + (size_t)px) * 4;
            Col pcol(
                rgba[pix + 0] / 255.0,
                rgba[pix + 1] / 255.0,
                rgba[pix + 2] / 255.0,
                1.0
            );

            Node* bl = grid_node(px,     py);
            Node* br = grid_node(px + 1, py);
            Node* tl = grid_node(px,     py + 1);
            Node* tr = grid_node(px + 1, py + 1);

            CellEdges& ce = cell_at(px, py);
            Tri* t0 = nullptr;
            Tri* t1 = nullptr;

            if (((px + py) & 1) == 0) {
                // Diagonal bl -- tr
                t0 = new Tri(bl, br, tr, Tri::Regular, pcol);
                t1 = new Tri(bl, tr, tl, Tri::Regular, pcol);
                t0->c.link(&t1->a);
                ce.S = &t0->a; // bl -> br
                ce.E = &t0->b; // br -> tr
                ce.N = &t1->b; // tr -> tl
                ce.W = &t1->c; // tl -> bl
            } else {
                // Diagonal tl -- br
                t0 = new Tri(bl, br, tl, Tri::Regular, pcol);
                t1 = new Tri(br, tr, tl, Tri::Regular, pcol);
                t0->b.link(&t1->c);
                ce.S = &t0->a; // bl -> br
                ce.E = &t1->a; // br -> tr
                ce.N = &t1->b; // tr -> tl
                ce.W = &t0->c; // tl -> bl
            }

            c->trigons.push_back(t0);
            c->trigons.push_back(t1);
        }
    }

    // 3. Link interior edges between neighboring pixel quads
    for (int py = 0; py < H; ++py) {
        for (int px = 0; px < W; ++px) {
            CellEdges& ce = cell_at(px, py);
            if (px + 1 < W) {
                ce.E->link(cell_at(px + 1, py).W);
            }
            if (py + 1 < H) {
                ce.N->link(cell_at(px, py + 1).S);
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

    std::vector<Tri*> ptS(W), ptN(W), ptE(H), ptW(H);

    // South padding strip (px = 0..W-1)
    for (int px = 0; px < W; ++px) {
        Node* bl = grid_node(px, 0);
        Node* br = grid_node(px + 1, 0);
        Tri* pt = new Tri(br, bl, pS, Tri::Padding, Col::Black);
        pt->a.link(cell_at(px, 0).S);
        ptS[px] = pt;
        c->trigons.push_back(pt);
    }
    for (int px = 0; px + 1 < W; ++px) {
        ptS[px]->c.link(&ptS[px + 1]->b);
    }

    // East padding strip (py = 0..H-1)
    for (int py = 0; py < H; ++py) {
        Node* br = grid_node(W, py);
        Node* tr = grid_node(W, py + 1);
        Tri* pt = new Tri(tr, br, pE, Tri::Padding, Col::Black);
        pt->a.link(cell_at(W - 1, py).E);
        ptE[py] = pt;
        c->trigons.push_back(pt);
    }
    for (int py = 0; py + 1 < H; ++py) {
        ptE[py]->c.link(&ptE[py + 1]->b);
    }

    // North padding strip (px = 0..W-1)
    for (int px = 0; px < W; ++px) {
        Node* tl = grid_node(px, H);
        Node* tr = grid_node(px + 1, H);
        Tri* pt = new Tri(tl, tr, pN, Tri::Padding, Col::Black);
        pt->a.link(cell_at(px, H - 1).N);
        ptN[px] = pt;
        c->trigons.push_back(pt);
    }
    for (int px = 0; px + 1 < W; ++px) {
        ptN[px]->b.link(&ptN[px + 1]->c);
    }

    // West padding strip (py = 0..H-1)
    for (int py = 0; py < H; ++py) {
        Node* bl = grid_node(0, py);
        Node* tl = grid_node(0, py + 1);
        Tri* pt = new Tri(bl, tl, pW, Tri::Padding, Col::Black);
        pt->a.link(cell_at(0, py).W);
        ptW[py] = pt;
        c->trigons.push_back(pt);
    }
    for (int py = 0; py + 1 < H; ++py) {
        ptW[py]->b.link(&ptW[py + 1]->c);
    }

    // 4 corner padding triangles closing the ring
    Node* cSW = grid_node(0, 0);
    Node* cSE = grid_node(W, 0);
    Node* cNE = grid_node(W, H);
    Node* cNW = grid_node(0, H);

    Tri* ptSE = new Tri(pS, pE, cSE, Tri::Padding, Col::Black);
    ptSE->b.link(&ptE[0]->b);
    ptSE->c.link(&ptS[W - 1]->c);

    Tri* ptNE = new Tri(pE, pN, cNE, Tri::Padding, Col::Black);
    ptNE->b.link(&ptN[W - 1]->b);
    ptNE->c.link(&ptE[H - 1]->c);

    Tri* ptNW = new Tri(pN, pW, cNW, Tri::Padding, Col::Black);
    ptNW->b.link(&ptW[H - 1]->b);
    ptNW->c.link(&ptN[0]->c);

    Tri* ptSW = new Tri(pW, pS, cSW, Tri::Padding, Col::Black);
    ptSW->b.link(&ptS[0]->b);
    ptSW->c.link(&ptW[0]->c);

    c->trigons.push_back(ptSE);
    c->trigons.push_back(ptNE);
    c->trigons.push_back(ptNW);
    c->trigons.push_back(ptSW);

    // 5. Assign valid entry half-edges for all nodes
    // First assign any outgoing regular edge to interior nodes
    for (auto t : c->trigons) {
        if (t->type != Tri::Regular) continue;
        if (!t->a.n->entry()) t->a.n->setentry(&t->a);
        if (!t->b.n->entry()) t->b.n->setentry(&t->b);
        if (!t->c.n->entry()) t->c.n->setentry(&t->c);
    }
    // Ensure border/corner nodes have their entry pointing along the canvas boundary
    for (int px = 0; px < W; ++px) {
        grid_node(px, 0)->setentry(cell_at(px, 0).S);
        grid_node(px + 1, H)->setentry(cell_at(px, H - 1).N);
    }
    for (int py = 0; py < H; ++py) {
        grid_node(W, py)->setentry(cell_at(W - 1, py).E);
        grid_node(0, py + 1)->setentry(cell_at(0, py).W);
    }
    pS->setentry(&ptSE->a);
    pE->setentry(&ptNE->a);
    pN->setentry(&ptNW->a);
    pW->setentry(&ptSW->a);

    c->color_to_line();
    return c;
}

} // namespace image_mesh
