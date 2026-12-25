# Handover: Automata Performance Optimization (`femton-web`)

This document gives a self-contained technical briefing for profiling and optimizing the **`femton-web`** automata engine on `main`. The original briefing describes `2def997`, merged from `harmonic-cielab-walk`.

---

## RGB mixing with a spherical boundary only

Select **Color → Mix space → RGB (wall only)** (`triangulation.color_space = "rgb_wall"`). For CIE76 distances, set **Metric** to **CIELAB (CIE76)** (`color_metric = "cielab"`). Same as mix uses ordinary sRGB distance in this mode, normalized to 100 across the cube diagonal.

The new mode uses unwarped premultiplied sRGB coordinates for mixing and contrast. In-gamut targets, including the boundary, pass through unchanged without drawing random numbers. For an overshoot, extend the radial RGB map beyond the cube before applying the existing sphere walk. With a target c, the radius is max |2c − 1| across channels. The angular step scales with the excess radius, twice the largest channel excess. With zero walk the projection follows the ray from mid-gray. Independent channel clipping would tend to concentrate colors at corners.

For a fixed direction and walk sample the output approaches the contact color as overshoot tends to zero. The slope can change at contact and at ties between channels. This local property does not imply continuous trajectories across changes to sector boundaries, the random stream, thresholds or triangulation.

### Checks with the main branch preset

The merge from `origin/main` at `518c912` brought in the random Boids torus, seed 139, log-polar view, Brush changes and Hz controls. PNG export remains off on this branch so Max Hz applies to live runs. Zero means unlimited. The earlier benchmarks below used the previous Khalimsky torus configuration, available via `git show 05464a7:public/config.json`. The brush rule always uses the radius-limited Delaunay pass, including in fast mode.

```bash
npm run build:wasm -- --clean
node scripts/test-determinism.mjs
node scripts/bench-automata.mjs --space rgb_wall --metric cielab --walk 0.00758 --seed 132 --fast --warmup 0 --steps 4000 --activity 100 --metrics
```

Mean area-weighted corner statistics across all 40 sample pairs per run, seeds 132–135, CIELAB metric. See the activity definitions below. Large changes are over 0.1 in any sRGB channel on a matching triangle between consecutive steps. They include changes from the entire automaton.

| Mix | Walk | Near cube corners | Changing | Large changes |
|---|---:|---:|---:|---:|
| RGB Sphere | 0.00758 | 0.22% | 15.1% | 0.0043% |
| RGB (wall only) | 0.00758 | 0.65% | 16.4% | 0.0225% |
| RGB Sphere | 0.02 | 0.23% | 23.3% | 0.0120% |
| RGB (wall only) | 0.02 | 0.51% | 31.7% | 0.0315% |

The native gamut test exercises 6,146 boundary samples, including edges and corners, at four overshoot sizes. A separate instrumented build compared each harmonic wall proposal with a zero-walk projection of the same target. In the eight wall-only runs, among 3,859,087 overshoots of at most 1/255 the maximum channel difference from the walk itself was 0.000264 (about 0.067 on an 8-bit scale). The maximum over all overshoots was 0.0293. All eight final mesh exports matched the uninstrumented build.

### Origin of large changes and fixed-snapshot timings

To check whether the higher `Large changes` rate (`> 0.1` in a single step) came from abrupt jumps at the spherical wall, a 2,000-step diagnostic on seed 132 (CIELAB metric, `walk = 0.00758`, sampled every 50 steps) split matched-triangle changes by whether the post-step color lay on a cube wall (`<= 1e-4` or `>= 1 - 1e-4` in any channel) and also ran pure color-only steps (motion, refract, decimate and Delaunay disabled) from the same 40 snapshots:

| Mix | Full > 0.1 | On wall (> 0.1) | Interior (> 0.1) | Full > 0.2 | Color-only > 0.1 (max Δ) |
|---|---:|---:|---:|---:|---:|
| CIELAB Rel | 0.0268% | 0.0056% | 0.0212% | 0.0090% | 0.0348% (0.475) |
| RGB Sphere | 0.0105% | 0.0062% | 0.0043% | 0.0009% | 0.0132% (0.265) |
| RGB (wall only) | 0.0544% | 0.0071% | 0.0473% | 0.0003% | 0.0164% (0.190) |

