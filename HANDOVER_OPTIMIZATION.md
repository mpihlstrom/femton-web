# Handover: Performance Optimization & Headless Frame Rendering (`edge-automata`)

This document provides context for picking up **profiling, C++ optimization, and headless video/frame rendering** on the `edge-automata` branch of `femton-web` without prior conversation history.

---

## 1. Goal

The user is running long edge-semantic automata simulations that scale up to **300,000+ nodes / 620,000+ triangles** (and thousands of frames for video encoding via `ffmpeg`). Currently, everything runs single-threaded inside a browser tab (WASM + WebGL 2 + `canvas.toBlob('image/png')` + HTTP `POST /api/save-frame`).

Two primary tracks to explore:
1. **Profile & optimize the C++ simulation engine** (`wasm/src/`) so large meshes (100k–500k+ nodes) iterate dramatically faster — benefiting both interactive WASM and offline runs.
2. **Build a headless native C++ runner & frame renderer** (CLI tool compiled with native `g++`/`clang++ -O3 -march=native`) that reads the same `public/config.json` and `.qua` / image inputs, runs `N` automata steps, and outputs video frames (e.g. PNGs or raw `rgb24` piped straight to `ffmpeg`) with zero browser/WASM/HTTP overhead.

---

## 2. Project Architecture & Core Concepts

`femton-web` is a C++17 half-edge kinetic triangulation engine compiled to WebAssembly (`public/femton.wasm` + `public/femton.js`) with a TypeScript + WebGL 2 frontend (`src/`).

### Key Data Model (`wasm/src/complex/`)
- **Half-edge mesh:** `Complex` owns `std::list<Node*> nodes` and `std::list<Tri*> trigons`. Each `Tri` embeds 3 `Edge` half-edges (`a`, `b`, `c`) with `nxt`, `prv`, twin `j`, origin `n`, and **per-half-edge color `Edge::c`** (allowing sharp color discontinuities across edges and Gouraud-interpolated colors inside each triangle).
- **Exact integer geometry (`Units = 262,144`):**
  - Node coordinates `Node::cp` / `Node::pp` are `int64_t` (`Vec2i`). Default half-canvas is `Complex::Units = 1024 * 256 = 262,144` (`524,288` across). Legacy `.qua` files with smaller `_canvas` are upscaled by an exact integer factor in `State::load()` (`wasm/src/state.cpp`).
  - **Triangulation movement modes** (only two exist; `KineticDelaunay` and `Hybrid` were intentionally removed):
    - **`Consec` (mode 2, primary mode for large meshes):** Sequential node moves in `moveconsec.cpp`, using exact `__int128` event ordering (`Flip::comp`).
    - **`Concur` (mode 0):** Simultaneous quadratic-motion solver in `moveconcur.cpp` + `equations.cpp`, using stack-allocated 640-bit big integers (`wasm/include/mpir/mpir.h`, `Cross::Root`).
- **Directed half-edge contour semantics (`wasm/src/complex/edge.h`, `canvas.cpp`):**
  - `half_edge_color_dist(e)` compares `e->c` vs `e->j->nxt->c` (`e->sprv()->c`) at node `A = e->n` in the active color space.
  - `e->line()` is true iff `e->w > 0` (set by `color_to_line()` when `d_ae > color_dist_th`).
  - Full-edge predicates: `half_line()` (XOR), `quasi_line()` (OR), `full_line()` (AND).
- **Color spaces (`wasm/src/common/color.h`, `color.cpp`):**
  - `Col::OklabSphere` (default, `color_space = 1`): Exact radial bijection from the Oklab sRGB gamut to the unit ball $B^3$ (avoids black/white pole collapse under negative blending), plus overshoot-proportional random surface drift (`sphere_walk`) in automata blending.
  - `Col::CieLab` (`color_space = 0`): CIE76 $\Delta E$ / Lab blending.
