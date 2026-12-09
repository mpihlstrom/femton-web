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
  const sliderMix = document.getElementById('slider-mix') as HTMLInputElement;
  const valMix = document.getElementById('val-mix') as HTMLElement;
  const sliderMixContour = document.getElementById('slider-mix-contour') as HTMLInputElement;
  const valMixContour = document.getElementById('val-mix-contour') as HTMLElement;
  const sliderSmooth = document.getElementById('slider-smooth') as HTMLInputElement;
  const valSmooth = document.getElementById('val-smooth') as HTMLElement;
  const sliderRule = document.getElementById('slider-rule') as HTMLInputElement;
  const valRule = document.getElementById('val-rule') as HTMLElement;
  const sliderDiffuse = document.getElementById('slider-diffuse') as HTMLInputElement;
  const valDiffuse = document.getElementById('val-diffuse') as HTMLElement;
  const sliderRadius = document.getElementById('slider-radius') as HTMLInputElement;
  const sliderContourCol = document.getElementById('slider-contour-col') as HTMLInputElement;
  const valContourCol = document.getElementById('val-contour-col') as HTMLElement;
  const sliderMergeCol = document.getElementById('slider-merge-col') as HTMLInputElement;
  const valMergeCol = document.getElementById('val-merge-col') as HTMLElement;
  const sliderMergeCos = document.getElementById('slider-merge-cos') as HTMLInputElement;
  const valMergeCos = document.getElementById('val-merge-cos') as HTMLElement;
  const sliderRefractLen = document.getElementById('slider-refract-len') as HTMLInputElement;
  const valRefractLen = document.getElementById('val-refract-len') as HTMLElement;
  const sliderMinEdge = document.getElementById('slider-min-edge') as HTMLInputElement;
  const valMinEdge = document.getElementById('val-min-edge') as HTMLElement;
  const sliderContrast = document.getElementById('slider-contrast') as HTMLInputElement;
  const sliderGaussian = document.getElementById('slider-gaussian') as HTMLInputElement;
  const selectPreset = document.getElementById('select-preset') as HTMLSelectElement;
  const inputFileQua = document.getElementById('input-file-qua') as HTMLInputElement;
  const selectImage = document.getElementById('select-image') as HTMLSelectElement;
  const selectMaxDim = document.getElementById('select-max-dim') as HTMLSelectElement;
  const selectImageMode = document.getElementById('select-image-mode') as HTMLSelectElement;
  const inputFileImage = document.getElementById('input-file-image') as HTMLInputElement;

  let loadedImgElement: HTMLImageElement | null = null;

  const engine = await FemtonEngine.create();
  const renderer = new FemtonRenderer(canvas);

  const settings: RenderSettings = {
    surface: true,
    gaussian: false,
    painting: false,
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

  let autoIterate = false;
  let currentRunId = '';
  let savedFramesInRun = 0;
  let pendingSaveFrame = false;
  let savingFrame = false;
  let customFrameDirHandle: any = null;

  const btnRunAutomata = document.getElementById('btn-run-automata') as HTMLButtonElement;
  const cbSaveFrames = document.getElementById('cb-save-frames') as HTMLInputElement;
  const btnPickFrameDir = document.getElementById('btn-pick-frame-dir') as HTMLButtonElement;
  const statusHint = document.getElementById('status-hint') as HTMLElement;
  const defaultStatusHint = statusHint?.textContent || '';

  const makeRunId = () => {
    const d = new Date();
    const p2 = (n: number) => String(n).padStart(2, '0');
    return `run-${d.getFullYear()}${p2(d.getMonth() + 1)}${p2(d.getDate())}-${p2(d.getHours())}${p2(d.getMinutes())}${p2(d.getSeconds())}`;
  };

  const syncRunUI = () => {
    btnRunAutomata.textContent = autoIterate
      ? (cbSaveFrames.checked ? `Stop (${savedFramesInRun})` : 'Stop')
      : 'Run';
    btnRunAutomata.classList.toggle('active', autoIterate);
  };

  const toggleAutoIterate = () => {
    autoIterate = !autoIterate;
    if (autoIterate) {
      currentRunId = makeRunId();
      savedFramesInRun = 0;
      if (cbSaveFrames.checked) {
        pendingSaveFrame = true;
        frameNeedsRender = true;
      }
    } else {
      pendingSaveFrame = false;
    }
    syncRunUI();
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
    const iter = engine.getIterationCount();
    statusStats.textContent = `Iter: ${iter} · Nodes: ${stats.nodes} · Trigons: ${stats.trigons}`;
    statusFlips.textContent = `Flips: ${flips.totalDelaunay} Del · ${flips.totalCollinear} Col`;
    statusZoom.textContent = `Zoom: ${cam.zoom.toFixed(2)}×`;
  };

  const markDirty = (meshChanged = true) => {
    if (meshChanged) meshNeedsUpload = true;
    frameNeedsRender = true;
  };

  const resizeCanvas = () => {
    const rect = canvasWrap.getBoundingClientRect();
    const availW = Math.max(200, rect.width - 24);
    const availH = Math.max(200, rect.height - 24);
    const cam = engine.getCamera();
    const aspect = cam.canvasY > 0 ? cam.canvasX / cam.canvasY : 1.0;

    let cssW = availW;
    let cssH = availW / aspect;
    if (cssH > availH) {
      cssH = availH;
      cssW = availH * aspect;
    }
    cssW = Math.max(160, Math.floor(cssW));
    cssH = Math.max(160, Math.floor(cssH));

    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const pxW = Math.max(1, Math.floor(cssW * dpr));
    const pxH = Math.max(1, Math.floor(cssH * dpr));

    canvas.style.width = `${cssW}px`;
    canvas.style.height = `${cssH}px`;
    if (canvas.width !== pxW || canvas.height !== pxH) {
      canvas.width = pxW;
      canvas.height = pxH;
      renderer.resize(pxW, pxH);
      engine.setScreenSize(pxW, pxH);
      markDirty(false);
    }
  };

  resizeCanvas();
  window.addEventListener('resize', resizeCanvas);

  const loadImageElement = (url: string): Promise<HTMLImageElement> =>
    new Promise((resolve, reject) => {
      const img = new Image();
      img.crossOrigin = 'anonymous';
      img.onload = () => resolve(img);
      img.onerror = () => reject(new Error(`Failed to load image: ${url}`));
      img.src = url;
    });

  const sampleImageToRgba = (img: HTMLImageElement, maxDim: number): { rgba: Uint8Array; width: number; height: number } => {
    let w = img.naturalWidth;
    let h = img.naturalHeight;
    if (maxDim > 0 && Math.max(w, h) > maxDim) {
      const scale = maxDim / Math.max(w, h);
      w = Math.max(2, Math.round(w * scale));
      h = Math.max(2, Math.round(h * scale));
    }
    const off = document.createElement('canvas');
    off.width = w;
    off.height = h;
    const ctx = off.getContext('2d')!;
    ctx.imageSmoothingEnabled = true;
    ctx.imageSmoothingQuality = 'high';
    ctx.drawImage(img, 0, 0, w, h);
    const imgData = ctx.getImageData(0, 0, w, h);
    return { rgba: new Uint8Array(imgData.data.buffer), width: w, height: h };
  };

  const applyLoadedImage = () => {
    if (!loadedImgElement) return;
    autoIterate = false;
    syncRunUI();
    const maxDim = Number(selectMaxDim.value) || 0;
    const meshMode: 0 | 1 = Number(selectImageMode.value) === 1 ? 1 : 0;
    const { rgba, width, height } = sampleImageToRgba(loadedImgElement, maxDim);
    if (engine.loadImage(rgba, width, height, meshMode)) {
      resizeCanvas();
      markDirty(true);
      syncStatsUI();
    }
  };

  const loadImageUrl = async (relUrl: string) => {
    const base = new URL(import.meta.env.BASE_URL, window.location.href);
    const fullUrl = new URL(relUrl, base).href;
    loadedImgElement = await loadImageElement(fullUrl);
    applyLoadedImage();
  };

  const loadImageFile = async (file: File) => {
    const url = URL.createObjectURL(file);
    try {
      loadedImgElement = await loadImageElement(url);
      selectImage.value = '';
      applyLoadedImage();
    } finally {
      URL.revokeObjectURL(url);
    }
  };

  const loadPresetUrl = async (url: string) => {
    try {
      const base = new URL(import.meta.env.BASE_URL, window.location.href);
      const res = await fetch(new URL(url, base).href);
      if (!res.ok) return false;
      const buf = new Uint8Array(await res.arrayBuffer());
      const ok = engine.loadQua(buf);
      if (ok) {
        loadedImgElement = null;
        selectImage.value = '';
        engine.resetView();
        resizeCanvas();
        markDirty(true);
        syncStatsUI();
      }
      return ok;
    } catch {
      return false;
    }
  };

  // Load default startup scene (presets/rand20.qua), falling back to rand.qua / cameraman.bmp / out.qua
  let loadedDefault = await loadPresetUrl('presets/rand20.qua');
  if (loadedDefault) {
    selectPreset.value = 'presets/rand20.qua';
  } else {
    try {
      await loadImageUrl('images/cameraman.bmp');
      selectImage.value = 'images/cameraman.bmp';
      loadedDefault = true;
    } catch {
      loadedDefault = await loadPresetUrl('presets/out.qua');
      if (loadedDefault) selectPreset.value = 'presets/out.qua';
    }
  }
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
    if (file.type.startsWith('image/') || /\.(png|jpe?g|webp|bmp|gif)$/i.test(file.name)) {
      await loadImageFile(file);
      return;
    }
    const buf = new Uint8Array(await file.arrayBuffer());
    if (engine.loadQua(buf)) {
      loadedImgElement = null;
      selectImage.value = '';
      engine.resetView();
      resizeCanvas();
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

  const syncMixIntensity = () => {
    const v = Number(sliderMix.value) / 1000.0;
    valMix.textContent = v.toFixed(3);
    engine.setMixIntensity(v);
  };
  sliderMix.addEventListener('input', syncMixIntensity);
  syncMixIntensity();

  const syncMixContour = () => {
    const v = Number(sliderMixContour.value) / 1000.0;
    valMixContour.textContent = v.toFixed(3);
    engine.setMixContour(v);
  };
  sliderMixContour.addEventListener('input', syncMixContour);
  syncMixContour();

  const syncSmoothScale = () => {
    const v = Number(sliderSmooth.value) / 1000.0;
    valSmooth.textContent = v.toFixed(3);
    engine.setSmoothScale(v);
  };
  sliderSmooth.addEventListener('input', syncSmoothScale);
  syncSmoothScale();

  const syncRuleScale = () => {
    const v = Number(sliderRule.value) / 1000.0;
    valRule.textContent = v.toFixed(2);
    engine.setRuleScale(v);
  };
  sliderRule.addEventListener('input', syncRuleScale);
  syncRuleScale();

  const syncDiffuse = () => {
    const v = Number(sliderDiffuse.value) / 1000.0;
    valDiffuse.textContent = v.toFixed(2);
    engine.setDiffuseRate(v);
  };
  sliderDiffuse.addEventListener('input', syncDiffuse);
  syncDiffuse();

  sliderRadius.addEventListener('input', () => {
    engine.setCursorRadius(Number(sliderRadius.value) / 1000.0);
    markDirty(false);
  });

  const actionMap: Record<string, number> = {
    blend: BrushAction.Blend,
    mix: BrushAction.Mix,
    drop: BrushAction.Drop,
    rub: BrushAction.Rub,
    push: BrushAction.Push,
    timer: BrushAction.Timer,
    contrast: BrushAction.Contrast,
    blur: BrushAction.Blur,
    smooth: BrushAction.Smooth,
    rule: BrushAction.Rule,
  };

  document.querySelectorAll<HTMLInputElement>('input[data-action]').forEach((cb) => {
    cb.addEventListener('change', () => {
      const bit = actionMap[cb.dataset.action!];
      if (bit) engine.toggleBrushAction(bit);
    });
  });

  const cbNormSmooth = document.getElementById('cb-norm-smooth') as HTMLInputElement;
  cbNormSmooth.addEventListener('change', () => {
    engine.setNormSmooth(cbNormSmooth.checked);
  });
  engine.setNormSmooth(cbNormSmooth.checked);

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
  document.getElementById('btn-sederberg')?.addEventListener('click', () => {
    engine.sederberg(true);
    markDirty(true);
  });
  document.getElementById('btn-automata')?.addEventListener('click', () => {
    engine.automata();
    markDirty(true);
  });
  btnRunAutomata.addEventListener('click', toggleAutoIterate);
  syncRunUI();

  const btnAutoBfs = document.getElementById('auto-mode-bfs') as HTMLButtonElement;
  const btnAutoWall = document.getElementById('auto-mode-wall') as HTMLButtonElement;
  const btnAutoChaos = document.getElementById('auto-mode-chaos') as HTMLButtonElement;
  const syncAutomataModeUI = () => {
    const m = engine.getAutomataMode();
    btnAutoBfs?.classList.toggle('active', m === 0);
    btnAutoWall?.classList.toggle('active', m === 1);
    btnAutoChaos?.classList.toggle('active', m === 2);
  };
  btnAutoBfs?.addEventListener('click', () => {
    engine.setAutomataMode(0);
    syncAutomataModeUI();
  });
  btnAutoWall?.addEventListener('click', () => {
    engine.setAutomataMode(1);
    syncAutomataModeUI();
  });
  btnAutoChaos?.addEventListener('click', () => {
    engine.setAutomataMode(2);
    syncAutomataModeUI();
  });
  syncAutomataModeUI();

  const selectTipMode = document.getElementById('select-tip-mode') as HTMLSelectElement;
  const syncTipMode = () => {
    const mode = Math.max(0, Math.min(3, Number(selectTipMode.value) || 0)) as 0 | 1 | 2 | 3;
    engine.setTipMode(mode);
  };
  selectTipMode?.addEventListener('change', syncTipMode);
  if (selectTipMode) syncTipMode();

  const btnReverseFlow = document.getElementById('btn-reverse-flow') as HTMLButtonElement;
  const syncReverseFlowUI = () => {
    const rev = engine.getReverseFlow();
    btnReverseFlow.textContent = rev ? 'Spin ↻' : 'Spin ↺';
    btnReverseFlow.classList.toggle('active', rev);
  };
  btnReverseFlow.addEventListener('click', () => {
    engine.setReverseFlow(!engine.getReverseFlow());
    syncReverseFlowUI();
  });
  syncReverseFlowUI();

  const cbProcRefract = document.getElementById('cb-proc-refract') as HTMLInputElement;
  const cbProcBlend = document.getElementById('cb-proc-blend') as HTMLInputElement;
  const cbProcDecimate = document.getElementById('cb-proc-decimate') as HTMLInputElement;
  const cbProcDelaunay = document.getElementById('cb-proc-delaunay') as HTMLInputElement;
  const cbProcSederberg = document.getElementById('cb-proc-sederberg') as HTMLInputElement;
  const cbProcMix = document.getElementById('cb-proc-mix') as HTMLInputElement;
  const syncProcessFlags = () => {
    engine.setProcessFlags(
      cbProcRefract.checked,
      cbProcBlend.checked,
      cbProcDecimate.checked,
      cbProcDelaunay.checked,
      cbProcSederberg.checked,
      cbProcMix.checked
    );
  };
  cbProcRefract.addEventListener('change', syncProcessFlags);
  cbProcBlend.addEventListener('change', syncProcessFlags);
  cbProcDecimate.addEventListener('change', syncProcessFlags);
  cbProcDelaunay.addEventListener('change', syncProcessFlags);
  cbProcSederberg.addEventListener('change', syncProcessFlags);
  cbProcMix.addEventListener('change', syncProcessFlags);
  syncProcessFlags();
  const expColorThreshold = (sliderVal: number): number => {
    const u = sliderVal / 1000.0;
    // Exponential scale for CIELAB CIE76 ΔE: u=0 -> 0.0, u in (0, 1] -> 0.1 * 1000^u (0.10 .. 100.0 ΔE)
    // Default sliderVal = 492 -> 3.00 ΔE (perceptual contour/merge threshold)
    return u <= 0 ? 0.0 : 0.1 * Math.pow(1000.0, u);
  };
  const fmtColorThreshold = (v: number): string => {
    if (v === 0) return '0.00';
    if (v < 10) return v.toFixed(2);
    return v.toFixed(1);
  };

  const syncContourCol = (redraw: boolean) => {
    const v = expColorThreshold(Number(sliderContourCol.value));
    valContourCol.textContent = fmtColorThreshold(v);
    engine.setColorDistTh(v);
    if (redraw) markDirty(true);
  };
  sliderContourCol.addEventListener('input', () => syncContourCol(true));
  syncContourCol(false);

  const syncMergeCol = () => {
    const v = expColorThreshold(Number(sliderMergeCol.value));
    valMergeCol.textContent = fmtColorThreshold(v);
    engine.setMergeColorDistTh(v);
  };
  sliderMergeCol.addEventListener('input', syncMergeCol);
  syncMergeCol();

  const syncMergeCos = () => {
    const u = Number(sliderMergeCos.value) / 1000.0;
    // Inverted exponential scale: u=1 -> 1.0000, u in [0, 1) -> 1 - 1e-4 * 3000^(1 - u)  (0.700 .. 0.9999)
    const v = u >= 1.0 ? 1.0 : 1.0 - 1e-4 * Math.pow(3000.0, 1.0 - u);
    valMergeCos.textContent = v >= 0.99 ? v.toFixed(4) : v.toFixed(3);
    engine.setMergeCosThresh(v);
  };
  sliderMergeCos.addEventListener('input', syncMergeCos);
  syncMergeCos();

  const syncRefractLen = () => {
    const u = Number(sliderRefractLen.value) / 1000.0;
    // Exponential scale in pixels: 0.10 px .. 10.0 px (default u=0.651 -> 2.00 px = 2018 UnitsPerPixel * 2)
    const v = 0.1 * Math.pow(100.0, u);
    valRefractLen.textContent = `${v.toFixed(2)} px`;
    engine.setRefractLen(v);
  };
  sliderRefractLen.addEventListener('input', syncRefractLen);
  syncRefractLen();

  const syncMinEdge = () => {
    const u = Number(sliderMinEdge.value) / 1000.0;
    // Exponential Euclidean distance in pixels: 0 -> 0.000 px, (0, 1] -> 0.002 * 1500^u (0.002 .. 3.00 px)
    // Default sliderVal = 55 -> ~0.0030 px (~1 unit at 334 units/px)
    const v = u <= 0 ? 0.0 : 0.002 * Math.pow(1500.0, u);
    const fmt = v === 0 ? '0.000' : v < 0.01 ? v.toFixed(4) : v < 0.1 ? v.toFixed(3) : v.toFixed(2);
    valMinEdge.textContent = `${fmt} px`;
    engine.setMinEdgeLen(v);
  };
  sliderMinEdge.addEventListener('input', syncMinEdge);
  syncMinEdge();

  document.getElementById('btn-purge')?.addEventListener('click', () => {
    engine.process();
    markDirty(true);
  });

  document.getElementById('btn-randomize')?.addEventListener('click', () => {
    engine.randomize();
    markDirty(true);
  });

  // Layers
  const btnRenderNode = document.getElementById('render-col-node') as HTMLButtonElement;
  const btnRenderEdge = document.getElementById('render-col-edge') as HTMLButtonElement;
  const btnRenderTri = document.getElementById('render-col-tri') as HTMLButtonElement;
  const syncRenderColorModeUI = () => {
    const m = engine.getColorRenderMode();
    btnRenderNode.classList.toggle('active', m === 0);
    btnRenderEdge.classList.toggle('active', m === 1);
    btnRenderTri.classList.toggle('active', m === 2);
  };
  btnRenderNode.addEventListener('click', () => {
    engine.setColorRenderMode(0);
    syncRenderColorModeUI();
    markDirty(true);
  });
  btnRenderEdge.addEventListener('click', () => {
    engine.setColorRenderMode(1);
    syncRenderColorModeUI();
    markDirty(true);
  });
  btnRenderTri.addEventListener('click', () => {
    engine.setColorRenderMode(2);
    syncRenderColorModeUI();
    markDirty(true);
  });
  syncRenderColorModeUI();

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
  const canvasToPngBlob = (): Promise<Blob | null> =>
    new Promise((resolve) => {
      renderer.render(engine, settings, false);
      canvas.toBlob((blob) => {
        renderer.render(engine, settings, true);
        resolve(blob);
      }, 'image/png');
    });

  const saveCurrentCanvasFrame = async (iter: number): Promise<void> => {
    const blob = await canvasToPngBlob();
    if (!blob) return;
    const runId = currentRunId || makeRunId();
    const name = `frame_${String(iter).padStart(4, '0')}.png`;

    try {
      if (customFrameDirHandle) {
        const subDir = await customFrameDirHandle.getDirectoryHandle(runId, { create: true });
        const fileHandle = await subDir.getFileHandle(name, { create: true });
        const writable = await fileHandle.createWritable();
        await writable.write(blob);
        await writable.close();
        savedFramesInRun++;
        if (statusHint) statusHint.textContent = `Saved ${customFrameDirHandle.name}/${runId}/${name} (${savedFramesInRun} png)`;
        syncRunUI();
        return;
      }

      const res = await fetch(`/api/save-frame?run=${encodeURIComponent(runId)}&name=${encodeURIComponent(name)}`, {
        method: 'POST',
        headers: { 'Content-Type': 'image/png' },
        body: blob,
      });
      if (res.ok) {
        const data = await res.json();
        savedFramesInRun++;
        if (statusHint) statusHint.textContent = `Saved ${data.path} (${savedFramesInRun} png)`;
        syncRunUI();
        return;
      }
    } catch (err) {
      console.warn('Direct frame save failed, falling back to download:', err);
    }

    // Fallback (e.g. static build without dev server or custom directory)
    const url = URL.createObjectURL(blob);
    const link = document.createElement('a');
    link.download = `${runId}_${name}`;
    link.href = url;
    link.click();
    URL.revokeObjectURL(url);
    savedFramesInRun++;
    if (statusHint) statusHint.textContent = `Downloaded ${runId}_${name} (${savedFramesInRun} png)`;
    syncRunUI();
  };

  const exportPng = () => {
    renderer.render(engine, settings, false);
    const link = document.createElement('a');
    link.download = `femton-${Date.now()}.png`;
    link.href = canvas.toDataURL('image/png');
    link.click();
    renderer.render(engine, settings, true);
  };

  document.getElementById('btn-render-png')?.addEventListener('click', exportPng);

  btnPickFrameDir?.addEventListener('click', async () => {
    const picker = (window as unknown as { showDirectoryPicker?: () => Promise<any> }).showDirectoryPicker;
    if (!picker) {
      if (statusHint) statusHint.textContent = 'Folder picker not supported in this browser — using data/frames/ on dev server';
      return;
    }
    try {
      customFrameDirHandle = await picker();
      btnPickFrameDir.textContent = customFrameDirHandle.name.slice(0, 10);
      btnPickFrameDir.title = `Saving Run PNG frames to: ${customFrameDirHandle.name}/<run>/`;
      btnPickFrameDir.classList.add('active');
      if (statusHint) statusHint.textContent = `Frame output folder: ${customFrameDirHandle.name}/`;
    } catch {
      // User cancelled picker
    }
  });

  cbSaveFrames?.addEventListener('change', () => {
    if (!cbSaveFrames.checked) {
      pendingSaveFrame = false;
      if (statusHint) statusHint.textContent = defaultStatusHint;
    } else if (autoIterate && !currentRunId) {
      currentRunId = makeRunId();
      savedFramesInRun = 0;
    }
    syncRunUI();
  });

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

  selectImage.addEventListener('change', async () => {
    const val = selectImage.value;
    if (val) {
      await loadImageUrl(val);
    }
  });

  selectMaxDim.addEventListener('change', () => {
    if (loadedImgElement) {
      applyLoadedImage();
    }
  });

  selectImageMode.addEventListener('change', () => {
    if (loadedImgElement) {
      applyLoadedImage();
    }
  });

  document.getElementById('btn-load-image')?.addEventListener('click', () => {
    inputFileImage.click();
  });

  document.getElementById('btn-reload-image')?.addEventListener('click', async () => {
    if (loadedImgElement) {
      applyLoadedImage();
    } else if (selectImage.value) {
      await loadImageUrl(selectImage.value);
    }
  });

  inputFileImage.addEventListener('change', async () => {
    const file = inputFileImage.files?.[0];
    if (file) await loadImageFile(file);
    inputFileImage.value = '';
  });

  inputFileQua.addEventListener('change', async () => {
    const file = inputFileQua.files?.[0];
    if (!file) return;
    const buf = new Uint8Array(await file.arrayBuffer());
    if (engine.loadQua(buf)) {
      loadedImgElement = null;
      selectImage.value = '';
      engine.resetView();
      resizeCanvas();
      markDirty(true);
    }
    inputFileQua.value = '';
  });

  selectPreset.addEventListener('change', async () => {
    const val = selectPreset.value;
    if (!val) return;
    autoIterate = false;
    syncRunUI();
    if (val === 'new') {
      loadedImgElement = null;
      selectImage.value = '';
      engine.newCanvas();
      engine.resetView();
      resizeCanvas();
      markDirty(true);
    } else {
      await loadPresetUrl(val);
    }
  });

  const reloadDefaultNewCanvas = async () => {
    autoIterate = false;
    pendingSaveFrame = false;
    syncRunUI();
    const ok = await loadPresetUrl('presets/rand20.qua');
    if (ok) {
      selectPreset.value = 'presets/rand20.qua';
    } else {
      loadedImgElement = null;
      selectImage.value = '';
      engine.newCanvas();
      engine.resetView();
      resizeCanvas();
      selectPreset.value = 'new';
      markDirty(true);
    }
  };

  document.getElementById('btn-new-canvas')?.addEventListener('click', () => {
    void reloadDefaultNewCanvas();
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
      case 's':
      case 'S':
        engine.sederberg(true);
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
        engine.automata();
        markDirty(true);
        break;
      case 'Q':
        toggleAutoIterate();
        break;
      case 'n':
      case 'N':
        void reloadDefaultNewCanvas();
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

  // Main render, brush timer, and continuous automata loop
  let lastTimerMs = 0;
  let lastAutoMs = 0;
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
      if (pendingSaveFrame && !savingFrame) {
        pendingSaveFrame = false;
        savingFrame = true;
        const iter = engine.getIterationCount();
        saveCurrentCanvasFrame(iter).finally(() => {
          savingFrame = false;
        });
      }
    } else if (autoIterate && !savingFrame && !pendingSaveFrame && !btns.left && !btns.right && now - lastAutoMs >= 16) {
      lastAutoMs = now;
      engine.automata();
      markDirty(true);
      if (cbSaveFrames.checked) {
        pendingSaveFrame = true;
      }
    }

    requestAnimationFrame(tick);
  };

  requestAnimationFrame(tick);
}

boot().catch((err) => {
  console.error('Failed to boot femton-web:', err);
  document.body.innerHTML = `<pre style="color:#f66;padding:24px;white-space:pre-wrap;">Failed to start femton-web:\n${String(err)}</pre>`;
});
