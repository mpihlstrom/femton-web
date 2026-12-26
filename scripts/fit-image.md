# Fitting an image with Femton

Run from the repository root with Bash, g++ (C++17 and OpenMP), GNU xargs and ImageMagick 6. The offline executable links Femton's native mesh, Consec and state code. The web app requires no changes.

```bash
bash scripts/fit-image.sh data/eclipse.jpg data/my-fit/eclipse 16 32 3600 kinetic
node scripts/test-fit.mjs data/my-fit/*.qua
```

The first command builds under `.wasm-build/fit` and writes the optimized mesh and preview as `eclipse.qua` and `eclipse.png`. The `-grid` files show the initial geometry with optimal colors. Use a fresh prefix to keep previous runs. The second command checks the files against the existing web build (run `npm run build:wasm` first if absent). For viewing use planar projection, Edge colors, no edges or contours overlaid, and no blur.

Arguments after the output prefix are the grid cell width in pixels (must divide both dimensions), iterations, additional interior node budget, and mode. The script defaults to eight OpenMP threads. Override with `OMP_NUM_THREADS`.

| Mode | Position search | Topology choices |
|---|---|---|
| fixed | Bounded descent | No flips. Use zero extra nodes to keep connectivity fixed. |
| diagonal | Bounded descent | Also try convex diagonal swaps scored by local image error. |
| kinetic | Bounded descent with one transverse crossing per move | Also test the post-crossing patch and commit accepted moves through Consec. |

## Objective and limits

Each opaque sRGB pixel is a constant unit square. Minimize the area integral of squared RGB error before quantizing. Triangle/pixel clipping gives exact target moments up to floating point error. For each channel the local Gram matrix is area/12 times identity plus the all-ones matrix, with the same scale on both terms. The solver enforces the unit box using a scalar root search when the unconstrained optimum is out of bounds.

On a fixed branch, the derivative of the minimized objective is the partial shape derivative at the optimal colors. It includes both the deformation of the affine field and the flux of the squared residual across a moving edge. The latter is integrated by two-point Gaussian quadrature on each pixel segment. At grid-aligned edges either one-sided derivative may be relevant. Backtracking tests the true loss at integer coordinates. The step direction is normalized per node. The image boundary is pinned.

Each iteration may add centroids in high-error triangles, then tests disjoint swaps and moves batches of nonadjacent vertices. Tiny or inverted proposals, multiple crossings and collisions are excluded. This prototype does not remove nodes, optimize the complete rendering pipeline or backpropagate through event order. It may settle at a local optimum. The PNG preview uses area means of the quantized mesh, so its pixel PSNR measures a different quantity from the loss. Neither measurement includes WebGL filtering.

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
