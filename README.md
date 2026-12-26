# femton-web

WebAssembly + WebGL 2 port of **femton** (edge-semantic triangulation painter).

Open **Mesh → Image import → Open Mesh Studio** or visit `/fit.html` to fit an image to a node budget or an error tolerance. See [Mesh Studio and image fitting](scripts/fit-image.md) for examples and PNG sequence export.

## Architecture

- **WASM Core (`wasm/src/`)**: C++ triangulation engine (`Complex`, `Concur`, `Consec`, `KineticDelaunay`, `Hybrid`, `Sederberg DDT`, `Contour`, `Brush`, `Selecttool`, `Cameratool`, `Colorpicker`, `.qua` binary `State`), compiled with Emscripten to `public/femton.wasm` + `public/femton.js`.
- **Exact Big-Integer Predicates (`wasm/include/mpir/mpir.h`)**: Lightweight 640-bit stack-allocated drop-in replacement for MPIR's `mpz_*` subset (`add`, `sub`, `mul`, `mul_si`, `sgn`) so `Concur` mode runs natively in WASM with zero external dependencies and zero heap allocations.
- **WebGL 2 Renderer (`src/renderer/`)**: Direct GLSL ES 3.00 port of all 7 active OpenGL render passes (`surface`, `edges`, `control_net`, `nodes`, `gaussian_h`, `gaussian_v`, `painting`, `composition`) with MRT framebuffers, `R32UI` object picking, and FBO readback for `blend` and `colorpicker`.
- **UI & File Support (`index.html`, `src/main.ts`, `src/style.css`)**: Sidebar controls, keyboard shortcuts (`B`, `X`, `C`, `R`, `A`, `Y`, `T`, `S`, `Q`, `Shift+Q`, `U`, `N`, `P`, `0`, `F3`–`F8`), PNG export + per-step `Run` PNG recording (`data/frames/`), image import (`Pixel quads` / `Pixel centers` / `Optimized`), and `.qua` save/load/drag-and-drop.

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