The wall contribution in `RGB (wall only)` (`0.0071%`) matches `RGB Sphere` (`0.0062%`) and `CIELAB Rel` (`0.0056%`). In pure color-only steps, `RGB (wall only)` has fewer `> 0.1` changes and a smaller peak jump (`0.190`) than `CIELAB Rel` (`0.475`), and very large jumps (`> 0.2`) are 30× rarer (`0.0003%` vs `0.0090%`). Most of the extra `> 0.1` interior weight in full steps comes from topology/sector updates relaxing across unwarped RGB gradients rather than wall discontinuities. Live WebGL verification (`RGB (wall only)` + `CIELAB`, `fast automata`, 1,804 steps, 1,753 nodes) ran with zero console/WebGL errors and smooth, varied color gradients with no corner lockup.

Interleaved fixed-snapshot Node timings (`fast_automata = true`, median ms/step across reloads of the exact same mesh so node counts are identical):

| Mix | Metric | 644-node Contours / Color / Total | 1,526-node Contours / Color / Total |
|---|---|---:|---:|
| CIELAB Rel | CIELAB | 0.410 / 1.039 / 2.551 | 1.462 / 2.840 / 9.019 |
| Oklab Sphere | Oklab Sphere | 0.539 / 0.995 / 2.753 | 1.827 / 2.777 / 9.722 |
| RGB Sphere | RGB Sphere | 0.240 / 0.812 / 1.993 | 0.905 / 2.530 / 7.447 |
| RGB Sphere | CIELAB | 0.375 / 0.851 / 2.255 | 1.315 / 2.653 / 8.234 |
| RGB (wall only) | RGB | 0.198 / 0.806 / 1.921 | 0.758 / 2.200 / 6.698 |
| RGB (wall only) | CIELAB | 0.378 / 0.842 / 2.252 | 1.486 / 2.482 / 8.185 |
| RGB (wall only) | Oklab | 0.403 / 0.854 / 2.454 | 1.401 / 2.444 / 8.352 |

### Harmonic star loop optimization (unified Pass 2a + compact Pass 2b)

The harmonic color rule (`Complex::apply_harmonic_star_color_rule`) was refactored to eliminate redundant work across all color spaces without changing the mathematical model:
- Removed the duplicate full-mesh `lap_inner_contrast` star pre-pass by computing `opp_colors` inline during the single star pass (reusing unnormalized area-weighted sector sums directly for Term 1 when `break_count >= 2` and `harmonic_weight_mode == 1`).
- Deduplicated ray vectors (`edge_vec_i`) and lengths (`sqrt`) across adjacent wedges in a star (`ac[i] = ab[i+1]` when `e->prv->j == star[i+1]`), and reused precomputed ray lengths inside `lap_along`.
- Cached `active_space` base coordinates directly in `Edge::o[0..2]` (stamped with `dstamp`), deduplicated consecutive identical premultiplied colors within each star, and shrunk `SpaceDelta` from 80 B to 48 B while only pushing touched wedges.
- Executed `lap_free`, `lap_along`, and non-contrast `lap_inner` inline in stack-local accumulators, deferring only the compact `lap_inner_contrast` contour support rays to Pass 2b.
- Added `Col::try_from_space_in_gamut()` so Pass 3 converts in-gamut CIELAB and Oklab (wall only) targets in a single transform instead of calling `lab_to_linear_rgb` / `oklab_to_linear_rgb` twice, skips zero-delta targets, and enables target deduplication when `walk == 0`.

Interleaved A/B Node timings vs `4f44729` (16 alternating rounds, `fast_automata = true`, median ms/step):

| Mix | Metric | 644-node Color (Δ) | 1,519-node Color (Δ) | 1,519-node Total (Δ) |
|---|---|---:|---:|---:|
| CIELAB Rel | CIELAB | 0.985 → 0.941 (−4.5%) | 2.369 → 1.956 (−17.5%) | 7.278 → 6.941 (−4.6%) |
| Oklab Sphere | Oklab Sphere | 1.000 → 0.908 (−9.2%) | 2.591 → 2.162 (−16.6%) | 8.443 → 8.151 (−3.5%) |
| Oklab (wall only) | Oklab | 0.956 → 0.864 (−9.6%) | 2.414 → 1.907 (−21.0%) | 7.510 → 6.856 (−8.7%) |
| Oklab (wall only) | CIELAB | 1.120 → 0.984 (−12.1%) | 2.791 → 2.067 (−25.9%) | 7.930 → 6.924 (−12.7%) |
| RGB Sphere | RGB Sphere | 0.839 → 0.767 (−8.5%) | 2.197 → 1.845 (−16.0%) | 6.389 → 6.201 (−2.9%) |
| RGB (wall only) | RGB | 0.838 → 0.762 (−9.1%) | 2.996 → 2.140 (−28.6%) | 9.000 → 7.485 (−16.8%) |
| RGB (wall only) | CIELAB | 0.857 → 0.757 (−11.7%) | 2.368 → 1.782 (−24.7%) | 7.565 → 6.860 (−9.3%) |

