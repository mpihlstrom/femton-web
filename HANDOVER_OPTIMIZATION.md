# Handover: Automata Performance Optimization (`femton-web`)

This document gives a self-contained technical briefing for profiling and optimizing the **`femton-web`** automata engine on `main`. The original briefing describes `2def997`, merged from `harmonic-cielab-walk`.

---

## Phase 1 update on top of `0051a90`

The sections below describe the earlier baseline. For new comparisons use the Node harness from the repo root. It reads the current `public/config.json` including the brush parameters used by the automaton. No browser, frame packing, verification or file export runs inside the step timer.

```bash
npm run build:wasm -- --clean
node scripts/bench-automata.mjs
node scripts/bench-automata.mjs --mesh small --profile
node scripts/bench-automata.mjs --mesh large --steps 10 --mode consec --profile
node scripts/bench-automata.mjs --mesh public/presets/stress_init.qua --warmup 0 --steps 10
```

- The default uses the configured Khalimsky torus. `small` starts with a 10×10 grid. `large` starts with 40×40 (the generator cap) and temporarily uses `refract_q=3` during creation to reach 25,659 nodes. All steps use the configured threshold. Both workloads use seed 132 with the current config. The earlier `data/femton-1798057640157.qua` is local data and was absent on this machine.
- `--warmup` advances the simulation before measuring (default 5). `--steps` counts additional measured steps (default 100). `--profile` reports mean milliseconds for the top-level contour refreshes, steering, motion including radial push and drift, color mixing, decimation, refraction including normal splits, Delaunay, Sederberg and waste. Internal local contour updates count toward their calling phase.
- For a regression test, save a known-good pair of `femton.js` and `femton.wasm` together under `.wasm-build/` before rebuilding. Pass `--reference .wasm-build/good/femton.js` to compare every step including warmup. This checks SHA-256 of the entire .qua export, counts, flip statistics and the final packed surface. The harness also checks mesh validity, finite surface attributes, corner RGBA bounds and positive alpha on these opaque workloads. Run timings separately without `--reference` to avoid cache effects from per-step serialization.

### Initial Phase 1 measurements

Median of three run means in ms/step, Ryzen 9 5900X, Node 20.20.2, Emscripten 7.0.4, `-O3 -flto`. Each run started in a fresh Node process with 5 warmup steps, no profiling and no intermediate exports. Before uses unmodified `0051a90`. The original §5 workload and configuration differ.

| Mesh | Solver | Nodes, initial → final | Timed steps | Before | After | Speedup |
|---|---|---:|---:|---:|---:|---:|
| Config | Concur | 396 → 457 | 100 | 8.35 | 2.34 | 3.56× |
| Config | Consec | 396 → 457 | 100 | 2.83 | 2.29 | 1.24× |
| Small | Concur | 2,414 → 2,514 | 100 | 49.26 | 11.37 | 4.33× |
| Small | Consec | 2,414 → 2,519 | 100 | 16.38 | 11.41 | 1.44× |
| Large | Concur | 25,659 → 17,738 | 10 | 485.71 | 149.64 | 3.25× |
| Large | Consec | 25,659 → 17,732 | 10 | 222.71 | 163.86 | 1.36× |

Large runs include rapid decimation and have more variance. Concur ranged from 425–498 ms before and 142–193 ms after. Consec ranged from 178–256 and 130–189 ms. Compare each solver to its own baseline as trajectories differ.

In separate profiles of small Concur, motion fell from 32.5 to 0.46 ms, Delaunay from 3.8 to 1.45 ms and contour refreshes from 4.2 to 1.74 ms. Harmonic color took about 42% of the step at that point.

### Harmonic color and browser scheduling

The next pass reused active-space coordinates from contour refreshes, shared the sector partition between the gamut walk and Laplace diffusion, and skipped unused angle and weight calculations. `Edge::o` holds raw coordinates during this pass. The length split guard disables reuse because it can change corner colors. Lawson repopulates the same storage with normalized coordinates before DDT.

In the default workload roughly two thirds of consecutive targets within the write pass repeated the same sector and color. The converter reuses the last result only for bit-identical coordinates and alpha in the same sector with coherent walk enabled. The first out-of-gamut corner still draws its guide in the original order.

