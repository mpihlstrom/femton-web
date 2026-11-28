# femton-web

WebAssembly + WebGL 2 port of **femton** (edge-semantic triangulation painter).

## Architecture

- **WASM Core (`wasm/src/`)**: Original C++ triangulation engine (`Complex`, `Concur`, `Consec`, `Contour`, `Brush`, `Selecttool`, `Cameratool`, `Colorpicker`, `.qua` binary `State`), compiled with Emscripten to `public/femton.wasm` + `public/femton.js`.
- **Exact Big-Integer Predicates (`wasm/include/mpir/mpir.h`)**: Lightweight 640-bit stack-allocated drop-in replacement for MPIR's `mpz_*` subset (`add`, `sub`, `mul`, `mul_si`, `sgn`) so `Concur` mode runs natively in WASM with zero external dependencies and zero heap allocations.
- **WebGL 2 Renderer (`src/renderer/`)**: Direct GLSL ES 3.00 port of all 7 active OpenGL render passes (`surface`, `edges`, `control_net`, `nodes`, `gaussian_h`, `gaussian_v`, `painting`, `composition`) with MRT framebuffers, `R32UI` object picking, and FBO readback for `blend` and `colorpicker`.
- **UI & File Support (`index.html`, `src/main.ts`, `src/style.css`)**: Familiar sidebar layout, keyboard shortcuts (`B`, `X`, `C`, `R`, `A`, `Y`, `T`, `Q`, `U`, `N`, `P`, `0`, `F3`–`F8`), PNG export, and full `.qua` save/load/drag-and-drop compatibility with the Qt desktop app.

## Commands

```powershell
# Recompile C++ core to WebAssembly (uses C:\emsdk)
npm run build:wasm

# Start local dev server
npm run dev

# Production build (outputs to dist/)
npm run build
```
