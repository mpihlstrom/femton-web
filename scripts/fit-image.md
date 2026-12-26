# Fitting an image with Femton

## Web import

Build with `npm run build:wasm` and start `npm run dev`. Under **Mesh → Image import**, select **Optimized**. To reproduce the Eclipse experiment choose **Original**, **8 px** and **32** iterations, then load `data/eclipse.jpg`. The mode selects Edge rendering on completion. Node and Tri views average the fitted corner colors.

Max dim controls the sampled target resolution, capped at 1024 px for this mode. Cell size controls the approximate spacing on that target. The grid rounds the number of cells per axis to the nearest integer while preserving the target aspect ratio. With zero iterations the geometry stays fixed and colors are still fitted independently per triangle. Positive iteration counts enable constant-budget redistribution, diagonal swaps and kinetic descent. The replacement limit per iteration is one twelfth of the cell count rounded down, with a minimum of one.

The worker uses a separate WASM instance. Changing an import setting restarts the fit for the current image. Cancel leaves the previous mesh in place. The result passes through the same 8-bit .qua serialization as manual export and import. Browser image decoding and floating point differences can change the optimization trajectory relative to the CLI. Run `node scripts/test-fit-web.mjs` to test without an image file.

## Command line

Run from the repository root with Bash, g++ (C++17 and OpenMP), GNU xargs and ImageMagick 6. The offline executable links Femton's native mesh, Consec and state code.

```bash
bash scripts/fit-image.sh data/eclipse.jpg data/my-fit/eclipse 16 32 3600 kinetic
node scripts/test-fit.mjs data/my-fit/*.qua
```

The first command builds under `.wasm-build/fit` and writes the optimized mesh and preview as `eclipse.qua` and `eclipse.png`. The `-grid` files show the initial geometry with optimal colors. Use a fresh prefix to keep previous runs. The second command checks the files against the existing web build (run `npm run build:wasm` first if absent). For viewing use planar projection, Edge colors, no edges or contours overlaid, and no blur.

Arguments after the output prefix are the grid cell width in pixels (must divide both dimensions), iterations, budget, and mode. The budget counts extra interior nodes over the whole run, except in `redistribute` where it caps replacement pairs per iteration. The script defaults to eight OpenMP threads. Override with `OMP_NUM_THREADS`.

| Mode | Position search | Topology choices |
|---|---|---|
| fixed | Bounded descent | No flips. Use zero extra nodes to keep connectivity fixed. |
| diagonal | Bounded descent | Also try convex diagonal swaps scored by local image error. |
| kinetic | Bounded descent with one transverse crossing per move | Also test the post-crossing patch and commit accepted moves through Consec. |
| redistribute | Same as kinetic | Pair an interior edge collapse with a centroid split elsewhere. |

## Objective and limits

Each opaque sRGB pixel is a constant unit square. Minimize the area integral of squared RGB error before quantizing. Triangle/pixel clipping gives exact target moments up to floating point error. For each channel the local Gram matrix is area/12 times identity plus the all-ones matrix, with the same scale on both terms. The solver enforces the unit box using a scalar root search when the unconstrained optimum is out of bounds.

On a fixed branch, the derivative of the minimized objective is the partial shape derivative at the optimal colors. It includes both the deformation of the affine field and the flux of the squared residual across a moving edge. The latter is integrated by two-point Gaussian quadrature on each pixel segment. At grid-aligned edges either one-sided derivative may be relevant. Backtracking tests the true loss at integer coordinates. The step direction is normalized per node. The image boundary is pinned.

Each iteration may add centroids in high-error triangles, then tests disjoint swaps and moves batches of nonadjacent vertices. Tiny or inverted proposals, multiple crossings and collisions are excluded. The prototype does not optimize the complete rendering pipeline or backpropagate through event order. It may settle at a local optimum. The PNG preview uses area means of the quantized mesh, so its pixel PSNR measures a different quantity from the loss. Neither measurement includes WebGL filtering.

## Eclipse experiment

| Cell | Iterations | Additional nodes | Mode | Triangles | Integrated loss | Pixel PSNR |
|---:|---:|---:|---|---:|---:|---:|
| 16 | 0 (baseline) | 0 | initial grid | 2400 | 8632.43 | 20.33 |
| 16 | 24 | 0 | fixed | 2400 | 6733.15 | 21.59 |
| 16 | 24 | 0 | diagonal | 2400 | 6243.62 | 21.95 |
| 16 | 24 | 0 | kinetic | 2400 | 6242.45 | 21.95 |
| 8 | 0 (baseline) | 0 | initial grid | 9600 | 5584.56 | 22.33 |
| 16 | 32 | 3600 | kinetic | 9600 | 2880.80 | 26.11 |
| 8 | 32 | 9600 | kinetic | 28800 | 1649.15 | 29.40 |

Each invocation checks six shape derivatives by centered differences and exercises one Consec flip in a synthetic image. In the latter test the inherited affine patch agrees exactly at contact. Re-optimizing the two resulting triangles lowers the local loss from 48.249 to 11.276. Even if the transported colors are continuous, minimizing over new independent corner colors can make the reduced loss jump. Compare candidate topologies explicitly.

## Constant node count

```bash
bash scripts/fit-image.sh data/eclipse.jpg data/my-fit/base 8 32 0 kinetic
bash scripts/fit-image.sh data/eclipse.jpg data/my-fit/paired 8 32 400 redistribute
node scripts/test-fit.mjs data/my-fit/{base,paired}{-grid,}.qua
```

Before moving nodes, score each possible centroid split and each interior node's cheapest valid collapse onto a floating neighbor. Refit the affected triangles for both estimates. Reject collapses with extra common neighbors or nonpositive or tiny surviving triangles. Greedily pair low costs with high gains, keeping their neighborhoods disjoint. Each accepted pair must reduce integrated loss. After the batch, check the predicted total gain against a full refit. Each iteration also checks the mesh budget. The pair count includes repeated replacements over time.

| Nodes | Triangles | Iterations | Pair limit per iteration | Total pairs | Integrated loss | Pixel PSNR (dB) |
|---:|---:|---:|---:|---:|---:|---:|
| 1271 | 2400 | 24 | 0 | 0 | 6242.45 | 21.95 |
| 1271 | 2400 | 48 | 0 | 0 | 6135.01 | 22.04 |
| 1271 | 2400 | 24 | 100 | 621 | 4755.38 | 23.32 |
| 4941 | 9600 | 32 | 0 | 0 | 3783.44 | 24.51 |
| 4941 | 9600 | 64 | 0 | 0 | 3745.38 | 24.56 |
| 4941 | 9600 | 32 | 400 | 2391 | 2653.06 | 26.46 |

Zero-limit rows use `kinetic`. Each group starts on the same grid (cell widths 16 and 8 respectively). The earlier growing 9600-triangle mesh has only 4871 nodes because it starts with fewer boundary nodes. These runs measure image fidelity on Eclipse. There is no penalty for thin triangles beyond the area threshold.