- **Dimensionless resolution units (`q`):**
  - `ev_quant = 0.0025 * max(_canvas.x, _canvas.y) * ev_quant_scale` (completely independent of browser viewport/pixels).
  - All length thresholds are multiples `q` of `ev_quant`: `refract_q` (default `10.0 q`), `min_edge_q` (`0.50 q`), `blend_q` (`30.0 q`), `mix_q` (`30.0 q`), `automata_v3_scale` (`2.20 q`).

### What Happens in One `Complex::automata()` Step (`wasm/src/complex/canvas.cpp`)
In the default `ContourBFS` mode (`automata_mode == 0`):
1. `recompute_resolution()` & `color_to_line()`
2. Optional `mix_global()` (if `do_mix` is enabled) + `color_to_line()`
3. `apply_line_color_rule()`:
   - **Pass 1:** For each node `n` with `cnt >= 1` outgoing `e->line()` half-edges and non-zero blend factor (`line_blend_1` / `line_blend_2` / `line_blend_3` chosen by breakpoints `line_blend_split` / `line_blend_split_2`), splits transverse edges `e->prv->j` and `sp = e->j->nxt` whenever their length exceeds `mix_q * ev_quant` (bounding spatial color bleed).
   - **Pass 2:** Accumulates symmetric color deltas between `e->c` and `e->sprv()->c` in the active color space and applies them with `sphere_walk` drift on clamp overshoot.
4. `automata_contour_bfs()` (or `automata_contour_wall()` / `automata_line_smooth()` / `edger_flat()`):
   - Builds an adjacency list of interior `line()` edges, runs a bounded BFS (up to `max_visited = 2 * automata_ngh2 + 1`, default 81 nodes) per contour node to compute Laplacian smoothing `v0` + near-neighborhood (`automata_ngh`) repulsion `v3`, then moves nodes via `Consec` or `Concur`.
5. `process()` (`canvas.cpp`): Per-node passes depending on flags: `refracture_flat()`, `blend_flat()`, `minlengthmerge()`, `decimate_flat()`, `delaunay_tri()`.
6. Optional `lawson_simple(false)` (Yu–Morse–Sederberg data-dependent edge flips if `do_sederberg`).
7. `waste()` (garbage-collects invalidated `Node`/`Tri` objects) & `color_to_line()`.

---

## 3. Repository Map

| Path | Role |
|---|---|
| `wasm/src/complex/canvas.cpp` | Main hot file: `automata()`, `automata_contour_bfs()`, `apply_line_color_rule()`, `mix_global()`, `process()`, `refracture_flat()`, `blend_flat()`, `minlengthmerge()`, `decimate_flat()`, `delaunay_tri()`, `ddt_flip()`, `lawson_simple()`, `quad_is_planar()`, `can_merge_star()`. |
| `wasm/src/common/color.h`, `color.cpp` | `Col`, `rgb_to_lab`, `rgb_to_oklab`, `oklab_gamut_radius()` (14-iter bisection), `to_space()` / `from_space()` / `dist()`. |
| `wasm/src/complex/complex.h`, `complex.cpp`, `config.cpp` | `Complex` class, `split_edge()`, `merge()`, `waste()`, defaults (`Units = 262144`). |
| `wasm/src/complex/moveconsec.cpp`, `moveconcur.cpp`, `equations.cpp` | `Consec` (`__int128`) and `Concur` (640-bit `mpz_t`) kinetic triangulation solvers. |
| `wasm/src/complex/edge.h`, `edge.cpp`, `node.h`, `node.cpp`, `trigon.h`, `trigon.cpp` | Mesh primitives and half-edge iterators. |
| `wasm/src/state.cpp`, `complex/image_mesh.cpp` | Binary `.qua` load/save (with exact integer upscaling to `>= Units`) and image-to-mesh loader. |
| `wasm/src/wasm_api.cpp` | The **only** file containing Emscripten/JS bindings + vertex buffer packing (`femton_prepare_frame`). |
| `scripts/build-wasm.mjs` | Parallel incremental `.o` + `.d` Emscripten build (`--fast` = `-O1`, default = `-O3`, `--watch`). |
| `src/renderer/pipeline.ts`, `shaders.ts` | WebGL 2 renderer (Gouraud surface triangles + optional 1px alpha-fading edges with `Col::h120()` `.brg` tint). |
| `src/main.ts`, `src/config.ts`, `public/config.json` | UI, JSON config serialization, and startup preset (`presets/rand20.qua`). |
| `vite.config.ts` | Dev server with `POST /api/save-frame` (writes PNGs to `data/frames/`) and `POST /api/save-config`. |

