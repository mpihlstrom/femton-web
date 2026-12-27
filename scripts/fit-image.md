# Fitting an image with Femton

## Mesh Studio

After `npm install`, `npm run build:wasm` and `npm run dev`, open `/fit.html`. The app starts with Eclipse. Browse or drop another image to replace it. Set width and height before starting. The aspect lock uses the original dimensions. Transparent pixels are composited onto black. Original restores the full size. The initial preview fits the longest side into 1024 px. You can manually select up to 4096 px per dimension and 4,194,304 pixels total.

Cell size controls the starting grid. At 1 px each pixel is an independent quad with two triangles. The node count includes the image boundary and excludes the four padding nodes. A 640 × 480 image with 1 px cells uses 308,321 nodes, close to the 320,000 node limit. Large runs can require several hundred MB. Reduce the input dimensions or increase the cell size if needed.

| Mode | Behavior |
|---|---|
| Target node count | Grow by the largest predicted reduction of integrated loss among valid centroid splits, or shrink by the least costly valid edge collapses. Stop at the requested count. Try 9600 with 8 px cells to grow and 4 px to shrink. |
| Refine & decimate | Split above **Max local error** and remove nodes where all new triangles meet **Collapse tolerance**. Both operations can happen in the same iteration. |
| Refine to error limit | Start on pixel boundaries and split edges of the worst offending triangles at pixel lines. Each split also updates the neighboring face. Stop when every triangle passes. |
| Decimate within tolerance | Start with a grid that meets the tolerance (try 1 px). Reject a collapse if any newly formed triangle would exceed the limit. Stop when no candidate passes. |
| Redistribute nodes | Keep the count fixed and pair splits and collapses as in the original optimized importer. |

**Area weighting** controls every local error test in the three error-based modes. For triangle area A in resized pixels squared and integrated squared RGB residual E (channels in [0,1]), the score is `255 × sqrt(E / (3A)) × A^(α/2)`. All measurements use fitted colors before rounding. The readout shows the largest triangle score. Image RMSE always uses total loss and total image area.

- **0** restores the original triangle RMSE on a 0–255 scale.
- **0.5** multiplies triangle RMSE by the fourth root of area.
- **1** (default) gives `255 × sqrt(E / 3)`. The squared scores add up across the mesh. Scores can exceed 255.

For positive weights, triangles smaller than one pixel in area count less and larger ones count more. Splitting a triangle can lower the maximum even with unchanged image RMSE. Retune the limits after changing weight or resolution. The weight applies to refinement, collapse checks, moves and flips. It leaves the global objective and node-budget modes unchanged.

Try **Refine & decimate** with 8 px cells, max local error 20 and collapse tolerance 12. A gap between the thresholds discourages repeated splitting and collapse in the same place. Collapse tolerance must be no greater than the upper limit. It tests the new triangles immediately after a proposed collapse. Subsequent position and diagonal optimization uses the upper limit. The combined run continues after reaching the upper limit until a step has no node edits or a stopping limit intervenes. This is a local stopping rule. Further geometry changes might allow additional collapses.

**Optimize positions and diagonals** is available in all modes. After structural edits it runs image-driven flips and position descent with Consec. In error-based modes each proposed move or flip must reduce integrated loss and keep every replacement face within the active upper bound. Standalone decimation uses its tolerance as this bound. A sweep temporarily leaves a ring around unresolved triangles alone so neighboring edits cannot keep redirecting pending splits. Refinement with optimization enabled can perform up to four split passes per step within the requested edit budget. The combined method protects split vertices and their neighbors from collapse until the refinement limit has been met. The live edit counts include kinetic crossings among flips.

A border node may collapse along the boundary. Corners stay fixed. All strategies are greedy. The status reports an unmet goal when iteration, geometry or node limits intervene.

Set **Edits per iteration** to slow down structural changes, e.g. 10 for ten insertions or removals per frame. An empty field uses automatic batching. Redistribution counts replacement pairs. The cap excludes position and diagonal changes. **Max iterations** set to zero gives the initial color fit only. Pause waits for a complete frame. Step advances one iteration, Finish exports the current mesh and Cancel discards unfinished work.

Frame 00000 shows the color-fitted grid. Every iteration produces the next frame at the chosen image dimensions using pixel area averages of the fitted 8-bit colors. The Mesh preview toggle is independent of **Include mesh in frames**. With the Vite dev server, write directly to `data/frames/fit-<timestamp>/frame_00000.png` and subsequent numbered PNGs. The ZIP option works in production too. It retains the whole sequence until download, so prefer direct disk output for long runs. Save .qua exports the last mesh for import in Femton.

Run `node scripts/test-studio.mjs` after rebuilding WASM to check both target directions, refinement to zero error, tolerance checks, constant-budget fitting, rendering and .qua round trips.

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
