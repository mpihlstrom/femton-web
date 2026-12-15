# femton-web

WebAssembly + WebGL 2 port of **femton** (edge-semantic triangulation painter).

## Architecture

- **WASM Core (`wasm/src/`)**: C++ triangulation engine (`Complex`, `Concur`, `Consec`, `KineticDelaunay`, `Hybrid`, `Sederberg DDT`, `Contour`, `Brush`, `Selecttool`, `Cameratool`, `Colorpicker`, `.qua` binary `State`), compiled with Emscripten to `public/femton.wasm` + `public/femton.js`.
- **Exact Big-Integer Predicates (`wasm/include/mpir/mpir.h`)**: Lightweight 640-bit stack-allocated drop-in replacement for MPIR's `mpz_*` subset (`add`, `sub`, `mul`, `mul_si`, `sgn`) so `Concur` mode runs natively in WASM with zero external dependencies and zero heap allocations.
- **WebGL 2 Renderer (`src/renderer/`)**: Direct GLSL ES 3.00 port of all 7 active OpenGL render passes (`surface`, `edges`, `control_net`, `nodes`, `gaussian_h`, `gaussian_v`, `painting`, `composition`) with MRT framebuffers, `R32UI` object picking, and FBO readback for `blend` and `colorpicker`.
- **UI & File Support (`index.html`, `src/main.ts`, `src/style.css`)**: Sidebar controls, keyboard shortcuts (`B`, `X`, `C`, `R`, `A`, `Y`, `T`, `S`, `Q`, `Shift+Q`, `U`, `N`, `P`, `0`, `F3`–`F8`), PNG export + per-step `Run` PNG recording (`data/frames/`), image import (`Pixel quads` / `Pixel centers`), and `.qua` save/load/drag-and-drop.

## Setup & Commands (Linux / WSL Ubuntu & Windows)

### Prerequisites
- **Node.js** 18+ (`npm install`)
- **Emscripten (`em++`)** — either on `PATH` or installed via `emsdk` (`~/emsdk` on Linux/WSL or `C:\emsdk` on Windows):

```bash
# Ubuntu / WSL Ubuntu (if emsdk is not already installed)
git clone https://github.com/emscripten-core/emsdk.git ~/emsdk
cd ~/emsdk && ./emsdk install latest && ./emsdk activate latest
```

### Build & Run

```bash
# 1. Install JS dependencies
npm install

# 2. Compile C++ core to WebAssembly (auto-detects em++ / ~/emsdk / C:\emsdk)
npm run build:wasm

# 3. Start local dev server (http://localhost:5173/)
npm run dev

# 4. Production build (outputs to dist/)
npm run build
```

> **WSL Ubuntu tip:** Clone the repository inside the Linux filesystem (e.g. `~/femton-web`) rather than `/mnt/c/...` for fast file watching and fast C++/Vite builds. `npm run dev` binds port `5173`, which WSL2 automatically forwards to `http://localhost:5173/` in your Windows browser.

## Experimental torus

Select **Triangulation → Torus** or **Mesh → Preset → rand20.qua · Torus**.
Changing topology loads a fresh rand20 mesh and replaces the current scene.
Save edits first. The original planar preset stays unchanged.

The torus joins opposite boundary nodes, including the four corners, leaving
400 nodes and 800 triangles. Each directed edge stores a translation by whole
periods. The twin has the opposite translation and the three translations
around a face sum to zero. This lets local operations use planar coordinates
even when a triangle crosses a seam.

**Preview 3 × 3** repeats the view on screen. PNG output remains a single
view. Torus meshes use version 5 of the .qua format to preserve translations.
Use this branch to reopen them. Planar saves still use version 4.

Run `npm run build:wasm` and then `node scripts/test-torus.mjs` to check the
topology, automata modes, brush operations and save/load round trips.

## Repeating an automata run

Set **Automata → Walk seed** (0–4294967295, default 0), then use **R**
to reload the source mesh. Compare runs at the same iteration with the
same settings and build. **Q** pauses and resumes the sequence, and
**Shift+Q** advances it one step. Changing the seed restarts the drift
sequence on the current mesh. The seed affects Oklab Sphere clamp drift
only when Sphere walk is positive and the color leaves the unit sphere.

The config stores `triangulation.sphere_seed`. A .qua file stores the mesh
without the random generator state. Loading a saved mesh starts a fresh
sequence from the configured seed.

After building WASM, run `node scripts/test-determinism.mjs` to compare
exported meshes step by step with and without intervening redraws and
random brush color changes.

## Experimental zoom torus

Select **Triangulation → Zoom** to load three connected square rings with
1,440 nodes and 2,880 triangles. Each ring covers one octave (a doubling)
and has its own half-edge colors. The mesh repeats after all the octaves.
Nodes crossing a seam change octave while keeping local coordinates in the
same range. The renderer repeats the full mesh down to subpixel size.

- Set **Octaves** (1–8) and **Cells per side** (4–64), then click
  **Rebuild zoom mesh**. This replaces the current mesh. Save edits first.
  One octave and 20 cells per side restore the original layout. Config
  fields are `triangulation.zoom_octaves` and `triangulation.zoom_side`.
- Drag **Zoom** or use the scroll wheel. With three octaves the image
  repeats at 8×. With four it repeats at 16×.
- **Preview zoom** plays at 24 frames per second. **Frames per octave**
  defaults to 120, so three octaves give 360 frames and 15 seconds per
  cycle. The config field is `triangulation.zoom_frames`.
- **Sync zoom with Run (Q)** is enabled by default. **Q** starts and pauses
  both from the current phase. **Shift+Q** advances both one step. The first
  PNG uses the starting phase and each subsequent step advances one frame.
  Disable sync to hold the zoom fixed during Run. Preview stops when Run or
  Step starts. Save the preference with `triangulation.zoom_sync`.
  Turn off **save png** for a dry run.
- **Export cycle** pauses the automaton and writes exactly one cycle of the
  current mesh at the selected PNG resolution. The final duplicate frame
  is omitted. Output goes into a new subdirectory of the selected folder
  or `data/frames` on Vite. Cancelling leaves completed files in place.
- **R** restores the starting mesh. Multi-octave meshes and custom
  resolutions use .qua version 7. The original single-ring layout still
  reads and writes version 6.
  Choose `"load": "zoom"` in the config to start with the generated ring.

Zoom uses Consec. Brush and pincers editing are unavailable in this mode.
To protect the missing center, the solver skips individual displacements
longer than 45% of the node's distance to the origin. Integer coordinates
are snapped to a fine grid so they can be halved across the seam.

After building WASM, run `node scripts/test-zoom.mjs` to exercise all four
rules and .qua round trips. The geometry checks include edge pairing,
positive face orientation and coverage of one full scale period.