Concur, median ms/step over three fresh `--profile` runs with five warmup steps. Before and after here isolate the harmonic and contour changes relative to the first Phase 1 implementation. Both builds used the same workload in each row.

| Mesh | Timed steps | Color before | Color after | Whole step before | Whole step after |
|---|---:|---:|---:|---:|---:|
| Config | 200 | 1.415 | 0.962 | 2.413 | 1.917 |
| Small | 200 | 4.792 | 4.045 | 11.197 | 10.161 |
| Large | 10 | 65.716 | 56.247 | 138.901 | 125.749 |

All 24 comparisons matched per-step exports and flip counts and the final packed surface, including a 1,000-step config run, all four Laplace weights, both solvers and both planar and torus inputs.

Run (Q) now advances one step per `MessageChannel` task. The screen renders the most recent state on `requestAnimationFrame`. The old loop alternated simulation and drawing and also enforced a 16 ms interval. With PNG recording on, the initial image counts toward the limit and each write completes before the next step. The 33 ms brush timer still applies only to brush input. Display refresh, browser scheduling and PNG throughput can still limit visible or recorded FPS.

### Verification

Both solvers matched their respective references at each step on all three generated workloads and a local 17,461-node torus. The same checks passed for planar and stress presets and variations covering OklabSphere, BFS, normal splitting, faster motion and Sederberg. In a separate 1,000-step Concur run with the default config against the unmodified binary, only the unused node `z` bytes were excluded from comparison. All step hashes and flip counts matched, as did the final surface buffer. The run ended with 698 nodes, `badArea=0` and minimum alpha 1.

### What changed

- Concur rejects provably positive signed-area polynomials before constructing a multiprecision root. Potential crossings, tangencies and zero endpoints still use the original exact solver.
- Delaunay tests every half-edge on its first sweep. Later sweeps keep the same order and retest changed quads and failed torus guards. Color conversion stops at the first failed continuity test.
- On a torus with `line_normal=false`, a topology-only pass refreshes weights at affected stars. Full refreshes remain at step entry, after color rules and normal splitting, and for planar or normal-based contours. New topology mutators must mark affected stars or request a full refresh.
- The legacy `File::Node::z` field was uninitialized and serialized. It now defaults to zero. Old binaries can emit different bytes at offsets 32–39 of each packed node even for the same trajectory. For strict parity against `0051a90`, build the comparison copy with only this initialization applied.

```bash
mkdir -p .wasm-build/reference
git archive 0051a90 wasm scripts/build-wasm.mjs package.json | tar -xf - -C .wasm-build/reference
sed -i 's/double z;/double z = 0.0;/' .wasm-build/reference/wasm/src/state.h
(cd .wasm-build/reference && node scripts/build-wasm.mjs)
node scripts/bench-automata.mjs --mesh small --reference .wasm-build/reference/public/femton.js
```

## 1. Origin, Theoretical Context & Evolution

`femton-web` is a WebAssembly (C++17) + WebGL 2 port and generalization of the original C++/Qt desktop project **`femton`**:
- **Original repository:** `https://github.com/mpihlstrom/femton` (local copy at `C:\femton`)
- **Essential background reading in the original repo:**
  - **`README.md` (`mpihlstrom/femton`)**: Articulates the conceptual foundation — triangulations as a manipulable image representation unifying pixel-grid connectivity with free-form polygon geometry, the role of **contour** as adaptive visual detail, and ***the principle of visual retention*** (the central dogma governing edge flips, vertex insertion, and vertex removal so topology changes preserve visual information). Also links to the author's Bachelor (2013) and Master (2015) theses.
  - **`exposition.md` (`mpihlstrom/femton`)**: Full mathematical derivation of the simultaneous **`Concur`** (*edge-semantic triangulation*) algorithm — expressing triangle self-intersection times $t' \in (0, 1]$ under simultaneous linear vertex trajectories $p(t) = p_0 + t(p_1 - p_0)$ as quadratic polynomials $f(t) = A t^2 + B t + C = 0$ and ordering roots $t'_f \diamond t'_s$ purely via exact big-integer inequality calculus without square roots or floating-point rounding.