## Independent mixing and measurement

**Color → Mix space** (`triangulation.color_space`) controls interpolation, harmonic color increments, projection and the boundary walk. It affects interior colors too. **Color → Metric** (`triangulation.color_metric`) controls contour detection, merge thresholds and guards, brush comparisons, normal and planarity tests, and Beltrami weights. The two paths meet at stored sRGB colors. A frozen mesh therefore has the same contours at a fixed metric across all mix spaces. Once mixing runs, the resulting colors feed back into the geometry.

| Metric setting | Config value | Distance |
|---|---|---|
| Same as mix | `same` or omitted | Follow the mix space, preserving old presets |
| CIELAB | `cielab` | CIE76, shared by both CIELAB walk policies |
| Oklab | `oklab` | Euclidean Oklab × 100, without spherical distortion |
| Oklab Sphere | `oklab_sphere` | Ball distance × 50 |
| RGB Sphere | `rgb_sphere` | Ball distance × 50 |
| RGB | `rgb` | Euclidean sRGB × 100 / √3 |

Matching black-to-white spans does not make thresholds equivalent for all colors. When changing the metric, check Contour ΔE, Merge ΔE and color z-scale. The harmonic pass only reuses contour coordinates when the two spaces use the same coordinates. With different coordinates and the optional merge clamp enabled, the original quadratic intersection is invalid. The implementation checks the post-walk proposal against the original neighbors and, when needed, bisects the sRGB segment back toward the original color for 12 iterations. This keeps the accepted endpoint within the metric threshold without drawing more random numbers. It can alter the direction of a guarded step.

```bash
node scripts/test-determinism.mjs
node scripts/bench-automata.mjs --fast --space rgb_sphere --metric cielab --walk 0.02 --warmup 0 --steps 4000 --seed 132 --activity 100 --metrics
```

Mean ms/step over four Chromium runs with the small mesh protocol below, including live rendering. All started from the same 485-node state. The final node counts differ because the rules alter the trajectory.

| Mix | Metric | Harmonic | Contours | Total | Final nodes |
|---|---|---:|---:|---:|---:|
| CIELAB Rel | CIELAB | 0.859 | 0.276 | 2.027 | 652 |
| RGB Sphere | RGB Sphere | 0.710 | 0.206 | 1.761 | 594 |
| RGB Sphere | CIELAB | 0.725 | 0.266 | 1.824 | 622 |
| RGB Sphere | Oklab | 0.708 | 0.262 | 1.778 | 598 |

With RGB Sphere mixing and CIELAB measurements, the four-seed activity test below gave 0.40% near cube corners and 15.7% changing at walk 0.00758. At walk 0.02 the corresponding figures were 0.29% and 26.6%.

## Phase 2 follow-up on harmonic color and attractors

Contrast can push independently clamped RGB channels to the eight cube corners, where many colors settle and stay. The design goal is to keep the full sRGB gamut accessible and sustain motion. A spherical boundary removes the geometric corners. Overshoot can then drive a coherent tangential walk. The shape and the strength of the walk can be tested independently.

- **Oklab Sphere with fast automata** uses the verified radius prediction described below in both directions. Contour refreshes can reuse Oklab coordinates across passes and redraws if all three premultiplied sRGB inputs match exactly. Lawson invalidates the cache before using the same scratch coordinates. The key costs three doubles per half-edge in all modes. Keeping RGB authoritative preserves the existing tools, renderer and file format. Over 1,000,001 test directions the largest fast vs original channel difference was 2.37e-14 and both poles matched.
- **RGB Sphere** is available under Color → Mix space or as `triangulation.color_space = "rgb_sphere"` with either automata mode. Center premultiplied sRGB at mid-gray with `v = 2 rgb − 1`. Preserve direction and set the ball radius to the largest absolute component of v. The inverse scales the unit direction by the radius divided by its largest absolute component. Handle the center separately. Every cube face maps to the sphere. This avoids gamut searches and gamma conversions but changes the spacing of colors. Contour distances follow this mapping when Metric is set to Same as mix. Both spheres use the same tangent walk and distance scale of 50 per unit radius. The shipped config still uses CIELAB Rel.

### Browser timings

Mean milliseconds per simulation step over four runs in alternating order, Chromium with WebGL on RTX 4080, seed 132, fast automata, live rendering without PNG export. Display draws follow the browser cadence. Each test started from the same exported state within its mesh group after 200 or 8 warmup steps in CIELAB Rel. The config mesh had 485 nodes at the switch and ran 250 timed steps. The saved torus had 14,881 nodes at the switch and ran 12. The previous binary was the first Phase 2 implementation.

