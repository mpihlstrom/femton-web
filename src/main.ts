import './style.css';
import {
  CostType,
  FemtonEngine,
  FlowType,
  MeasureType,
  MoveMode,
  OptProc,
  type CostTypeValue,
  type FlowParams,
  type FlowTypeValue,
  type MeasureTypeValue,
  type OptProcValue,
} from './wasm/engine';
import { ThesisRenderer, ViewMode, type RenderSettings, type ViewModeValue } from './renderer/pipeline';

interface LoadedImage {
  name: string;
  rgba: Uint8Array;
  width: number;
  height: number;
  imgElement: HTMLImageElement;
}

function rasterizeImage(img: HTMLImageElement, maxDim: number): { rgba: Uint8Array; width: number; height: number } {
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
  ctx.drawImage(img, 0, 0, w, h);
  const data = ctx.getImageData(0, 0, w, h).data;
  return { rgba: new Uint8Array(data.buffer, data.byteOffset, data.byteLength), width: w, height: h };
}

function loadImageElement(src: string): Promise<HTMLImageElement> {
  return new Promise((resolve, reject) => {
    const img = new Image();
    img.crossOrigin = 'anonymous';
    img.onload = () => resolve(img);
    img.onerror = () => reject(new Error(`Failed to load image: ${src}`));
    img.src = src;
  });
}