### How `femton-web` Generalizes the Original C++/Qt Model
While the original `femton` attached a single flat color to each triangle (`Tri::color`), **`femton-web` treats color as an attribute of directed half-edges (`Edge::c`)**:
- Equivalently, **every interior corner (wedge) of every triangle carries its own independent color**, decoupled from neighboring triangles around the same vertex star.
- A single mesh therefore represents both **razor-sharp discontinuities** across contour edges (where `e->c != e->sprv()->c`) and **smooth Gouraud-interpolated gradients** across triangle interiors (`!e->line()` sectors).
- **The principle of visual retention generalizes directly to this half-edge color model:**
  - Splitting an edge linearly interpolates `Edge::c` on both sides of the split.
  - Flipping an edge at the exact moment of vertex intersection preserves contour and corner colors cleanly.
  - Constrained Delaunay flips only touch `quad_is_planar()` support edges (continuous color across the edge and coplanar color-surface normals across all 3 channels), guaranteeing zero visual disruption.
- `femton-web` also adds **periodic torus topology** (exact integer wrap shifts `Edge::sx, sy`), **perceptual color spaces with gamut-wall walk** (`OklabSphere` and `CIELAB`), **Harmonic Star color mixing** (Contour contrast + Star weld + Interior Laplace), and **topological Boids + BFS kinetics**.

---

## 2. Scope & Optimization Philosophy (Three Phases)

### Scope
- **In scope:** The **automata simulation loop** (`Complex::automata()` and its callees) as exercised by **`public/config.json`** (and representative `.qua` / generated torus runs). The goal is accelerating simulation runs — both for faster offline/batch iteration and toward the **long-term goal of real-time interactive automata**.
- **Out of scope:** Interactive painting/editing tools (`Brush`, `Selecttool`, `Colorpicker` in `wasm/src/tool/tools.cpp`) are not important here and can be left untouched.

### Three-Phase Optimization Roadmap

#### Phase 1 — Non-Invasive Optimization (Exact / Bitwise Reproducibility)
- **Contract:** Zero algorithmic or behavioral changes. Given `public/config.json`, a fixed `sphere_seed`, and a starting mesh (e.g. `data/femton-1798057640157.qua` or a generated torus), an `N`-step run should reproduce the baseline **identically** (ideally **bitwise identical** exported `.qua` / vertex positions / `Edge::c` colors / flip counts).
- **Focus:** Data structures, memory locality, redundant recomputation elimination, adaptive exact-predicate fast paths, caching, SIMD, and deterministic parallelism.

#### Phase 2 — Controlled / "Destructive" Algorithmic Substitutions (Essential Behavioral Parity)
- **Contract:** Bitwise/trajectory identity is relaxed; individual runs may diverge in exact frame-by-frame detail, **provided the macroscopic visual behavior and the principle of visual retention are preserved**.
- **Canonical example — `Concur` vs. small-step `Consec`:**
  - Algorithmically, `Concur` (simultaneous quadratic trajectories with 640-bit exact integer root ordering) and `Consec` (sequential per-vertex linear moves using `__int128`) are radically different, and can diverge strongly under large simultaneous displacements.
  - Yet both implement the **same overarching principle of visual retention**, and **converge to identical behavior in the small-step limit** (breaking large displacements into small sequential `Consec` sub-steps reproduces `Concur`).
  - **Key takeaway:** Do **not** treat `Concur` as sacred! In the current automata config, per-step displacements are already modest, and switching `Concur → Consec` *already* cuts step time by **2.3×** (see baseline below). If sub-stepped `Consec`, spatially independent-set parallel `Consec`, or localized dirty-region re-triangulation yields huge speedups with minor trajectory divergence, pursue it eagerly.

#### Phase 3 — Exploratory Dynamics & Real-Time Architecture ("Same in Spirit")
- **Contract:** More substantial changes to the kinetics, color-update schedule, or re-triangulation mechanics are on the table **if they unlock order-of-magnitude speedups** (e.g. **60 FPS real-time interactive automata** on 10k–100k+ nodes in-browser or native) while keeping the emergent dynamics, organic contour/gradient aesthetics, and spirit of `femton`.
- **Examples to explore:**
  - Safe-step / 1-ring-kernel vertex motion + local edge-flip relaxation instead of global event-heap kinetic re-triangulation.
  - Decoupling cheap color-diffusion / velocity substeps from heavier topology maintenance (`decimate` / `refract` / `delaunify`), or amortizing maintenance across a rolling mesh slice.
  - Simpler local-stencil kinetics that preserve droplet/stream dynamics without per-node 14-neighbor BFS traversals.
  - Native C++ headless runner (OpenMP + CPU software rasterizer piping `rgb24` directly to `ffmpeg`) and/or WASM SIMD + Web Workers / WebGPU offload for interactive real-time play.

