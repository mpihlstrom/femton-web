import './style.css';
import { initialGrid, maxNodes } from './fit/protocol';
import {
  BrushAction,
  FemtonEngine,
  MoveMode,
  ToolId,
  type ToolIdValue,
} from './wasm/engine';
import { FemtonRenderer, type RenderSettings } from './renderer/pipeline';
import {
  boidsNbrModeToString,
  boidsTieModeToString,
  boidsVelBalModeToString,
  brushStrengthToGamma,
  colorModeToString,
  colorSpaceToString,
  delaunayModeToString,
  expBlendLen,
  expBoidsSpeed,
  expColorThreshold,
  expColorZScale,
  expEvQuantScale,
  expMergeCos,
  expMinEdge,
  expRefractCos,
  expRefractLen,
  expSignedContrast,
  expSphereWalk,
  expTorusColorStd,
  fmtBoidsSpeed,
  fmtColorThreshold,
  fmtColorZScale,
  fmtMergeCos,
  fmtMinEdge,
  fmtRefractCos,
  fmtSignedContrast,
  fmtSphereWalk,
  fmtTorusColorStd,
  frameAspectRatio,
  gammaToBrushStrength,
  harmonicContrastLenModeToString,
  harmonicContrastModeToString,
  harmonicLaplaceWeightToString,
  harmonicWeightToString,
  invBlendLen,
  invBoidsSpeed,
  invColorThreshold,
  invColorZScale,
  invEvQuantScale,
  invMergeCos,
  invMinEdge,
  invRefractCos,
  invRefractLen,
  invSignedContrast,
  invSphereWalk,
  invTorusColorStd,
  linePredToString,
  meshModeToString,
  mixGuardToString,
  moveModeToString,
  normalizeConfig,
  parseBoidsDelaunay,
  parseBoidsNbrMode,
  parseBoidsTieMode,
  parseBoidsVelBalMode,
  parseColorMode,
  parseColorMetric,
  parseColorSpace,
  parseDelaunayMode,
  parseFrameAspect,
  parseHarmonicContrastLenMode,
  parseHarmonicContrastMode,
  parseHarmonicLaplaceWeight,
  parseHarmonicWeight,
  parseLinePred,
  parseLogPolarFit,
  parseMeshMode,
  parseMixGuard,
  parseMoveMode,
  parseProjection,
  parseRadialField,
  parseRadialMode,
  parseTipMode,
  parseTool,
  radialFieldToString,
  radialModeToString,
  roundNum,
  tipModeToString,
  toolToString,
  type BrushActionName,
  type FemtonConfig,
  type FrameAspect,
} from './config';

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

  // Size canvas immediately before WASM loads so the default 300x150 box never flashes.
  {
    const rect = canvasWrap.getBoundingClientRect();
    const availW = Math.max(200, rect.width - 24);
    const availH = Math.max(200, rect.height - 24);
    const size = Math.max(160, Math.floor(Math.min(availW, availH)));
    canvas.style.width = `${size}px`;
    canvas.style.height = `${size}px`;
  }

  const statusMode = document.getElementById('status-mode') as HTMLSpanElement;
  const statusStats = document.getElementById('status-stats') as HTMLSpanElement;
  const statusFlips = document.getElementById('status-flips') as HTMLSpanElement;
  const statusZoom = document.getElementById('status-zoom') as HTMLSpanElement;

  const inputColor = document.getElementById('input-color') as HTMLInputElement;
  const colorSwatch = document.getElementById('color-swatch') as HTMLSpanElement;
  const sliderBlend = document.getElementById('slider-blend') as HTMLInputElement | null;
  const sliderMix = document.getElementById('slider-mix') as HTMLInputElement | null;
  const valMix = document.getElementById('val-mix') as HTMLElement | null;
  const sliderMixContour = document.getElementById('slider-mix-contour') as HTMLInputElement | null;
  const valMixContour = document.getElementById('val-mix-contour') as HTMLElement | null;
  const sliderSmooth = document.getElementById('slider-smooth') as HTMLInputElement | null;
  const valSmooth = document.getElementById('val-smooth') as HTMLElement | null;
  const sliderRadius = document.getElementById('slider-radius') as HTMLInputElement;
  const valRadius = document.getElementById('val-radius') as HTMLElement;
  const sliderBrushStrength = document.getElementById('slider-brush-strength') as HTMLInputElement;
  const valBrushStrength = document.getElementById('val-brush-strength') as HTMLElement;
  const sliderContourCol = document.getElementById('slider-contour-col') as HTMLInputElement;
  const valContourCol = document.getElementById('val-contour-col') as HTMLElement;
  const sliderMergeCol = document.getElementById('slider-merge-col') as HTMLInputElement;
  const valMergeCol = document.getElementById('val-merge-col') as HTMLElement;
  const sliderMergeCos = document.getElementById('slider-merge-cos') as HTMLInputElement;
  const valMergeCos = document.getElementById('val-merge-cos') as HTMLElement;
  const sliderColorZ = document.getElementById('slider-color-z') as HTMLInputElement;
  const valColorZ = document.getElementById('val-color-z') as HTMLElement;
  const sliderRefractLen = document.getElementById('slider-refract-len') as HTMLInputElement;
  const valRefractLen = document.getElementById('val-refract-len') as HTMLElement;
  const cbLineNormal = document.getElementById('cb-line-normal') as HTMLInputElement;
  const cbNormSplit = document.getElementById('cb-norm-split') as HTMLInputElement;
  const rowRefractCos = document.getElementById('row-refract-cos') as HTMLElement;
  const sliderRefractCos = document.getElementById('slider-refract-cos') as HTMLInputElement;
  const valRefractCos = document.getElementById('val-refract-cos') as HTMLElement;
  const sliderMinEdge = document.getElementById('slider-min-edge') as HTMLInputElement;
  const valMinEdge = document.getElementById('val-min-edge') as HTMLElement;
  const sliderEvQuant = document.getElementById('slider-ev-quant') as HTMLInputElement;
  const valEvQuant = document.getElementById('val-ev-quant') as HTMLElement;
  const sliderBlendLen = document.getElementById('slider-blend-len') as HTMLInputElement | null;
  const valBlendLen = document.getElementById('val-blend-len') as HTMLElement | null;
  const cbMixGuardLen = document.getElementById('cb-mix-guard-len') as HTMLInputElement;
  const cbMixGuardDe = document.getElementById('cb-mix-guard-de') as HTMLInputElement;
  const rowMixLen = document.getElementById('row-mix-len') as HTMLElement;
  const sliderMixLen = document.getElementById('slider-mix-len') as HTMLInputElement;
  const valMixLen = document.getElementById('val-mix-len') as HTMLElement;
  const sliderAutoNgh = document.getElementById('slider-auto-ngh') as HTMLInputElement;
  const valAutoNgh = document.getElementById('val-auto-ngh') as HTMLElement;
  const lblAutoNgh2 = document.getElementById('lbl-auto-ngh2') as HTMLElement;
  const sliderAutoNgh2 = document.getElementById('slider-auto-ngh2') as HTMLInputElement;
  const valAutoNgh2 = document.getElementById('val-auto-ngh2') as HTMLElement;
  const cbAutoBfsExactM = document.getElementById('cb-auto-bfs-exact-m') as HTMLInputElement;
  const sliderAutoV0 = document.getElementById('slider-auto-v0') as HTMLInputElement;
  const valAutoV0 = document.getElementById('val-auto-v0') as HTMLElement;
  const sliderAutoDamp = document.getElementById('slider-auto-damp') as HTMLInputElement;
  const valAutoDamp = document.getElementById('val-auto-damp') as HTMLElement;
  const sliderAutoRadial = document.getElementById('slider-auto-radial') as HTMLInputElement;
  const valAutoRadial = document.getElementById('val-auto-radial') as HTMLElement;
  const selectAutoRadialField = document.getElementById('select-auto-radial-field') as HTMLSelectElement;
  const selectAutoRadialMode = document.getElementById('select-auto-radial-mode') as HTMLSelectElement;
  const sliderAutoRadialFalloff = document.getElementById('slider-auto-radial-falloff') as HTMLInputElement;
  const valAutoRadialFalloff = document.getElementById('val-auto-radial-falloff') as HTMLElement;
  const sliderAutoDriftY = document.getElementById('slider-auto-drift-y') as HTMLInputElement;
  const valAutoDriftY = document.getElementById('val-auto-drift-y') as HTMLElement;
  const sliderAutoDriftX = document.getElementById('slider-auto-drift-x') as HTMLInputElement;
  const valAutoDriftX = document.getElementById('val-auto-drift-x') as HTMLElement;
  const selectColorMetric = document.getElementById('select-color-metric') as HTMLSelectElement;
  const selectColorSpace = document.getElementById('select-color-space') as HTMLSelectElement;
  const sliderSphereWalk = document.getElementById('slider-sphere-walk') as HTMLInputElement;
  const valSphereWalk = document.getElementById('val-sphere-walk') as HTMLElement;
  const inputSphereSeed = document.getElementById('input-sphere-seed') as HTMLInputElement;
  const inputLineSplit = document.getElementById('input-line-split') as HTMLInputElement;
  const inputLineSplit2 = document.getElementById('input-line-split2') as HTMLInputElement;
  const lblLineBlend1 = document.getElementById('lbl-line-blend1') as HTMLElement;
  const lblLineBlend2 = document.getElementById('lbl-line-blend2') as HTMLElement;
  const lblLineBlend3 = document.getElementById('lbl-line-blend3') as HTMLElement;
  const sliderLineBlend2 = document.getElementById('slider-line-blend2') as HTMLInputElement;
  const valLineBlend2 = document.getElementById('val-line-blend2') as HTMLElement;
  const sliderLineBlend1 = document.getElementById('slider-line-blend1') as HTMLInputElement;
  const valLineBlend1 = document.getElementById('val-line-blend1') as HTMLElement;
  const sliderLineBlend3 = document.getElementById('slider-line-blend3') as HTMLInputElement;
  const valLineBlend3 = document.getElementById('val-line-blend3') as HTMLElement;
  const lblNonlineBlend1 = document.getElementById('lbl-nonline-blend1') as HTMLElement;
  const lblNonlineBlend2 = document.getElementById('lbl-nonline-blend2') as HTMLElement;
  const lblNonlineBlend3 = document.getElementById('lbl-nonline-blend3') as HTMLElement;
  const sliderNonlineBlend1 = document.getElementById('slider-nonline-blend1') as HTMLInputElement;
  const valNonlineBlend1 = document.getElementById('val-nonline-blend1') as HTMLElement;
  const sliderNonlineBlend2 = document.getElementById('slider-nonline-blend2') as HTMLInputElement;
  const valNonlineBlend2 = document.getElementById('val-nonline-blend2') as HTMLElement;
  const sliderNonlineBlend3 = document.getElementById('slider-nonline-blend3') as HTMLInputElement;
  const valNonlineBlend3 = document.getElementById('val-nonline-blend3') as HTMLElement;
  const cbHarmonicColor = document.getElementById('cb-harmonic-color') as HTMLInputElement;
  const colorRuleHarmonic = document.getElementById('color-rule-harmonic') as HTMLElement;
  const sliderHarmContrast = document.getElementById('slider-harm-contrast') as HTMLInputElement;
  const valHarmContrast = document.getElementById('val-harm-contrast') as HTMLElement;
  const sliderHarmContrastLen = document.getElementById('slider-harm-contrast-len') as HTMLInputElement;
  const valHarmContrastLen = document.getElementById('val-harm-contrast-len') as HTMLElement;
  const selectHarmContrastLenMode = document.getElementById('select-harm-contrast-len-mode') as HTMLSelectElement;
  const sliderHarmWeld = document.getElementById('slider-harm-weld') as HTMLInputElement;
  const valHarmWeld = document.getElementById('val-harm-weld') as HTMLElement;
  const sliderHarmLaplace = document.getElementById('slider-harm-laplace') as HTMLInputElement;
  const valHarmLaplace = document.getElementById('val-harm-laplace') as HTMLElement;
  const cbHarmLapAlong = document.getElementById('cb-harm-lap-along') as HTMLInputElement;
  const cbHarmLapFree = document.getElementById('cb-harm-lap-free') as HTMLInputElement;
  const sliderHarmLapInner = document.getElementById('slider-harm-lap-inner') as HTMLInputElement;
  const valHarmLapInner = document.getElementById('val-harm-lap-inner') as HTMLElement;
  const cbHarmLapContrast = document.getElementById('cb-harm-lap-contrast') as HTMLInputElement;
  const selectHarmLapWeight = document.getElementById('select-harm-lap-weight') as HTMLSelectElement;
  const selectHarmWeight = document.getElementById('select-harm-weight') as HTMLSelectElement;
  const selectHarmContrastMode = document.getElementById('select-harm-contrast-mode') as HTMLSelectElement;
  const lblAutoV3_1 = document.getElementById('lbl-auto-v3-1') as HTMLElement;
  const lblAutoV3_2 = document.getElementById('lbl-auto-v3-2') as HTMLElement;
  const lblAutoV3_3 = document.getElementById('lbl-auto-v3-3') as HTMLElement;
  const sliderAutoV3_1 = document.getElementById('slider-auto-v3-1') as HTMLInputElement;
  const valAutoV3_1 = document.getElementById('val-auto-v3-1') as HTMLElement;
  const sliderAutoV3_2 = document.getElementById('slider-auto-v3-2') as HTMLInputElement;
  const valAutoV3_2 = document.getElementById('val-auto-v3-2') as HTMLElement;
  const sliderAutoV3_3 = document.getElementById('slider-auto-v3-3') as HTMLInputElement;
  const valAutoV3_3 = document.getElementById('val-auto-v3-3') as HTMLElement;
  const selectPreset = document.getElementById('select-preset') as HTMLSelectElement;
  const inputFileQua = document.getElementById('input-file-qua') as HTMLInputElement;
  const selectMaxDim = document.getElementById('select-max-dim') as HTMLSelectElement;
  const selectImageMode = document.getElementById('select-image-mode') as HTMLSelectElement;
  const inputFileImage = document.getElementById('input-file-image') as HTMLInputElement;
  const inputFileConfig = document.getElementById('input-file-config') as HTMLInputElement;
  const configModal = document.getElementById('config-modal') as HTMLDivElement;
  const configJsonEditor = document.getElementById('config-json-editor') as HTMLTextAreaElement;
  const configJsonError = document.getElementById('config-json-error') as HTMLDivElement;

  const brushSettings = document.getElementById('brush-settings')!;
  const pngWidth = document.getElementById('png-width') as HTMLInputElement;
  const pngHeight = document.getElementById('png-height') as HTMLInputElement;
  const inputVideoFps = document.getElementById('video-fps') as HTMLInputElement;
  const inputVideoCrf = document.getElementById('video-crf') as HTMLInputElement;
  const inputVideoSpeed = document.getElementById('video-speed') as HTMLInputElement;
  const cbVideoBlend = document.getElementById('cb-video-blend') as HTMLInputElement;
  type MeshSource =
    | { kind: 'blank' }
    | { kind: 'bw_torus'; subdivide: boolean }
    | { kind: 'boids'; count: number }
    | { kind: 'khalimsky'; count: number }
    | { kind: 'octave'; octaves: number; cols: number }
    | { kind: 'qua'; bytes: Uint8Array; preset: string }
    | { kind: 'image'; image: HTMLImageElement; sample: string };
  let meshSource: MeshSource = { kind: 'blank' };
  let octaveTorusOctaves = 2.0;
  let octaveTorusCols = 80;
  let boidsCount = 200;
  let torusGenLayout: 'random' | 'khalimsky' = 'random';
  const fitOptions = document.getElementById('fit-options')!;
  const fitCell = document.getElementById('fit-cell') as HTMLSelectElement;
  const fitSteps = document.getElementById('fit-steps') as HTMLSelectElement;
  const fitStatus = document.getElementById('fit-status')!;
  const fitCancel = document.getElementById('fit-cancel') as HTMLButtonElement;
  let loadRequest = 0;
  let pendingFit: { image: HTMLImageElement; sample: string; cancel: () => void } | undefined;
  const beginLoad = () => {
    pendingFit?.cancel();
    fitStatus.textContent = '';
    return ++loadRequest;
  };
  fitCancel.addEventListener('click', () => {
    beginLoad();
    fitStatus.textContent = 'Fit cancelled';
  });
  let configuredLoadPath = 'presets/rand20.qua';
  let currentBlending = 1.0;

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
    projection: 'planar',
    logPolarSectors: 1,
    logPolarRings: 1.0,
    logPolarTwist: 0,
    logPolarFit: 'radial',
    logPolarFitPow: 1.0,
    tileTorus: false,
    tileN: 2,
    tileRhombus: false,
  };

  let autoIterate = false;
  let runPaused = false;
  let currentRunId = '';
  let runStepsInRun = 0;
  let savedFramesInRun = 0;
  let runFrameTarget = 0;
  let pendingSaveFrame = false;
  let savingFrame = false;
  let runGeneration = 0;

  // One task per step yields to input and painting without waiting for vsync.
  const runChannel = new MessageChannel();
  let stepQueued = false;
  let automataMaxHz = 0; // 0 = unlimited (Max)
  let brushTimerHz = 30;
  let lastAutoStepMs = 0;
  let runTimerId: number | null = null;
  const clearScheduledRunStep = () => {
    if (runTimerId !== null) {
      window.clearTimeout(runTimerId);
      runTimerId = null;
      stepQueued = false;
    }
  };
  const scheduleRunStep = () => {
    if (!autoIterate || stepQueued || savingFrame) return;
    if (!cbSaveFrames.checked && !cbSaveVideo.checked && automataMaxHz > 0) {
      const minInterval = 1000 / automataMaxHz;
      const wait = Math.ceil(lastAutoStepMs + minInterval - performance.now());
      if (wait > 0) {
        stepQueued = true;
        runTimerId = window.setTimeout(() => {
          runTimerId = null;
          stepQueued = false;
          if (!autoIterate || savingFrame) return;
          stepQueued = true;
          runChannel.port2.postMessage(null);
        }, wait);
        return;
      }
    }
    stepQueued = true;
    runChannel.port2.postMessage(null);
  };
  let customFrameDirHandle: any = null;

  const btnRunAutomata = document.getElementById('btn-run-automata') as HTMLButtonElement;
  const btnStopAutomata = document.getElementById('btn-stop-automata') as HTMLButtonElement;
  const inputRunFrames = document.getElementById('input-run-frames') as HTMLInputElement;
  const sliderAutoMaxHz = document.getElementById('slider-auto-max-hz') as HTMLInputElement;
  const valAutoMaxHz = document.getElementById('val-auto-max-hz') as HTMLElement;
  const sliderBrushTimerHz = document.getElementById('slider-brush-timer-hz') as HTMLInputElement;
  const valBrushTimerHz = document.getElementById('val-brush-timer-hz') as HTMLElement;
  const cbSaveFrames = document.getElementById('cb-save-frames') as HTMLInputElement;
  const cbSaveVideo = document.getElementById('cb-save-video') as HTMLInputElement;
  const btnPickFrameDir = document.getElementById('btn-pick-frame-dir') as HTMLButtonElement;
  const isRecordingFrames = () => cbSaveFrames.checked || cbSaveVideo.checked;
  const statusHint = document.getElementById('status-hint') as HTMLElement;
  const defaultStatusHint = statusHint?.textContent || '';

  const getRunFramesLimit = (): number => {
    const raw = Number(inputRunFrames?.value);
    if (!Number.isFinite(raw) || raw < 0) return 12000;
    return Math.floor(raw);
  };

  const makeRunId = () => {
    const d = new Date();
    const p2 = (n: number) => String(n).padStart(2, '0');
    return `run-${d.getFullYear()}${p2(d.getMonth() + 1)}${p2(d.getDate())}-${p2(d.getHours())}${p2(d.getMinutes())}${p2(d.getSeconds())}`;
  };

  // Silent AudioContext keepalive active ONLY while Run (Q) is running.
  // Prevents Chrome on Windows from putting an occluded/background tab into
  // Efficiency Mode (EcoQoS) or throttling its renderer & WebGL queue.
  let keepAliveCtx: AudioContext | null = null;
  const syncBgKeepAlive = () => {
    try {
      if (autoIterate) {
        if (!keepAliveCtx) {
          const AC = window.AudioContext || (window as unknown as { webkitAudioContext?: typeof AudioContext }).webkitAudioContext;
          if (!AC) return;
          keepAliveCtx = new AC();
          const osc = keepAliveCtx.createOscillator();
          const gain = keepAliveCtx.createGain();
          osc.frequency.value = 1; // 1 Hz sub-audible
          gain.gain.value = 1e-5;  // -100 dB (inaudible, non-zero so Chrome keeps audio active)
          osc.connect(gain);
          gain.connect(keepAliveCtx.destination);
          osc.start();
        }
        if (keepAliveCtx.state === 'suspended') {
          void keepAliveCtx.resume();
        }
      } else if (keepAliveCtx && keepAliveCtx.state === 'running') {
        void keepAliveCtx.suspend();
      }
    } catch {
      // Ignore autoplay/audio errors
    }
  };

  const syncRunUI = () => {
    const count = cbSaveFrames.checked ? savedFramesInRun : runStepsInRun;
    if (autoIterate) {
      btnRunAutomata.textContent = runFrameTarget > 0
        ? `Pause (Q) · ${count}/${runFrameTarget}`
        : (isRecordingFrames() ? `Pause (Q) · ${count}` : 'Pause (Q)');
    } else if (runPaused) {
      btnRunAutomata.textContent = runFrameTarget > 0
        ? `Resume (Q) · ${count}/${runFrameTarget}`
        : `Resume (Q) · ${count}`;
    } else {
      btnRunAutomata.textContent = 'Run (Q)';
    }
    btnRunAutomata.classList.toggle('active', autoIterate);
    syncBgKeepAlive();
  };

  let finishVideoRecording = async (_showStatus = true): Promise<void> => {};
  let flushVideoInFlight = async (): Promise<void> => {};

  const stopRun = () => {
    ++runGeneration;
    clearScheduledRunStep();
    autoIterate = false;
    runPaused = false;
    currentRunId = '';
    runStepsInRun = 0;
    savedFramesInRun = 0;
    runFrameTarget = 0;
    pendingSaveFrame = false;
    void finishVideoRecording(true);
    syncRunUI();
  };

  const pauseRun = (statusMsg?: string) => {
    if (!autoIterate) return;
    clearScheduledRunStep();
    autoIterate = false;
    runPaused = true;
    pendingSaveFrame = false;
    void flushVideoInFlight();
    if (statusHint) {
      const count = cbSaveFrames.checked ? savedFramesInRun : runStepsInRun;
      statusHint.textContent = statusMsg || (currentRunId
        ? `Paused at ${count} frames (${currentRunId})`
        : `Paused at ${count} frames`);
    }
    syncRunUI();
  };

  inputRunFrames?.addEventListener('change', () => {
    const v = getRunFramesLimit();
    inputRunFrames.value = String(v);
    if (autoIterate || runPaused) {
      const count = cbSaveFrames.checked ? savedFramesInRun : runStepsInRun;
      if (v === 0) runFrameTarget = 0;
      else if (count < v) runFrameTarget = v;
    }
    syncRunUI();
  });

  const syncAutoMaxHz = () => {
    const raw = Math.round(Number(sliderAutoMaxHz?.value ?? 121));
    automataMaxHz = raw >= 121 || !Number.isFinite(raw) ? 0 : Math.max(1, raw);
    if (valAutoMaxHz) valAutoMaxHz.textContent = automataMaxHz === 0 ? 'Max' : `${automataMaxHz} Hz`;
    if (autoIterate) {
      clearScheduledRunStep();
      scheduleRunStep();
    }
  };
  sliderAutoMaxHz?.addEventListener('input', syncAutoMaxHz);
  syncAutoMaxHz();

  const syncBrushTimerHz = () => {
    const raw = Math.round(Number(sliderBrushTimerHz?.value ?? 30));
    brushTimerHz = Number.isFinite(raw) ? Math.max(1, Math.min(60, raw)) : 30;
    if (valBrushTimerHz) valBrushTimerHz.textContent = `${brushTimerHz} Hz`;
  };
  sliderBrushTimerHz?.addEventListener('input', syncBrushTimerHz);
  syncBrushTimerHz();

  const toggleAutoIterate = () => {
    if (autoIterate) {
      pauseRun();
      return;
    }
    if (runPaused) {
      // Resume in the same run folder / MP4 session without duplicating the last saved frame
      autoIterate = true;
      runPaused = false;
      if (isRecordingFrames() && !currentRunId) {
        currentRunId = makeRunId();
      }
      const limit = getRunFramesLimit();
      const count = cbSaveFrames.checked ? savedFramesInRun : runStepsInRun;
      if (limit === 0) {
        runFrameTarget = 0;
      } else if (runFrameTarget === 0 || count >= runFrameTarget) {
        runFrameTarget = count + limit;
      }
      syncRunUI();
      scheduleRunStep();
      return;
    }
    // Start a fresh run session (new folder or MP4 file)
    ++runGeneration;
    autoIterate = true;
    runPaused = false;
    currentRunId = makeRunId();
    runStepsInRun = 0;
    savedFramesInRun = 0;
    runFrameTarget = getRunFramesLimit();
    if (cbSaveFrames.checked) {
      pendingSaveFrame = true;
      frameNeedsRender = true;
    }
    syncRunUI();
    scheduleRunStep();
  };

  btnStopAutomata?.addEventListener('click', () => {
    stopRun();
    if (statusHint) statusHint.textContent = defaultStatusHint;
  });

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

    const topo = engine.isTorus() ? ' · Torus' : '';
    if (mode === MoveMode.Concur) statusMode.textContent = `Mode: Concur (grad 2 exact)${topo}`;
    else statusMode.textContent = `Mode: Consec${topo}`;
  };

  const fmtRadiusQ = (q: number): string => (q < 10 ? `${q.toFixed(2)} q` : `${q.toFixed(1)} q`);
  const syncBrushRadiusUI = () => {
    const r = engine.getBrushRadius();
    sliderRadius.value = String(Math.max(5, Math.min(1000, Math.round(r * 1000))));
    if (valRadius) valRadius.textContent = fmtRadiusQ(engine.getBrushRadiusQ());
  };

  const syncToolUI = () => {
    const cur = engine.getTool();
    brushSettings.hidden = cur !== ToolId.Brush;
    document.querySelectorAll<HTMLButtonElement>('.tool-btn').forEach((btn) => {
      btn.classList.toggle('active', Number(btn.dataset.tool) === cur);
    });
    syncBrushRadiusUI();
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

  let frameAspect: FrameAspect = '1:1';

  const resizeCanvas = () => {
    const rect = canvasWrap.getBoundingClientRect();
    const availW = Math.max(200, rect.width - 24);
    const availH = Math.max(200, rect.height - 24);
    const cam = engine.getCamera();
    const aspect = frameAspect !== '1:1'
      ? frameAspectRatio(frameAspect)
      : ((settings.projection === 'log_polar' || (settings.tileTorus && engine.isTorus()))
          ? 1.0
          : (cam.canvasY > 0 ? cam.canvasX / cam.canvasY : 1.0));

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

  // Persist open/collapsed state of sidebar <details> categories across refreshes
  const PANEL_STATE_KEY = 'femton-panel-open-state';
  const panelGroups = Array.from(document.querySelectorAll<HTMLDetailsElement>('#sidebar > details.panel-group[data-panel]'));
  try {
    const raw = localStorage.getItem(PANEL_STATE_KEY);
    if (raw) {
      const saved = JSON.parse(raw) as Record<string, unknown>;
      for (const g of panelGroups) {
        const key = g.dataset.panel;
        if (key && typeof saved[key] === 'boolean') {
          g.open = saved[key];
        }
      }
    }
  } catch {
    // Ignore storage errors
  }

  const savePanelState = () => {
    try {
      const state: Record<string, boolean> = {};
      for (const g of panelGroups) {
        const key = g.dataset.panel;
        if (key) state[key] = g.open;
      }
      localStorage.setItem(PANEL_STATE_KEY, JSON.stringify(state));
    } catch {
      // Ignore storage errors
    }
  };
  for (const g of panelGroups) {
    g.addEventListener('toggle', savePanelState);
  }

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

  const finishMeshLoad = () => {
    stopRun();
    engine.resetView();
    resizeCanvas();
    markDirty();
    syncModeUI();
    syncStatsUI();
  };

  const fitInWorker = (image: HTMLImageElement, sample: string, rgba: Uint8Array, width: number, height: number) =>
    new Promise<Uint8Array | null>((resolve, reject) => {
      const worker = new Worker(new URL('./wasm/fit.worker.ts', import.meta.url), { type: 'module' });
      const steps = Number(fitSteps.value);
      const finish = (bytes: Uint8Array | null, error?: string) => {
        worker.terminate();
        pendingFit = undefined;
        fitCancel.hidden = true;
        if (error) reject(new Error(error));
        else resolve(bytes);
      };
      pendingFit = { image, sample, cancel: () => finish(null) };
      fitCancel.hidden = false;
      fitStatus.textContent = 'Building grid…';
      worker.onerror = event => finish(null, event.message || 'Worker failed');
      worker.onmessage = ({ data }) => {
        if (data.error || data.bytes) return finish(data.bytes, data.error);
        fitStatus.textContent = `${data.triangles} triangles · ${data.step}/${steps}`;
      };
      const baseUrl = new URL(import.meta.env.BASE_URL, window.location.href).href;
      worker.postMessage({ baseUrl, rgba, width, height, cell: Number(fitCell.value), steps }, [rgba.buffer]);
    });

  const applyLoadedImage = async (image: HTMLImageElement, sample: string) => {
    const maxDim = Number(selectMaxDim.value) || 0;
    const meshMode = Number(selectImageMode.value);
    const optimized = meshMode === 2;
    const { rgba, width, height } = sampleImageToRgba(image, optimized ? Math.min(maxDim || 1024, 1024) : maxDim);
    if (optimized) {
      const cell = Number(fitCell.value);
      if (initialGrid(width, height, cell).nodes > maxNodes) {
        fitStatus.textContent = 'Grid exceeds 320,000 nodes. Reduce Max dim or increase cell size.';
        return false;
      }
      const request = loadRequest;
      try {
        const bytes = await fitInWorker(image, sample, rgba, width, height);
        if (!bytes || request !== loadRequest) return false;
        if (!engine.loadQua(bytes)) throw new Error('Invalid fitted mesh');
        engine.setColorRenderMode(1);
        syncRenderColorModeUI();
      } catch (error) {
        console.error(error);
        fitStatus.textContent = 'Fit failed. Try a larger cell size.';
        return false;
      }
    } else if (!engine.loadImage(rgba, width, height, meshMode === 1 ? 1 : 0)) return false;
    meshSource = { kind: 'image', image, sample };
    selectPreset.value = sample;
    finishMeshLoad();
    return true;
  };

  const loadImageUrl = async (path: string) => {
    const request = beginLoad();
    const base = new URL(import.meta.env.BASE_URL, window.location.href);
    const image = await loadImageElement(new URL(path, base).href);
    return request === loadRequest && applyLoadedImage(image, path);
  };

  const loadImageFile = async (file: File) => {
    const request = beginLoad();
    const url = URL.createObjectURL(file);
    try {
      const image = await loadImageElement(url);
      return request === loadRequest && applyLoadedImage(image, '');
    } finally {
      URL.revokeObjectURL(url);
    }
  };

  const applyQua = (bytes: Uint8Array, preset = '') => {
    if (!engine.loadQua(bytes)) return false;
    meshSource = { kind: 'qua', bytes, preset };
    selectPreset.value = preset;
    finishMeshLoad();
    return true;
  };

  const loadQuaFile = async (file: File) => {
    const request = beginLoad();
    const bytes = new Uint8Array(await file.arrayBuffer());
    if (request === loadRequest) applyQua(bytes);
  };

  const loadPresetUrl = async (url: string) => {
    const request = beginLoad();
    try {
      const base = new URL(import.meta.env.BASE_URL, window.location.href);
      const res = await fetch(new URL(url, base).href);
      if (!res.ok) return false;
      const bytes = new Uint8Array(await res.arrayBuffer());
      return request === loadRequest && applyQua(bytes, url);
    } catch {
      return false;
    }
  };

  const newCanvas = () => {
    engine.newCanvas();
    beginLoad();
    meshSource = { kind: 'blank' };
    selectPreset.value = 'new';
    finishMeshLoad();
  };

  const newBwTorus = (subdivide: boolean) => {
    if (!engine.newBwTorus(subdivide)) return false;
    beginLoad();
    meshSource = { kind: 'bw_torus', subdivide };
    selectPreset.value = subdivide ? 'new_torus' : 'quad_torus';
    finishMeshLoad();
    return true;
  };

  let syncBoidsUI = () => {};
  let syncTorusGenUI = () => {};
  const khalimskyGridSide = (n: number): number =>
    Math.max(2, Math.min(128, Math.round(Math.sqrt(Math.max(4, n)) * 0.5) * 2));

  const buildBoidsTorus = (count = boidsCount) => {
    const n = Math.max(0, Math.min(1600, Math.round(count)));
    boidsCount = n;
    torusGenLayout = 'random';
    if (!engine.newBoidsTorus(n)) return false;
    syncTorusGenUI();
    beginLoad();
    meshSource = { kind: 'boids', count: n };
    selectPreset.value = 'boids_torus';
    finishMeshLoad();
    return true;
  };

  const buildKhalimskyTorus = (count = boidsCount) => {
    const n = Math.max(0, Math.min(1600, Math.round(count)));
    boidsCount = n;
    torusGenLayout = 'khalimsky';
    if (!engine.newKhalimskyTorus(n)) return false;
    syncTorusGenUI();
    beginLoad();
    meshSource = { kind: 'khalimsky', count: n };
    selectPreset.value = 'khalimsky_torus';
    finishMeshLoad();
    return true;
  };

  const buildOctaveTorus = (octaves = octaveTorusOctaves, cols = octaveTorusCols) => {
    const k = Math.max(1.0, Math.min(12.0, Math.round(octaves * 2) / 2));
    const c = Math.max(4, Math.min(128, Math.round(cols / 2) * 2));
    octaveTorusOctaves = k;
    octaveTorusCols = c;
    if (!engine.newOctaveTorus(k, c)) return false;
    beginLoad();
    meshSource = { kind: 'octave', octaves: k, cols: c };
    selectPreset.value = 'octave_torus';
    finishMeshLoad();
    return true;
  };

  const reloadMesh = () => {
    beginLoad();
    if (meshSource.kind === 'image') applyLoadedImage(meshSource.image, meshSource.sample);
    else if (meshSource.kind === 'qua') applyQua(meshSource.bytes, meshSource.preset);
    else if (meshSource.kind === 'octave') buildOctaveTorus(meshSource.octaves, meshSource.cols);
    else if (meshSource.kind === 'bw_torus') newBwTorus(meshSource.subdivide);
    else if (meshSource.kind === 'boids') buildBoidsTorus(meshSource.count);
    else if (meshSource.kind === 'khalimsky') buildKhalimskyTorus(meshSource.count);
    else newCanvas();
  };

  const loadScenePath = async (scenePath: string): Promise<boolean> => {
    const trimmed = scenePath.trim();
    if (!trimmed) return false;
    stopRun();

    const lower = trimmed.toLowerCase();
    if (lower === 'new') {
      newCanvas();
      return true;
    }

    if (lower === 'new_torus') {
      return newBwTorus(true);
    }

    if (lower === 'quad_torus') {
      return newBwTorus(false);
    }

    if (lower === 'boids_torus') {
      return buildBoidsTorus(boidsCount);
    }

    if (lower === 'khalimsky_torus') {
      return buildKhalimskyTorus(boidsCount);
    }

    if (lower === 'octave_torus') {
      return buildOctaveTorus(octaveTorusOctaves, octaveTorusCols);
    }

    if (/\.(png|jpe?g|webp|bmp|gif)$/i.test(trimmed)) {
      try {
        return await loadImageUrl(trimmed);
      } catch {
        return false;
      }
    }

    // Allow legacy short preset names like "out" -> "presets/out.qua"
    const normalized = trimmed.includes('/') || trimmed.endsWith('.qua')
      ? trimmed
      : `presets/${trimmed}.qua`;
    return loadPresetUrl(normalized);
  };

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
      if (tool === ToolId.Camera) syncBrushRadiusUI();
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
    scheduleRunStep();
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
      syncBrushRadiusUI();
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
    if (file.type === 'application/json' || /\.json$/i.test(file.name)) {
      try {
        const parsed = JSON.parse(await file.text());
        await applyConfig(parsed, { applyLoad: false });
        if (statusHint) statusHint.textContent = `Loaded config from ${file.name}`;
      } catch (err) {
        if (statusHint) statusHint.textContent = `Config JSON error: ${String(err)}`;
      }
      return;
    }
    if (file.type.startsWith('image/') || /\.(png|jpe?g|webp|bmp|gif)$/i.test(file.name)) {
      await loadImageFile(file);
      return;
    }
    await loadQuaFile(file);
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
    syncBrushRadiusUI();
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

  sliderBlend?.addEventListener('input', () => {
    currentBlending = Number(sliderBlend.value) / 1000.0;
    engine.setBlendDistTh(1.0 - currentBlending);
  });

  if (sliderMix) {
    const syncMixIntensity = () => {
      const v = Number(sliderMix.value) / 1000.0;
      if (valMix) valMix.textContent = v.toFixed(3);
      engine.setMixIntensity(v);
    };
    sliderMix.addEventListener('input', syncMixIntensity);
    syncMixIntensity();
  }

  if (sliderMixContour) {
    const syncMixContour = () => {
      const v = Number(sliderMixContour.value) / 1000.0;
      if (valMixContour) valMixContour.textContent = v.toFixed(3);
      engine.setMixContour(v);
    };
    sliderMixContour.addEventListener('input', syncMixContour);
    syncMixContour();
  }

  if (sliderSmooth) {
    const syncSmoothScale = () => {
      const v = Number(sliderSmooth.value) / 1000.0;
      if (valSmooth) valSmooth.textContent = v.toFixed(3);
      engine.setSmoothScale(v);
    };
    sliderSmooth.addEventListener('input', syncSmoothScale);
    syncSmoothScale();
  }

  sliderRadius.addEventListener('input', () => {
    engine.setCursorRadius(Number(sliderRadius.value) / 1000.0);
    syncBrushRadiusUI();
    markDirty(false);
  });
  syncBrushRadiusUI();

  const syncBrushStrength = () => {
    const h = Math.max(0, Math.min(1, Number(sliderBrushStrength?.value ?? 250) / 1000.0));
    if (valBrushStrength) valBrushStrength.textContent = h.toFixed(3);
    engine.setBrushStrength(brushStrengthToGamma(h));
  };
  sliderBrushStrength?.addEventListener('input', syncBrushStrength);
  syncBrushStrength();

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

  document.getElementById('btn-automata')?.addEventListener('click', () => {
    engine.automata();
    markDirty(true);
  });
  btnRunAutomata.addEventListener('click', toggleAutoIterate);
  syncRunUI();

  const btnAutoBfs = document.getElementById('auto-mode-bfs') as HTMLButtonElement;
  const btnAutoBoids = document.getElementById('auto-mode-boids') as HTMLButtonElement;
  const boidsControls = document.getElementById('boids-controls') as HTMLDivElement;
  const bfsControls = document.getElementById('bfs-controls') as HTMLDivElement;
  const sliderTorusN = document.getElementById('slider-torus-n') as HTMLInputElement;
  const valTorusN = document.getElementById('val-torus-n') as HTMLElement;
  const btnTorusLayoutRandom = document.getElementById('torus-layout-random') as HTMLButtonElement;
  const btnTorusLayoutKhalimsky = document.getElementById('torus-layout-khalimsky') as HTMLButtonElement;
  const cbTorusColorUniform = document.getElementById('cb-torus-color-uniform') as HTMLInputElement;
  const rowTorusColorStd = document.getElementById('row-torus-color-std') as HTMLElement;
  const sliderTorusColorStd = document.getElementById('slider-torus-color-std') as HTMLInputElement;
  const valTorusColorStd = document.getElementById('val-torus-color-std') as HTMLElement;
  const cbTorusRefract = document.getElementById('cb-torus-refract') as HTMLInputElement;
  const btnGenerateTorus = document.getElementById('btn-generate-torus') as HTMLButtonElement;
  const sliderBoidsM = document.getElementById('slider-boids-m') as HTMLInputElement;
  const valBoidsM = document.getElementById('val-boids-m') as HTMLElement;
  const sliderBoidsSpeed = document.getElementById('slider-boids-speed') as HTMLInputElement;
  const valBoidsSpeed = document.getElementById('val-boids-speed') as HTMLElement;
  const sliderBoidsAlign = document.getElementById('slider-boids-align') as HTMLInputElement;
  const valBoidsAlign = document.getElementById('val-boids-align') as HTMLElement;
  const sliderBoidsCohesion = document.getElementById('slider-boids-cohesion') as HTMLInputElement;
  const valBoidsCohesion = document.getElementById('val-boids-cohesion') as HTMLElement;
  const sliderBoidsSeparation = document.getElementById('slider-boids-separation') as HTMLInputElement;
  const valBoidsSeparation = document.getElementById('val-boids-separation') as HTMLElement;
  const sliderBoidsSepR = document.getElementById('slider-boids-sep-r') as HTMLInputElement;
  const valBoidsSepR = document.getElementById('val-boids-sep-r') as HTMLElement;
  const selectBoidsNbr = document.getElementById('select-boids-nbr') as HTMLSelectElement;
  const selectBoidsTie = document.getElementById('select-boids-tie') as HTMLSelectElement;
  const cbBoidsBfs = document.getElementById('cb-boids-bfs') as HTMLInputElement;
  const cbBoidsBfsVel = document.getElementById('cb-boids-bfs-vel') as HTMLInputElement;
  const sliderBoidsVelBal = document.getElementById('slider-boids-vel-bal') as HTMLInputElement;
  const valBoidsVelBal = document.getElementById('val-boids-vel-bal') as HTMLElement;
  const selectBoidsVelBalMode = document.getElementById('select-boids-vel-bal-mode') as HTMLSelectElement;
  const rowBoidsBfsWeight = document.getElementById('row-boids-bfs-weight') as HTMLElement;
  const sliderBoidsBfsWeight = document.getElementById('slider-boids-bfs-weight') as HTMLInputElement;
  const valBoidsBfsWeight = document.getElementById('val-boids-bfs-weight') as HTMLElement;
  const cbBoidsZeroMean = document.getElementById('cb-boids-zero-mean') as HTMLInputElement;

  syncTorusGenUI = () => {
    const isK = torusGenLayout === 'khalimsky';
    btnTorusLayoutRandom?.classList.toggle('active', !isK);
    btnTorusLayoutKhalimsky?.classList.toggle('active', isK);
    if (sliderTorusN) sliderTorusN.value = String(boidsCount);
    if (valTorusN) {
      if (isK) {
        const g = khalimskyGridSide(boidsCount);
        valTorusN.textContent = `${g * g} (${g}×${g})`;
      } else {
        valTorusN.textContent = boidsCount === 0 ? '0 (1 node)' : String(boidsCount);
      }
    }
  };
  syncBoidsUI = () => {
    const isBoids = engine.getBoidsMode();
    btnAutoBfs?.classList.toggle('active', !isBoids);
    btnAutoBoids?.classList.toggle('active', isBoids);
    if (bfsControls) bfsControls.hidden = isBoids;
    if (boidsControls) boidsControls.hidden = !isBoids;
  };
  btnAutoBfs?.addEventListener('click', () => {
    engine.setBoidsMode(false);
    syncBoidsUI();
  });
  btnAutoBoids?.addEventListener('click', () => {
    engine.setBoidsMode(true);
    syncBoidsUI();
  });
  sliderTorusN?.addEventListener('input', () => {
    const raw = Number(sliderTorusN.value);
    boidsCount = Number.isFinite(raw) ? Math.max(0, Math.min(1600, Math.round(raw))) : 200;
    syncTorusGenUI();
  });
  btnTorusLayoutRandom?.addEventListener('click', () => {
    torusGenLayout = 'random';
    syncTorusGenUI();
  });
  btnTorusLayoutKhalimsky?.addEventListener('click', () => {
    torusGenLayout = 'khalimsky';
    syncTorusGenUI();
  });
  const syncTorusColorDist = () => {
    const isUniform = Boolean(cbTorusColorUniform?.checked ?? true);
    engine.setTorusColorUniform(isUniform);
    if (rowTorusColorStd) rowTorusColorStd.hidden = isUniform;
    const std = expTorusColorStd(Number(sliderTorusColorStd?.value ?? 639));
    if (valTorusColorStd) valTorusColorStd.textContent = fmtTorusColorStd(std);
    engine.setTorusColorStd(std);
  };
  cbTorusColorUniform?.addEventListener('change', syncTorusColorDist);
  sliderTorusColorStd?.addEventListener('input', syncTorusColorDist);
  syncTorusColorDist();
  const syncTorusRefract = () => {
    engine.setTorusRefract(Boolean(cbTorusRefract?.checked ?? false));
  };
  cbTorusRefract?.addEventListener('change', syncTorusRefract);
  syncTorusRefract();
  btnGenerateTorus?.addEventListener('click', () => {
    const nextSeed = ((engine.getSphereSeed() + 1) >>> 0);
    inputSphereSeed.value = String(nextSeed);
    engine.setSphereSeed(nextSeed);
    if (torusGenLayout === 'khalimsky') buildKhalimskyTorus(boidsCount);
    else buildBoidsTorus(boidsCount);
  });
  syncTorusGenUI();
  const syncBoidsM = () => {
    const v = Math.max(1, Math.min(30, Math.round(Number(sliderBoidsM.value)) || 7));
    valBoidsM.textContent = String(v);
    engine.setBoidsM(v);
  };
  sliderBoidsM?.addEventListener('input', syncBoidsM);
  if (sliderBoidsM) syncBoidsM();
  const syncBoidsSpeed = () => {
    const v = expBoidsSpeed(Number(sliderBoidsSpeed.value));
    valBoidsSpeed.textContent = fmtBoidsSpeed(v);
    engine.setBoidsSpeed(v);
  };
  sliderBoidsSpeed?.addEventListener('input', syncBoidsSpeed);
  if (sliderBoidsSpeed) syncBoidsSpeed();
  const syncBoidsAlign = () => {
    const v = Number(sliderBoidsAlign.value) / 1000.0;
    valBoidsAlign.textContent = v.toFixed(2);
    engine.setBoidsAlign(v);
  };
  sliderBoidsAlign?.addEventListener('input', syncBoidsAlign);
  if (sliderBoidsAlign) syncBoidsAlign();
  const syncBoidsCohesion = () => {
    const v = Number(sliderBoidsCohesion.value) / 1000.0;
    valBoidsCohesion.textContent = v.toFixed(2);
    engine.setBoidsCohesion(v);
  };
  sliderBoidsCohesion?.addEventListener('input', syncBoidsCohesion);
  if (sliderBoidsCohesion) syncBoidsCohesion();
  const syncBoidsSeparation = () => {
    const v = Number(sliderBoidsSeparation.value) / 1000.0;
    valBoidsSeparation.textContent = v.toFixed(2);
    engine.setBoidsSeparation(v);
  };
  sliderBoidsSeparation?.addEventListener('input', syncBoidsSeparation);
  if (sliderBoidsSeparation) syncBoidsSeparation();
  const syncBoidsSepR = () => {
    const v = Number(sliderBoidsSepR.value) / 1000.0;
    valBoidsSepR.textContent = `${v.toFixed(2)}×`;
    engine.setBoidsSepR(v);
  };
  sliderBoidsSepR?.addEventListener('input', syncBoidsSepR);
  if (sliderBoidsSepR) syncBoidsSepR();
  const syncBoidsNbr = () => {
    const mode = Math.max(0, Math.min(2, Number(selectBoidsNbr.value) || 0)) as 0 | 1 | 2;
    engine.setBoidsNbrMode(mode);
  };
  selectBoidsNbr?.addEventListener('change', syncBoidsNbr);
  if (selectBoidsNbr) syncBoidsNbr();
  const syncBoidsTie = () => {
    const mode = Math.max(0, Math.min(2, Number(selectBoidsTie.value) || 0)) as 0 | 1 | 2;
    engine.setBoidsTieMode(mode);
  };
  selectBoidsTie?.addEventListener('change', syncBoidsTie);
  if (selectBoidsTie) syncBoidsTie();
  const syncBoidsBfs = () => {
    const on = Boolean(cbBoidsBfs?.checked);
    engine.setBoidsBfs(on);
    if (rowBoidsBfsWeight) rowBoidsBfsWeight.hidden = !on;
  };
  cbBoidsBfs?.addEventListener('change', syncBoidsBfs);
  if (cbBoidsBfs) syncBoidsBfs();
  const syncBoidsBfsWeight = () => {
    const v = Number(sliderBoidsBfsWeight.value) / 1000.0;
    valBoidsBfsWeight.textContent = v.toFixed(2);
    engine.setBoidsBfsWeight(v);
  };
  sliderBoidsBfsWeight?.addEventListener('input', syncBoidsBfsWeight);
  if (sliderBoidsBfsWeight) syncBoidsBfsWeight();
  const syncBoidsBfsVel = () => {
    engine.setBoidsBfsVel(Boolean(cbBoidsBfsVel?.checked));
  };
  cbBoidsBfsVel?.addEventListener('change', syncBoidsBfsVel);
  if (cbBoidsBfsVel) syncBoidsBfsVel();

  const syncBoidsVelBal = () => {
    const v = Number(sliderBoidsVelBal.value) / 1000.0;
    valBoidsVelBal.textContent = v.toFixed(3);
    engine.setBoidsVelBalance(v);
  };
  sliderBoidsVelBal?.addEventListener('input', syncBoidsVelBal);
  if (sliderBoidsVelBal) syncBoidsVelBal();

  const syncBoidsVelBalMode = () => {
    const m = (Number(selectBoidsVelBalMode?.value) === 1 ? 1 : 0) as 0 | 1;
    engine.setBoidsVelBalMode(m);
  };
  selectBoidsVelBalMode?.addEventListener('change', syncBoidsVelBalMode);
  if (selectBoidsVelBalMode) syncBoidsVelBalMode();
  const syncBoidsZeroMean = () => {
    engine.setBoidsZeroMean(cbBoidsZeroMean.checked);
  };
  cbBoidsZeroMean?.addEventListener('change', syncBoidsZeroMean);
  if (cbBoidsZeroMean) syncBoidsZeroMean();

  const syncHarmonicColor = () => {
    const on = Boolean(cbHarmonicColor?.checked);
    engine.setHarmonicColor(on);
    if (colorRuleHarmonic) colorRuleHarmonic.hidden = !on;
  };
  cbHarmonicColor?.addEventListener('change', syncHarmonicColor);
  syncHarmonicColor();

  syncBoidsUI();

  const syncColorSpace = (redraw: boolean) => {
    const raw = Number(selectColorSpace.value);
    const sp = raw === 1 || raw === 2 || raw === 3 || raw === 4 || raw === 5 || raw === 6 || raw === 7 ? raw : 0;
    engine.setColorSpace(sp);
    if (redraw) markDirty(true);
  };
  selectColorSpace.addEventListener('change', () => syncColorSpace(true));
  syncColorSpace(false);

  selectColorMetric.addEventListener('change', () => {
    engine.setColorMetric(parseColorMetric(selectColorMetric.value));
    markDirty(true);
  });

  const syncSphereWalk = () => {
    const v = expSphereWalk(Number(sliderSphereWalk.value));
    valSphereWalk.textContent = fmtSphereWalk(v);
    engine.setSphereWalk(v);
  };
  sliderSphereWalk.addEventListener('input', syncSphereWalk);
  syncSphereWalk();

  const syncSphereSeed = () => {
    const raw = Number(inputSphereSeed.value);
    const seed = Number.isFinite(raw) ? (Math.max(0, Math.min(4294967295, Math.floor(raw))) >>> 0) : 0;
    inputSphereSeed.value = String(seed);
    engine.setSphereSeed(seed);
  };
  inputSphereSeed.addEventListener('change', syncSphereSeed);
  syncSphereSeed();

  const updateLineSplitLabels = (n1: number, n2: number) => {
    lblLineBlend1.textContent = `<${n1} lines`;
    lblNonlineBlend1.textContent = `!line <${n1}`;
    lblAutoV3_1.textContent = `Repulse <${n1}`;
    if (n2 <= n1) {
      lblLineBlend2.textContent = `${n1}..<${n2} (empty)`;
      lblNonlineBlend2.textContent = `!line ${n1}..<${n2}`;
      lblAutoV3_2.textContent = `Repulse ${n1}..<${n2}`;
    } else if (n2 === n1 + 1) {
      lblLineBlend2.textContent = `${n1} lines`;
      lblNonlineBlend2.textContent = `!line ${n1}`;
      lblAutoV3_2.textContent = `Repulse ${n1}`;
    } else {
      lblLineBlend2.textContent = `${n1}–${n2 - 1} lines`;
      lblNonlineBlend2.textContent = `!line ${n1}–${n2 - 1}`;
      lblAutoV3_2.textContent = `Repulse ${n1}–${n2 - 1}`;
    }
    lblLineBlend3.textContent = `≥${n2} lines`;
    lblNonlineBlend3.textContent = `!line ≥${n2}`;
    lblAutoV3_3.textContent = `Repulse ≥${n2}`;
  };

  const syncLineBlendSplits = (changed: 'n1' | 'n2' | 'both' = 'both') => {
    const raw1 = Math.round(Number(inputLineSplit.value));
    const raw2 = Math.round(Number(inputLineSplit2.value));
    let n1 = Number.isFinite(raw1) ? Math.max(1, Math.min(16, raw1)) : 2;
    let n2 = Number.isFinite(raw2) ? Math.max(1, Math.min(16, raw2)) : 3;
    if (n2 < n1) {
      if (changed === 'n1') n2 = n1;
      else n1 = n2;
    }
    inputLineSplit.value = String(n1);
    inputLineSplit2.value = String(n2);
    updateLineSplitLabels(n1, n2);
    engine.setLineBlendSplit(n1);
    engine.setLineBlendSplit2(n2);
  };
  inputLineSplit.addEventListener('input', () => syncLineBlendSplits('n1'));
  inputLineSplit.addEventListener('change', () => syncLineBlendSplits('n1'));
  inputLineSplit2.addEventListener('input', () => syncLineBlendSplits('n2'));
  inputLineSplit2.addEventListener('change', () => syncLineBlendSplits('n2'));
  syncLineBlendSplits('both');

  const syncLineBlend2 = () => {
    const v = Number(sliderLineBlend2.value) / 1000.0;
    valLineBlend2.textContent = v.toFixed(3);
    engine.setLineBlend2(v);
  };
  sliderLineBlend2.addEventListener('input', syncLineBlend2);
  syncLineBlend2();

  const syncLineBlend1 = () => {
    const v = Number(sliderLineBlend1.value) / 1000.0;
    valLineBlend1.textContent = v.toFixed(3);
    engine.setLineBlend1(v);
  };
  sliderLineBlend1.addEventListener('input', syncLineBlend1);
  syncLineBlend1();

  const syncLineBlend3 = () => {
    const v = Number(sliderLineBlend3.value) / 1000.0;
    valLineBlend3.textContent = v.toFixed(3);
    engine.setLineBlend3(v);
  };
  sliderLineBlend3.addEventListener('input', syncLineBlend3);
  syncLineBlend3();

  const syncNonlineBlend1 = () => {
    const v = Number(sliderNonlineBlend1.value) / 1000.0;
    valNonlineBlend1.textContent = v.toFixed(3);
    engine.setNonlineBlend1(v);
  };
  sliderNonlineBlend1.addEventListener('input', syncNonlineBlend1);
  syncNonlineBlend1();

  const syncNonlineBlend2 = () => {
    const v = Number(sliderNonlineBlend2.value) / 1000.0;
    valNonlineBlend2.textContent = v.toFixed(3);
    engine.setNonlineBlend2(v);
  };
  sliderNonlineBlend2.addEventListener('input', syncNonlineBlend2);
  syncNonlineBlend2();

  const syncNonlineBlend3 = () => {
    const v = Number(sliderNonlineBlend3.value) / 1000.0;
    valNonlineBlend3.textContent = v.toFixed(3);
    engine.setNonlineBlend3(v);
  };
  sliderNonlineBlend3.addEventListener('input', syncNonlineBlend3);
  syncNonlineBlend3();

  const syncHarmContrast = () => {
    const v = expSignedContrast(Number(sliderHarmContrast.value));
    valHarmContrast.textContent = fmtSignedContrast(v);
    engine.setHarmonicContrast(v);
  };
  sliderHarmContrast.addEventListener('input', syncHarmContrast);
  syncHarmContrast();

  const syncHarmWeld = () => {
    const v = Number(sliderHarmWeld.value) / 1000.0;
    valHarmWeld.textContent = v.toFixed(3);
    engine.setHarmonicStarWeld(v);
  };
  sliderHarmWeld.addEventListener('input', syncHarmWeld);
  syncHarmWeld();

  const syncHarmLaplace = () => {
    const v = Number(sliderHarmLaplace.value) / 1000.0;
    valHarmLaplace.textContent = v.toFixed(3);
    engine.setHarmonicLaplace(v);
  };
  sliderHarmLaplace.addEventListener('input', syncHarmLaplace);
  syncHarmLaplace();

  const syncHarmLapInner = () => {
    const v = Number(sliderHarmLapInner.value) / 1000.0;
    valHarmLapInner.textContent = v.toFixed(3);
    engine.setHarmonicLaplaceInner(v);
  };
  sliderHarmLapInner.addEventListener('input', syncHarmLapInner);
  syncHarmLapInner();

  const syncHarmLaplaceMask = () => {
    const mask =
      (cbHarmLapAlong?.checked ? 1 : 0) |
      (cbHarmLapFree?.checked ? 4 : 0) |
      (cbHarmLapContrast?.checked ? 8 : 0);
    engine.setHarmonicLaplaceMask(mask);
  };
  cbHarmLapAlong?.addEventListener('change', syncHarmLaplaceMask);
  cbHarmLapFree?.addEventListener('change', syncHarmLaplaceMask);
  cbHarmLapContrast?.addEventListener('change', syncHarmLaplaceMask);
  syncHarmLaplaceMask();

  const syncHarmLapWeight = () => {
    const raw = Number(selectHarmLapWeight.value);
    const mode = (raw === 1 ? 1 : raw === 2 ? 2 : raw === 3 ? 3 : 0) as 0 | 1 | 2 | 3;
    engine.setHarmonicLaplaceWeight(mode);
  };
  selectHarmLapWeight.addEventListener('change', syncHarmLapWeight);
  syncHarmLapWeight();

  const syncHarmWeight = () => {
    const mode = (Number(selectHarmWeight.value) === 1 ? 1 : 0) as 0 | 1;
    engine.setHarmonicWeightMode(mode);
  };
  selectHarmWeight.addEventListener('change', syncHarmWeight);
  syncHarmWeight();

  const syncHarmContrastMode = () => {
    const raw = Number(selectHarmContrastMode.value);
    const mode = (raw === 1 ? 1 : raw === 2 ? 2 : 0) as 0 | 1 | 2;
    engine.setHarmonicContrastMode(mode);
  };
  selectHarmContrastMode.addEventListener('change', syncHarmContrastMode);
  syncHarmContrastMode();

  const syncHarmContrastLen = () => {
    const v = Number(sliderHarmContrastLen.value) / 1000.0;
    valHarmContrastLen.textContent = v.toFixed(3);
    engine.setHarmonicContrastLen(v);
  };
  sliderHarmContrastLen.addEventListener('input', syncHarmContrastLen);
  syncHarmContrastLen();

  const syncHarmContrastLenMode = () => {
    const raw = Number(selectHarmContrastLenMode.value);
    const mode = (raw === 1 ? 1 : raw === 2 ? 2 : raw === 3 ? 3 : 0) as 0 | 1 | 2 | 3;
    engine.setHarmonicContrastLenMode(mode);
  };
  selectHarmContrastLenMode.addEventListener('change', syncHarmContrastLenMode);
  syncHarmContrastLenMode();

  const syncAutoV3_1 = () => {
    const v = Number(sliderAutoV3_1.value) / 1000.0;
    valAutoV3_1.textContent = `${v.toFixed(2)} q`;
    engine.setAutomataV3_1(v);
  };
  sliderAutoV3_1.addEventListener('input', syncAutoV3_1);
  syncAutoV3_1();

  const syncAutoV3_2 = () => {
    const v = Number(sliderAutoV3_2.value) / 1000.0;
    valAutoV3_2.textContent = `${v.toFixed(2)} q`;
    engine.setAutomataV3_2(v);
  };
  sliderAutoV3_2.addEventListener('input', syncAutoV3_2);
  syncAutoV3_2();

  const syncAutoV3_3 = () => {
    const v = Number(sliderAutoV3_3.value) / 1000.0;
    valAutoV3_3.textContent = `${v.toFixed(2)} q`;
    engine.setAutomataV3_3(v);
  };
  sliderAutoV3_3.addEventListener('input', syncAutoV3_3);
  syncAutoV3_3();

  const selectTipMode = document.getElementById('select-tip-mode') as HTMLSelectElement;
  const syncTipMode = () => {
    const mode = Math.max(0, Math.min(3, Number(selectTipMode.value) || 0)) as 0 | 1 | 2 | 3;
    engine.setTipMode(mode);
  };
  selectTipMode?.addEventListener('change', syncTipMode);
  if (selectTipMode) syncTipMode();

  const selectAutoLinePred = document.getElementById('select-auto-line-pred') as HTMLSelectElement;
  const syncAutoLinePred = () => {
    const pred = Math.max(0, Math.min(2, Number(selectAutoLinePred.value) || 0)) as 0 | 1 | 2;
    engine.setAutomataLinePred(pred);
  };
  selectAutoLinePred?.addEventListener('change', syncAutoLinePred);
  if (selectAutoLinePred) syncAutoLinePred();

  const cbFastAutomata = document.getElementById('cb-fast-automata') as HTMLInputElement;
  cbFastAutomata.addEventListener('change', () => engine.setFastAutomata(cbFastAutomata.checked));
  const cbProcRefract = document.getElementById('cb-proc-refract') as HTMLInputElement;
  const cbProcDecimate = document.getElementById('cb-proc-decimate') as HTMLInputElement;
  const cbProcSederberg = document.getElementById('cb-proc-sederberg') as HTMLInputElement;
  const cbProcColorMix = document.getElementById('cb-proc-color-mix') as HTMLInputElement;
  const selectDelaunayMode = document.getElementById('select-delaunay-mode') as HTMLSelectElement;
  const syncProcessFlags = () => {
    engine.setProcessFlags(
      cbProcRefract.checked,
      cbProcDecimate.checked,
      cbProcSederberg.checked,
      cbProcColorMix.checked
    );
  };
  cbProcRefract.addEventListener('change', syncProcessFlags);
  cbProcDecimate.addEventListener('change', syncProcessFlags);
  cbProcSederberg.addEventListener('change', syncProcessFlags);
  cbProcColorMix.addEventListener('change', syncProcessFlags);
  syncProcessFlags();
  const syncDelaunayMode = () => {
    const raw = Number(selectDelaunayMode.value);
    const mode = (raw === 0 ? 0 : raw === 2 ? 2 : 1) as 0 | 1 | 2;
    engine.setDelaunayMode(mode);
  };
  selectDelaunayMode?.addEventListener('change', syncDelaunayMode);
  if (selectDelaunayMode) syncDelaunayMode();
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
    const v = expMergeCos(Number(sliderMergeCos.value));
    valMergeCos.textContent = fmtMergeCos(v);
    engine.setMergeCosThresh(v);
  };
  sliderMergeCos.addEventListener('input', syncMergeCos);
  syncMergeCos();

  const syncColorZ = (redraw: boolean) => {
    const v = expColorZScale(Number(sliderColorZ.value));
    valColorZ.textContent = fmtColorZScale(v);
    engine.setColorZScale(v);
    if (redraw && engine.getLineNormal()) markDirty(true);
  };
  sliderColorZ.addEventListener('input', () => syncColorZ(true));
  syncColorZ(false);

  const syncRefractLen = () => {
    const v = expRefractLen(Number(sliderRefractLen.value));
    valRefractLen.textContent = `${v.toFixed(1)} q`;
    engine.setRefractLen(v);
  };
  sliderRefractLen.addEventListener('input', syncRefractLen);
  syncRefractLen();

  const syncLineNormal = (redraw: boolean) => {
    const on = Boolean(cbLineNormal?.checked);
    const ns = Boolean(cbNormSplit?.checked);
    engine.setLineNormal(on);
    engine.setNormSplit(ns);
    if (rowRefractCos) rowRefractCos.hidden = !(on || ns);
    if (redraw) markDirty(true);
  };
  cbLineNormal?.addEventListener('change', () => syncLineNormal(true));
  cbNormSplit?.addEventListener('change', () => syncLineNormal(true));
  syncLineNormal(false);

  const syncRefractCos = (redraw: boolean) => {
    const v = expRefractCos(Number(sliderRefractCos.value));
    valRefractCos.textContent = fmtRefractCos(v);
    engine.setRefractCosThresh(v);
    if (redraw && engine.getLineNormal()) markDirty(true);
  };
  sliderRefractCos.addEventListener('input', () => syncRefractCos(true));
  syncRefractCos(false);

  const syncMinEdge = () => {
    const v = expMinEdge(Number(sliderMinEdge.value));
    valMinEdge.textContent = fmtMinEdge(v);
    engine.setMinEdgeLen(v);
  };
  sliderMinEdge.addEventListener('input', syncMinEdge);
  syncMinEdge();

  const syncEvQuant = () => {
    const v = expEvQuantScale(Number(sliderEvQuant.value));
    valEvQuant.textContent = `${v.toFixed(2)}×`;
    engine.setEvQuantScale(v);
    syncBrushRadiusUI();
  };
  sliderEvQuant.addEventListener('input', syncEvQuant);
  syncEvQuant();

  if (sliderBlendLen) {
    const syncBlendLen = () => {
      const v = expBlendLen(Number(sliderBlendLen.value));
      if (valBlendLen) valBlendLen.textContent = `${v.toFixed(1)} q`;
      engine.setBlendLen(v);
    };
    sliderBlendLen.addEventListener('input', syncBlendLen);
    syncBlendLen();
  }

  const syncMixGuard = () => {
    const mask = (cbMixGuardLen?.checked ? 1 : 0) | (cbMixGuardDe?.checked ? 2 : 0);
    engine.setMixGuard(mask);
    if (rowMixLen) rowMixLen.hidden = (mask & 1) === 0;
  };
  cbMixGuardLen?.addEventListener('change', syncMixGuard);
  cbMixGuardDe?.addEventListener('change', syncMixGuard);
  syncMixGuard();

  const syncMixLen = () => {
    const v = expBlendLen(Number(sliderMixLen.value));
    valMixLen.textContent = `${v.toFixed(1)} q`;
    engine.setMixLen(v);
  };
  sliderMixLen.addEventListener('input', syncMixLen);
  syncMixLen();

  const syncAutoNgh = () => {
    const v = Math.max(1, Math.min(20, Math.round(Number(sliderAutoNgh.value)) || 4));
    valAutoNgh.textContent = String(v);
    engine.setAutomataNgh(v);
  };
  sliderAutoNgh.addEventListener('input', syncAutoNgh);
  syncAutoNgh();

  const syncAutoNgh2 = () => {
    const v = Math.max(1, Math.min(120, Math.round(Number(sliderAutoNgh2.value)) || 40));
    valAutoNgh2.textContent = String(v);
    engine.setAutomataNgh2(v);
  };
  sliderAutoNgh2.addEventListener('input', syncAutoNgh2);
  syncAutoNgh2();

  const syncAutoBfsExactM = () => {
    const on = cbAutoBfsExactM.checked;
    lblAutoNgh2.textContent = on ? 'Neighbors M' : 'Far ngh2';
    engine.setAutomataBfsExactM(on);
  };
  cbAutoBfsExactM.addEventListener('change', syncAutoBfsExactM);
  syncAutoBfsExactM();

  const syncAutoV0 = () => {
    const v = Number(sliderAutoV0.value) / 1000.0;
    valAutoV0.textContent = v.toFixed(2);
    engine.setAutomataV0Scale(v);
  };
  sliderAutoV0.addEventListener('input', syncAutoV0);
  syncAutoV0();

  const syncAutoDamp = () => {
    const v = Number(sliderAutoDamp.value) / 1000.0;
    valAutoDamp.textContent = v.toFixed(2);
    engine.setAutomataDamp(v);
  };
  sliderAutoDamp.addEventListener('input', syncAutoDamp);
  syncAutoDamp();

  const syncAutoRadial = () => {
    const v = Number(sliderAutoRadial.value) / 1000.0;
    valAutoRadial.textContent = `${v.toFixed(2)} q`;
    engine.setAutomataRadialPush(v);
  };
  sliderAutoRadial.addEventListener('input', syncAutoRadial);
  syncAutoRadial();

  const fmtRadialFalloff = (k: number, mode: 0 | 1): string => {
    if (k <= 0) return '0.0 (flat)';
    if (mode === 1) return `${k.toFixed(1)} (r₀=${(1 / k).toFixed(2)})`;
    return `k=${k.toFixed(1)}`;
  };
  const syncAutoRadialShape = () => {
    const field = Math.max(0, Math.min(2, Number(selectAutoRadialField.value) || 0)) as 0 | 1 | 2;
    const mode = (Number(selectAutoRadialMode.value) === 1 ? 1 : 0) as 0 | 1;
    const k = Number(sliderAutoRadialFalloff.value) / 100.0;
    engine.setAutomataRadialField(field);
    engine.setAutomataRadialMode(mode);
    engine.setAutomataRadialFalloff(k);
    valAutoRadialFalloff.textContent = fmtRadialFalloff(k, mode);
  };
  selectAutoRadialField.addEventListener('change', syncAutoRadialShape);
  selectAutoRadialMode.addEventListener('change', syncAutoRadialShape);
  sliderAutoRadialFalloff.addEventListener('input', syncAutoRadialShape);
  syncAutoRadialShape();

  const syncAutoDriftY = () => {
    const v = Number(sliderAutoDriftY.value) / 1000.0;
    valAutoDriftY.textContent = `${v.toFixed(2)} q`;
    engine.setAutomataDriftY(v);
  };
  sliderAutoDriftY.addEventListener('input', syncAutoDriftY);
  syncAutoDriftY();

  const syncAutoDriftX = () => {
    const v = Number(sliderAutoDriftX.value) / 1000.0;
    valAutoDriftX.textContent = `${v.toFixed(2)} q`;
    engine.setAutomataDriftX(v);
  };
  sliderAutoDriftX.addEventListener('input', syncAutoDriftX);
  syncAutoDriftX();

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

  const bindLayer = (id: string, key: keyof Pick<RenderSettings, 'nodes' | 'edges' | 'controlNet'>) => {
    const el = document.getElementById(id) as HTMLInputElement;
    el.checked = settings[key];
    el.addEventListener('change', () => {
      settings[key] = el.checked;
      markDirty(false);
    });
    return el;
  };
  const cbNodes = bindLayer('layer-nodes', 'nodes');
  const cbEdges = bindLayer('layer-edges', 'edges');
  const cbMesh = bindLayer('layer-mesh', 'controlNet');

  const sliderLineWidth = document.getElementById('slider-line-width') as HTMLInputElement;
  const valLineWidth = document.getElementById('val-line-width') as HTMLElement;
  const syncLineWidthUI = () => {
    const lw = Math.max(0.25, Math.min(15.0, settings.lineWidth));
    sliderLineWidth.value = String(Math.round(lw * 100));
    valLineWidth.textContent = `${(lw * 2.0).toFixed(1)} px`;
  };
  sliderLineWidth.addEventListener('input', () => {
    settings.lineWidth = Math.max(0.25, Math.min(15.0, Number(sliderLineWidth.value) / 100.0));
    syncLineWidthUI();
    markDirty(false);
  });
  syncLineWidthUI();

  const btnProjPlanar = document.getElementById('proj-planar') as HTMLButtonElement;
  const btnProjLogPolar = document.getElementById('proj-log-polar') as HTMLButtonElement;
  const selectFrameAspect = document.getElementById('select-frame-aspect') as HTMLSelectElement;
  const planarTileControls = document.getElementById('planar-tile-controls') as HTMLDivElement;
  const cbTileTorus = document.getElementById('cb-tile-torus') as HTMLInputElement;
  const lblTileRhombus = document.getElementById('lbl-tile-rhombus') as HTMLLabelElement;
  const cbTileRhombus = document.getElementById('cb-tile-rhombus') as HTMLInputElement;
  const tileOptions = document.getElementById('tile-options') as HTMLDivElement;
  const sliderTileN = document.getElementById('slider-tile-n') as HTMLInputElement;
  const valTileN = document.getElementById('val-tile-n') as HTMLElement;
  const logPolarControls = document.getElementById('log-polar-controls') as HTMLDivElement;
  const sliderLpOctaves = document.getElementById('slider-lp-octaves') as HTMLInputElement;
  const valLpOctaves = document.getElementById('val-lp-octaves') as HTMLElement;
  const sliderLpCols = document.getElementById('slider-lp-cols') as HTMLInputElement;
  const valLpCols = document.getElementById('val-lp-cols') as HTMLElement;
  const btnBuildOctaveTorus = document.getElementById('btn-build-octave-torus') as HTMLButtonElement;
  const sliderLpSectors = document.getElementById('slider-lp-sectors') as HTMLInputElement;
  const valLpSectors = document.getElementById('val-lp-sectors') as HTMLElement;
  const sliderLpRings = document.getElementById('slider-lp-rings') as HTMLInputElement;
  const valLpRings = document.getElementById('val-lp-rings') as HTMLElement;
  const sliderLpTwist = document.getElementById('slider-lp-twist') as HTMLInputElement;
  const valLpTwist = document.getElementById('val-lp-twist') as HTMLElement;
  const rowLpFit = document.getElementById('row-lp-fit') as HTMLElement | null;
  const selectLpFit = document.getElementById('select-lp-fit') as HTMLSelectElement | null;
  const rowLpFitPow = document.getElementById('row-lp-fit-pow') as HTMLElement | null;
  const sliderLpFitPow = document.getElementById('slider-lp-fit-pow') as HTMLInputElement | null;
  const valLpFitPow = document.getElementById('val-lp-fit-pow') as HTMLElement | null;

  const fmtOctaves = (k: number): string => {
    const mult = Math.pow(2, k);
    const multStr = Number.isInteger(mult) ? `${mult}×` : `${mult.toFixed(1)}×`;
    return `${k.toFixed(1)} (${multStr})`;
  };
  const syncProjectionUI = () => {
    const isLp = settings.projection === 'log_polar';
    btnProjPlanar.classList.toggle('active', !isLp);
    btnProjLogPolar.classList.toggle('active', isLp);
    planarTileControls.hidden = isLp;
    cbTileTorus.checked = settings.tileTorus;
    lblTileRhombus.hidden = !settings.tileTorus;
    cbTileRhombus.checked = settings.tileRhombus;
    tileOptions.hidden = !settings.tileTorus;
    sliderTileN.value = String(settings.tileN);
    valTileN.textContent = `${settings.tileN}×${settings.tileN}`;
    logPolarControls.hidden = !isLp;
    sliderLpOctaves.value = String(octaveTorusOctaves);
    valLpOctaves.textContent = fmtOctaves(octaveTorusOctaves);
    sliderLpCols.value = String(octaveTorusCols);
    valLpCols.textContent = String(octaveTorusCols);
    sliderLpSectors.value = String(settings.logPolarSectors);
    valLpSectors.textContent = String(settings.logPolarSectors);
    sliderLpRings.value = String(Math.round(settings.logPolarRings * 100));
    valLpRings.textContent = `${settings.logPolarRings.toFixed(2)}×`;
    sliderLpTwist.value = String(settings.logPolarTwist);
    valLpTwist.textContent = String(settings.logPolarTwist);
    if (selectFrameAspect) selectFrameAspect.value = frameAspect;
    const isNonSquare = frameAspect !== '1:1';
    if (rowLpFit) rowLpFit.hidden = !isNonSquare;
    if (selectLpFit) selectLpFit.value = settings.logPolarFit;
    if (rowLpFitPow) rowLpFitPow.hidden = !isNonSquare || settings.logPolarFit !== 'radial';
    if (sliderLpFitPow) sliderLpFitPow.value = String(Math.round(settings.logPolarFitPow * 100));
    if (valLpFitPow) valLpFitPow.textContent = settings.logPolarFitPow.toFixed(2);
    engine.setViewTiling(!isLp && settings.tileTorus, settings.tileN, settings.tileRhombus);
    syncBrushRadiusUI();
  };
  selectFrameAspect?.addEventListener('change', () => {
    frameAspect = parseFrameAspect(selectFrameAspect.value) ?? '1:1';
    syncProjectionUI();
    resizeCanvas();
    markDirty(false);
  });
  selectLpFit?.addEventListener('change', () => {
    settings.logPolarFit = parseLogPolarFit(selectLpFit.value) ?? 'radial';
    syncProjectionUI();
    markDirty(false);
  });
  sliderLpFitPow?.addEventListener('input', () => {
    const v = Math.max(0.25, Math.min(4.0, Number(sliderLpFitPow.value) / 100.0));
    settings.logPolarFitPow = Number.isFinite(v) ? v : 1.0;
    if (valLpFitPow) valLpFitPow.textContent = settings.logPolarFitPow.toFixed(2);
    markDirty(false);
  });
  btnProjPlanar.addEventListener('click', () => {
    settings.projection = 'planar';
    syncProjectionUI();
    resizeCanvas();
    markDirty(false);
  });
  btnProjLogPolar.addEventListener('click', () => {
    settings.projection = 'log_polar';
    syncProjectionUI();
    resizeCanvas();
    markDirty(false);
  });
  cbTileTorus.addEventListener('change', () => {
    settings.tileTorus = cbTileTorus.checked;
    syncProjectionUI();
    resizeCanvas();
    markDirty(false);
  });
  cbTileRhombus.addEventListener('change', () => {
    settings.tileRhombus = cbTileRhombus.checked;
    engine.setViewTiling(settings.projection === 'planar' && settings.tileTorus, settings.tileN, settings.tileRhombus);
    syncBrushRadiusUI();
    markDirty(false);
  });
  sliderTileN.addEventListener('input', () => {
    settings.tileN = Math.max(1, Math.min(16, Math.round(Number(sliderTileN.value)) || 1));
    valTileN.textContent = `${settings.tileN}×${settings.tileN}`;
    engine.setViewTiling(settings.projection === 'planar' && settings.tileTorus, settings.tileN, settings.tileRhombus);
    syncBrushRadiusUI();
    markDirty(false);
  });
  sliderLpOctaves.addEventListener('input', () => {
    const raw = Number(sliderLpOctaves.value);
    octaveTorusOctaves = Math.max(1.0, Math.min(12.0, Number.isFinite(raw) ? Math.round(raw * 2) / 2 : 2.0));
    valLpOctaves.textContent = fmtOctaves(octaveTorusOctaves);
  });
  sliderLpCols.addEventListener('input', () => {
    octaveTorusCols = Math.max(4, Math.min(128, Math.round((Number(sliderLpCols.value) || 40) / 2) * 2));
    valLpCols.textContent = String(octaveTorusCols);
  });
  btnBuildOctaveTorus.addEventListener('click', () => {
    buildOctaveTorus(octaveTorusOctaves, octaveTorusCols);
  });
  sliderLpSectors.addEventListener('input', () => {
    settings.logPolarSectors = Math.max(1, Math.min(16, Math.round(Number(sliderLpSectors.value)) || 1));
    valLpSectors.textContent = String(settings.logPolarSectors);
    markDirty(false);
  });
  sliderLpRings.addEventListener('input', () => {
    settings.logPolarRings = Math.max(0.25, Math.min(8.0, Number(sliderLpRings.value) / 100.0));
    valLpRings.textContent = `${settings.logPolarRings.toFixed(2)}×`;
    markDirty(false);
  });
  sliderLpTwist.addEventListener('input', () => {
    settings.logPolarTwist = Math.max(-4, Math.min(4, Math.round(Number(sliderLpTwist.value)) || 0));
    valLpTwist.textContent = String(settings.logPolarTwist);
    markDirty(false);
  });
  syncProjectionUI();

  // Painting export / save / load / presets / new
  const pngCanvas = document.createElement('canvas');
  let pngRenderer: FemtonRenderer | undefined;
  const displayGl = canvas.getContext('webgl2')!;
  const maxPngDim = String(Math.min(displayGl.getParameter(displayGl.MAX_TEXTURE_SIZE),
    displayGl.getParameter(displayGl.MAX_RENDERBUFFER_SIZE), ...displayGl.getParameter(displayGl.MAX_VIEWPORT_DIMS)));
  pngWidth.max = maxPngDim;
  pngHeight.max = maxPngDim;

  const uploadPreparedMesh = (target: FemtonRenderer) => {
    const frame = engine.getPreparedFrame();
    target.uploadMesh(
      frame.surfaceBytes,
      frame.surfaceVertexCount,
      frame.edgesBytes,
      frame.edgesVertexCount,
      frame.contourBytes,
      frame.contourCount
    );
  };

  const updateDisplayMesh = () => {
    engine.prepareFrame();
    uploadPreparedMesh(renderer);
    meshNeedsUpload = false;
    frameNeedsRender = true;
  };

  const canvasToPngBlob = async (): Promise<Blob | null> => {
    try {
      if (!pngWidth.checkValidity()) throw new Error(pngWidth.validationMessage);
      if (!pngHeight.checkValidity()) throw new Error(pngHeight.validationMessage);
      const exportW = Math.floor(pngWidth.valueAsNumber);
      const exportH = Math.floor(pngHeight.valueAsNumber);
      const cam = engine.getCamera();
      const liveFrameAspect = frameAspect !== '1:1'
        ? frameAspectRatio(frameAspect)
        : ((settings.projection === 'log_polar' || (settings.tileTorus && engine.isTorus()))
            ? 1.0
            : (cam.canvasY > 0 ? cam.canvasX / cam.canvasY : 1.0));
      if (pngCanvas.width !== exportW || pngCanvas.height !== exportH) {
        pngCanvas.width = exportW;
        pngCanvas.height = exportH;
      }
      pngRenderer ??= new FemtonRenderer(pngCanvas);
      pngRenderer.resize(exportW, exportH);
      if (meshNeedsUpload) updateDisplayMesh();
      uploadPreparedMesh(pngRenderer);
      pngRenderer.render(engine, settings, false, liveFrameAspect);
      const blob = await new Promise<Blob | null>(resolve => pngCanvas.toBlob(resolve, 'image/png'));
      if (!blob) throw new Error('PNG encoding failed');
      return blob;
    } catch (error) {
      autoIterate = false;
      pendingSaveFrame = false;
      syncRunUI();
      statusHint.textContent = `PNG export failed: ${error}`;
      return null;
    }
  };

  const saveCurrentCanvasFrame = async (iter: number): Promise<string | undefined> => {
    const runId = currentRunId || makeRunId();
    const blob = await canvasToPngBlob();
    if (!blob) return;
    const name = `frame_${String(iter).padStart(4, '0')}.png`;

    try {
      if (customFrameDirHandle) {
        const subDir = await customFrameDirHandle.getDirectoryHandle(runId, { create: true });
        const fileHandle = await subDir.getFileHandle(name, { create: true });
        const writable = await fileHandle.createWritable();
        await writable.write(blob);
        await writable.close();
        return `Saved ${customFrameDirHandle.name}/${runId}/${name}`;
      }

      const res = await fetch(`/api/save-frame?run=${encodeURIComponent(runId)}&name=${encodeURIComponent(name)}`, {
        method: 'POST',
        headers: { 'Content-Type': 'image/png' },
        body: blob,
      });
      if (res.ok) {
        const data = await res.json();
        return `Saved ${data.path}`;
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
    return `Downloaded ${runId}_${name}`;
  };

  const exportPng = async () => {
    const blob = await canvasToPngBlob();
    if (!blob) return;
    const link = document.createElement('a');
    link.download = `femton-${Date.now()}.png`;
    link.href = URL.createObjectURL(blob);
    link.click();
    URL.revokeObjectURL(link.href);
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

  // Direct raw WebGL -> ffmpeg MP4 recording (double-buffered, 1 frame in-flight over localhost)
  let videoSessionId: string | null = null;
  let videoSessionPath = '';
  let videoSessionW = 0;
  let videoSessionH = 0;
  let videoPixelBufs: [Uint8Array, Uint8Array] | null = null;
  let videoBufIdx = 0;
  let videoInFlight: Promise<void> | null = null;
  let videoUploadError: string | null = null;
  let videoStartTimeMs = 0;

  const getVideoFps = (): number => {
    const v = Math.round(Number(inputVideoFps?.value ?? 60));
    return Number.isFinite(v) ? Math.max(1, Math.min(240, v)) : 60;
  };
  const getVideoCrf = (): number => {
    const v = Math.round(Number(inputVideoCrf?.value ?? 14));
    return Number.isFinite(v) ? Math.max(0, Math.min(51, v)) : 14;
  };
  const getVideoSpeed = (): number => {
    const v = Math.round(Number(inputVideoSpeed?.value ?? 1));
    return Number.isFinite(v) ? Math.max(1, Math.min(64, v)) : 1;
  };
  let videoCpuAccumBuf: Uint32Array | null = null;
  let videoCpuTmpBuf: Uint8Array | null = null;

  flushVideoInFlight = async () => {
    if (videoInFlight) {
      await videoInFlight;
      videoInFlight = null;
    }
  };

  finishVideoRecording = async (showStatus = true) => {
    await flushVideoInFlight();
    const id = videoSessionId;
    if (!id) return;
    videoSessionId = null;
    videoSessionW = 0;
    videoSessionH = 0;
    const savedPath = videoSessionPath;
    videoSessionPath = '';
    try {
      const res = await fetch(`/api/video/finish?id=${encodeURIComponent(id)}`, { method: 'POST' });
      const data = await res.json();
      if (!res.ok || !data.ok) {
        if (showStatus && statusHint) statusHint.textContent = `MP4 finalize error: ${data.error || res.statusText}`;
        return;
      }
      if (showStatus && statusHint && !data.alreadyClosed) {
        const mb = ((Number(data.bytes) || 0) / (1024 * 1024)).toFixed(2);
        statusHint.textContent = `Saved MP4: ${data.path || savedPath} (${data.frames} frames · ${mb} MB)`;
      }
    } catch (err) {
      if (showStatus && statusHint) statusHint.textContent = `MP4 finalize failed: ${String(err)}`;
    }
  };

  const startVideoSessionIfNeeded = async (exportW: number, exportH: number): Promise<boolean> => {
    if (videoSessionId && videoSessionW === exportW && videoSessionH === exportH) {
      return true;
    }
    if (videoSessionId) {
      await finishVideoRecording(false);
    }
    const runId = currentRunId || makeRunId();
    const fps = getVideoFps();
    const crf = getVideoCrf();
    const res = await fetch('/api/video/start', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ run: runId, width: exportW, height: exportH, fps, crf, preset: 'veryfast' }),
    });
    const data = await res.json();
    if (!res.ok || !data.ok) {
      throw new Error(data.error || `HTTP ${res.status}`);
    }
    videoSessionId = data.id;
    videoSessionPath = data.path;
    videoSessionW = exportW;
    videoSessionH = exportH;
    videoUploadError = null;
    videoStartTimeMs = performance.now();
    const byteLen = exportW * exportH * 4;
    if (!videoPixelBufs || videoPixelBufs[0].length !== byteLen) {
      videoPixelBufs = [new Uint8Array(byteLen), new Uint8Array(byteLen)];
      videoBufIdx = 0;
    }
    return true;
  };

  const captureAndSendVideoFrame = async (stepsThisFrame: number): Promise<string | undefined> => {
    try {
      if (videoUploadError) {
        const err = videoUploadError;
        videoUploadError = null;
        throw new Error(err);
      }
      if (!pngWidth.checkValidity()) throw new Error(pngWidth.validationMessage);
      if (!pngHeight.checkValidity()) throw new Error(pngHeight.validationMessage);
      const exportW = Math.floor(pngWidth.valueAsNumber);
      const exportH = Math.floor(pngHeight.valueAsNumber);
      if ((exportW & 1) !== 0 || (exportH & 1) !== 0) {
        throw new Error(`MP4 requires even Width & Height (got ${exportW}×${exportH})`);
      }
      await startVideoSessionIfNeeded(exportW, exportH);

      const cam = engine.getCamera();
      const liveFrameAspect = frameAspect !== '1:1'
        ? frameAspectRatio(frameAspect)
        : ((settings.projection === 'log_polar' || (settings.tileTorus && engine.isTorus()))
            ? 1.0
            : (cam.canvasY > 0 ? cam.canvasX / cam.canvasY : 1.0));
      if (pngCanvas.width !== exportW || pngCanvas.height !== exportH) {
        pngCanvas.width = exportW;
        pngCanvas.height = exportH;
      }
      pngRenderer ??= new FemtonRenderer(pngCanvas);
      pngRenderer.resize(exportW, exportH);

      const steps = Math.max(1, stepsThisFrame);
      const blend = steps > 1 && Boolean(cbVideoBlend?.checked);
      const buf = videoPixelBufs![videoBufIdx];

      if (blend) {
        const useGpuAccum = pngRenderer.supportsGpuAccum();
        const byteLen = exportW * exportH * 4;
        if (!useGpuAccum) {
          if (!videoCpuAccumBuf || videoCpuAccumBuf.length !== byteLen) {
            videoCpuAccumBuf = new Uint32Array(byteLen);
            videoCpuTmpBuf = new Uint8Array(byteLen);
          } else {
            videoCpuAccumBuf.fill(0);
          }
        }
        let gpuOk = useGpuAccum;
        for (let k = 0; k < steps; ++k) {
          lastAutoStepMs = performance.now();
          engine.automata();
          ++runStepsInRun;
          meshNeedsUpload = true;
          if (k === steps - 1) {
            if (meshNeedsUpload) updateDisplayMesh();
          } else {
            engine.prepareFrame();
          }
          uploadPreparedMesh(pngRenderer);
          if (gpuOk) {
            gpuOk = pngRenderer.renderAccumulateStep(engine, settings, k, steps, liveFrameAspect);
            if (!gpuOk) {
              // Rare fallback if RGBA16F framebuffer failed at runtime: re-render current frame to CPU accum
              if (!videoCpuAccumBuf || videoCpuAccumBuf.length !== byteLen) {
                videoCpuAccumBuf = new Uint32Array(byteLen);
                videoCpuTmpBuf = new Uint8Array(byteLen);
              } else {
                videoCpuAccumBuf.fill(0);
              }
            }
          }
          if (!gpuOk) {
            pngRenderer.render(engine, settings, false, liveFrameAspect);
            pngRenderer.readDefaultFramebufferInto(videoCpuTmpBuf!);
            const acc = videoCpuAccumBuf!;
            const tmp = videoCpuTmpBuf!;
            for (let i = 0; i < byteLen; ++i) acc[i] += tmp[i];
          }
        }
        if (gpuOk) {
          pngRenderer.readDefaultFramebufferInto(buf);
        } else {
          const acc = videoCpuAccumBuf!;
          const half = steps >> 1;
          for (let i = 0; i < byteLen; ++i) buf[i] = Math.floor((acc[i] + half) / steps);
        }
      } else {
        for (let k = 0; k < steps; ++k) {
          lastAutoStepMs = performance.now();
          engine.automata();
          ++runStepsInRun;
        }
        markDirty(true);
        if (meshNeedsUpload) updateDisplayMesh();
        uploadPreparedMesh(pngRenderer);
        pngRenderer.render(engine, settings, false, liveFrameAspect);
        pngRenderer.readDefaultFramebufferInto(buf);
      }

      // Await the previous in-flight HTTP/ffmpeg frame write before queuing the next one
      // (keeps at most 1 frame in-flight while overlapping simulation + GPU render with ffmpeg encoding).
      await flushVideoInFlight();
      if (videoUploadError) {
        const err = videoUploadError;
        videoUploadError = null;
        throw new Error(err);
      }

      const sid = videoSessionId;
      if (!sid) return undefined;
      videoBufIdx ^= 1;
      videoInFlight = fetch(`/api/video/frame?id=${encodeURIComponent(sid)}`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/octet-stream' },
        body: buf as unknown as BodyInit,
      }).then(async (res) => {
        if (!res.ok) {
          let msg = `HTTP ${res.status}`;
          try {
            const d = await res.json();
            if (d?.error) msg = d.error;
          } catch {
            // ignore
          }
          videoUploadError = msg;
        }
      }).catch((err) => {
        videoUploadError = String(err);
      });

      return videoSessionPath;
    } catch (error) {
      autoIterate = false;
      pendingSaveFrame = false;
      void finishVideoRecording(false);
      syncRunUI();
      statusHint.textContent = `MP4 export failed: ${error}`;
      return undefined;
    }
  };

  cbSaveFrames?.addEventListener('change', () => {
    if (cbSaveFrames.checked && cbSaveVideo.checked) {
      cbSaveVideo.checked = false;
      void finishVideoRecording(true);
    }
    if (!cbSaveFrames.checked) {
      pendingSaveFrame = false;
      if (statusHint) statusHint.textContent = defaultStatusHint;
    } else if (autoIterate && !currentRunId) {
      currentRunId = makeRunId();
      savedFramesInRun = 0;
    }
    syncRunUI();
  });

  cbSaveVideo?.addEventListener('change', () => {
    if (cbSaveVideo.checked && cbSaveFrames.checked) {
      cbSaveFrames.checked = false;
    }
    if (!cbSaveVideo.checked) {
      pendingSaveFrame = false;
      void finishVideoRecording(true);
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

  const updateImageImport = () => {
    fitOptions.hidden = selectImageMode.value !== '2';
    const source = pendingFit ?? (meshSource.kind === 'image' ? meshSource : undefined);
    if (source) {
      beginLoad();
      void applyLoadedImage(source.image, source.sample);
    }
  };
  for (const control of [selectMaxDim, selectImageMode, fitCell, fitSteps]) {
    control.addEventListener('change', updateImageImport);
  }

  document.getElementById('btn-load-image')?.addEventListener('click', () => {
    inputFileImage.click();
  });

  document.getElementById('btn-reload-mesh')?.addEventListener('click', reloadMesh);

  inputFileImage.addEventListener('change', async () => {
    const file = inputFileImage.files?.[0];
    if (file) await loadImageFile(file);
    inputFileImage.value = '';
  });

  inputFileQua.addEventListener('change', async () => {
    const file = inputFileQua.files?.[0];
    if (!file) return;
    await loadQuaFile(file);
    inputFileQua.value = '';
  });

  selectPreset.addEventListener('change', async () => {
    const val = selectPreset.value;
    if (!val) return;
    await loadScenePath(val);
  });

  document.getElementById('btn-new-canvas')?.addEventListener('click', newCanvas);

  // --- JSON Config (public/config.json) collect / apply / modal / save / load ---

  const collectConfig = (): FemtonConfig => {
    const [br, bg, bb] = engine.getBrushColor();
    const mask = engine.getBrushActions();
    const actions: Record<BrushActionName, boolean> = {
      blend: (mask & BrushAction.Blend) !== 0,
      mix: (mask & BrushAction.Mix) !== 0,
      drop: (mask & BrushAction.Drop) !== 0,
      rub: (mask & BrushAction.Rub) !== 0,
      push: (mask & BrushAction.Push) !== 0,
      timer: (mask & BrushAction.Timer) !== 0,
      contrast: (mask & BrushAction.Contrast) !== 0,
      blur: (mask & BrushAction.Blur) !== 0,
      smooth: (mask & BrushAction.Smooth) !== 0,
      rule: (mask & BrushAction.Rule) !== 0,
    };

    const currentLoad =
      (meshSource.kind === 'image' && meshSource.sample) ||
      selectPreset.value ||
      configuredLoadPath;

    return {
      load: currentLoad,
      brush: {
        tool: toolToString(engine.getTool()),
        color: rgbToHex(br, bg, bb),
        blend_q: roundNum(engine.getBlendLen(), 4),
        blending: roundNum(currentBlending, 4),
        mix: roundNum(engine.getMixIntensity(), 4),
        mix_contour: roundNum(engine.getMixContour(), 4),
        smooth: roundNum(engine.getSmoothScale(), 4),
        rule: roundNum(engine.getRuleScale(), 4),
        diffuse: roundNum(engine.getDiffuseRate(), 4),
        radius: roundNum(engine.getBrushRadius(), 4),
        strength: roundNum(gammaToBrushStrength(engine.getBrushStrength()), 3),
        timer_hz: brushTimerHz,
        norm_smooth: engine.getNormSmooth(),
        actions,
      },
      triangulation: {
        move_mode: moveModeToString(engine.getMoveMode()),
        reverse_flow: engine.getReverseFlow(),
        tip_mode: tipModeToString(engine.getTipMode()),
        automata_line_pred: linePredToString(engine.getAutomataLinePred()),
        color_space: colorSpaceToString(engine.getColorSpace()),
        color_metric: engine.getColorMetric(),
        sphere_walk: roundNum(engine.getSphereWalk(), 5),
        sphere_seed: engine.getSphereSeed(),
        line_blend_split: engine.getLineBlendSplit(),
        line_blend_split_2: engine.getLineBlendSplit2(),
        line_blend_1: roundNum(engine.getLineBlend1(), 4),
        line_blend_2: roundNum(engine.getLineBlend2(), 4),
        line_blend_3: roundNum(engine.getLineBlend3(), 4),
        nonline_blend_1: roundNum(engine.getNonlineBlend1(), 4),
        nonline_blend_2: roundNum(engine.getNonlineBlend2(), 4),
        nonline_blend_3: roundNum(engine.getNonlineBlend3(), 4),
        harmonic_contrast: roundNum(engine.getHarmonicContrast(), 5),
        harmonic_star_weld: roundNum(engine.getHarmonicStarWeld(), 4),
        harmonic_laplace: roundNum(engine.getHarmonicLaplace(), 4),
        harmonic_laplace_along: (engine.getHarmonicLaplaceMask() & 1) !== 0,
        harmonic_laplace_inner: roundNum(engine.getHarmonicLaplaceInner(), 4),
        harmonic_laplace_contrast: (engine.getHarmonicLaplaceMask() & 8) !== 0,
        harmonic_laplace_free: (engine.getHarmonicLaplaceMask() & 4) !== 0,
        harmonic_laplace_weight: harmonicLaplaceWeightToString(engine.getHarmonicLaplaceWeight()),
        harmonic_color: engine.getHarmonicColor(),
        harmonic_weight: harmonicWeightToString(engine.getHarmonicWeightMode()),
        harmonic_contrast_mode: harmonicContrastModeToString(engine.getHarmonicContrastMode()),
        harmonic_contrast_len: roundNum(engine.getHarmonicContrastLen(), 4),
        harmonic_contrast_len_mode: harmonicContrastLenModeToString(engine.getHarmonicContrastLenMode()),
        process: {
          refract: cbProcRefract.checked,
          decimate: cbProcDecimate.checked,
          sederberg: cbProcSederberg.checked,
          color_mix: cbProcColorMix.checked,
        },
        fast_automata: cbFastAutomata.checked,
        delaunay_mode: delaunayModeToString(engine.getDelaunayMode()),
        save_frames: cbSaveFrames.checked,
        save_video: cbSaveVideo.checked,
        video_fps: getVideoFps(),
        video_crf: getVideoCrf(),
        video_speed: getVideoSpeed(),
        video_blend: Boolean(cbVideoBlend?.checked),
        run_frames: getRunFramesLimit(),
        automata_max_hz: automataMaxHz,
        png_width: pngWidth.checkValidity() ? Math.floor(pngWidth.valueAsNumber) : 1080,
        png_height: pngHeight.checkValidity() ? Math.floor(pngHeight.valueAsNumber) : 1080,
        contour_delta_e: roundNum(engine.getColorDistTh(), 4),
        merge_delta_e: roundNum(engine.getMergeColorDistTh(), 4),
        merge_cos: roundNum(engine.getMergeCosThresh(), 6),
        ev_quant_scale: roundNum(engine.getEvQuantScale(), 4),
        color_z_q: roundNum(engine.getColorZScale(), 4),
        refract_q: roundNum(engine.getRefractLen(), 4),
        line_normal: engine.getLineNormal(),
        norm_split: engine.getNormSplit(),
        refract_cos: roundNum(engine.getRefractCosThresh(), 6),
        min_edge_q: roundNum(engine.getMinEdgeLen(), 4),
        mix_q: roundNum(engine.getMixLen(), 4),
        mix_guard: mixGuardToString(engine.getMixGuard()),
        automata_ngh: engine.getAutomataNgh(),
        automata_ngh2: engine.getAutomataNgh2(),
        automata_bfs_exact_m: engine.getAutomataBfsExactM(),
        automata_v3_1: roundNum(engine.getAutomataV3_1(), 4),
        automata_v3_2: roundNum(engine.getAutomataV3_2(), 4),
        automata_v3_3: roundNum(engine.getAutomataV3_3(), 4),
        automata_v0_scale: roundNum(engine.getAutomataV0Scale(), 4),
        automata_damp: roundNum(engine.getAutomataDamp(), 4),
        automata_radial_push: roundNum(engine.getAutomataRadialPush(), 4),
        automata_radial_field: radialFieldToString(engine.getAutomataRadialField()),
        automata_radial_mode: radialModeToString(engine.getAutomataRadialMode()),
        automata_radial_falloff: roundNum(engine.getAutomataRadialFalloff(), 4),
        automata_drift_x: roundNum(engine.getAutomataDriftX(), 4),
        automata_drift_y: roundNum(engine.getAutomataDriftY(), 4),
        boids_mode: engine.getBoidsMode(),
        boids_n: boidsCount,
        torus_color_uniform: engine.getTorusColorUniform(),
        torus_color_std: roundNum(engine.getTorusColorStd(), 5),
        torus_refract: engine.getTorusRefract(),
        boids_m: engine.getBoidsM(),
        boids_speed: roundNum(engine.getBoidsSpeed(), 5),
        boids_align: roundNum(engine.getBoidsAlign(), 4),
        boids_cohesion: roundNum(engine.getBoidsCohesion(), 4),
        boids_separation: roundNum(engine.getBoidsSeparation(), 4),
        boids_sep_r: roundNum(engine.getBoidsSepR(), 4),
        boids_nbr_mode: boidsNbrModeToString(engine.getBoidsNbrMode()),
        boids_tie_mode: boidsTieModeToString(engine.getBoidsTieMode()),
        boids_bfs: engine.getBoidsBfs(),
        boids_bfs_weight: roundNum(engine.getBoidsBfsWeight(), 4),
        boids_bfs_vel: engine.getBoidsBfsVel(),
        boids_vel_balance: roundNum(engine.getBoidsVelBalance(), 4),
        boids_vel_bal_mode: boidsVelBalModeToString(engine.getBoidsVelBalMode()),
        boids_zero_mean: engine.getBoidsZeroMean(),
      },
      layers: {
        color_mode: colorModeToString(engine.getColorRenderMode()),
        projection: settings.projection,
        frame_aspect: frameAspect,
        tile_torus: settings.tileTorus,
        tile_n: settings.tileN,
        tile_rhombus: settings.tileRhombus,
        log_polar_sectors: settings.logPolarSectors,
        log_polar_rings: roundNum(settings.logPolarRings, 4),
        log_polar_twist: settings.logPolarTwist,
        log_polar_fit: settings.logPolarFit,
        log_polar_fit_pow: roundNum(settings.logPolarFitPow, 3),
        log_polar_octaves: octaveTorusOctaves,
        log_polar_cols: octaveTorusCols,
        nodes: settings.nodes,
        edges: settings.edges,
        mesh: settings.controlNet,
        line_width: roundNum(settings.lineWidth, 4),
        point_size: roundNum(settings.pointSize, 4),
      },
      image_import: {
        max_dim: Number(selectMaxDim.value) || 0,
        mesh_mode: meshModeToString(Number(selectImageMode.value)),
        fit_cell: Number(fitCell.value),
        fit_steps: Number(fitSteps.value),
      },
    };
  };

  const applyConfig = async (raw: unknown, opts: { applyLoad?: boolean } = {}): Promise<FemtonConfig> => {
    const cfg = normalizeConfig(raw);
    let meshChanged = false;

    if (typeof cfg.load === 'string' && cfg.load.trim()) {
      configuredLoadPath = cfg.load.trim();
    }

    // 1. Image import settings (apply BEFORE loading an image if applyLoad is true)
    if (cfg.image_import) {
      const imp = cfg.image_import;
      if (typeof imp.max_dim === 'number' && Number.isFinite(imp.max_dim)) {
        const dimStr = String(Math.max(0, Math.round(imp.max_dim)));
        if (!Array.from(selectMaxDim.options).some((o) => o.value === dimStr)) {
          const opt = document.createElement('option');
          opt.value = dimStr;
          opt.textContent = dimStr === '0' ? 'Original' : `${dimStr} px`;
          selectMaxDim.appendChild(opt);
        }
        selectMaxDim.value = dimStr;
      }
      const mm = parseMeshMode(imp.mesh_mode);
      if (mm !== undefined) {
        selectImageMode.value = String(mm);
      }
      fitOptions.hidden = selectImageMode.value !== '2';
      for (const [select, value] of [[fitCell, imp.fit_cell], [fitSteps, imp.fit_steps]] as const) {
        if (Array.from(select.options).some(o => o.value === String(value))) select.value = String(value);
      }
    }

    // 2. Brush & Blending
    if (cfg.brush) {
      const b = cfg.brush;
      const toolId = parseTool(b.tool);
      if (toolId !== undefined) {
        engine.setTool(toolId);
        syncToolUI();
      }
      if (typeof b.color === 'string') {
        const [r, g, bl] = hexToRgb(b.color);
        engine.setBrushColor(r, g, bl, 1.0);
        syncColorUI();
      }
      if (typeof b.blend_q === 'number' && Number.isFinite(b.blend_q)) {
        const v = Math.max(0.5, Math.min(300, b.blend_q));
        if (sliderBlendLen) sliderBlendLen.value = String(invBlendLen(v));
        if (valBlendLen) valBlendLen.textContent = `${v.toFixed(1)} q`;
        engine.setBlendLen(v);
      }
      if (typeof b.blending === 'number' && Number.isFinite(b.blending)) {
        currentBlending = Math.max(0, Math.min(1, b.blending));
        if (sliderBlend) sliderBlend.value = String(Math.round(currentBlending * 1000));
        engine.setBlendDistTh(1.0 - currentBlending);
      }
      if (typeof b.mix === 'number' && Number.isFinite(b.mix)) {
        const v = Math.max(-1, Math.min(1, b.mix));
        if (sliderMix) sliderMix.value = String(Math.round(v * 1000));
        if (valMix) valMix.textContent = v.toFixed(3);
        engine.setMixIntensity(v);
      }
      if (typeof b.mix_contour === 'number' && Number.isFinite(b.mix_contour)) {
        const v = Math.max(-1, Math.min(1, b.mix_contour));
        if (sliderMixContour) sliderMixContour.value = String(Math.round(v * 1000));
        if (valMixContour) valMixContour.textContent = v.toFixed(3);
        engine.setMixContour(v);
      }
      if (typeof b.smooth === 'number' && Number.isFinite(b.smooth)) {
        const v = Math.max(0, Math.min(1, b.smooth));
        if (sliderSmooth) sliderSmooth.value = String(Math.round(v * 1000));
        if (valSmooth) valSmooth.textContent = v.toFixed(3);
        engine.setSmoothScale(v);
      }
      if (typeof b.rule === 'number' && Number.isFinite(b.rule)) {
        const v = Math.max(0, Math.min(2, b.rule));
        engine.setRuleScale(v);
      }
      if (typeof b.diffuse === 'number' && Number.isFinite(b.diffuse)) {
        const v = Math.max(0, Math.min(1, b.diffuse));
        engine.setDiffuseRate(v);
      }
      if (typeof b.radius === 'number' && Number.isFinite(b.radius)) {
        const v = Math.max(0.005, Math.min(1.0, b.radius));
        engine.setCursorRadius(v);
        syncBrushRadiusUI();
      }
      if (typeof b.strength === 'number' && Number.isFinite(b.strength)) {
        const h = Math.max(0, Math.min(1, b.strength));
        if (sliderBrushStrength) sliderBrushStrength.value = String(Math.round(h * 1000));
        if (valBrushStrength) valBrushStrength.textContent = h.toFixed(3);
        engine.setBrushStrength(brushStrengthToGamma(h));
      }
      if (typeof b.timer_hz === 'number' && Number.isFinite(b.timer_hz)) {
        const hz = Math.max(1, Math.min(60, Math.round(b.timer_hz)));
        brushTimerHz = hz;
        if (sliderBrushTimerHz) sliderBrushTimerHz.value = String(hz);
        if (valBrushTimerHz) valBrushTimerHz.textContent = `${hz} Hz`;
      }
      if (typeof b.norm_smooth === 'boolean') {
        cbNormSmooth.checked = b.norm_smooth;
        engine.setNormSmooth(b.norm_smooth);
      }
      if (b.actions && typeof b.actions === 'object') {
        document.querySelectorAll<HTMLInputElement>('input[data-action]').forEach((cb) => {
          const name = cb.dataset.action as BrushActionName | undefined;
          if (!name) return;
          const desired = b.actions?.[name];
          if (typeof desired !== 'boolean') return;
          const bit = actionMap[name];
          if (!bit) return;
          const cur = (engine.getBrushActions() & bit) !== 0;
          if (cur !== desired) {
            engine.toggleBrushAction(bit);
          }
          cb.checked = desired;
        });
      }
    }

    // 3. Triangulation
    if (cfg.triangulation) {
      const t = cfg.triangulation;
      const mv = parseMoveMode(t.move_mode);
      if (mv !== undefined) {
        engine.setMoveMode(mv);
        syncModeUI();
      }
      if (typeof t.reverse_flow === 'boolean') {
        engine.setReverseFlow(t.reverse_flow);
      }
      const tm = parseTipMode(t.tip_mode);
      if (tm !== undefined) {
        selectTipMode.value = String(tm);
        engine.setTipMode(tm);
      }
      const lp = parseLinePred(t.automata_line_pred);
      if (lp !== undefined) {
        selectAutoLinePred.value = String(lp);
        engine.setAutomataLinePred(lp);
      }
      const cs = parseColorSpace(t.color_space);
      if (cs !== undefined) {
        selectColorSpace.value = String(cs);
        engine.setColorSpace(cs);
        meshChanged = true;
      }
      // Loading an older preset must also clear any previous metric override.
      const metric = parseColorMetric(t.color_metric);
      selectColorMetric.value = metric;
      if (metric !== engine.getColorMetric()) {
        engine.setColorMetric(metric);
        meshChanged = true;
      }
      if (typeof t.sphere_walk === 'number' && Number.isFinite(t.sphere_walk)) {
        const v = Math.max(0, Math.min(10, t.sphere_walk));
        sliderSphereWalk.value = String(invSphereWalk(v));
        valSphereWalk.textContent = fmtSphereWalk(v);
        engine.setSphereWalk(v);
      }
      if (typeof t.sphere_seed === 'number' && Number.isFinite(t.sphere_seed)) {
        const seed = (Math.max(0, Math.min(4294967295, Math.floor(t.sphere_seed))) >>> 0);
        inputSphereSeed.value = String(seed);
        engine.setSphereSeed(seed);
      }
      if (typeof t.line_blend_split === 'number' && Number.isFinite(t.line_blend_split)) {
        const n1 = Math.max(1, Math.min(16, Math.round(t.line_blend_split)));
        inputLineSplit.value = String(n1);
        if (typeof t.line_blend_split_2 !== 'number') {
          const curN2 = Math.max(n1, Math.round(Number(inputLineSplit2.value)) || n1 + 1);
          inputLineSplit2.value = String(curN2);
        }
      }
      if (typeof t.line_blend_split_2 === 'number' && Number.isFinite(t.line_blend_split_2)) {
        const n2 = Math.max(1, Math.min(16, Math.round(t.line_blend_split_2)));
        inputLineSplit2.value = String(n2);
      }
      if (typeof t.line_blend_split === 'number' || typeof t.line_blend_split_2 === 'number') {
        syncLineBlendSplits('both');
      }
      if (typeof t.line_blend_2 === 'number' && Number.isFinite(t.line_blend_2)) {
        const v = Math.max(-1, Math.min(1, t.line_blend_2));
        sliderLineBlend2.value = String(Math.round(v * 1000));
        valLineBlend2.textContent = v.toFixed(3);
        engine.setLineBlend2(v);
      }
      if (typeof t.line_blend_1 === 'number' && Number.isFinite(t.line_blend_1)) {
        const v = Math.max(-1, Math.min(1, t.line_blend_1));
        sliderLineBlend1.value = String(Math.round(v * 1000));
        valLineBlend1.textContent = v.toFixed(3);
        engine.setLineBlend1(v);
      }
      if (typeof t.line_blend_3 === 'number' && Number.isFinite(t.line_blend_3)) {
        const v = Math.max(-1, Math.min(1, t.line_blend_3));
        sliderLineBlend3.value = String(Math.round(v * 1000));
        valLineBlend3.textContent = v.toFixed(3);
        engine.setLineBlend3(v);
      }
      if (typeof t.nonline_blend_1 === 'number' && Number.isFinite(t.nonline_blend_1)) {
        const v = Math.max(-1, Math.min(1, t.nonline_blend_1));
        sliderNonlineBlend1.value = String(Math.round(v * 1000));
        valNonlineBlend1.textContent = v.toFixed(3);
        engine.setNonlineBlend1(v);
      }
      if (typeof t.nonline_blend_2 === 'number' && Number.isFinite(t.nonline_blend_2)) {
        const v = Math.max(-1, Math.min(1, t.nonline_blend_2));
        sliderNonlineBlend2.value = String(Math.round(v * 1000));
        valNonlineBlend2.textContent = v.toFixed(3);
        engine.setNonlineBlend2(v);
      }
      if (typeof t.nonline_blend_3 === 'number' && Number.isFinite(t.nonline_blend_3)) {
        const v = Math.max(-1, Math.min(1, t.nonline_blend_3));
        sliderNonlineBlend3.value = String(Math.round(v * 1000));
        valNonlineBlend3.textContent = v.toFixed(3);
        engine.setNonlineBlend3(v);
      }
      if (typeof t.harmonic_contrast === 'number' && Number.isFinite(t.harmonic_contrast)) {
        const v = Math.max(-1, Math.min(1, t.harmonic_contrast));
        sliderHarmContrast.value = String(invSignedContrast(v));
        valHarmContrast.textContent = fmtSignedContrast(v);
        engine.setHarmonicContrast(v);
      }
      if (typeof t.harmonic_star_weld === 'number' && Number.isFinite(t.harmonic_star_weld)) {
        const v = Math.max(0, Math.min(1, t.harmonic_star_weld));
        sliderHarmWeld.value = String(Math.round(v * 1000));
        valHarmWeld.textContent = v.toFixed(3);
        engine.setHarmonicStarWeld(v);
      }
      if (typeof t.harmonic_laplace === 'number' && Number.isFinite(t.harmonic_laplace)) {
        const v = Math.max(0, Math.min(1, t.harmonic_laplace));
        sliderHarmLaplace.value = String(Math.round(v * 1000));
        valHarmLaplace.textContent = v.toFixed(3);
        engine.setHarmonicLaplace(v);
      }
      if (typeof t.harmonic_laplace_inner === 'number' && Number.isFinite(t.harmonic_laplace_inner)) {
        const v = Math.max(0, Math.min(1, t.harmonic_laplace_inner));
        sliderHarmLapInner.value = String(Math.round(v * 1000));
        valHarmLapInner.textContent = v.toFixed(3);
        engine.setHarmonicLaplaceInner(v);
      } else if (typeof t.harmonic_laplace_inner === 'boolean') {
        const v = t.harmonic_laplace_inner ? engine.getHarmonicLaplace() : 0;
        sliderHarmLapInner.value = String(Math.round(v * 1000));
        valHarmLapInner.textContent = v.toFixed(3);
        engine.setHarmonicLaplaceInner(v);
      }
      if (
        typeof t.harmonic_laplace_along === 'boolean' ||
        typeof t.harmonic_laplace_free === 'boolean' ||
        typeof t.harmonic_laplace_contrast === 'boolean'
      ) {
        if (typeof t.harmonic_laplace_along === 'boolean') cbHarmLapAlong.checked = t.harmonic_laplace_along;
        if (typeof t.harmonic_laplace_free === 'boolean') cbHarmLapFree.checked = t.harmonic_laplace_free;
        if (typeof t.harmonic_laplace_contrast === 'boolean') cbHarmLapContrast.checked = t.harmonic_laplace_contrast;
        syncHarmLaplaceMask();
      }
      const hlw = parseHarmonicLaplaceWeight(t.harmonic_laplace_weight);
      if (hlw !== undefined) {
        selectHarmLapWeight.value = String(hlw);
        engine.setHarmonicLaplaceWeight(hlw);
      }
      const hw = parseHarmonicWeight(t.harmonic_weight);
      if (hw !== undefined) {
        selectHarmWeight.value = String(hw);
        engine.setHarmonicWeightMode(hw);
      }
      if (typeof t.harmonic_color === 'boolean') {
        cbHarmonicColor.checked = t.harmonic_color;
        syncHarmonicColor();
      }
      const hcm = parseHarmonicContrastMode(t.harmonic_contrast_mode);
      if (hcm !== undefined) {
        selectHarmContrastMode.value = String(hcm);
        engine.setHarmonicContrastMode(hcm);
      }
      if (typeof t.harmonic_contrast_len === 'number' && Number.isFinite(t.harmonic_contrast_len)) {
        const v = Math.max(-2, Math.min(2, t.harmonic_contrast_len));
        sliderHarmContrastLen.value = String(Math.round(v * 1000));
        valHarmContrastLen.textContent = v.toFixed(3);
        engine.setHarmonicContrastLen(v);
      }
      const hclm = parseHarmonicContrastLenMode(t.harmonic_contrast_len_mode);
      if (hclm !== undefined) {
        selectHarmContrastLenMode.value = String(hclm);
        engine.setHarmonicContrastLenMode(hclm);
      }
      if (t.process && typeof t.process === 'object') {
        if (typeof t.process.refract === 'boolean') cbProcRefract.checked = t.process.refract;
        if (typeof t.process.decimate === 'boolean') cbProcDecimate.checked = t.process.decimate;
        if (typeof t.process.sederberg === 'boolean') cbProcSederberg.checked = t.process.sederberg;
        if (typeof t.process.color_mix === 'boolean') cbProcColorMix.checked = t.process.color_mix;
        else if (typeof t.process.mix === 'boolean') cbProcColorMix.checked = t.process.mix;
        syncProcessFlags();
      }
      cbFastAutomata.checked = t.fast_automata === true;
      engine.setFastAutomata(cbFastAutomata.checked);
      const dm = parseDelaunayMode(t.delaunay_mode);
      if (dm !== undefined) {
        selectDelaunayMode.value = String(dm);
        engine.setDelaunayMode(dm);
      } else if (t.process && typeof t.process.delaunay === 'boolean' && !t.boids_mode) {
        const legacyDm = (t.process.delaunay ? 1 : 2) as 0 | 1 | 2;
        selectDelaunayMode.value = String(legacyDm);
        engine.setDelaunayMode(legacyDm);
      }
      const maxDimNum = Number(maxPngDim) || 8192;
      const validDim = (v: unknown): v is number =>
        typeof v === 'number' && Number.isInteger(v) && v > 0 && v <= maxDimNum;
      if (validDim(t.png_width)) {
        pngWidth.value = String(t.png_width);
      } else if (validDim(t.png_size)) {
        pngWidth.value = String(t.png_size);
      }
      if (validDim(t.png_height)) {
        pngHeight.value = String(t.png_height);
      } else if (validDim(t.png_size)) {
        pngHeight.value = String(t.png_size);
      }
      if (typeof t.save_frames === 'boolean') {
        cbSaveFrames.checked = t.save_frames;
        if (!t.save_frames && !cbSaveVideo.checked) pendingSaveFrame = false;
        syncRunUI();
      }
      if (typeof t.save_video === 'boolean') {
        cbSaveVideo.checked = t.save_video;
        if (cbSaveVideo.checked) cbSaveFrames.checked = false;
        if (!cbSaveVideo.checked) void finishVideoRecording(false);
        syncRunUI();
      }
      if (typeof t.video_fps === 'number' && Number.isFinite(t.video_fps) && t.video_fps >= 1 && t.video_fps <= 240) {
        inputVideoFps.value = String(Math.round(t.video_fps));
      }
      if (typeof t.video_crf === 'number' && Number.isFinite(t.video_crf) && t.video_crf >= 0 && t.video_crf <= 51) {
        inputVideoCrf.value = String(Math.round(t.video_crf));
      }
      if (typeof t.video_speed === 'number' && Number.isFinite(t.video_speed) && t.video_speed >= 1 && t.video_speed <= 64) {
        inputVideoSpeed.value = String(Math.round(t.video_speed));
      }
      if (typeof t.video_blend === 'boolean') {
        cbVideoBlend.checked = t.video_blend;
      }
      if (typeof t.run_frames === 'number' && Number.isFinite(t.run_frames) && t.run_frames >= 0) {
        inputRunFrames.value = String(Math.floor(t.run_frames));
        syncRunUI();
      }
      if (typeof t.automata_max_hz === 'number' && Number.isFinite(t.automata_max_hz) && t.automata_max_hz >= 0) {
        const hz = t.automata_max_hz === 0 ? 0 : Math.max(1, Math.min(120, Math.round(t.automata_max_hz)));
        automataMaxHz = hz;
        if (sliderAutoMaxHz) sliderAutoMaxHz.value = String(hz === 0 ? 121 : hz);
        if (valAutoMaxHz) valAutoMaxHz.textContent = hz === 0 ? 'Max' : `${hz} Hz`;
      }
      if (typeof t.contour_delta_e === 'number' && Number.isFinite(t.contour_delta_e)) {
        const v = Math.max(0, Math.min(260, t.contour_delta_e));
        sliderContourCol.value = String(invColorThreshold(v));
        valContourCol.textContent = fmtColorThreshold(v);
        engine.setColorDistTh(v);
        meshChanged = true;
      }
      if (typeof t.merge_delta_e === 'number' && Number.isFinite(t.merge_delta_e)) {
        const v = Math.max(0, Math.min(260, t.merge_delta_e));
        sliderMergeCol.value = String(invColorThreshold(v));
        valMergeCol.textContent = fmtColorThreshold(v);
        engine.setMergeColorDistTh(v);
      }
      if (typeof t.merge_cos === 'number' && Number.isFinite(t.merge_cos)) {
        const v = Math.max(-1, Math.min(1, t.merge_cos));
        sliderMergeCos.value = String(invMergeCos(v));
        valMergeCos.textContent = fmtMergeCos(v);
        engine.setMergeCosThresh(v);
      }
      if (typeof t.ev_quant_scale === 'number' && Number.isFinite(t.ev_quant_scale)) {
        const v = Math.max(0.05, Math.min(20, t.ev_quant_scale));
        sliderEvQuant.value = String(invEvQuantScale(v));
        valEvQuant.textContent = `${v.toFixed(2)}×`;
        engine.setEvQuantScale(v);
      }
      if (typeof t.color_z_q === 'number' && Number.isFinite(t.color_z_q)) {
        const v = Math.max(0.01, Math.min(500, t.color_z_q));
        sliderColorZ.value = String(invColorZScale(v));
        valColorZ.textContent = fmtColorZScale(v);
        engine.setColorZScale(v);
      }
      const refractQ = typeof t.refract_q === 'number' && Number.isFinite(t.refract_q)
        ? t.refract_q
        : (typeof t.refract_len_px === 'number' && Number.isFinite(t.refract_len_px) ? t.refract_len_px * 5.0 : undefined);
      if (refractQ !== undefined) {
        const v = Math.max(0.2, Math.min(200, refractQ));
        sliderRefractLen.value = String(invRefractLen(v));
        valRefractLen.textContent = `${v.toFixed(1)} q`;
        engine.setRefractLen(v);
      }
      if (typeof t.line_normal === 'boolean') {
        cbLineNormal.checked = t.line_normal;
      }
      if (typeof t.norm_split === 'boolean') {
        cbNormSplit.checked = t.norm_split;
      }
      if (typeof t.line_normal === 'boolean' || typeof t.norm_split === 'boolean') {
        syncLineNormal(false);
      }
      if (typeof t.refract_cos === 'number' && Number.isFinite(t.refract_cos)) {
        const v = Math.max(-1, Math.min(1, t.refract_cos));
        sliderRefractCos.value = String(invRefractCos(v));
        valRefractCos.textContent = fmtRefractCos(v);
        engine.setRefractCosThresh(v);
      }
      const minEdgeQ = typeof t.min_edge_q === 'number' && Number.isFinite(t.min_edge_q)
        ? t.min_edge_q
        : (typeof t.min_edge_px === 'number' && Number.isFinite(t.min_edge_px) ? t.min_edge_px * 5.0 : undefined);
      if (minEdgeQ !== undefined) {
        const v = Math.max(0, Math.min(100, minEdgeQ));
        sliderMinEdge.value = String(invMinEdge(v));
        valMinEdge.textContent = fmtMinEdge(v);
        engine.setMinEdgeLen(v);
      }
      const mixQ = t.mix_q;
      if (typeof mixQ === 'number' && Number.isFinite(mixQ)) {
        const v = Math.max(0.5, Math.min(300, mixQ));
        sliderMixLen.value = String(invBlendLen(v));
        valMixLen.textContent = `${v.toFixed(1)} q`;
        engine.setMixLen(v);
      }
      const mg = parseMixGuard(t.mix_guard);
      if (mg !== undefined) {
        cbMixGuardLen.checked = (mg & 1) !== 0;
        cbMixGuardDe.checked = (mg & 2) !== 0;
        syncMixGuard();
      }
      if (typeof t.automata_ngh === 'number' && Number.isFinite(t.automata_ngh)) {
        const v = Math.max(1, Math.min(64, Math.round(t.automata_ngh)));
        sliderAutoNgh.value = String(Math.min(20, v));
        valAutoNgh.textContent = String(v);
        engine.setAutomataNgh(v);
      }
      if (typeof t.automata_ngh2 === 'number' && Number.isFinite(t.automata_ngh2)) {
        const v = Math.max(1, Math.min(256, Math.round(t.automata_ngh2)));
        sliderAutoNgh2.value = String(Math.min(120, v));
        valAutoNgh2.textContent = String(v);
        engine.setAutomataNgh2(v);
      }
      if (typeof t.automata_bfs_exact_m === 'boolean') {
        cbAutoBfsExactM.checked = t.automata_bfs_exact_m;
        syncAutoBfsExactM();
      }
      const legacyV3 =
        typeof t.automata_v3_scale === 'number' && Number.isFinite(t.automata_v3_scale)
          ? t.automata_v3_scale
          : undefined;
      const v3_1 =
        typeof t.automata_v3_1 === 'number' && Number.isFinite(t.automata_v3_1)
          ? t.automata_v3_1
          : legacyV3;
      const v3_2 =
        typeof t.automata_v3_2 === 'number' && Number.isFinite(t.automata_v3_2)
          ? t.automata_v3_2
          : legacyV3;
      const v3_3 =
        typeof t.automata_v3_3 === 'number' && Number.isFinite(t.automata_v3_3)
          ? t.automata_v3_3
          : legacyV3;
      if (v3_1 !== undefined) {
        const v = Math.max(-20, Math.min(20, v3_1));
        sliderAutoV3_1.value = String(Math.max(-8000, Math.min(8000, Math.round(v * 1000))));
        valAutoV3_1.textContent = `${v.toFixed(2)} q`;
        engine.setAutomataV3_1(v);
      }
      if (v3_2 !== undefined) {
        const v = Math.max(-20, Math.min(20, v3_2));
        sliderAutoV3_2.value = String(Math.max(-8000, Math.min(8000, Math.round(v * 1000))));
        valAutoV3_2.textContent = `${v.toFixed(2)} q`;
        engine.setAutomataV3_2(v);
      }
      if (v3_3 !== undefined) {
        const v = Math.max(-20, Math.min(20, v3_3));
        sliderAutoV3_3.value = String(Math.max(-8000, Math.min(8000, Math.round(v * 1000))));
        valAutoV3_3.textContent = `${v.toFixed(2)} q`;
        engine.setAutomataV3_3(v);
      }
      if (typeof t.automata_v0_scale === 'number' && Number.isFinite(t.automata_v0_scale)) {
        const v = Math.max(0, Math.min(10, t.automata_v0_scale));
        sliderAutoV0.value = String(Math.min(3000, Math.round(v * 1000)));
        valAutoV0.textContent = v.toFixed(2);
        engine.setAutomataV0Scale(v);
      }
      if (typeof t.automata_damp === 'number' && Number.isFinite(t.automata_damp)) {
        const v = Math.max(0, Math.min(5, t.automata_damp));
        sliderAutoDamp.value = String(Math.min(2000, Math.round(v * 1000)));
        valAutoDamp.textContent = v.toFixed(2);
        engine.setAutomataDamp(v);
      }
      if (typeof t.automata_radial_push === 'number' && Number.isFinite(t.automata_radial_push)) {
        const v = Math.max(-10, Math.min(10, t.automata_radial_push));
        sliderAutoRadial.value = String(Math.max(-10000, Math.min(10000, Math.round(v * 1000))));
        valAutoRadial.textContent = `${v.toFixed(2)} q`;
        engine.setAutomataRadialPush(v);
      }
      const rf = parseRadialField(t.automata_radial_field);
      if (rf !== undefined) {
        selectAutoRadialField.value = String(rf);
        engine.setAutomataRadialField(rf);
      }
      const rm = parseRadialMode(t.automata_radial_mode);
      if (rm !== undefined) {
        selectAutoRadialMode.value = String(rm);
        engine.setAutomataRadialMode(rm);
      }
      if (typeof t.automata_radial_falloff === 'number' && Number.isFinite(t.automata_radial_falloff)) {
        const k = Math.max(0, Math.min(40, t.automata_radial_falloff));
        sliderAutoRadialFalloff.value = String(Math.min(2000, Math.round(k * 100)));
        engine.setAutomataRadialFalloff(k);
      }
      valAutoRadialFalloff.textContent = fmtRadialFalloff(engine.getAutomataRadialFalloff(), engine.getAutomataRadialMode());
      if (typeof t.automata_drift_x === 'number' && Number.isFinite(t.automata_drift_x)) {
        const v = Math.max(-10, Math.min(10, t.automata_drift_x));
        sliderAutoDriftX.value = String(Math.max(-10000, Math.min(10000, Math.round(v * 1000))));
        valAutoDriftX.textContent = `${v.toFixed(2)} q`;
        engine.setAutomataDriftX(v);
      }
      if (typeof t.automata_drift_y === 'number' && Number.isFinite(t.automata_drift_y)) {
        const v = Math.max(-10, Math.min(10, t.automata_drift_y));
        sliderAutoDriftY.value = String(Math.max(-10000, Math.min(10000, Math.round(v * 1000))));
        valAutoDriftY.textContent = `${v.toFixed(2)} q`;
        engine.setAutomataDriftY(v);
      }
      if (typeof t.boids_n === 'number' && Number.isFinite(t.boids_n)) {
        boidsCount = Math.max(0, Math.min(1600, Math.round(t.boids_n)));
        syncTorusGenUI();
      }
      if (typeof t.torus_color_uniform === 'boolean') {
        cbTorusColorUniform.checked = t.torus_color_uniform;
      }
      if (typeof t.torus_color_std === 'number' && Number.isFinite(t.torus_color_std)) {
        const v = Math.max(0, Math.min(4, t.torus_color_std));
        sliderTorusColorStd.value = String(invTorusColorStd(v));
        valTorusColorStd.textContent = fmtTorusColorStd(v);
        engine.setTorusColorStd(v);
      }
      if (typeof t.torus_color_uniform === 'boolean') {
        engine.setTorusColorUniform(t.torus_color_uniform);
        if (rowTorusColorStd) rowTorusColorStd.hidden = t.torus_color_uniform;
      }
      if (typeof t.torus_refract === 'boolean') {
        cbTorusRefract.checked = t.torus_refract;
        engine.setTorusRefract(t.torus_refract);
      }
      if (typeof t.boids_m === 'number' && Number.isFinite(t.boids_m)) {
        const v = Math.max(1, Math.min(30, Math.round(t.boids_m)));
        sliderBoidsM.value = String(v);
        valBoidsM.textContent = String(v);
        engine.setBoidsM(v);
      }
      if (typeof t.boids_speed === 'number' && Number.isFinite(t.boids_speed)) {
        const v = Math.max(0, Math.min(30, t.boids_speed));
        sliderBoidsSpeed.value = String(invBoidsSpeed(v));
        valBoidsSpeed.textContent = fmtBoidsSpeed(v);
        engine.setBoidsSpeed(v);
      }
      if (typeof t.boids_align === 'number' && Number.isFinite(t.boids_align)) {
        const v = Math.max(0, Math.min(5, t.boids_align));
        sliderBoidsAlign.value = String(Math.min(3000, Math.round(v * 1000)));
        valBoidsAlign.textContent = v.toFixed(2);
        engine.setBoidsAlign(v);
      }
      if (typeof t.boids_cohesion === 'number' && Number.isFinite(t.boids_cohesion)) {
        const v = Math.max(0, Math.min(5, t.boids_cohesion));
        sliderBoidsCohesion.value = String(Math.min(3000, Math.round(v * 1000)));
        valBoidsCohesion.textContent = v.toFixed(2);
        engine.setBoidsCohesion(v);
      }
      if (typeof t.boids_separation === 'number' && Number.isFinite(t.boids_separation)) {
        const v = Math.max(0, Math.min(5, t.boids_separation));
        sliderBoidsSeparation.value = String(Math.min(3000, Math.round(v * 1000)));
        valBoidsSeparation.textContent = v.toFixed(2);
        engine.setBoidsSeparation(v);
      }
      if (typeof t.boids_sep_r === 'number' && Number.isFinite(t.boids_sep_r)) {
        const v = Math.max(0.05, Math.min(3, t.boids_sep_r));
        sliderBoidsSepR.value = String(Math.max(100, Math.min(2000, Math.round(v * 1000))));
        valBoidsSepR.textContent = `${v.toFixed(2)}×`;
        engine.setBoidsSepR(v);
      }
      // Legacy fallback: map old boids_* process flags into unified Triangulation controls if new keys are absent
      if (t.delaunay_mode === undefined) {
        const bd = parseBoidsDelaunay(t.boids_delaunay);
        if (bd !== undefined) {
          selectDelaunayMode.value = String(bd);
          engine.setDelaunayMode(bd);
        }
      }
      if (t.boids_mode && t.process?.color_mix === undefined) {
        if (typeof t.boids_refract === 'boolean') cbProcRefract.checked = t.boids_refract;
        if (typeof t.boids_decimate === 'boolean') cbProcDecimate.checked = t.boids_decimate;
        if (typeof t.boids_sederberg === 'boolean') cbProcSederberg.checked = t.boids_sederberg;
        if (typeof t.boids_color_mix === 'boolean') cbProcColorMix.checked = t.boids_color_mix;
        syncProcessFlags();
      }
      const bn = parseBoidsNbrMode(t.boids_nbr_mode);
      if (bn !== undefined) {
        selectBoidsNbr.value = String(bn);
        engine.setBoidsNbrMode(bn);
      }
      const bt = parseBoidsTieMode(t.boids_tie_mode);
      if (bt !== undefined) {
        selectBoidsTie.value = String(bt);
        engine.setBoidsTieMode(bt);
      }
      if (typeof t.boids_bfs === 'boolean') {
        cbBoidsBfs.checked = t.boids_bfs;
        syncBoidsBfs();
      }
      if (typeof t.boids_bfs_weight === 'number' && Number.isFinite(t.boids_bfs_weight)) {
        const v = Math.max(0, Math.min(10, t.boids_bfs_weight));
        sliderBoidsBfsWeight.value = String(Math.round(v * 1000));
        valBoidsBfsWeight.textContent = v.toFixed(2);
        engine.setBoidsBfsWeight(v);
      }
      if (typeof t.boids_bfs_vel === 'boolean') {
        cbBoidsBfsVel.checked = t.boids_bfs_vel;
        syncBoidsBfsVel();
      }
      if (typeof t.boids_vel_balance === 'number' && Number.isFinite(t.boids_vel_balance)) {
        const v = Math.max(0, Math.min(1, t.boids_vel_balance));
        sliderBoidsVelBal.value = String(Math.round(v * 1000));
        valBoidsVelBal.textContent = v.toFixed(3);
        engine.setBoidsVelBalance(v);
      }
      const vbm = parseBoidsVelBalMode(t.boids_vel_bal_mode);
      if (vbm !== undefined) {
        selectBoidsVelBalMode.value = String(vbm);
        engine.setBoidsVelBalMode(vbm);
      }
      if (typeof t.boids_zero_mean === 'boolean') {
        cbBoidsZeroMean.checked = t.boids_zero_mean;
        engine.setBoidsZeroMean(t.boids_zero_mean);
      }
      if (typeof t.boids_mode === 'boolean') {
        engine.setBoidsMode(t.boids_mode);
        syncBoidsUI();
      } else if (typeof t.automata_mode === 'string') {
        engine.setBoidsMode(t.automata_mode.trim().toLowerCase() === 'boids');
        syncBoidsUI();
      }
    }

    // 4. Layers
    if (cfg.layers) {
      const l = cfg.layers;
      const cm = parseColorMode(l.color_mode);
      if (cm !== undefined) {
        engine.setColorRenderMode(cm);
        syncRenderColorModeUI();
        meshChanged = true;
      }
      const proj = parseProjection(l.projection);
      if (proj !== undefined) {
        settings.projection = proj;
      }
      const fa = parseFrameAspect(l.frame_aspect);
      if (fa !== undefined) {
        frameAspect = fa;
      }
      if (typeof l.tile_torus === 'boolean') {
        settings.tileTorus = l.tile_torus;
      }
      if (typeof l.tile_n === 'number' && Number.isFinite(l.tile_n)) {
        settings.tileN = Math.max(1, Math.min(16, Math.round(l.tile_n)));
      }
      if (typeof l.tile_rhombus === 'boolean') {
        settings.tileRhombus = l.tile_rhombus;
      }
      if (typeof l.log_polar_sectors === 'number' && Number.isFinite(l.log_polar_sectors)) {
        settings.logPolarSectors = Math.max(1, Math.min(16, Math.round(l.log_polar_sectors)));
      }
      if (typeof l.log_polar_rings === 'number' && Number.isFinite(l.log_polar_rings)) {
        settings.logPolarRings = Math.max(0.25, Math.min(8.0, l.log_polar_rings));
      }
      if (typeof l.log_polar_twist === 'number' && Number.isFinite(l.log_polar_twist)) {
        settings.logPolarTwist = Math.max(-4, Math.min(4, Math.round(l.log_polar_twist)));
      }
      const lpf = parseLogPolarFit(l.log_polar_fit);
      if (lpf !== undefined) {
        settings.logPolarFit = lpf;
      }
      if (typeof l.log_polar_fit_pow === 'number' && Number.isFinite(l.log_polar_fit_pow)) {
        settings.logPolarFitPow = Math.max(0.25, Math.min(4.0, l.log_polar_fit_pow));
      }
      if (typeof l.log_polar_octaves === 'number' && Number.isFinite(l.log_polar_octaves)) {
        octaveTorusOctaves = Math.max(1.0, Math.min(12.0, Math.round(l.log_polar_octaves * 2) / 2));
      }
      if (typeof l.log_polar_cols === 'number' && Number.isFinite(l.log_polar_cols)) {
        octaveTorusCols = Math.max(4, Math.min(128, Math.round(l.log_polar_cols / 2) * 2));
      }
      syncProjectionUI();
      resizeCanvas();
      if (typeof l.surface === 'boolean') settings.surface = l.surface;
      if (typeof l.gaussian === 'boolean') settings.gaussian = l.gaussian;
      if (typeof l.painting === 'boolean') settings.painting = l.painting;
      if (typeof l.nodes === 'boolean') settings.nodes = cbNodes.checked = l.nodes;
      if (typeof l.edges === 'boolean') settings.edges = cbEdges.checked = l.edges;
      if (typeof l.mesh === 'boolean') settings.controlNet = cbMesh.checked = l.mesh;
      if (typeof l.contrast === 'number' && Number.isFinite(l.contrast)) {
        settings.contrastScale = Math.max(1, Math.min(200, l.contrast));
      }
      if (typeof l.blur_size === 'number' && Number.isFinite(l.blur_size)) {
        settings.gaussianSize = Math.max(1, Math.min(30, l.blur_size));
      }
      if (typeof l.line_width === 'number' && Number.isFinite(l.line_width) && l.line_width > 0) {
        settings.lineWidth = Math.max(0.25, Math.min(15.0, l.line_width));
        syncLineWidthUI();
      }
      if (typeof l.point_size === 'number' && Number.isFinite(l.point_size) && l.point_size > 0) {
        settings.pointSize = l.point_size;
      }
    }

    if (opts.applyLoad && cfg.load) {
      await loadScenePath(cfg.load);
    }

    markDirty(meshChanged);
    syncStatsUI();
    return cfg;
  };

  const downloadConfigJson = (cfg: FemtonConfig) => {
    const pretty = JSON.stringify(cfg, null, 2) + '\n';
    const blob = new Blob([pretty], { type: 'application/json' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = 'config.json';
    a.click();
    URL.revokeObjectURL(url);
  };

  const saveConfigToDisk = async (cfg: FemtonConfig): Promise<boolean> => {
    const pretty = JSON.stringify(cfg, null, 2) + '\n';
    try {
      const res = await fetch('/api/save-config', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: pretty,
      });
      if (res.ok) {
        if (statusHint) statusHint.textContent = 'Saved public/config.json';
        return true;
      }
    } catch {
      // Static build without dev-server endpoint; fall back to download
    }
    downloadConfigJson(cfg);
    if (statusHint) statusHint.textContent = 'Downloaded config.json';
    return false;
  };

  const fetchDiskConfig = async (): Promise<unknown | null> => {
    try {
      const base = new URL(import.meta.env.BASE_URL, window.location.href);
      const url = new URL(`config.json?t=${Date.now()}`, base).href;
      const res = await fetch(url, { cache: 'no-store' });
      if (!res.ok) return null;
      return await res.json();
    } catch {
      return null;
    }
  };

  const closeConfigModal = () => {
    configModal.hidden = true;
    configJsonError.hidden = true;
    configJsonError.textContent = '';
  };

  const openConfigModal = () => {
    configJsonEditor.value = JSON.stringify(collectConfig(), null, 2) + '\n';
    configJsonError.hidden = true;
    configJsonError.textContent = '';
    configModal.hidden = false;
    configJsonEditor.focus();
  };

  document.getElementById('btn-edit-config')?.addEventListener('click', openConfigModal);

  document.getElementById('btn-reload-config')?.addEventListener('click', async () => {
    const raw = await fetchDiskConfig();
    if (!raw) {
      if (statusHint) statusHint.textContent = 'Could not load public/config.json';
      return;
    }
    try {
      await applyConfig(raw, { applyLoad: false });
      if (statusHint) statusHint.textContent = 'Reloaded public/config.json';
    } catch (err) {
      if (statusHint) statusHint.textContent = `config.json error: ${String(err)}`;
    }
  });

  document.getElementById('btn-save-config')?.addEventListener('click', async () => {
    await saveConfigToDisk(collectConfig());
  });

  document.getElementById('btn-load-config')?.addEventListener('click', () => {
    inputFileConfig.click();
  });

  inputFileConfig.addEventListener('change', async () => {
    const file = inputFileConfig.files?.[0];
    if (!file) return;
    try {
      const parsed = JSON.parse(await file.text());
      await applyConfig(parsed, { applyLoad: false });
      if (statusHint) statusHint.textContent = `Loaded config from ${file.name}`;
    } catch (err) {
      if (statusHint) statusHint.textContent = `Config JSON error: ${String(err)}`;
    }
    inputFileConfig.value = '';
  });

  document.getElementById('btn-config-apply')?.addEventListener('click', async () => {
    try {
      const parsed = JSON.parse(configJsonEditor.value);
      await applyConfig(parsed, { applyLoad: false });
      if (statusHint) statusHint.textContent = 'Applied JSON config';
      closeConfigModal();
    } catch (err) {
      configJsonError.textContent = String(err);
      configJsonError.hidden = false;
    }
  });

  document.getElementById('btn-config-save-disk')?.addEventListener('click', async () => {
    try {
      const parsed = JSON.parse(configJsonEditor.value);
      await applyConfig(parsed, { applyLoad: false });
      await saveConfigToDisk(collectConfig());
      closeConfigModal();
    } catch (err) {
      configJsonError.textContent = String(err);
      configJsonError.hidden = false;
    }
  });

  document.getElementById('btn-config-download')?.addEventListener('click', () => {
    try {
      const parsed = JSON.parse(configJsonEditor.value);
      downloadConfigJson(normalizeConfig(parsed));
    } catch (err) {
      configJsonError.textContent = String(err);
      configJsonError.hidden = false;
    }
  });

  document.getElementById('btn-config-close')?.addEventListener('click', closeConfigModal);
  configModal.addEventListener('click', (e) => {
    if (e.target === configModal) closeConfigModal();
  });

  // Load startup config.json (if present) and initial scene
  let loadedStartupScene = false;
  const startupConfig = await fetchDiskConfig();
  if (startupConfig) {
    try {
      const cfg = await applyConfig(startupConfig, { applyLoad: false });
      if (cfg.load) {
        loadedStartupScene = await loadScenePath(cfg.load);
      }
    } catch (err) {
      console.warn('Failed to apply startup config.json:', err);
    }
  }
  if (!loadedStartupScene) {
    let loadedDefault = await loadPresetUrl('presets/rand20.qua');
    if (!loadedDefault) {
      try {
        loadedDefault = await loadImageUrl('images/cameraman.bmp');
      } catch {
        // Fall through to the next preset if the sample image is unavailable.
      }
    }
    if (!loadedDefault) loadedDefault = await loadPresetUrl('presets/out.qua');
    if (!loadedDefault) {
      newCanvas();
    }
  }

  // Keyboard shortcuts (matching C:\femton\src\input.cpp & window.cpp)
  window.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && !configModal.hidden) {
      closeConfigModal();
      return;
    }
    if (
      e.target instanceof HTMLInputElement ||
      (e.target instanceof HTMLSelectElement && e.key.toLowerCase() !== 'r') ||
      e.target instanceof HTMLTextAreaElement
    ) {
      return;
    }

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
        if (e.ctrlKey || e.metaKey || e.altKey || e.repeat) return;
        e.preventDefault();
        reloadMesh();
        break;
      case '0':
        engine.resetView();
        markDirty(false);
        break;
      case 'a':
      case 'A': {
        const next = engine.getMoveMode() === MoveMode.Concur ? MoveMode.Consec : MoveMode.Concur;
        engine.setMoveMode(next);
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
      case 'Q':
        if (e.ctrlKey || e.metaKey || e.altKey) return;
        if (e.shiftKey) {
          engine.automata();
          markDirty(true);
        } else if (!e.repeat) {
          toggleAutoIterate();
        }
        break;
      case 'n':
      case 'N':
        newCanvas();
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

  // The simulation can advance several times between display frames. Recording
  // instead captures the initial state and awaits each PNG before advancing.
  runChannel.port1.onmessage = async () => {
    stepQueued = false;
    if (!autoIterate || savingFrame) return;
    if (cbSaveVideo.checked) {
      const btns = engine.getMouseButtons();
      if (engine.getTool() === ToolId.Pincers && (btns.left || btns.right)) return;
      pendingSaveFrame = false;
      savingFrame = true;
      const generation = runGeneration;
      const sp = getVideoSpeed();
      const stepsThisFrame = runFrameTarget > 0
        ? Math.min(sp, Math.max(1, runFrameTarget - runStepsInRun))
        : sp;
      try {
        const savedPath = await captureAndSendVideoFrame(stepsThisFrame);
        if (savedPath && generation === runGeneration) {
          ++savedFramesInRun;
          const elapsedSec = Math.max(0.001, (performance.now() - videoStartTimeMs) / 1000);
          const recFps = (savedFramesInRun / elapsedSec).toFixed(1);
          const modeLabel = sp > 1 ? ` · ${sp}×${cbVideoBlend?.checked ? ' blend' : ''}` : '';
          const stepLabel = runFrameTarget > 0 ? `${runStepsInRun}/${runFrameTarget} iter` : `${runStepsInRun} iter`;
          statusHint.textContent = `Recording ${savedPath} (${savedFramesInRun} frames · ${stepLabel}${modeLabel} · ${recFps} fps)`;
          if (autoIterate && runFrameTarget > 0 && runStepsInRun >= runFrameTarget) {
            pauseRun(`Finalizing ${savedPath} (${savedFramesInRun} frames, ${runStepsInRun} iter)...`);
            void finishVideoRecording(true);
          } else {
            syncRunUI();
          }
        }
      } finally {
        savingFrame = false;
      }
      scheduleRunStep();
      return;
    }

    if (!pendingSaveFrame) {
      const btns = engine.getMouseButtons();
      if (engine.getTool() === ToolId.Pincers && (btns.left || btns.right)) return; // Pointer release restarts the loop.
      lastAutoStepMs = performance.now();
      engine.automata();
      ++runStepsInRun;
      markDirty(true);
    }

    if (cbSaveFrames.checked) {
      pendingSaveFrame = false;
      savingFrame = true;
      const generation = runGeneration;
      try {
        const saved = await saveCurrentCanvasFrame(engine.getIterationCount());
        // A stopped run's last write may finish after a restart.
        if (saved && generation === runGeneration) {
          ++savedFramesInRun;
          statusHint.textContent = `${saved} (${savedFramesInRun} png)`;
          if (autoIterate && runFrameTarget > 0 && savedFramesInRun >= runFrameTarget) {
            pauseRun(`Paused at ${savedFramesInRun} frames (${currentRunId})`);
          } else {
            syncRunUI();
          }
        }
      } finally {
        savingFrame = false;
      }
    } else if (runFrameTarget > 0 && runStepsInRun >= runFrameTarget) {
      pauseRun(`Paused at ${runStepsInRun} frames`);
    }
    scheduleRunStep();
  };

  let lastTimerMs = 0;
  const tick = (now: number) => {
    const btns = engine.getMouseButtons();
    const timerIntervalMs = 1000 / Math.max(1, brushTimerHz);
    if ((btns.left || btns.right) && now - lastTimerMs >= timerIntervalMs - 1.5) {
      lastTimerMs = now;
      if (engine.getTool() === ToolId.Brush && (engine.getBrushActions() & BrushAction.Timer)) {
        prepareBlendBufferIfNeeded();
        engine.timerTick();
        markDirty(true);
      }
    }

    if (meshNeedsUpload) updateDisplayMesh();
    if (frameNeedsRender) {
      renderer.render(engine, settings, true);
      frameNeedsRender = false;
      syncStatsUI();
      if (autoIterate && !isRecordingFrames()) syncRunUI();
    }
    requestAnimationFrame(tick);
  };

  requestAnimationFrame(tick);
  window.addEventListener('beforeunload', () => {
    if (videoSessionId) {
      navigator.sendBeacon(`/api/video/finish?id=${encodeURIComponent(videoSessionId)}`);
    }
    void keepAliveCtx?.close();
  });
}

boot().catch((err) => {
  console.error('Failed to boot femton-web:', err);
  document.body.innerHTML = `<pre style="color:#f66;padding:24px;white-space:pre-wrap;">Failed to start femton-web:\n${String(err)}</pre>`;
});