| Space | Config mix | Config contours | Config total | Torus mix | Torus contours | Torus total |
|---|---:|---:|---:|---:|---:|---:|
| Previous Oklab Sphere | 0.883 | 0.779 | 2.674 | 55.60 | 44.40 | 186.13 |
| Oklab Sphere | 0.812 | 0.378 | 2.133 | 52.98 | 25.69 | 150.42 |
| RGB Sphere | 0.746 | 0.218 | 1.894 | 49.60 | 19.40 | 139.45 |
| CIELAB Rel | 0.854 | 0.280 | 2.028 | 50.27 | 22.35 | 146.01 |

The two Oklab implementations produced byte-identical final screenshots on both workloads. Most of the saving came from contour conversion and frame preparation. In a separate Node check, reloading the same 20 small snapshots six times each gave median harmonic times of 0.927, 0.859, 0.745 and 0.908 ms in table order. RGB Sphere ended the browser runs with 594 and 13,539 nodes vs 649 and 13,622 for Oklab. The timing advantage can disappear on longer runs as mesh sizes diverge.

### Color activity

Use the Node harness after building WASM. Vary `--space`, `--seed` and `--walk` independently. Sampling packs two adjacent frames outside the step timer. Leave `--activity` off when benchmarking speed.

```bash
node scripts/bench-automata.mjs --fast --warmup 0 --steps 4000 --seed 132 --space rgb_sphere --walk 0.02 --activity 100 --metrics
```

Mean of the last ten samples (steps 3100–4000) for each of seeds 132–135. Each triangle contributes its area once, split equally between corners, excluding periodic duplicates. Near a cube corner means every channel is within 0.05 of either endpoint. Effective bins is the exponential of Shannon entropy in an 8×8×8 sRGB histogram. Changing means a channel changed by more than 1/255 in one step, restricted to triangles with matching ID and ordered node IDs (about 90% by area). These measure corner colors before rasterization. A larger changing fraction can include jitter. The cube control used a temporary build with centered sRGB and independent channel clipping without a walk.

| Space | Walk | Near cube corners | Effective bins | Changing |
|---|---:|---:|---:|---:|
| Clipped RGB cube | 0 | 78.42% | 9.1 | 9.3% |
| CIELAB Rel | 0.00758 | 0.32% | 84.8 | 18.6% |
| Oklab Sphere | 0.00758 | 0.74% | 72.6 | 14.5% |
| Oklab Sphere | 0.05 | 0.38% | 66.3 | 37.7% |
| RGB Sphere | 0 | 0.26% | 87.1 | 11.3% |
| RGB Sphere | 0.00758 | 0.18% | 85.8 | 12.1% |
| RGB Sphere | 0.02 | 0.18% | 91.4 | 28.4% |
| RGB Sphere | 0.05 | 0.21% | 87.5 | 50.1% |
| RGB Sphere | 0.5 | 0.29% | 114.4 | 84.5% |

Over the last 1,000 steps of 12,000-step runs with seeds 132 and 133 at walk 0.00758, corner weights were 0.37% for RGB Sphere and 0.78% for Oklab Sphere. Changing fractions were 13.8% and 17.3%. These checks would reveal collapse to the cube corners but cannot exclude all local attractors.

## Phase 2 on top of `05464a7`

Enable **fast automata** in the Automata panel, or set `triangulation.fast_automata` to `true`. The shipped config stays in Phase 1 mode. The switch affects subsequent steps. To compare runs, restart from the same mesh and seed. Turning the switch off mid-run cannot undo divergence.

### Changes and limits

- Concur and Consec keep their existing motion solvers. Their Phase 1 costs were similar. Both modes retain the exact integer predicates, torus shifts, synchronous color snapshot and original alpha and walk rules. Refraction and short-edge merging still run every enabled step.
- For mean-value weights that only need the half-angle tangent, select the stable half-angle identity from the dot product sign. Keep the angular cap and use the original trigonometry wherever angles are needed, including one-line tips.
- For CIELAB and CIELAB Rel harmonic projection, two nearby samples predict a crossing of the sRGB cube. Accept a bin on the original ten-bisection grid only after checking both endpoints. Otherwise run the original search. This reuses the 65×65 table. The original Phase 2 version kept the previous OklabSphere search. See the follow-up above.
- On a torus with color-only contours, a fresh jump above twice Merge ΔE rules out any common mean within tolerance of both corners. A jump above Merge ΔE also rules out a constrained diagonal flip. Changed stars fall back to the full tests.
- Delaunay retains sweep order, shares failed tests between twins, revisits changed quads and retries blocked torus diagonals. It stops after at most eight sweeps per step. Some work can carry over to the next step. A separate local queue gave similar timings and changed the flip order earlier, so the ordered version was retained. Manual Delaunay commands still use the original solver.

