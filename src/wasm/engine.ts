export const MoveMode = {
  Concur: 0,
  Consec: 2,
} as const;
export type MoveModeValue = (typeof MoveMode)[keyof typeof MoveMode];

export const CostType = {
  Delaunay: 0,
  SSC: 1,
  ASC: 2,
} as const;
export type CostTypeValue = (typeof CostType)[keyof typeof CostType];

export const OptProc = {
  LOP: 0,
  NOP: 1,
} as const;
export type OptProcValue = (typeof OptProc)[keyof typeof OptProc];

export const MeasureType = {
  EM: 0,
  RM: 1,
  REM: 2,
} as const;
export type MeasureTypeValue = (typeof MeasureType)[keyof typeof MeasureType];

export const FlowType = {
  Umbrella: 0,
  DDT: 1,
  Curvature: 2,
  Thresholded: 3,
  SoftAnisotropic: 4,
} as const;
export type FlowTypeValue = (typeof FlowType)[keyof typeof FlowType];

export interface FlowParams {
  flowType: FlowTypeValue;
  ddtCost: CostTypeValue;
  ddtOpt: OptProcValue;
  measure: MeasureTypeValue;
  stepSize: number;
  colorScale: number;
  zScale: number;
  threshold: number;
  sharpenW: number;
  gamma: number;
}

export interface CameraState {
  posX: number;
  posY: number;
  rotzDeg: number;
  zoom: number;
  canvasX: number;
  canvasY: number;
}

export interface MeshStats {
  nodes: number;
  trigons: number;
  initialNodes: number;
  iteration: number;
  lastFlips: number;
  lastCollapsed: number;
  lastCostBefore: number;
  lastCostAfter: number;
  maxMeasure: number;
}

export const MESH_VERTEX_STRIDE = 24;

interface FemtonWasmModule {
  HEAPU8: Uint8Array;
  HEAPF32: Float32Array;
  HEAP32: Int32Array;
  HEAPU32: Uint32Array;
  _malloc(size: number): number;
  _free(ptr: number): void;

  _femton_init(): void;
  _femton_set_screen_size(w: number, h: number): void;
  _femton_reset_view(): void;
  _femton_get_camera(outPtr: number): void;
  _femton_pan(dxNorm: number, dyNorm: number): void;
  _femton_zoom_at(factor: number, ndcX: number, ndcY: number): void;

  _femton_set_move_mode(mode: number): void;
  _femton_get_move_mode(): number;

  _femton_load_image(rgbaPtr: number, w: number, h: number, grayscale: number): number;
  _femton_reset_mesh(grayscale: number): void;
  _femton_compute_measures(measureType: number, zScale: number): void;
  _femton_run_ddt(costType: number, optProc: number, zScale: number, maxPasses: number): number;
  _femton_step_flow(
    flowType: number,
    ddtCost: number,
    ddtOpt: number,
    measureType: number,
    stepSize: number,
    colorScale: number,
    zScale: number,
    threshold: number,
    sharpenW: number,
    gamma: number
  ): number;
  _femton_step_decimate(measureType: number, threshold: number, minEdgePx: number, zScale: number): number;

  _femton_prepare_frame(): void;
  _femton_get_mesh_ptr(): number;
  _femton_get_mesh_vertex_count(): number;
  _femton_get_stats(outIPtr: number, outFPtr: number): void;
}

export class FemtonEngine {
  private mod: FemtonWasmModule;
  private scratchIntPtr: number;
  private scratchFloatPtr: number;

  private constructor(mod: FemtonWasmModule) {
    this.mod = mod;
    this.scratchIntPtr = mod._malloc(64);
    this.scratchFloatPtr = mod._malloc(64);
    mod._femton_init();
  }

  static async create(): Promise<FemtonEngine> {
    const baseUrl = new URL(import.meta.env.BASE_URL, window.location.href).href;
    const jsUrl = new URL('femton.js', baseUrl).href;
    const factoryMod = await import(/* @vite-ignore */ jsUrl);
    const createFemtonModule = factoryMod.default as (opts?: Record<string, unknown>) => Promise<FemtonWasmModule>;
    const mod = await createFemtonModule({
      locateFile: (path: string) => new URL(path, baseUrl).href,
    });
    return new FemtonEngine(mod);
  }

