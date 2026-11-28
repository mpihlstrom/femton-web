import './style.css';
import {
  BrushAction,
  FemtonEngine,
  MoveMode,
  ToolId,
  type ToolIdValue,
} from './wasm/engine';
import { FemtonRenderer, type RenderSettings } from './renderer/pipeline';

function rgbToHex(r: number, g: number, b: number): string {
  const c = (v: number) =>
    Math.max(0, Math.min(255, Math.round(v * 255)))
      .toString(16)
      .padStart(2, '0');
  return `#${c(r)}${c(g)}${c(b)}`;
}

function hexToRgb(hex: string): [number, number, number] {
  const m = /^#?([0-9a-f]{6})$/i.exec(hex);
  if (!m) return [1, 1, 1];
  const n = parseInt(m[1], 16);
  return [((n >> 16) & 255) / 255, ((n >> 8) & 255) / 255, (n & 255) / 255];
}

async function boot() {
  const canvas = document.getElementById('gl-canvas') as HTMLCanvasElement;
  const canvasWrap = document.getElementById('canvas-wrap') as HTMLDivElement;

  const statusMode = document.getElementById('status-mode') as HTMLSpanElement;
  const statusStats = document.getElementById('status-stats') as HTMLSpanElement;
  const statusFlips = document.getElementById('status-flips') as HTMLSpanElement;
  const statusZoom = document.getElementById('status-zoom') as HTMLSpanElement;

  const inputColor = document.getElementById('input-color') as HTMLInputElement;
  const colorSwatch = document.getElementById('color-swatch') as HTMLSpanElement;
  const sliderBlend = document.getElementById('slider-blend') as HTMLInputElement;
  const sliderRadius = document.getElementById('slider-radius') as HTMLInputElement;
  const sliderContrast = document.getElementById('slider-contrast') as HTMLInputElement;
  const sliderGaussian = document.getElementById('slider-gaussian') as HTMLInputElement;
  const selectPreset = document.getElementById('select-preset') as HTMLSelectElement;
  const inputFileQua = document.getElementById('input-file-qua') as HTMLInputElement;

  const engine = await FemtonEngine.create();
  const renderer = new FemtonRenderer(canvas);

  const settings: RenderSettings = {
    surface: true,
    gaussian: true,
    painting: true,
    nodes: false,
    edges: false,
    controlNet: false,
    lineWidth: 1.0,
    pointSize: 1.0,
    gaussianSize: 10.0,
    minGaussianQ: 0.0,
    contrastScale: 25.0,
    drawCursor: false,
  };

  let meshNeedsUpload = true;
  let frameNeedsRender = true;
  let lastPointerX = 0;
  let lastPointerY = 0;
  let hasPointer = false;

  const syncColorUI = () => {
    const [r, g, b] = engine.getBrushColor();
    const hex = rgbToHex(r, g, b);
    inputColor.value = hex;
    colorSwatch.style.backgroundColor = hex;
  };

  const syncModeUI = () => {
    const mode = engine.getMoveMode();
    document.getElementById('mode-concur')?.classList.toggle('active', mode === MoveMode.Concur);
    document.getElementById('mode-consec')?.classList.toggle('active', mode === MoveMode.Consec);
    document.getElementById('mode-delaunay')?.classList.toggle('active', mode === MoveMode.KineticDelaunay);
    document.getElementById('mode-hybrid')?.classList.toggle('active', mode === MoveMode.Hybrid);

    if (mode === MoveMode.Concur) statusMode.textContent = 'Mode: Concur (grad 2 exact)';
    else if (mode === MoveMode.Consec) statusMode.textContent = 'Mode: Consec';
    else if (mode === MoveMode.KineticDelaunay) statusMode.textContent = 'Mode: Kinetic Delaunay (grad 4 exact)';
    else statusMode.textContent = 'Mode: Hybrid (Delaunay + Edge-Semantic)';
  };

  const syncToolUI = () => {
    const cur = engine.getTool();
    document.querySelectorAll<HTMLButtonElement>('.tool-btn').forEach((btn) => {
      btn.classList.toggle('active', Number(btn.dataset.tool) === cur);
    });
    sliderRadius.value = String(Math.round(engine.getCursorRadius() * 1000));
  };

  const syncStatsUI = () => {
    const stats = engine.getStats();
    const flips = engine.getFlipStats();
    const cam = engine.getCamera();
    statusStats.textContent = `Nodes: ${stats.nodes} · Trigons: ${stats.trigons}`;
    statusFlips.textContent = `Flips: ${flips.totalDelaunay} Del · ${flips.totalCollinear} Col`;
    statusZoom.textContent = `Zoom: ${cam.zoom.toFixed(2)}×`;
  };

  const markDirty = (meshChanged = true) => {
    if (meshChanged) meshNeedsUpload = true;
    frameNeedsRender = true;
  };

  const resizeCanvas = () => {
    const rect = canvasWrap.getBoundingClientRect();
    const avail = Math.max(200, Math.floor(Math.min(rect.width - 24, rect.height - 24)));
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const px = Math.floor(avail * dpr);

    canvas.style.width = `${avail}px`;
    canvas.style.height = `${avail}px`;
    if (canvas.width !== px || canvas.height !== px) {
      canvas.width = px;
      canvas.height = px;
      renderer.resize(px, px);
      engine.setScreenSize(px, px);
      markDirty(false);
    }
  };

  resizeCanvas();
  window.addEventListener('resize', resizeCanvas);

  const loadPresetUrl = async (url: string) => {
    try {
      const base = new URL(import.meta.env.BASE_URL, window.location.href);
      const res = await fetch(new URL(url, base).href);
      if (!res.ok) return false;
      const buf = new Uint8Array(await res.arrayBuffer());
      const ok = engine.loadQua(buf);
      if (ok) {
        engine.resetView();
        markDirty(true);
        syncStatsUI();
      }
      return ok;
    } catch {
      return false;
    }
  };

  // Load default preset (matching C:\femton\src\config.json "load": "out")
  const loadedDefault = await loadPresetUrl('presets/out.qua');
  if (!loadedDefault) {
    selectPreset.value = 'new';
  }

  syncColorUI();
  syncModeUI();
  syncToolUI();

  // Helper: map client coords to canvas pixel coords
  const getCanvasCoords = (e: PointerEvent | WheelEvent): [number, number] => {
    const rect = canvas.getBoundingClientRect();
    const scaleX = canvas.width / rect.width;
    const scaleY = canvas.height / rect.height;
    return [(e.clientX - rect.left) * scaleX, (e.clientY - rect.top) * scaleY];
  };

  const prepareBlendBufferIfNeeded = () => {
    if (engine.needsBlendBuffer()) {
      const { width, height } = renderer.getSize();
      const target = engine.getBlendBufferView(width, height);
      renderer.readBlendBufferInto(target, settings);
    }
  };

  canvas.addEventListener('contextmenu', (e) => e.preventDefault());

  canvas.addEventListener('pointerenter', (e) => {
    settings.drawCursor = true;
    const [x, y] = getCanvasCoords(e);
    lastPointerX = x;
    lastPointerY = y;
    hasPointer = true;
    engine.pointerMove(x, y, 0, 0);
    markDirty(false);
  });

  canvas.addEventListener('pointerleave', () => {
    settings.drawCursor = false;
    hasPointer = false;
    markDirty(false);
  });

  canvas.addEventListener('pointerdown', (e) => {
    if (e.button !== 0 && e.button !== 2) return;
    canvas.setPointerCapture(e.pointerId);
    const [x, y] = getCanvasCoords(e);
    lastPointerX = x;
    lastPointerY = y;
    hasPointer = true;

    let pickedId = 0;
    let coordU = 0.3333;
    let coordV = 0.3333;

    const tool = engine.getTool();
    if (tool === ToolId.Pincers) {
      const pick = renderer.pickAt(x, y, settings);
      pickedId = pick.id;
      coordU = pick.coordU;
      coordV = pick.coordV;
    } else if (tool === ToolId.Colorpicker) {
      const [r, g, b, a] = renderer.pickColorAt(x, y, settings);
      engine.setPickColor(r, g, b, a);
    } else if (tool === ToolId.Brush && (engine.getBrushActions() & BrushAction.Blend)) {
      const { width, height } = renderer.getSize();
      const target = engine.getBlendBufferView(width, height);
      renderer.readBlendBufferInto(target, settings);
    }

    engine.pointerDown(e.button, x, y, pickedId, coordU, coordV);
    if (tool === ToolId.Colorpicker) syncColorUI();
    markDirty(true);
  });

  canvas.addEventListener('pointermove', (e) => {
    const [x, y] = getCanvasCoords(e);
    const dx = hasPointer ? x - lastPointerX : 0;
    const dy = hasPointer ? y - lastPointerY : 0;
    lastPointerX = x;
    lastPointerY = y;
    hasPointer = true;

    const btns = engine.getMouseButtons();
    const active = btns.left || btns.right;

    if (active) {
      const tool = engine.getTool();
      if (tool === ToolId.Colorpicker) {
        const [r, g, b, a] = renderer.pickColorAt(x, y, settings);
        engine.setPickColor(r, g, b, a);
      } else {
        prepareBlendBufferIfNeeded();
      }
      engine.pointerMove(x, y, dx, dy);
      if (tool === ToolId.Colorpicker) syncColorUI();
      markDirty(tool !== ToolId.Camera);
    } else {
      engine.pointerMove(x, y, dx, dy);
      markDirty(false);
    }
  });

  const handlePointerUp = (e: PointerEvent) => {
    if (e.button !== 0 && e.button !== 2) return;
    if (canvas.hasPointerCapture(e.pointerId)) {
      canvas.releasePointerCapture(e.pointerId);
    }
    const [x, y] = getCanvasCoords(e);
    engine.pointerUp(e.button, x, y);
    markDirty(false);
  };

  canvas.addEventListener('pointerup', handlePointerUp);
  canvas.addEventListener('pointercancel', handlePointerUp);

  canvas.addEventListener(
    'wheel',
    (e) => {
      e.preventDefault();
      // Browser deltaY < 0 means scroll up; Qt angleDelta.y > 0 means scroll up
      engine.wheel(-e.deltaY * 1.2);
      sliderRadius.value = String(Math.round(engine.getCursorRadius() * 1000));
      markDirty(false);
    },
    { passive: false }
  );

  // Drag & drop .qua onto canvas
  canvasWrap.addEventListener('dragover', (e) => {
    e.preventDefault();
    canvasWrap.classList.add('drag-over');
  });
  canvasWrap.addEventListener('dragleave', () => {
    canvasWrap.classList.remove('drag-over');
  });
  canvasWrap.addEventListener('drop', async (e) => {
    e.preventDefault();
    canvasWrap.classList.remove('drag-over');
    const file = e.dataTransfer?.files?.[0];
    if (!file) return;
    const buf = new Uint8Array(await file.arrayBuffer());
    if (engine.loadQua(buf)) {
      engine.resetView();
      markDirty(true);
    }
  });

  // UI wiring
  document.querySelectorAll<HTMLButtonElement>('.tool-btn').forEach((btn) => {
    btn.addEventListener('click', () => {
      engine.setTool(Number(btn.dataset.tool) as ToolIdValue);
      syncToolUI();
      markDirty(false);
    });
  });

  document.getElementById('btn-reset')?.addEventListener('click', () => {
    engine.resetView();
    markDirty(false);
  });

  inputColor.addEventListener('input', () => {
    const [r, g, b] = hexToRgb(inputColor.value);
    engine.setBrushColor(r, g, b, 1.0);
    colorSwatch.style.backgroundColor = inputColor.value;
  });

  document.getElementById('btn-random-color')?.addEventListener('click', () => {
    engine.randomBrushColor();
    syncColorUI();
  });

  sliderBlend.addEventListener('input', () => {
    const v = 1.0 - Number(sliderBlend.value) / 1000.0;
    engine.setBlendDistTh(v);
  });

  sliderRadius.addEventListener('input', () => {
    engine.setCursorRadius(Number(sliderRadius.value) / 1000.0);
    markDirty(false);
  });

  const actionMap: Record<string, number> = {
    blend: BrushAction.Blend,
    drop: BrushAction.Drop,
    rub: BrushAction.Rub,
    push: BrushAction.Push,
    timer: BrushAction.Timer,
    contrast: BrushAction.Contrast,
    blur: BrushAction.Blur,
    smooth: BrushAction.Smooth,
  };

  document.querySelectorAll<HTMLInputElement>('input[data-action]').forEach((cb) => {
    cb.addEventListener('change', () => {
      const bit = actionMap[cb.dataset.action!];
      if (bit) engine.toggleBrushAction(bit);
    });
  });

  document.getElementById('mode-concur')?.addEventListener('click', () => {
    engine.setMoveMode(MoveMode.Concur);
    syncModeUI();
    syncStatsUI();
  });
  document.getElementById('mode-consec')?.addEventListener('click', () => {
    engine.setMoveMode(MoveMode.Consec);
    syncModeUI();
    syncStatsUI();
  });
  document.getElementById('mode-delaunay')?.addEventListener('click', () => {
    engine.setMoveMode(MoveMode.KineticDelaunay);
    syncModeUI();
    syncStatsUI();
  });
  document.getElementById('mode-hybrid')?.addEventListener('click', () => {
    engine.setMoveMode(MoveMode.Hybrid);
    syncModeUI();
    syncStatsUI();
  });

  document.getElementById('btn-delaunay')?.addEventListener('click', () => {
    engine.delaunify(true);
    markDirty(true);
  });
  document.getElementById('btn-automata')?.addEventListener('click', () => {
    engine.automata();
    markDirty(true);
  });
  document.getElementById('btn-randomize')?.addEventListener('click', () => {
    engine.randomize();
    markDirty(true);
  });

  // Layers
  const bindLayer = (id: string, key: keyof Pick<RenderSettings, 'surface' | 'gaussian' | 'painting' | 'nodes' | 'edges' | 'controlNet'>) => {
    const el = document.getElementById(id) as HTMLInputElement;
    el.checked = settings[key];
    el.addEventListener('change', () => {
      settings[key] = el.checked;
      markDirty(false);
    });
    return el;
  };
  const cbSurface = bindLayer('layer-surface', 'surface');
  const cbGaussian = bindLayer('layer-gaussian', 'gaussian');
  const cbPainting = bindLayer('layer-painting', 'painting');
  const cbNodes = bindLayer('layer-nodes', 'nodes');
  const cbEdges = bindLayer('layer-edges', 'edges');
  const cbMesh = bindLayer('layer-mesh', 'controlNet');

  sliderContrast.addEventListener('input', () => {
    settings.contrastScale = Number(sliderContrast.value);
    markDirty(false);
  });
  sliderGaussian.addEventListener('input', () => {
    settings.gaussianSize = Number(sliderGaussian.value);
    markDirty(false);
  });

  // Painting export / save / load / presets / new
  const exportPng = () => {
    renderer.render(engine, settings, false);
    const link = document.createElement('a');
    link.download = `femton-${Date.now()}.png`;
    link.href = canvas.toDataURL('image/png');
    link.click();
    renderer.render(engine, settings, true);
  };

  document.getElementById('btn-render-png')?.addEventListener('click', exportPng);

  document.getElementById('btn-save-qua')?.addEventListener('click', () => {
    const data = engine.exportQua();
    if (!data) return;
    const blob = new Blob([data.buffer as ArrayBuffer], { type: 'application/octet-stream' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `femton-${Date.now()}.qua`;
    a.click();
    URL.revokeObjectURL(url);
  });

  document.getElementById('btn-load-qua')?.addEventListener('click', () => {
    inputFileQua.click();
  });

  inputFileQua.addEventListener('change', async () => {
    const file = inputFileQua.files?.[0];
    if (!file) return;
    const buf = new Uint8Array(await file.arrayBuffer());
    if (engine.loadQua(buf)) {
      engine.resetView();
      markDirty(true);
    }
    inputFileQua.value = '';
  });

  selectPreset.addEventListener('change', async () => {
    const val = selectPreset.value;
    if (val === 'new') {
      engine.newCanvas();
      engine.resetView();
      markDirty(true);
    } else {
      await loadPresetUrl(val);
    }
  });

  document.getElementById('btn-new-canvas')?.addEventListener('click', () => {
    engine.newCanvas();
    engine.resetView();
    selectPreset.value = 'new';
    markDirty(true);
  });

  // Keyboard shortcuts (matching C:\femton\src\input.cpp & window.cpp)
  window.addEventListener('keydown', (e) => {
    if (e.target instanceof HTMLInputElement || e.target instanceof HTMLSelectElement) return;

    switch (e.key) {
      case 'b':
      case 'B':
        engine.setTool(ToolId.Brush);
        syncToolUI();
        markDirty(false);
        break;
      case 'x':
      case 'X':
        engine.setTool(ToolId.Pincers);
        syncToolUI();
        markDirty(false);
        break;
      case 'c':
      case 'C':
        engine.setTool(ToolId.Camera);
        syncToolUI();
        markDirty(false);
        break;
      case 'r':
      case 'R':
        engine.randomBrushColor();
        syncColorUI();
        break;
      case '0':
        engine.resetView();
        markDirty(false);
        break;
      case 'a':
      case 'A': {
        const order = [MoveMode.Concur, MoveMode.Consec, MoveMode.KineticDelaunay, MoveMode.Hybrid];
        const idx = order.indexOf(engine.getMoveMode());
        engine.setMoveMode(order[(idx + 1) % order.length]);
        syncModeUI();
        syncStatsUI();
        break;
      }
      case 'y':
      case 'Y':
        engine.delaunify(true);
        markDirty(true);
        break;
      case 't':
      case 'T':
        engine.delaunify(false);
        markDirty(true);
        break;
      case 'u':
      case 'U':
        engine.randomize();
        markDirty(true);
        break;
      case 'q':
      case 'Q':
        engine.automata();
        markDirty(true);
        break;
      case 'n':
      case 'N':
        engine.newCanvas();
        engine.resetView();
        selectPreset.value = 'new';
        markDirty(true);
        break;
      case 'p':
      case 'P':
        exportPng();
        break;
      case '+':
      case '=':
        settings.lineWidth *= 1.1;
        markDirty(false);
        break;
      case '-':
        settings.lineWidth = Math.max(0.1, settings.lineWidth / 1.1);
        markDirty(false);
        break;
      case 'F3':
        e.preventDefault();
        settings.surface = cbSurface.checked = !settings.surface;
        markDirty(false);
        break;
      case 'F4':
        e.preventDefault();
        settings.gaussian = cbGaussian.checked = !settings.gaussian;
        markDirty(false);
        break;
      case 'F5':
        e.preventDefault();
        settings.painting = cbPainting.checked = !settings.painting;
        markDirty(false);
        break;
      case 'F6':
        e.preventDefault();
        settings.nodes = cbNodes.checked = !settings.nodes;
        markDirty(false);
        break;
      case 'F7':
        e.preventDefault();
        settings.edges = cbEdges.checked = !settings.edges;
        markDirty(false);
        break;
      case 'F8':
        e.preventDefault();
        settings.controlNet = cbMesh.checked = !settings.controlNet;
        markDirty(false);
        break;
    }
  });

  // Main render & brush timer loop
  let lastTimerMs = 0;
  const tick = (now: number) => {
    const btns = engine.getMouseButtons();
    if ((btns.left || btns.right) && now - lastTimerMs >= 33) {
      lastTimerMs = now;
      if (engine.getTool() === ToolId.Brush && (engine.getBrushActions() & BrushAction.Timer)) {
        prepareBlendBufferIfNeeded();
        engine.timerTick();
        markDirty(true);
      }
    }

    if (meshNeedsUpload) {
      const frame = engine.prepareFrame();
      renderer.uploadMesh(
        frame.surfaceBytes,
        frame.surfaceVertexCount,
        frame.edgesBytes,
        frame.edgesVertexCount
      );
      meshNeedsUpload = false;
      frameNeedsRender = true;
      syncStatsUI();
    }

    if (frameNeedsRender) {
      renderer.render(engine, settings, true);
      frameNeedsRender = false;
      syncStatsUI();
    }

    requestAnimationFrame(tick);
  };

  requestAnimationFrame(tick);
}

boot().catch((err) => {
  console.error('Failed to boot femton-web:', err);
  document.body.innerHTML = `<pre style="color:#f66;padding:24px;white-space:pre-wrap;">Failed to start femton-web:\n${String(err)}</pre>`;
});