### Reproduction

```bash
npm run build:wasm -- --clean
node scripts/bench-automata.mjs --no-fast --profile --metrics --steps 200
node scripts/bench-automata.mjs --fast --profile --metrics --steps 200
node scripts/bench-automata.mjs --fast --warmup 0 --steps 2000 --seed 132 --verify-each
for seed in $(seq 132 147); do
  for mode in --no-fast --fast; do
    node scripts/bench-automata.mjs "$mode" --warmup 0 --steps 2000 --seed "$seed" --metrics
  done
done
g++ -std=c++17 -O3 -ffunction-sections -Wl,--gc-sections -Iwasm/src -Iwasm/include \
  scripts/test-gamut.cpp wasm/src/common/color.cpp -o .wasm-build/test-gamut
.wasm-build/test-gamut
```

Use `--no-fast` with `--reference` for Phase 1 parity. `--verify-each` checks the mesh and packed surface after every step including warmup. Keep it off for timing. The two Delaunay violation counts measure positive in-circle tests before checking color continuity, planarity or torus restrictions, so constrained meshes can legitimately have nonzero counts.

### Measurements

Median ms/step of three fresh Node processes per column, alternating order, five warmup steps, seed 132, Concur, `--profile --metrics`. Measurements exclude rendering, export and final checks. The last column compares modes within the same build.

| Mesh | Initial nodes | Timed steps | Phase 1 binary | Fast off | Fast on | Time saved |
|---|---:|---:|---:|---:|---:|---:|
| Config | 396 | 200 | 1.929 | 1.945 | 1.511 | 22% |
| Small | 2,414 | 200 | 10.310 | 10.312 | 8.651 | 16% |
| Large | 25,659 | 12 | 171.075 | 159.094 | 145.509 | 9% |
| Local `data/frames/run-20261215-132555.qua` | 17,461 | 12 | 113.653 | 103.047 | 84.312 | 18% |

On the config run, harmonic color went from 0.968 to 0.740 ms, decimation from 0.150 to 0.048 ms and Delaunay from 0.226 to 0.133 ms. The two larger cases have high variance during rapid decimation. Large ranged from 150–195 ms off and 140–154 ms on. All four short comparisons matched final node counts, both Delaunay violation counts and the five visual metrics to reported precision.

### Visual and numerical checks

Each value below averages the final frame of 16 generated runs per mode, seeds 132–147, 2,000 steps each. The harness counts triangles once across seam copies and weights corner statistics by triangle area. Brightness is the mean of sRGB channels, chroma is their range, and gradient is mean Euclidean sRGB distance along triangle sides. Contour length is in mesh units. These are diagnostics for changes in appearance.

| Metric | Fast off | Fast on |
|---|---:|---:|
| Nodes | 1,053 | 1,047 |
| Total contour length | 7,197,851 | 7,225,490 |
| Brightness | 0.450 | 0.453 |
| Chroma | 0.478 | 0.456 |
| Gradient | 0.689 | 0.694 |
| Near black or white (all channels below 0.02 or above 0.98) | 0.001% | 0.015% |

Individual trajectories diverged. Seed 132 ended with 922 vs 1,279 nodes. Both browser renders still showed curved contours and smooth interior gradients. The lower mean chroma merits watching on longer runs. Seed 147 accounted for most of the near-pole weight in fast mode. This sample cannot establish long-term equivalence.

The standalone test compared 2,000,001 CIELAB projections including both poles. The poles matched exactly and the largest sRGB channel difference was 1.44e-14 or less. All 24 Phase 1 regression cases matched with fast mode off. All 24 fast cases passed mesh and color checks. Per-step checks also passed on 2,000 fast config steps and 1,000 fast OklabSphere steps.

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
- **Color spaces (`wasm/src/common/color.h`, `color.cpp`):**
  - `Col::OklabSphere` (`1`): Radial bijection from the Oklab sRGB gamut onto the unit ball $B^3$ (65×65 octahedral LUT + 10-step bisection polish) with overshoot-proportional tangent walk (`SphereWalk` / sector-coherent `SphereWalkGuide`).
  - `Col::RgbSphere` (`3`) maps sRGB radially to the unit ball with the same overshoot walk as Oklab Sphere.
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