---

## 3. Current Architecture & Automata Pipeline (`main` @ `2def997`)

### Core Data Model (`wasm/src/complex/`)
- **Half-edge mesh (`Complex`):** Owns `std::list<Node*> nodes` and `std::list<Tri*> trigons`. Each `Tri` embeds 3 `Edge` half-edges (`a`, `b`, `c`) with `nxt`, `prv`, twin `j`, origin `n`, torus shifts `int8_t sx, sy`, cached contour weight `double w`, and per-corner color `Col c`.
- **Exact integer coordinates (`Units = 262,144`):** `Node::cp` / `Node::pp` / `Node::np` are `Vec2i` (`int64_t`). Default canvas half-span is `262,144` (`524,288` across; torus period `period_x = period_y = 2 * _canvas`). Dimensionless resolution unit `ev_quant = 0.0025 * half_span * ev_quant_scale`.
- **Two movement solvers:**
  - **`Concur` (`move_mode == 0`, `moveconcur.cpp` + `equations.cpp`):** Simultaneous linear-trajectory solver using stack-allocated 640-bit `mpz_t` (`wasm/include/mpir/mpir.h`, `Cross::Root`). Currently selected in `public/config.json`.
  - **`Consec` (`move_mode == 2`, `moveconsec.cpp`):** Sequential node moves using exact `__int128` predicates (`Flip::comp`).
- **Directed half-edge contours (`edge.h`, `canvas.cpp`):**
  - `e->line()` is `e->w > 0.0` (cached by `color_to_line()` when `half_edge_color_dist(e) > color_dist_th`, or when `line_normal && edge_normal_crease(e)`).
  - `e->quasi_line()` is `e->w > 0.0 || e->j->w > 0.0`.
- **Three perceptual color spaces (`wasm/src/common/color.h`, `color.cpp`):**
  - `Col::OklabSphere` (`1`): Radial bijection from the Oklab sRGB gamut onto the unit ball $B^3$ (65×65 octahedral LUT + 10-step bisection polish) with overshoot-proportional tangent walk (`SphereWalk` / sector-coherent `SphereWalkGuide`).
  - `Col::CieLab` (`0`, `CIELAB (ΔE /50)`): True CIE76 $\Delta E$ inside sRGB; out-of-gamut colors project along the star-shaped ray from `(50, 0, 0)` onto a 65×65 octahedral sRGB gamut LUT (+ 10-step polish) and drift tangentially with `overshoot = (r - R) / 50`.
  - `Col::CieLabRel` (`2`, `CIELAB (rel /R)` — **active in `public/config.json`**): Same as `CieLab` with relative overshoot `(r - R) / R`.