  setScreenSize(w: number, h: number): void {
    this.mod._femton_set_screen_size(w, h);
  }

  resetView(): void {
    this.mod._femton_reset_view();
  }

  pan(dxNorm: number, dyNorm: number): void {
    this.mod._femton_pan(dxNorm, dyNorm);
  }

  zoomAt(factor: number, ndcX: number, ndcY: number): void {
    this.mod._femton_zoom_at(factor, ndcX, ndcY);
  }

  getCamera(): CameraState {
    this.mod._femton_get_camera(this.scratchFloatPtr);
    const f = this.mod.HEAPF32;
    const off = this.scratchFloatPtr >> 2;
    return {
      posX: f[off + 0],
      posY: f[off + 1],
      rotzDeg: f[off + 2],
      zoom: f[off + 3],
      canvasX: f[off + 4],
      canvasY: f[off + 5],
    };
  }

  setMoveMode(mode: MoveModeValue): void {
    this.mod._femton_set_move_mode(mode);
  }

  getMoveMode(): MoveModeValue {
    return this.mod._femton_get_move_mode() === 0 ? MoveMode.Concur : MoveMode.Consec;
  }

  loadImage(rgba: Uint8Array, w: number, h: number, grayscale: boolean): boolean {
    const ptr = this.mod._malloc(rgba.byteLength);
    try {
      this.mod.HEAPU8.set(rgba, ptr);
      return this.mod._femton_load_image(ptr, w, h, grayscale ? 1 : 0) !== 0;
    } finally {
      this.mod._free(ptr);
    }
  }

  resetMesh(grayscale: boolean): void {
    this.mod._femton_reset_mesh(grayscale ? 1 : 0);
  }

  computeMeasures(measure: MeasureTypeValue, zScale: number): void {
    this.mod._femton_compute_measures(measure, zScale);
  }

  runDdt(cost: CostTypeValue, proc: OptProcValue, zScale: number, maxPasses = 1): number {
    return this.mod._femton_run_ddt(cost, proc, zScale, maxPasses);
  }

  stepFlow(p: FlowParams): number {
    return this.mod._femton_step_flow(
      p.flowType,
      p.ddtCost,
      p.ddtOpt,
      p.measure,
      p.stepSize,
      p.colorScale,
      p.zScale,
      p.threshold,
      p.sharpenW,
      p.gamma
    );
  }

  stepDecimate(measure: MeasureTypeValue, threshold: number, minEdgePx: number, zScale: number): number {
    return this.mod._femton_step_decimate(measure, threshold, minEdgePx, zScale);
  }

  prepareFrame(): { meshBytes: Uint8Array; vertexCount: number } {
    this.mod._femton_prepare_frame();
    const count = this.mod._femton_get_mesh_vertex_count();
    const ptr = this.mod._femton_get_mesh_ptr();
    const meshBytes =
      count > 0 && ptr
        ? this.mod.HEAPU8.subarray(ptr, ptr + count * MESH_VERTEX_STRIDE)
        : new Uint8Array(0);
    return { meshBytes, vertexCount: count };
  }

  getStats(): MeshStats {
    this.mod._femton_get_stats(this.scratchIntPtr, this.scratchFloatPtr);
    const i = this.mod.HEAP32;
    const f = this.mod.HEAPF32;
    const oi = this.scratchIntPtr >> 2;
    const of = this.scratchFloatPtr >> 2;
    return {
      nodes: i[oi + 0],
      trigons: i[oi + 1],
      initialNodes: i[oi + 2],
      iteration: i[oi + 3],
      lastFlips: i[oi + 4],
      lastCollapsed: i[oi + 5],
      lastCostBefore: f[of + 0],
      lastCostAfter: f[of + 1],
      maxMeasure: f[of + 2],
    };
  }
}
