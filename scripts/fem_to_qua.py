#!/usr/bin/env python3
"""Convert a legacy 2015 femton .fem state file (v3, Y-down [0..W]x[0..H])
into a femton-web .qua v4 state file (centered Y-up [-W/2..W/2]x[-H/2..H/2],
CCW winding preserved, alpha forced opaque, half-edge colors initialized).

Usage:
    python scripts/fem_to_qua.py <input.fem> <output.qua>
"""

import struct
import sys
import os


def area2(ax: int, ay: int, bx: int, by: int, cx: int, cy: int) -> int:
    return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)


def convert_fem_to_qua(in_path: str, out_path: str) -> None:
    with open(in_path, "rb") as f:
        hdr = f.read(28)
        ver, nn, nt, cx, cy = struct.unpack("<IIIqq", hdr)
        node_bytes = f.read(26 * nn)
        tri_bytes = f.read(36 * nt)

    print(f"Loaded {in_path}: v{ver}, {nn} nodes, {nt} trigons, canvas=({cx}, {cy})")

    half_w = cx // 2
    half_h = cy // 2
    out_cx = (cx + 1) // 2
    out_cy = (cy + 1) // 2

    # Reflection (x, y) -> (x - half_w, (cy - y) - half_h) flips triangle winding,
    # so we swap (na, nb, nc) -> (na, nc, nb):
    #   new A (na->nc) replaces old C (nc->na)
    #   new B (nc->nb) replaces old B (nb->nc)
    #   new C (nb->na) replaces old A (na->nb)
    swap_edge_label = (0, 3, 2, 1)   # A(1)<->C(3), B(2)->B(2)
    remap_entry_label = (0, 1, 3, 2) # orig na: A->A; orig nb: B->C; orig nc: C->B

    # 1. Transform nodes
    nodes_out = []
    node_xy = [None] * nn
    node_col = [0] * nn

    unpack_node = struct.Struct("<qqBIBI").unpack_from
    for i in range(nn):
        x, y, ntype, eti, elbl, col = unpack_node(node_bytes, i * 26)
        nx = x - half_w
        ny = (cy - y) - half_h
        ocol = (col & 0x00FFFFFF) | 0xFF000000
        nelbl = remap_entry_label[elbl]
        node_xy[i] = (nx, ny)
        node_col[i] = ocol
        nodes_out.append((nx, ny, ntype, eti, nelbl, ocol))

    # 2. Transform trigons
    tris_out = []
    edge_cols_out = []
    unpack_tri = struct.Struct("<IIIIIIIBBBBI").unpack_from

    neg_reg = 0
    zero_reg = 0
    for i in range(nt):
        idx, na, nb, nc, aj, bj, cj, al, bl, cl, ttype, tcol = unpack_tri(tri_bytes, i * 36)
        # Reflected CCW vertex order: (na, nc, nb)
        rna, rnb, rnc = na, nc, nb
        raj, ral = cj, swap_edge_label[cl]
        rbj, rbl = bj, swap_edge_label[bl]
        rcj, rcl = aj, swap_edge_label[al]
        otcol = (tcol & 0x00FFFFFF) | 0xFF000000

        if ttype == 0:
            ar = area2(*node_xy[rna], *node_xy[rnb], *node_xy[rnc])
            if ar < 0:
                neg_reg += 1
            elif ar == 0:
                zero_reg += 1

        tris_out.append((idx, ttype, otcol, rna, rnb, rnc, raj, rbj, rcj, ral, rbl, rcl))
        edge_cols_out.append((node_col[rna], node_col[rnb], node_col[rnc]))

    # 3. Verify topology invariants
    bad_entry = 0
    for i, (_, _, _, eti, elbl, _) in enumerate(nodes_out):
        t = tris_out[eti]
        orig = t[3 + (elbl - 1)] if 1 <= elbl <= 3 else -1
        if orig != i:
            bad_entry += 1

    bad_twin = 0
    for i, t in enumerate(tris_out):
        verts = (t[3], t[4], t[5])
        adjs = ((t[6], t[9]), (t[7], t[10]), (t[8], t[11]))
        for k in range(3):
            ji, jl = adjs[k]
            if ji == 0xFFFFFFFF:
                continue
            jt = tris_out[ji]
            jverts = (jt[3], jt[4], jt[5])
            e_o, e_d = verts[k], verts[(k + 1) % 3]
            jk = jl - 1
            j_o, j_d = jverts[jk], jverts[(jk + 1) % 3]
            if e_o != j_d or e_d != j_o:
                bad_twin += 1

    print(f"Verification: neg_reg_area={neg_reg}, zero_reg_area={zero_reg}, bad_entry={bad_entry}, bad_twin={bad_twin}")
    if neg_reg or bad_entry or bad_twin:
        raise RuntimeError("Topology verification failed!")

    # 4. Write .qua v4 file
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    pack_node = struct.Struct("<qqqqdBIBIdddd").pack
    pack_tri = struct.Struct("<IBIIIIIIIBBBddd").pack
    pack_ec = struct.Struct("<III").pack

    with open(out_path, "wb") as f:
        f.write(struct.pack("<IIIqq", 4, nn, nt, out_cx, out_cy))
        for nx, ny, ntype, eti, nelbl, ocol in nodes_out:
            # x, y, px, py, z, type, entry_ti, entry_label, color, n.x, n.y, w, ctrst
            f.write(pack_node(nx, ny, nx, ny, 0.0, ntype, eti, nelbl, ocol, 0.0, 0.0, 0.0, 1.0))
        for idx, ttype, otcol, rna, rnb, rnc, raj, rbj, rcj, ral, rbl, rcl in tris_out:
            f.write(pack_tri(idx, ttype, otcol, rna, rnb, rnc, raj, rbj, rcj, ral, rbl, rcl, 0.0, 0.0, 0.0))
        for ac, bc, cc in edge_cols_out:
            f.write(pack_ec(ac, bc, cc))

    sz_mb = os.path.getsize(out_path) / (1024 * 1024)
    print(f"Wrote {out_path} ({sz_mb:.2f} MB) successfully.")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print("Usage: python scripts/fem_to_qua.py <input.fem> <output.qua>")
        sys.exit(1)
    convert_fem_to_qua(sys.argv[1], sys.argv[2])