---

## 4. Build, Run & Verification Commands

```bash
# Fast incremental WASM build (-O1, ~3s for 1 changed .cpp — DO NOT benchmark perf on -O1!)
npm run build:wasm:fast

# Optimized WASM build (-O3 — use this as the WASM baseline for benchmarks)
npm run build:wasm

# TypeScript typecheck
npx tsc --noEmit

# Dev server (http://localhost:5173/)
npm run dev
```

### Headless Node.js Verification & Timing Harness
You can load `public/femton.js` + `public/femton.wasm` directly in Node.js (no browser needed) to verify correctness (`badArea === 0`) and time individual steps:
- `_femton_init()`
- `_femton_load_qua(ptr, len)` on `public/presets/rand20.qua`
- `_femton_verify_mesh(out3Ptr)` → `out3[0]` is `bad_area` (count of triangles with `area() <= 0`, **must remain 0**).
- `_femton_get_stats(out2Ptr)` → `[nodes, trigons]`.

---

## 5. Suspected Performance Bottlenecks & Optimization Proposals

**Always profile first** (e.g. `perf` / Instruments / Tracy / simple `std::chrono` per-phase timers inside `Complex::automata()` on a native `-O3` build with 50k–300k nodes) before committing to major refactors. Based on code inspection, here are the highest-leverage areas in rough priority order:

### Proposal 1 — Native C++ Headless CLI + Direct Video Pipeline (Biggest Immediate Win for Video Runs)
- **Why:** Everything in `wasm/src/` except `wasm_api.cpp` is pure standard C++17 with zero Emscripten dependencies (just remove `-DWASM_BUILD` or provide a tiny native `main.cpp` replacing `wasm_api.cpp`).
- **Expected gains:**
  - Native `-O3 -march=native -flto` immediately beats WASM (`-O1` is ~3× slower than `-O3`, and native `-O3` typically beats WASM `-O3` by another 1.3–2×, especially for 64-bit/`__int128` math and memory throughput).
  - Unlocks native multithreading (OpenMP / `std::thread`) and AVX2/NEON SIMD.
  - Eliminates WebGL readback, browser PNG compression (`canvas.toBlob`), and HTTP `POST /api/save-frame` entirely.
- **Headless rendering options:**
  - **Option A (Simplest, zero GPU deps, super fast):** A compact ~150-line **CPU software rasterizer** in C++ (scanline/edge-function Gouraud triangle rasterizer matching `shaders.ts`, optional MSAA/SSAA + 1px anti-aliased alpha-gradient edges with `.brg` `h120` transform). For `512×512` or `1024×1024` output, multi-threaded tile rasterization of 500k triangles takes only a few milliseconds per frame and runs identically on any Linux/Windows/headless server.
  - **Option B:** Headless EGL / OSMesa / Vulkan if exact GLSL parity (e.g. Gaussian/painting passes) is later needed.
  - **Output:** Pipe raw `rgb24` frames directly to `ffmpeg` (`-f rawvideo -pix_fmt rgb24 -s WxH -r 24 -i - -c:v libx264 -pix_fmt yuv420p ...`), or optionally write PNGs (`stb_image_write.h`) and `.qua` checkpoints every $K$ frames so long runs can be resumed or inspected in the web UI.
  - **Config parity:** Parse `public/config.json` (e.g. with `nlohmann/json` single header or minimal parser) so a user can tune parameters interactively in the web app, click **Save config**, and run the exact same scene headlessly from CLI.