async function boot() {
  const canvas = document.getElementById('gl-canvas') as HTMLCanvasElement;
  const canvasWrap = document.getElementById('canvas-wrap') as HTMLDivElement;

  const statusMode = document.getElementById('status-mode') as HTMLSpanElement;
  const statusImage = document.getElementById('status-image') as HTMLSpanElement;
  const statusStats = document.getElementById('status-stats') as HTMLSpanElement;
  const statusIter = document.getElementById('status-iter') as HTMLSpanElement;
  const statusMse = document.getElementById('status-mse') as HTMLSpanElement;
  const statusExtra = document.getElementById('status-extra') as HTMLSpanElement;
  const statusZoom = document.getElementById('status-zoom') as HTMLSpanElement;

  const selectImage = document.getElementById('select-image') as HTMLSelectElement;
  const selectMaxDim = document.getElementById('select-max-dim') as HTMLSelectElement;
  const cbGrayscale = document.getElementById('cb-grayscale') as HTMLInputElement;
  const inputFileImage = document.getElementById('input-file-image') as HTMLInputElement;

  const cbWireframe = document.getElementById('cb-wireframe') as HTMLInputElement;
  const selectWireColor = document.getElementById('select-wire-color') as HTMLSelectElement;
  const sliderWireOpacity = document.getElementById('slider-wire-opacity') as HTMLInputElement;
  const sliderDiffGain = document.getElementById('slider-diff-gain') as HTMLInputElement;
  const valWireOpacity = document.getElementById('val-wire-opacity') as HTMLElement;
  const valDiffGain = document.getElementById('val-diff-gain') as HTMLElement;

  const selectDdtCost = document.getElementById('select-ddt-cost') as HTMLSelectElement;
  const selectDdtOpt = document.getElementById('select-ddt-opt') as HTMLSelectElement;

  const selectFlow = document.getElementById('select-flow') as HTMLSelectElement;
  const selectMeasure = document.getElementById('select-measure') as HTMLSelectElement;
  const sliderStep = document.getElementById('slider-step') as HTMLInputElement;
  const sliderColorScale = document.getElementById('slider-color-scale') as HTMLInputElement;
  const sliderZScale = document.getElementById('slider-z-scale') as HTMLInputElement;
  const valStep = document.getElementById('val-step') as HTMLElement;
  const valColorScale = document.getElementById('val-color-scale') as HTMLElement;
  const valZScale = document.getElementById('val-z-scale') as HTMLElement;
  const inputThresh = document.getElementById('input-thresh') as HTMLInputElement;
  const inputSharpen = document.getElementById('input-sharpen') as HTMLInputElement;
  const btnFlowPlay = document.getElementById('btn-flow-play') as HTMLButtonElement;

  const inputDecThresh = document.getElementById('input-dec-thresh') as HTMLInputElement;
  const inputDecMinEdge = document.getElementById('input-dec-minedge') as HTMLInputElement;

  const engine = await FemtonEngine.create();
  const renderer = new ThesisRenderer(canvas);

  const settings: RenderSettings = {
    viewMode: ViewMode.Interpolated,
    showWireframe: false,
    wireColor: [0.95, 0.16, 0.16],
    wireOpacity: 0.65,
    wireThickness: 1.15,
    diffGain: 6.0,
    measureGain: 12.0,
  };

  let currentImg: LoadedImage | null = null;
  let meshDirty = true;
  let frameDirty = true;
  let mseDirty = true;
  let lastMse = 0;
  let playing = false;
  let lastExtraText = '';

  const getFlowParams = (): FlowParams => ({
    flowType: Number(selectFlow.value) as FlowTypeValue,
    ddtCost: Number(selectDdtCost.value) as CostTypeValue,
    ddtOpt: Number(selectDdtOpt.value) as OptProcValue,
    measure: Number(selectMeasure.value) as MeasureTypeValue,
    stepSize: Number(sliderStep.value),
    colorScale: Number(sliderColorScale.value),
    zScale: Number(sliderZScale.value),
    threshold: Math.max(0, Number(inputThresh.value) || 0),
    sharpenW: Math.max(0, Number(inputSharpen.value) || 0),
    gamma: 4.0,
  });

  const syncModeUI = () => {
    const mode = engine.getMoveMode();
    document.getElementById('mode-consec')?.classList.toggle('active', mode === MoveMode.Consec);
    document.getElementById('mode-concur')?.classList.toggle('active', mode === MoveMode.Concur);
    statusMode.textContent = mode === MoveMode.Concur ? 'EPT: Concur (640-bit)' : 'EPT: Consec';
  };

  const syncViewUI = () => {
    document.querySelectorAll<HTMLButtonElement>('.view-btn').forEach((b) => {
      b.classList.toggle('active', Number(b.dataset.view) === settings.viewMode);
    });
  };

  const syncStatsUI = () => {
    const s = engine.getStats();
    const cam = engine.getCamera();
    const pct =
      s.initialNodes > 0 && s.nodes < s.initialNodes
        ? ` (−${(((s.initialNodes - s.nodes) / s.initialNodes) * 100).toFixed(1)}%)`
        : '';
    statusStats.textContent = `Vertices: ${s.nodes.toLocaleString()}${pct} · Triangles: ${s.trigons.toLocaleString()}`;
    statusIter.textContent = `Iter: ${s.iteration}`;
    statusMse.textContent = `MSE: ${lastMse.toFixed(2)}`;
    statusExtra.textContent = lastExtraText;
    statusZoom.textContent = `Zoom: ${cam.zoom.toFixed(2)}×`;
  };

  const markDirty = (meshChanged = true, recomputeMse = meshChanged) => {
    if (meshChanged) meshDirty = true;
    if (recomputeMse) mseDirty = true;
    frameDirty = true;
  };

  const resizeCanvas = () => {
    const rect = canvasWrap.getBoundingClientRect();
    const availW = Math.max(200, rect.width - 28);
    const availH = Math.max(200, rect.height - 28);
    const aspect = currentImg ? currentImg.width / currentImg.height : 4 / 3;

    let cssW = availW;
    let cssH = cssW / aspect;
    if (cssH > availH) {
      cssH = availH;
      cssW = cssH * aspect;
    }
    cssW = Math.max(160, Math.floor(cssW));
    cssH = Math.max(120, Math.floor(cssH));

    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const pxW = Math.floor(cssW * dpr);
    const pxH = Math.floor(cssH * dpr);

    canvas.style.width = `${cssW}px`;
    canvas.style.height = `${cssH}px`;
    if (canvas.width !== pxW || canvas.height !== pxH) {
      canvas.width = pxW;
      canvas.height = pxH;
      renderer.resize(pxW, pxH);
      engine.setScreenSize(pxW, pxH);
      markDirty(false, false);
    }
  };

  window.addEventListener('resize', resizeCanvas);

  const rebuildFromCurrentImage = () => {
    if (!currentImg) return;
    playing = false;
    btnFlowPlay.textContent = 'Play';
    btnFlowPlay.classList.remove('playing');

    const maxDim = Number(selectMaxDim.value);
    const gray = cbGrayscale.checked;
    const { rgba, width, height } = rasterizeImage(currentImg.imgElement, maxDim);
    currentImg.rgba = rgba;
    currentImg.width = width;
    currentImg.height = height;

    engine.loadImage(rgba, width, height, gray);
    renderer.uploadOriginalImage(rgba, width, height, gray);
    statusImage.textContent = `${currentImg.name} (${width}×${height})`;
    lastExtraText = 'Khalimsky mesh ready';
    resizeCanvas();
    markDirty(true, true);
  };

  const loadSampleUrl = async (relUrl: string) => {
    const base = new URL(import.meta.env.BASE_URL, window.location.href);
    const fullUrl = new URL(relUrl, base).href;
    const img = await loadImageElement(fullUrl);
    const name = relUrl.split('/').pop() || relUrl;
    currentImg = { name, rgba: new Uint8Array(0), width: img.naturalWidth, height: img.naturalHeight, imgElement: img };
    rebuildFromCurrentImage();
  };

  const loadImageFile = async (file: File) => {
    const url = URL.createObjectURL(file);
    try {
      const img = await loadImageElement(url);
      currentImg = { name: file.name, rgba: new Uint8Array(0), width: img.naturalWidth, height: img.naturalHeight, imgElement: img };
      rebuildFromCurrentImage();
    } finally {
      URL.revokeObjectURL(url);
    }
  };

  // Pan & Zoom camera controls directly on canvas
  let dragging = false;
  let lastX = 0;
  let lastY = 0;

  canvas.addEventListener('pointerdown', (e) => {
    if (e.button !== 0) return;
    dragging = true;
    lastX = e.clientX;
    lastY = e.clientY;
    canvas.setPointerCapture(e.pointerId);
    canvas.classList.add('dragging');
  });

  canvas.addEventListener('pointermove', (e) => {
    if (!dragging) return;
    const rect = canvas.getBoundingClientRect();
    const dx = ((e.clientX - lastX) / rect.width) * 2.0;
    const dy = -((e.clientY - lastY) / rect.height) * 2.0;
    lastX = e.clientX;
    lastY = e.clientY;
    engine.pan(dx, dy);
    markDirty(false, false);
  });

  const endDrag = (e: PointerEvent) => {
    if (!dragging) return;
    dragging = false;
    if (canvas.hasPointerCapture(e.pointerId)) canvas.releasePointerCapture(e.pointerId);
    canvas.classList.remove('dragging');
  };
  canvas.addEventListener('pointerup', endDrag);
  canvas.addEventListener('pointercancel', endDrag);

  canvas.addEventListener(
    'wheel',
    (e) => {
      e.preventDefault();
      const rect = canvas.getBoundingClientRect();
      const ndcX = ((e.clientX - rect.left) / rect.width) * 2.0 - 1.0;
      const ndcY = 1.0 - ((e.clientY - rect.top) / rect.height) * 2.0;
      const factor = Math.pow(1.0015, -e.deltaY);
      engine.zoomAt(factor, ndcX, ndcY);
      markDirty(false, false);
    },
    { passive: false }
  );

  // Drag & drop image files onto canvas
  canvasWrap.addEventListener('dragover', (e) => {
    e.preventDefault();
    canvasWrap.classList.add('drag-over');
  });
  canvasWrap.addEventListener('dragleave', () => canvasWrap.classList.remove('drag-over'));
  canvasWrap.addEventListener('drop', async (e) => {
    e.preventDefault();
    canvasWrap.classList.remove('drag-over');
    const file = e.dataTransfer?.files?.[0];
    if (file && file.type.startsWith('image/')) {
      await loadImageFile(file);
    }
  });

  // UI event wiring
  selectImage.addEventListener('change', () => loadSampleUrl(selectImage.value));
  selectMaxDim.addEventListener('change', () => rebuildFromCurrentImage());
  cbGrayscale.addEventListener('change', () => rebuildFromCurrentImage());

  document.getElementById('btn-upload-image')?.addEventListener('click', () => inputFileImage.click());
  inputFileImage.addEventListener('change', async () => {
    const f = inputFileImage.files?.[0];
    if (f) await loadImageFile(f);
    inputFileImage.value = '';
  });
  document.getElementById('btn-reset-mesh')?.addEventListener('click', () => rebuildFromCurrentImage());

  document.querySelectorAll<HTMLButtonElement>('.view-btn').forEach((btn) => {
    btn.addEventListener('click', () => {
      settings.viewMode = Number(btn.dataset.view) as ViewModeValue;
      if (settings.viewMode === ViewMode.FeatureMap) {
        engine.computeMeasures(Number(selectMeasure.value) as MeasureTypeValue, Number(sliderZScale.value));
        markDirty(true, false);
      } else {
        markDirty(false, false);
      }
      syncViewUI();
    });
  });

  cbWireframe.addEventListener('change', () => {
    settings.showWireframe = cbWireframe.checked;
    markDirty(false, false);
  });

  selectWireColor.addEventListener('change', () => {
    if (selectWireColor.value === 'red') settings.wireColor = [0.95, 0.16, 0.16];
    else if (selectWireColor.value === 'white') settings.wireColor = [0.95, 0.96, 1.0];
    else settings.wireColor = [0.05, 0.05, 0.07];
    markDirty(false, false);
  });

  sliderWireOpacity.addEventListener('input', () => {
    settings.wireOpacity = Number(sliderWireOpacity.value) / 100;
    valWireOpacity.textContent = settings.wireOpacity.toFixed(2);
    markDirty(false, false);
  });

  sliderDiffGain.addEventListener('input', () => {
    settings.diffGain = Number(sliderDiffGain.value);
    settings.measureGain = settings.diffGain * 2.5;
    valDiffGain.textContent = settings.diffGain.toFixed(1);
    markDirty(false, false);
  });

  document.getElementById('btn-reset-view')?.addEventListener('click', () => {
    engine.resetView();
    markDirty(false, false);
  });

  const exportPng = () => {
    renderer.render(engine, settings);
    const a = document.createElement('a');
    a.download = `femton-thesis-${Date.now()}.png`;
    a.href = canvas.toDataURL('image/png');
    a.click();
  };
  document.getElementById('btn-export-png')?.addEventListener('click', exportPng);

  document.getElementById('mode-consec')?.addEventListener('click', () => {
    engine.setMoveMode(MoveMode.Consec);
    syncModeUI();
  });
  document.getElementById('mode-concur')?.addEventListener('click', () => {
    engine.setMoveMode(MoveMode.Concur);
    syncModeUI();
  });

  // 1. DDT buttons
  const runDdtAction = (passes: number) => {
    const cost = Number(selectDdtCost.value) as CostTypeValue;
    const opt = Number(selectDdtOpt.value) as OptProcValue;
    const zScale = Number(sliderZScale.value);
    const t0 = performance.now();
    const flips = engine.runDdt(cost, opt, zScale, passes);
    const dt = (performance.now() - t0).toFixed(0);
    const s = engine.getStats();
    const red =
      s.lastCostBefore > 1e-9
        ? ` (−${(((s.lastCostBefore - s.lastCostAfter) / s.lastCostBefore) * 100).toFixed(1)}% cost)`
        : '';
    lastExtraText = `DDT: ${flips.toLocaleString()} flips${red} in ${dt}ms`;
    if (settings.viewMode === ViewMode.FeatureMap) {
      engine.computeMeasures(Number(selectMeasure.value) as MeasureTypeValue, zScale);
    }
    markDirty(true, true);
  };

  document.getElementById('btn-ddt-step')?.addEventListener('click', () => runDdtAction(1));
  document.getElementById('btn-ddt-converge')?.addEventListener('click', () => runDdtAction(12));

  // 2. Flow sliders & thesis figure presets
  const syncFlowLabels = () => {
    valStep.textContent = Number(sliderStep.value).toFixed(2);
    valColorScale.textContent = Number(sliderColorScale.value).toFixed(2);
    valZScale.textContent = Number(sliderZScale.value).toFixed(1);
  };
  sliderStep.addEventListener('input', syncFlowLabels);
  sliderColorScale.addEventListener('input', syncFlowLabels);
  sliderZScale.addEventListener('input', () => {
    syncFlowLabels();
    if (settings.viewMode === ViewMode.FeatureMap) {
      engine.computeMeasures(Number(selectMeasure.value) as MeasureTypeValue, Number(sliderZScale.value));
      markDirty(true, false);
    }
  });
  selectMeasure.addEventListener('change', () => {
    if (settings.viewMode === ViewMode.FeatureMap) {
      engine.computeMeasures(Number(selectMeasure.value) as MeasureTypeValue, Number(sliderZScale.value));
      markDirty(true, false);
    }
  });

  // Auto-set recommended z-scale when switching to Curvature/Thresholded flow (Sec 3.11: z=10)
  selectFlow.addEventListener('change', () => {
    const ft = Number(selectFlow.value);
    if (ft === FlowType.Curvature || ft === FlowType.Thresholded || ft === FlowType.SoftAnisotropic) {
      sliderZScale.value = '10';
    } else {
      sliderZScale.value = '1';
    }
    syncFlowLabels();
  });

  document.getElementById('chip-ddt-sharp')?.addEventListener('click', () => {
    selectFlow.value = String(FlowType.DDT);
    selectDdtCost.value = String(CostType.ASC);
    selectDdtOpt.value = String(OptProc.LOP);
    sliderStep.value = '0.50';
    sliderColorScale.value = '0.00';
    sliderZScale.value = '1.0';
    syncFlowLabels();
    lastExtraText = 'Preset: Fig 20 DDT Flow (zero color diffusion)';
    syncStatsUI();
  });

  document.getElementById('chip-rem-denoise')?.addEventListener('click', () => {
    selectFlow.value = String(FlowType.Thresholded);
    selectMeasure.value = String(MeasureType.REM);
    sliderStep.value = '0.50';
    sliderColorScale.value = '1.00';
    sliderZScale.value = '10.0';
    inputThresh.value = '0.005';
    inputSharpen.value = '0.0';
    syncFlowLabels();
    lastExtraText = 'Preset: Fig 16–17 T(REM, 0.005, 0.0)';
    syncStatsUI();
  });

  document.getElementById('chip-rem-enhance')?.addEventListener('click', () => {
    selectFlow.value = String(FlowType.Thresholded);
    selectMeasure.value = String(MeasureType.REM);
    sliderStep.value = '0.50';
    sliderColorScale.value = '1.00';
    sliderZScale.value = '10.0';
    inputThresh.value = '0.001';
    inputSharpen.value = '0.1';
    syncFlowLabels();
    lastExtraText = 'Preset: Fig 18 T(REM, 0.001, 0.1)';
    syncStatsUI();
  });

  const runFlowSteps = (count: number) => {
    const p = getFlowParams();
    const t0 = performance.now();
    let moved = 0;
    for (let i = 0; i < count; ++i) {
      moved = engine.stepFlow(p);
    }
    const dt = (performance.now() - t0).toFixed(0);
    lastExtraText = `Flow ×${count}: ${moved.toLocaleString()} moved (${dt}ms)`;
    if (settings.viewMode === ViewMode.FeatureMap) {
      engine.computeMeasures(p.measure, p.zScale);
    }
    markDirty(true, true);
  };

  document.getElementById('btn-flow-1')?.addEventListener('click', () => runFlowSteps(1));
  document.getElementById('btn-flow-5')?.addEventListener('click', () => runFlowSteps(5));
  btnFlowPlay.addEventListener('click', () => {
    playing = !playing;
    btnFlowPlay.textContent = playing ? 'Pause' : 'Play';
    btnFlowPlay.classList.toggle('playing', playing);
  });

  // 3. Mesh Decimation (Fig. 19)
  document.querySelectorAll<HTMLButtonElement>('.dec-chip').forEach((chip) => {
    chip.addEventListener('click', () => {
      inputDecThresh.value = chip.dataset.th!;
    });
  });

  const runDecimate = (maxPasses: number) => {
    const m = Number(selectMeasure.value) as MeasureTypeValue;
    const th = Math.max(0, Number(inputDecThresh.value) || 0);
    const minE = Math.max(0, Number(inputDecMinEdge.value) || 0);
    const zScale = Number(sliderZScale.value);
    const t0 = performance.now();
    let totalRemoved = 0;
    let passes = 0;
    for (let i = 0; i < maxPasses; ++i) {
      const rem = engine.stepDecimate(m, th, minE, zScale);
      totalRemoved += rem;
      ++passes;
      if (rem === 0) break;
    }
    const dt = (performance.now() - t0).toFixed(0);
    lastExtraText = `Decimated −${totalRemoved.toLocaleString()} verts (${passes} pass, ${dt}ms)`;
    if (settings.viewMode === ViewMode.FeatureMap) {
      engine.computeMeasures(m, zScale);
    }
    markDirty(true, true);
  };

  document.getElementById('btn-dec-step')?.addEventListener('click', () => runDecimate(1));
  document.getElementById('btn-dec-all')?.addEventListener('click', () => runDecimate(25));

  // Keyboard shortcuts
  window.addEventListener('keydown', (e) => {
    if (e.target instanceof HTMLInputElement || e.target instanceof HTMLSelectElement) return;
    switch (e.key) {
      case 'w':
      case 'W':
        settings.showWireframe = cbWireframe.checked = !settings.showWireframe;
        markDirty(false, false);
        break;
      case 'a':
      case 'A':
        engine.setMoveMode(engine.getMoveMode() === MoveMode.Consec ? MoveMode.Concur : MoveMode.Consec);
        syncModeUI();
        break;
      case '0':
        engine.resetView();
        markDirty(false, false);
        break;
      case 'r':
      case 'R':
        rebuildFromCurrentImage();
        break;
      case 'p':
      case 'P':
        exportPng();
        break;
      case ' ':
        e.preventDefault();
        playing = !playing;
        btnFlowPlay.textContent = playing ? 'Pause' : 'Play';
        btnFlowPlay.classList.toggle('playing', playing);
        break;
    }
  });

  syncModeUI();
  syncViewUI();
  syncFlowLabels();

  // Load initial sample image
  await loadSampleUrl(selectImage.value);

  // Main render + play loop
  let lastPlayMs = 0;
  const tick = (now: number) => {
    if (playing && now - lastPlayMs >= 60) {
      lastPlayMs = now;
      runFlowSteps(1);
    }

    if (meshDirty) {
      const { meshBytes, vertexCount } = engine.prepareFrame();
      renderer.uploadMesh(meshBytes, vertexCount);
      meshDirty = false;
      frameDirty = true;
    }

    if (mseDirty && currentImg) {
      lastMse = renderer.computeMse(engine, currentImg.rgba, cbGrayscale.checked);
      mseDirty = false;
    }

    if (frameDirty) {
      renderer.render(engine, settings);
      frameDirty = false;
      syncStatsUI();
    }

    requestAnimationFrame(tick);
  };

  requestAnimationFrame(tick);
}

boot().catch((err) => {
  console.error('Failed to boot femton thesis lab:', err);
  document.body.innerHTML = `<pre style="color:#f66;padding:24px;white-space:pre-wrap;">Failed to start femton thesis lab:\n${String(err)}</pre>`;
});