### What Happens in One `Complex::automata()` Step (`wasm/src/complex/canvas.cpp:3557–3623`)
1. `color_to_line()` — full-mesh scan refreshing `e->w` (scan #1).
2. **Kinetics:**
   - **`boids_mode == true` (active in `public/config.json`) → `automata_boids()` (`canvas.cpp:1598`):**
     - Builds a flat CSR adjacency graph over `all_nodes` (filtered by `boids_nbr_mode`: `line` in config).
     - For each Floating node, runs a level-by-level torus-lifted BFS up to `M = boids_m` (default `14`) neighbors with tie-breaking (`velocity` / `consensus` / `shortest`), computing Craig Reynolds Boids steering (Align, Cohesion, Separation) **plus** optional embedded BFS smoothing/repulsion (`boids_bfs: true`, reusing the same BFS tree).
     - Applies global DC velocity balance (`boids_vel_balance: 1.0`) to damp global polarization ($k = 0$) while preserving local streams/vortices ($k \neq 0$).
     - Dispatches displacements via `move_consec()` (`Consec`) or `move()` + `move_nodes()` (`Concur`).
   - **`boids_mode == false` → `automata_contour_bfs()` (`canvas.cpp:1388`).**
3. Optional `apply_radial_push()` / `apply_torus_drift()`, then `color_to_line()` (scan #2).
4. **Color mixing (`do_color_mix: true`):**
   - If `!boids_mode`: `apply_line_color_rule()` + `color_to_line()`.
   - If `do_harmonic_color` (**active in `public/config.json`**): **`apply_harmonic_star_color_rule()` (`canvas.cpp:2269–3454`)** + `color_to_line()` (scan #3):
     - Precomputes sector-opposite colors (when `harmonic_laplace_contrast` is enabled), per-star angles/areas/edge lengths, contiguous `!line` topological sectors, and signed `Contrast len` interior-edge multipliers (`harmonic_contrast_len = 1.8`, `power_sym`).
     - **Term 1 — Contour contrast:** Pushes colors apart across `e->line()` contours (`Sector`, `cos(Δφ)`, or `cos(Δφ/2)`). Never extrapolates `alpha` negatively.
     - **Term 2 — Star weld:** Angle- or area-weighted convex smoothing across `!line` edges inside each star.
     - **Term 3 — Interior Laplace:** Node-to-node diffusion (Mean Value / Cotangent / 5D Beltrami / Area weights) across `Along contour`, `Free nodes`, and `Inner → contour` (with optional `contrast sectors` opposite-sector target).
     - Applies accumulated deltas with sector-coherent `SphereWalkGuide` gamut-wall drift.
5. **Decimation (`do_decimate: true`):** Loops over every node calling `minlengthmerge(*n)` and `decimate(*n)` (`can_merge_star` checks 3-channel color-surface planarity against `merge_cos` & `merge_delta_e`, then collapses via `move_consec`), then `color_to_line()` (scan #4).
6. **Refracture (`do_refracture: true`):** Loops over every node splitting `quasi_line()` edges longer than `refract_q * ev_quant` at `0.5`, then `color_to_line()` (scan #5).
7. Optional `split_normal_creases()` (`norm_split: false` in config).
8. **Delaunay (`delaunay_mode == 1`, Constrained):** `delaunify(true)` loops over **all** triangles repeatedly (`do { ... } while (f)`) flipping `jt_inside_circumcircle(e) && quad_is_planar(e)` edges, then `color_to_line()` (scan #6).
9. Optional `lawson_simple(false)` (Sederberg DDT, `do_sederberg: false` in config).
10. `waste()` — frees retired `Node` and `Tri` objects from `nodes` / `trigons`.

---

## 4. What Was Already Optimized (Do Not Redo)

Commit `0fdc1a9` previously delivered a 3×–5.8× speedup over the initial port by implementing:
- 65×65 L1-resident octahedral gamut LUTs (`g_gamut_oct_lut` for OklabSphere, and now `g_lab_gamut_oct_lut` for CIELAB), plus `srgb` and `fast_cbrt` LUTs (`wasm/src/common/color.cpp`).
- Cached `e->w` contour weights (`e->line()`, `e->quasi_line()`) instead of recomputing color distances inside inner predicates.
- Inline half-edge iterators (`edge.h`), flat CSR adjacency and intrusive `scratch_stamp`/`scratch_idx` buffers (replacing `std::unordered_map` in BFS and color rules).
- `-flto` enabled for `-O3` WASM builds (`scripts/build-wasm.mjs`).

---

## 5. Original Baseline Benchmark & Bottlenecks

Measured in Node.js against the `-O3 -flto` WASM build (`public/femton.js` + `public/femton.wasm`) on **`data/femton-1798057640157.qua`** (~1,840 nodes / ~3,680 triangles) with the exact **`public/config.json`** settings over **100 automata steps**:

| Mode | Total (100 steps) | Per step | Nodes (`step 0 → 100`) | `badArea` |
|---|---:|---:|---|---:|
| **`Concur` (`mode=0`, config default)** | **6,497 ms** | **64.97 ms/step** (~15 FPS) | `1,839 → 1,865` | `0` |
| **`Consec` (`mode=2`, same config)** | **2,844 ms** | **28.44 ms/step** (~35 FPS) | `1,839 → 2,297` | `0` |

> See the Phase 1 update above for per-phase measurements on generated small and large meshes.

### Highest-Leverage Bottlenecks to Profile & Attack

#### Phase 1 Candidates (Bitwise-Exact / Zero Behavioral Change)
1. **`Concur` solver (`moveconcur.cpp`, `equations.cpp`, `mpir.h`) — >55% of step time in `Concur` mode!**
   - `Cross::Root` executes 640-bit `mpz_t` arithmetic even for triangles far from any tie or whose vertices barely moved.
   - **Floating-point interval / `__int128` filter (Shewchuk-style adaptive exact predicates):** Compute error-bounded `double` (or `__int128`) bounds on $A, B, C$ and $t'_f \diamond t'_s$, falling back to 640-bit `mpz_t` *only* when the interval straddles zero. Produces the **exact same bit-for-bit comparison result** while skipping big-int math on >99% of comparisons.
   - **Skip stationary triangles** (`a->np == a->cp && b->np == b->cp && c->np == c->cp`) during `move_nodes()` initialization.
   - **Replace per-flip `new Cross` / `delete`** and `std::list` traversal with a preallocated `Cross` pool / flat binary heap.
2. **Six full-mesh `color_to_line()` passes per step (`canvas.cpp:3563–3613`):**
   - Each call loops over every triangle and converts every half-edge RGB → CIELAB/OklabSphere (`fast_cbrt` + matrix multiply).
   - **Fix:** Cache active-space `(float s0, s1, s2)` on `Edge` (invalidated when `Edge::c` changes) and/or maintain a dirty-node/edge worklist so `color_to_line` only recomputes edges whose colors or adjacency actually changed since the last pass!
3. **Full-mesh repeated sweeps in `delaunify(true)` (`canvas.cpp:3660`) and `quad_is_planar()` (`canvas.cpp:1022`):**
   - `delaunify(true)` scans all triangles in a `do { ... } while (f)` loop until zero flips occur across the entire mesh.
   - Using an edge worklist seeded by modified/neighboring edges after flips (and reusing cached color-space coords in `quad_is_planar` instead of re-calling `col_to_norm_space` 6× per candidate quad) eliminates almost all wasted work on static regions.
4. **Hot color-conversion & gamut-polish loops in `apply_harmonic_star_color_rule()` (`canvas.cpp:2269`) and `color.cpp`:**
   - Every `from_lab()` / `from_oklab_sphere()` out-of-gamut call runs **10 iterations of bisection polish** (`lab_gamut_radius` / `oklab_gamut_radius`) even when the 65×65 LUT is already close. Profile how much time sits in `lab_gamut_radius` / `to_lab` / `from_lab` vs. `can_merge_star` vs. `automata_boids`.
   - `apply_harmonic_star_color_rule()` also calls `to_space()` repeatedly on the same edges across pre-pass and main pass — caching `(s0, s1, s2)` on `Edge` removes redundant conversions across *all* phases (`color_to_line`, `harmonic`, `decimate`, `delaunify`).
5. **Memory locality (`std::list<Node*>` / `std::list<Tri*>`):**
   - Individual `new Node` / `new Tri` allocations scatter across the heap. Replacing `new`/`delete` with a chunked **slab/pool freelist allocator** keeps raw `Node*`/`Tri*` pointers valid while dramatically improving L1/L2/L3 cache hit rates.
6. **Build & parallelism:**
   - Test `-msimd128` for WASM `-O3`.
   - For native builds (`g++`/`clang++ -O3 -march=native -flto`), parallelize read-only phases with OpenMP / `std::thread`: `automata_boids()` per-node BFS loop (deterministic because `moves[u]` is written per-index!), `color_to_line()`, and the read phase of `apply_harmonic_star_color_rule()`.

#### Phase 2 Candidates (Controlled Divergence, Same Visual Retention)
1. **Sub-stepped / parallel `Consec` replacing `Concur`:**
   - Already 2.3× faster with zero code changes (`64.97 → 28.44 ms/step` on 1,850 nodes).
   - If large steps ever appear, subdividing displacements into $K$ small `Consec` sub-steps recovers `Concur`-like visual retention while staying strictly in fast `__int128` arithmetic.
   - Further win: graph-coloring / spatial-grid independent sets allow moving non-adjacent vertices in parallel under `Consec`.
2. **Dirty-region / amortized `decimate`, `refract`, and bounded-pass `delaunify`:**
   - Only check `minlengthmerge` / `decimate` / `refracture` on nodes that moved or had color/topology changes (plus their 1-ring neighbors).
   - Cap `delaunify` to a small local worklist instead of full-mesh convergence sweeps.
3. **Faster gamut boundary lookup:**
   - Increase octahedral LUT resolution (`129×129` or `257×257`) and drop the 10-iteration bisection polish down to 0–2 secant/bisection steps (verify zero pole drift in `OklabSphere` and `CIELAB`).
4. **Native headless CLI runner + direct `ffmpeg` pipe:**
   - Everything in `wasm/src/` except `wasm_api.cpp` is pure C++17 with zero Emscripten dependencies. A thin native CLI reading `public/config.json` + `.qua` and software-rasterizing Gouraud triangles directly to `ffmpeg` eliminates browser/WASM/WebGL/PNG/HTTP overhead completely for long renders.

#### Phase 3 Candidates (Real-Time Interactive Redesign, "Same in Spirit")
1. **Kernel-clamped vertex motion + local flip relaxation:** Clamp each node's step within its 1-ring star or allow small steps with cheap local flip repair instead of exact event-time sorting — eliminates `Concur`/`Consec` event queues and unlocks full multi-core or GPU/WebGPU parallelism.
2. **Multi-rate / split-cadence simulation:** Run fast Boids velocity + Harmonic color updates every frame (60 Hz), while running heavier topology maintenance (`decimate` / `refract` / `delaunify`) every $K$ frames or incrementally over $1/K$ of the mesh per frame.
3. **Web Workers / SharedArrayBuffer + WebGL 2 / WebGPU:** Run the WASM simulation in a worker thread (or off-main-thread WASM pthreads) decoupled from WebGL rendering, or explore GPU compute for color diffusion / neighborhood queries.

---

## 6. Repository Map

| Path | Role |
|---|---|
| `wasm/src/complex/canvas.cpp` | Primary hot file (~3,700 lines): `automata()`, `automata_boids()`, `automata_contour_bfs()`, `apply_harmonic_star_color_rule()`, `apply_line_color_rule()`, `minlengthmerge()`, `decimate()`, `refracture()`, `refract_to_saturation()`, `split_normal_creases()`, `delaunify()`, `quad_is_planar()`, `can_merge_star()`, `lawson_simple()`. |
| `wasm/src/common/color.h`, `color.cpp` | `Col`, `OklabSphere`, `CieLab`, `CieLabRel`, 65×65 octahedral gamut LUTs (`oklab_gamut_radius`, `lab_gamut_radius`), `SphereWalk` / `SphereWalkGuide`. |
| `wasm/src/complex/moveconcur.cpp`, `equations.cpp` | Simultaneous `Concur` solver and exact root comparison (`Cross::Root`). |
| `wasm/include/mpir/mpir.h` | Stack-allocated 640-bit integer replacement for MPIR `mpz_*`. |
| `wasm/src/complex/moveconsec.cpp` | Sequential `Consec` solver (`__int128` `Flip::comp`) and `Core::dflip`. |
| `wasm/src/complex/complex.h`, `complex.cpp`, `config.cpp` | `Complex`, `split_edge()`, `merge()`, `waste()`, torus generators (`create_khalimsky_torus`, `populate_boids_random`), defaults. |
| `wasm/src/complex/edge.h`, `node.h`, `trigon.h` | Half-edge mesh primitives, `Edge::c`, `Edge::sx/sy`, inline iterators. |
| `wasm/src/state.cpp` | Binary `.qua` v4/v5 serialization (`EdgeColors`, `EdgeShifts`). |
| `wasm/src/wasm_api.cpp` | Emscripten exports + WebGL vertex buffer packing (`femton_prepare_frame`). |
| `scripts/build-wasm.mjs` | Parallel incremental `.o`+`.d` Emscripten build (`--fast` = `-O1`, default = `-O3 -flto`). |
| `public/config.json` | Active user automata configuration (reference workload!). |
| `data/femton-1798057640157.qua` | Representative saved torus mesh (~1,840 nodes) used in the baseline above. |
| `src/renderer/pipeline.ts`, `shaders.ts` | WebGL 2 renderer (Gouraud triangles, seamless $N\times N$ / 45° rhombus torus tiling, log-polar projection). |
| `src/main.ts`, `src/config.ts`, `src/wasm/engine.ts` | UI, JSON config serialization, WASM TypeScript bridge. |

---

## 7. Build, Benchmark & Verification Harness

```bash
# Optimized WASM build (-O3 -flto — ALWAYS benchmark against this, never --fast!)
npm run build:wasm

# Fast incremental dev build (-O1, for quick compile checks only)
npm run build:wasm:fast

# TypeScript typecheck
npx tsc --noEmit

# Dev server (http://localhost:5173/)
npm run dev
```

### Headless Node.js Correctness & Bitwise Parity Harness
You can run the compiled WASM module directly in Node.js (zero browser overhead) to time steps, check mesh invariants, and verify **Phase 1 bitwise parity** by hashing the exported `.qua` buffer (or raw vertex buffer):

- `_femton_init()`
- Apply settings matching `public/config.json` (remember `move_mode`: `0 = Concur`, `2 = Consec`; `color_space`: `0 = cielab`, `1 = oklab_sphere`, `2 = cielab_rel`; `delaunay_mode`: `0 = unconstrained`, `1 = constrained`, `2 = none`).
- Load `data/femton-1798057640157.qua` via `_femton_load_qua(ptr, len)`, or generate a fresh torus via `_femton_new_khalimsky_torus(n)` / `_femton_new_boids_torus(n)`.
- Step with `_femton_automata()`.
- Verify invariants after every run:
  - `_femton_verify_mesh(out3Ptr)` → `out3[0]` (`bad_area`) **must be `0`**.
  - `_femton_prepare_frame()` + inspect `_femton_get_surface_ptr()` (`18` floats/vertex; `Edge::c` RGBA at floats `12, 13, 14, 15`): verify zero `NaN`/`Inf`, RGB in `[0, 1]`, and alpha does not collapse.
  - For **Phase 1 exact parity**, compare SHA-256 of `_femton_export_qua()` (`_femton_get_export_ptr()`, length returned by `_femton_export_qua()`) and compare `_femton_get_stats(out2Ptr)` plus `_femton_get_flip_stats(out4Ptr)` before vs. after optimization.

---

## 8. Critical Invariants & Gotchas

1. **Exact geometric predicates must stay exact (Phases 1 & 2):**
   - Never replace `Vec2i` (`int64_t`), `Flip::comp` (`__int128`), `jt_inside_circumcircle` (`__int128`), or `Cross::Root` with unguarded floating-point comparisons — `Units = 262,144` relies on exact predicates to maintain `bad_area == 0` over tens of thousands of steps. Floating-point **interval filters** with exact fallback are great; unguarded float predicates are not.
2. **Torus wrap shifts (`Edge::sx, sy`) must remain exact:**
   - Every edge flip (`dflip`), edge split (`split_edge`), and node wrap (`wrap_node`) maintains exact integer torus sheet offsets so lifted edge vectors (`edge_vec_i`) are continuous across the periodic seam.
3. **Never extrapolate `alpha` negatively:**
   - `Col::to_lab()` and `Col::to_oklab_sphere()` premultiply RGB by `a`. Negative contrast must keep `da = 0` (already enforced in `canvas.cpp` and `color.cpp`), otherwise any `a < 1` blows up exponentially to `0` and turns the mesh gray-black.
4. **Two-pass invariant in color rules:**
   - All color reads/deltas in `apply_harmonic_star_color_rule()` and `apply_line_color_rule()` are accumulated from a synchronous snapshot before writing back `e->c` so update order does not bias the mesh.
5. **Preserve `OklabSphere` and `public/config.json` compatibility:**
   - Keep existing `config.json` keys and enum strings compatible (`src/config.ts`). Any new Phase 2/3 optimization modes (e.g. sub-stepped `Consec`, fast gamut LUT, split-cadence mode) should ideally be toggleable or cleanly benchmarkable against the Phase 1 exact baseline.