### Proposal 2 — Eliminate `OklabSphere` Gamut Bisection & Redundant Color Conversions (`color.cpp`, `canvas.cpp`)
This is likely the **single hottest CPU bottleneck** right now:
1. **`oklab_gamut_radius()` (`wasm/src/common/color.cpp:127-155`):**
   - Runs a **14-iteration binary search** (each iteration calling `oklab_to_linear_rgb` with 3 cubes + 3×3 matrix multiply) on **every single** `to_space()`, `from_space()`, and `dist()` call!
   - **Fix:** Precompute a **2D octahedral or `(theta, phi)` float LUT** (e.g. `128×128` or `256×256`) at startup (< 1 ms) and replace the 14-iter bisection with a bilinear LUT lookup (optionally followed by 1–2 secant/bisection refinement steps if exact boundary accuracy is desired). Also precompute a 1D LUT (e.g. 4096 entries) for `srgb_to_linear` / `linear_to_srgb`, avoiding `std::pow` and `std::cbrt` in inner loops.
2. **Redundant `quasi_line(e)` recomputation (`canvas.cpp`):**
   - `Complex::constrained(Edge* e)` (`canvas.cpp:1367`), `redelaunay_tri()` (`canvas.cpp:619`), `ddt_flip()` (`canvas.cpp:673`), and `refracture_flat()` (`canvas.cpp:514`) call `quasi_line(e)`, which calls `half_edge_color_dist(e)` AND `half_edge_color_dist(e->j)` = **4 full `OklabSphere` conversions + 4 gamut bisections** on every edge check in every `delaunay_tri` / `lawson_simple` loop!
   - **Fix:** Rely on cached `e->quasi_line()` (`e->w > 0 || e->j->w > 0`) and keep `e->w` locally updated after any `split_edge` / `dflip` / color mutation, instead of recomputing full color distances on untouched edges.
3. **Cache per-half-edge color-space coords (`(c0, c1, c2)`):**
   - Even when `color_to_line()` or `apply_line_color_rule()` runs, each half-edge's RGB is converted to OklabSphere multiple times per step. Caching `float s0, s1, s2` (or computing once per pass into a flat array) avoids redundant `pow`/`cbrt`/LUT work.

### Proposal 3 — Memory Layout, Allocator Locality & Hash-Map Elimination (`complex.h`, `canvas.cpp`)
- `nodes` and `trigons` are `std::list<Node*>` and `std::list<Tri*>` with individual `new`/`delete` heap allocations. At 300k nodes / 620k trigons, traversing `ns` / `ts` suffers heavy L2/L3 cache misses.
  - **Low-risk win:** Replace `new Node`/`new Tri` with a chunked **pool/slab freelist allocator** (keeps raw `Node*`/`Tri*` pointers completely valid with minimal code churn, while packing objects contiguously in cache lines).
  - **Easy wins right away:**
    - In `automata_contour_bfs()` (`canvas.cpp`), replace `std::unordered_map<Node*, int> node_idx` with an intrusive `int bfs_idx` field on `Node` (zero hash table allocations/probes).
    - In `apply_line_color_rule()` (`canvas.cpp`), replace `std::unordered_map<Edge*, SpaceDelta> deltas` with a flat `std::vector<std::pair<Edge*, SpaceDelta>>` or intrusive delta slot/stamp on `Edge`.
    - In `purge_nonlines()` (`canvas.cpp:139`), replace `std::unordered_set<Node*> locked` with a stamp integer on `Node`.
    - Reuse `std::vector` scratch buffers across steps instead of reallocating every iteration.

### Proposal 4 — Dirty-Region / Worklist Sweeps for `delaunay_tri()`, `lawson_simple()`, and `process()`
- Currently `process()` loops over every node in the entire mesh, and `lawson_simple(false)` scans all 620k+ triangles repeatedly until convergence (or cap).
- Maintaining a **dirty edge/node worklist** (seeded by nodes moved in `automata`, edges created by `split_edge` / `apply_line_color_rule`, and neighbors of flipped edges) can dramatically cut redundant checks on static/flat regions.
- Also check `quad_is_planar()` (`canvas.cpp:579`): it computes 5 `sqrt()`s (`l2()`) + 2 `sqrt()`s (`length()`) on every edge tested by `redelaunay_tri()` — much of that can short-circuit cheaply (e.g., if `e->c`, `e->nxt->c`, `e->prv->c`, `j->c`, `j->nxt->c`, `j->prv->c` are nearly equal, or checking `jt_inside_circumcircle(e)` **before** `quad_is_planar(e)` since most edges already satisfy Delaunay!).
  - **Quick micro-win to test immediately:** In `redelaunay_tri()` (`canvas.cpp:619-625`), `jt_inside_circumcircle(e)` (pure integer `__int128`) is probably much cheaper than `quasi_line(e)` + `quad_is_planar(e)` (7× `sqrt` + 4× OklabSphere!), AND rejects the majority of edges immediately. Reordering the short-circuit check (`if (!jt_inside_circumcircle(e)) return false;` before `quad_is_planar` / `quasi_line`) is a 2-line change worth profiling!

### Proposal 5 — Multithreading (Native OpenMP / `std::thread`)
Several phases per step are **read-only on mesh topology** and trivially parallelizable:
- `automata_contour_bfs()`: Computing target positions `moves[u]` for all `N` contour nodes (each running an 81-node BFS) is 100% read-only on `line_nodes` and `adj` → `#pragma omp parallel for` with thread-local `stamp`/`q_node`/`q_dist` buffers!
- `color_to_line()`: Embarrassingly parallel across triangles/edges.
- `apply_line_color_rule()` Pass 2 & `mix_global()` read phase: Parallelizable if converted from `unordered_map` to indexed arrays.
- Headless software rasterizer: Tile-based parallel rendering across all CPU cores.

### Proposal 6 — Browser / WASM-Specific Improvements
- Ensure performance comparisons use `npm run build:wasm` (`-O3`), not `build:wasm:fast` (`-O1`).
- In `scripts/build-wasm.mjs`, test `-flto` and `-msimd128` for `-O3` builds.
- Note that all algorithmic wins (Proposals 2, 3, 4) automatically speed up the interactive WASM build too!

---

## 6. Critical Invariants & Gotchas

1. **Exact integer predicates must remain exact:**
   - Do **not** downgrade `Vec2i` (`int64_t`), `Flip::comp` (`__int128`), `jt_inside_circumcircle` (`__int128`), or `Cross::Root` (640-bit `mpz_t`) to floating-point — `Units = 262,144` ($2^{18}$) relies on exact predicates to guarantee zero inverted triangles (`badArea == 0`).
2. **Always verify mesh integrity after optimizations:**
   - Run `femton_verify_mesh` (or equivalent native check: `t->area() > 0` for all `t`, valid twin symmetry `e->j->j == e`, no NaNs in colors) over multi-step `Consec` and `Concur` runs on `public/presets/rand20.qua`.
3. **Two-pass invariant in `apply_line_color_rule()` (`canvas.cpp:1193`):**
   - Pass 1 (`split_edge`) MUST finish before Pass 2 collects `Edge*` color deltas, because splitting an edge from another node's side can reassign which `Edge*` sits at a vertex.
4. **Keep `public/config.json` schema compatible:**
   - Any headless CLI should read the same JSON keys produced by the web UI (`src/config.ts`: `refract_q`, `min_edge_q`, `blend_q`, `mix_q`, `ev_quant_scale`, `color_space`, `sphere_walk`, `line_blend_1/2/3`, `line_blend_split`, `line_blend_split_2`, `automata_ngh`, `automata_ngh2`, `automata_v3_scale`, `automata_v0_scale`, `automata_damp`, etc.).
5. **Respect user scratch work in `canvas.cpp`:**
   - `wasm/src/complex/canvas.cpp` currently contains a commented-out earlier version of `automata_contour_bfs()` kept by the user for reference — avoid deleting it unless asked.
6. **Working tree note:**
   - On the originating machine, the `edge-automata` branch had uncommitted changes (all recent features: directed half-edge `e->line()`, `OklabSphere` + `sphere_walk`, `q` units, `Units = 262,144`, `Mix len`, fast startup, removal of `KineticDelaunay`/`Hybrid`). Make sure those changes are committed/pushed before pulling on the second machine.
