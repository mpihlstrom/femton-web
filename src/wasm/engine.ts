export const BrushAction = {
  Drop: 1 << 1,
  SplitLine: 1 << 2,
  Push: 1 << 3,
  Rub: 1 << 4,
  Contrast: 1 << 5,
  Blur: 1 << 6,
  RepelPinch: 1 << 7,
  Smooth: 1 << 8,
  Blend: 1 << 9,
  Timer: 1 << 10,
  Mix: 1 << 11,
  Rule: 1 << 12,
} as const;

export const ToolId = {
  Brush: 0,
  Pincers: 1,
  Camera: 2,
  Colorpicker: 3,
} as const;

export type ToolIdValue = (typeof ToolId)[keyof typeof ToolId];

// Col::ColorMetric order in the WASM API.
export const colorMetrics = ['same', 'cielab', 'oklab', 'oklab_sphere', 'rgb_sphere', 'rgb', 'cielab_sphere'] as const;
export type ColorMetric = (typeof colorMetrics)[number];

export const MoveMode = {
  Concur: 0,
  Consec: 2,
} as const;

export type MoveModeValue = (typeof MoveMode)[keyof typeof MoveMode];

export interface FlipStats {
  lastDelaunay: number;
  lastCollinear: number;
  totalDelaunay: number;
  totalCollinear: number;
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
}

interface FemtonWasmModule {
  HEAPU8: Uint8Array;
  HEAPF32: Float32Array;
  HEAP32: Int32Array;
  HEAPU32: Uint32Array;
  _malloc(size: number): number;
  _free(ptr: number): void;

  _femton_init(): void;
  _femton_new_canvas(): void;
  _femton_set_screen_size(w: number, h: number): void;
  _femton_reset_view(): void;
  _femton_get_camera(outPtr: number): void;

  _femton_set_move_mode(mode: number): void;
  _femton_get_move_mode(): number;
  _femton_get_flip_stats(outPtr: number): void;
  _femton_verify_mesh(outPtr: number): void;

  _femton_set_tool(toolId: number): void;
  _femton_get_tool(): number;

  _femton_toggle_brush_action(bit: number): void;
  _femton_get_brush_actions(): number;
  _femton_set_blend_dist_th(v: number): void;
  _femton_set_mix_intensity(v: number): void;
  _femton_get_mix_intensity(): number;
  _femton_set_mix_contour(v: number): void;
  _femton_get_mix_contour(): number;
  _femton_set_smooth_scale(v: number): void;
  _femton_get_smooth_scale(): number;
  _femton_set_rule_scale(v: number): void;
  _femton_get_rule_scale(): number;
  _femton_set_diffuse_rate(v: number): void;
  _femton_get_diffuse_rate(): number;
  _femton_set_norm_smooth(enabled: number): void;
  _femton_get_norm_smooth(): number;
  _femton_set_reverse_flow(enabled: number): void;
  _femton_get_reverse_flow(): number;
  _femton_get_cursor_radius(): number;
  _femton_set_cursor_radius(r: number): void;
  _femton_get_brush_radius(): number;
  _femton_get_brush_radius_q(): number;
  _femton_set_brush_strength(logGamma: number): void;
  _femton_get_brush_strength(): number;

  _femton_set_brush_color(r: number, g: number, b: number, a: number): void;
  _femton_random_brush_color(): void;
  _femton_get_brush_color(outPtr: number): void;

  _femton_needs_blend_buffer(): number;
  _femton_alloc_blend_buffer(w: number, h: number): number;
  _femton_set_pick_color(r: number, g: number, b: number, a: number): void;

  _femton_pointer_move(x: number, y: number, dx: number, dy: number): void;
  _femton_pointer_down(button: number, x: number, y: number, pickedId: number, coordU: number, coordV: number): void;
  _femton_pointer_up(button: number, x: number, y: number): void;
  _femton_wheel(delta: number): void;
  _femton_timer_tick(): void;

  _femton_set_view_tiling(tileTorus: number, tileN: number, tileRhombus: number): void;
  _femton_get_cursor_uni(outPtr: number): void;
  _femton_get_mouse_buttons(): number;
  _femton_get_selected_id(): number;

  _femton_delaunify(constrained: number): void;
  _femton_sederberg(converged: number): number;
  _femton_randomize(): void;
  _femton_automata(): void;
  _femton_process(): void;
  _femton_set_process_flags(refracture: number, decimate: number, sederberg: number, colorMix: number): void;
  _femton_set_fast_automata(enabled: number): void;
  _femton_set_delaunay_mode(mode: number): void;
  _femton_get_delaunay_mode(): number;
  _femton_get_iteration_count(): number;
  _femton_set_line_blend_2(v: number): void;
  _femton_get_line_blend_2(): number;
  _femton_set_line_blend_1(v: number): void;
  _femton_get_line_blend_1(): number;
  _femton_set_line_blend_3(v: number): void;
  _femton_get_line_blend_3(): number;
  _femton_set_nonline_blend_1(v: number): void;
  _femton_get_nonline_blend_1(): number;
  _femton_set_nonline_blend_2(v: number): void;
  _femton_get_nonline_blend_2(): number;
  _femton_set_nonline_blend_3(v: number): void;
  _femton_get_nonline_blend_3(): number;
  _femton_set_line_blend_split(n: number): void;
  _femton_get_line_blend_split(): number;
  _femton_set_line_blend_split_2(n: number): void;
  _femton_get_line_blend_split_2(): number;
  _femton_set_harmonic_contrast(v: number): void;
  _femton_get_harmonic_contrast(): number;
  _femton_set_harmonic_star_weld(v: number): void;
  _femton_get_harmonic_star_weld(): number;
  _femton_set_harmonic_laplace(v: number): void;
  _femton_get_harmonic_laplace(): number;
  _femton_set_harmonic_laplace_inner(v: number): void;
  _femton_get_harmonic_laplace_inner(): number;
  _femton_set_harmonic_laplace_mask(mask: number): void;
  _femton_get_harmonic_laplace_mask(): number;
  _femton_set_harmonic_laplace_weight(mode: number): void;
  _femton_get_harmonic_laplace_weight(): number;
  _femton_set_harmonic_weight_mode(mode: number): void;
  _femton_get_harmonic_weight_mode(): number;
  _femton_set_harmonic_contrast_mode(mode: number): void;
  _femton_get_harmonic_contrast_mode(): number;
  _femton_set_harmonic_contrast_len(v: number): void;
  _femton_get_harmonic_contrast_len(): number;
  _femton_set_harmonic_contrast_len_mode(mode: number): void;
  _femton_get_harmonic_contrast_len_mode(): number;
  _femton_set_harmonic_color(enabled: number): void;
  _femton_get_harmonic_color(): number;
  _femton_set_color_space(space: number): void;
  _femton_get_color_space(): number;
  _femton_set_color_metric(metric: number): void;
  _femton_get_color_metric(): number;
  _femton_set_sphere_walk(v: number): void;
  _femton_get_sphere_walk(): number;
  _femton_set_sphere_seed(seed: number): void;
  _femton_get_sphere_seed(): number;
  _femton_get_contour_count(): number;
  _femton_set_tip_mode(mode: number): void;
  _femton_get_tip_mode(): number;
  _femton_set_automata_line_pred(pred: number): void;
  _femton_get_automata_line_pred(): number;
  _femton_set_boids_mode(enabled: number): void;
  _femton_get_boids_mode(): number;
  _femton_set_boids_m(m: number): void;
  _femton_get_boids_m(): number;
  _femton_set_boids_speed(v: number): void;
  _femton_get_boids_speed(): number;
  _femton_set_boids_align(v: number): void;
  _femton_get_boids_align(): number;
  _femton_set_boids_cohesion(v: number): void;
  _femton_get_boids_cohesion(): number;
  _femton_set_boids_separation(v: number): void;
  _femton_get_boids_separation(): number;
  _femton_set_boids_sep_r(v: number): void;
  _femton_get_boids_sep_r(): number;
  _femton_set_boids_nbr_mode(mode: number): void;
  _femton_get_boids_nbr_mode(): number;
  _femton_set_boids_tie_mode(mode: number): void;
  _femton_get_boids_tie_mode(): number;
  _femton_set_boids_bfs(enabled: number): void;
  _femton_get_boids_bfs(): number;
  _femton_set_boids_bfs_weight(v: number): void;
  _femton_get_boids_bfs_weight(): number;
  _femton_set_boids_bfs_vel(enabled: number): void;
  _femton_get_boids_bfs_vel(): number;
  _femton_set_boids_vel_balance(v: number): void;
  _femton_get_boids_vel_balance(): number;
  _femton_set_boids_vel_bal_mode(mode: number): void;
  _femton_get_boids_vel_bal_mode(): number;
  _femton_set_boids_zero_mean(enabled: number): void;
  _femton_get_boids_zero_mean(): number;
  _femton_purge(): void;
  _femton_set_merge_cos_thresh(v: number): void;
  _femton_get_merge_cos_thresh(): number;
  _femton_set_merge_color_dist_th(v: number): void;
  _femton_get_merge_color_dist_th(): number;
  _femton_set_color_dist_th(v: number): void;
  _femton_get_color_dist_th(): number;
  _femton_set_ev_quant_scale(v: number): void;
  _femton_get_ev_quant_scale(): number;
  _femton_set_color_z_scale(v: number): void;
  _femton_get_color_z_scale(): number;
  _femton_set_refract_len(v: number): void;
  _femton_get_refract_len(): number;
  _femton_set_line_normal(enabled: number): void;
  _femton_get_line_normal(): number;
  _femton_set_norm_split(enabled: number): void;
  _femton_get_norm_split(): number;
  _femton_set_refract_cos_thresh(v: number): void;
  _femton_get_refract_cos_thresh(): number;
  _femton_set_min_edge_len(v: number): void;
  _femton_get_min_edge_len(): number;
  _femton_set_blend_len(v: number): void;
  _femton_get_blend_len(): number;
  _femton_set_mix_len(v: number): void;
  _femton_get_mix_len(): number;
  _femton_set_mix_guard(mode: number): void;
  _femton_get_mix_guard(): number;
  _femton_set_automata_ngh(v: number): void;
  _femton_get_automata_ngh(): number;
  _femton_set_automata_ngh2(v: number): void;
  _femton_get_automata_ngh2(): number;
  _femton_set_automata_bfs_exact_m(enabled: number): void;
  _femton_get_automata_bfs_exact_m(): number;
  _femton_set_automata_v3_1(v: number): void;
  _femton_get_automata_v3_1(): number;
  _femton_set_automata_v3_2(v: number): void;
  _femton_get_automata_v3_2(): number;
  _femton_set_automata_v3_3(v: number): void;
  _femton_get_automata_v3_3(): number;
  _femton_set_automata_v0_scale(v: number): void;
  _femton_get_automata_v0_scale(): number;
  _femton_set_automata_damp(v: number): void;
  _femton_get_automata_damp(): number;
  _femton_set_automata_radial_push(v: number): void;
  _femton_get_automata_radial_push(): number;
  _femton_set_automata_radial_field(field: number): void;
  _femton_get_automata_radial_field(): number;
  _femton_set_automata_radial_mode(mode: number): void;
  _femton_get_automata_radial_mode(): number;
  _femton_set_automata_radial_falloff(v: number): void;
  _femton_get_automata_radial_falloff(): number;
  _femton_set_automata_drift_x(v: number): void;
  _femton_get_automata_drift_x(): number;
  _femton_set_automata_drift_y(v: number): void;
  _femton_get_automata_drift_y(): number;
  _femton_set_color_render_mode(mode: number): void;
  _femton_get_color_render_mode(): number;

  _femton_prepare_frame(): void;
  _femton_get_surface_ptr(): number;
  _femton_get_surface_vertex_count(): number;
  _femton_get_edges_ptr(): number;
  _femton_get_edges_vertex_count(): number;
  _femton_get_contour_seg_ptr(): number;
  _femton_get_contour_seg_count(): number;
  _femton_get_stats(outPtr: number): void;

  _femton_fit_begin(ptr: number, w: number, h: number, cell: number, steps: number, alignPixels: number, areaWeight: number): number;
  _femton_fit_adapt(mode: number, target: number, threshold: number, batch: number, relax: number, tolerance: number): number;
  _femton_fit_edits(ptr: number): void;
  _femton_fit_peak(): number;
  _femton_fit_rmse(): number;
  _femton_fit_finish(): void;
  _femton_fit_render(rgba: number, xy: number): void;
  _femton_fit_step(): number;
  _femton_load_image(rgbaPtr: number, w: number, h: number, mode: number): number;
  _femton_load_qua(ptr: number, len: number): number;
  _femton_export_qua(): number;
  _femton_get_export_ptr(): number;
  _femton_is_torus(): number;
  _femton_stitch_to_torus(): number;
  _femton_new_octave_torus(octaves: number, cols: number): number;
  _femton_new_bw_torus(subdivide: number): number;
  _femton_new_boids_torus(count: number): number;
  _femton_new_khalimsky_torus(count: number): number;
  _femton_set_torus_color_uniform(uniform: number): void;
  _femton_get_torus_color_uniform(): number;
  _femton_set_torus_color_std(v: number): void;
  _femton_get_torus_color_std(): number;
  _femton_set_torus_refract(enabled: number): void;
  _femton_get_torus_refract(): number;
  _femton_refract_to_saturation(): number;
}

export const SURFACE_VERTEX_STRIDE = 72;
export const EDGE_VERTEX_STRIDE = 96;
export const CONTOUR_SEG_STRIDE = 36;

export async function loadFemtonModule(baseUrl: string): Promise<FemtonWasmModule> {
  const bust = import.meta.env.DEV ? `?t=${Date.now()}` : '';
  const jsUrl = new URL(`femton.js${bust}`, baseUrl).href;
  const factoryMod = await import(/* @vite-ignore */ jsUrl);
  const createFemtonModule = factoryMod.default as (opts?: Record<string, unknown>) => Promise<FemtonWasmModule>;
  return createFemtonModule({
    locateFile: (path: string) => new URL(`${path}${bust}`, baseUrl).href,
  });
}

export class FemtonEngine {
  private mod: FemtonWasmModule;
  private scratchPtr: number;

  private constructor(mod: FemtonWasmModule) {
    this.mod = mod;
    this.scratchPtr = mod._malloc(64);
    mod._femton_init();
  }

  static async create(baseUrl = new URL(import.meta.env.BASE_URL, window.location.href).href): Promise<FemtonEngine> {
    const mod = await loadFemtonModule(baseUrl);
    return new FemtonEngine(mod);
  }

  newCanvas(): void {
    this.mod._femton_new_canvas();
  }

  setScreenSize(w: number, h: number): void {
    this.mod._femton_set_screen_size(w, h);
  }

  resetView(): void {
    this.mod._femton_reset_view();
  }

  getCamera(): CameraState {
    this.mod._femton_get_camera(this.scratchPtr);
    const f = this.mod.HEAPF32;
    const off = this.scratchPtr >> 2;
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
    const m = this.mod._femton_get_move_mode();
    if (m === 2) return MoveMode.Consec;
    return MoveMode.Concur;
  }

  getFlipStats(): FlipStats {
    this.mod._femton_get_flip_stats(this.scratchPtr);
    const i = this.mod.HEAP32;
    const off = this.scratchPtr >> 2;
    return {
      lastDelaunay: i[off + 0],
      lastCollinear: i[off + 1],
      totalDelaunay: i[off + 2],
      totalCollinear: i[off + 3],
    };
  }

  setTool(toolId: ToolIdValue): void {
    this.mod._femton_set_tool(toolId);
  }

  getTool(): ToolIdValue {
    return this.mod._femton_get_tool() as ToolIdValue;
  }

  toggleBrushAction(bit: number): void {
    this.mod._femton_toggle_brush_action(bit);
  }

  getBrushActions(): number {
    return this.mod._femton_get_brush_actions();
  }

  setBlendDistTh(v: number): void {
    this.mod._femton_set_blend_dist_th(v);
  }

  setMixIntensity(v: number): void {
    this.mod._femton_set_mix_intensity(v);
  }

  getMixIntensity(): number {
    return this.mod._femton_get_mix_intensity();
  }

  setMixContour(v: number): void {
    this.mod._femton_set_mix_contour(v);
  }

  getMixContour(): number {
    return this.mod._femton_get_mix_contour();
  }

  setSmoothScale(v: number): void {
    this.mod._femton_set_smooth_scale(v);
  }

  getSmoothScale(): number {
    return this.mod._femton_get_smooth_scale();
  }

  setRuleScale(v: number): void {
    this.mod._femton_set_rule_scale(v);
  }

  getRuleScale(): number {
    return this.mod._femton_get_rule_scale();
  }

  setDiffuseRate(v: number): void {
    this.mod._femton_set_diffuse_rate(v);
  }

  getDiffuseRate(): number {
    return this.mod._femton_get_diffuse_rate();
  }

  setNormSmooth(enabled: boolean): void {
    this.mod._femton_set_norm_smooth(enabled ? 1 : 0);
  }

  getNormSmooth(): boolean {
    return this.mod._femton_get_norm_smooth() !== 0;
  }

  setReverseFlow(enabled: boolean): void {
    this.mod._femton_set_reverse_flow(enabled ? 1 : 0);
  }

  getReverseFlow(): boolean {
    return this.mod._femton_get_reverse_flow() !== 0;
  }

  getCursorRadius(): number {
    return this.mod._femton_get_cursor_radius();
  }

  setCursorRadius(r: number): void {
    this.mod._femton_set_cursor_radius(r);
  }

  getBrushRadius(): number {
    return this.mod._femton_get_brush_radius();
  }

  getBrushRadiusQ(): number {
    return this.mod._femton_get_brush_radius_q();
  }

  setBrushStrength(logGamma: number): void {
    this.mod._femton_set_brush_strength(logGamma);
  }

  getBrushStrength(): number {
    return this.mod._femton_get_brush_strength();
  }

  setBrushColor(r: number, g: number, b: number, a = 1): void {
    this.mod._femton_set_brush_color(r, g, b, a);
  }

  randomBrushColor(): void {
    this.mod._femton_random_brush_color();
  }

  getBrushColor(): [number, number, number, number] {
    this.mod._femton_get_brush_color(this.scratchPtr);
    const f = this.mod.HEAPF32;
    const off = this.scratchPtr >> 2;
    return [f[off + 0], f[off + 1], f[off + 2], f[off + 3]];
  }

  needsBlendBuffer(): boolean {
    return this.mod._femton_needs_blend_buffer() !== 0;
  }

  getBlendBufferView(w: number, h: number): Uint8Array {
    const ptr = this.mod._femton_alloc_blend_buffer(w, h);
    return this.mod.HEAPU8.subarray(ptr, ptr + w * h * 4);
  }

  setPickColor(r: number, g: number, b: number, a: number): void {
    this.mod._femton_set_pick_color(r, g, b, a);
  }

  pointerMove(x: number, y: number, dx: number, dy: number): void {
    this.mod._femton_pointer_move(x, y, dx, dy);
  }

  pointerDown(button: number, x: number, y: number, pickedId: number, coordU: number, coordV: number): void {
    this.mod._femton_pointer_down(button, x, y, pickedId, coordU, coordV);
  }

  pointerUp(button: number, x: number, y: number): void {
    this.mod._femton_pointer_up(button, x, y);
  }

  wheel(delta: number): void {
    this.mod._femton_wheel(delta);
  }

  timerTick(): void {
    this.mod._femton_timer_tick();
  }

  setViewTiling(tileTorus: boolean, tileN: number, tileRhombus: boolean): void {
    this.mod._femton_set_view_tiling(tileTorus ? 1 : 0, tileN, tileRhombus ? 1 : 0);
  }

  getCursorUni(): [number, number] {
    this.mod._femton_get_cursor_uni(this.scratchPtr);
    const f = this.mod.HEAPF32;
    const off = this.scratchPtr >> 2;
    return [f[off + 0], f[off + 1]];
  }

  getMouseButtons(): { left: boolean; right: boolean } {
    const mask = this.mod._femton_get_mouse_buttons();
    return { left: (mask & 1) !== 0, right: (mask & 2) !== 0 };
  }

  getSelectedId(): number {
    return this.mod._femton_get_selected_id();
  }

  delaunify(constrained = true): void {
    this.mod._femton_delaunify(constrained ? 1 : 0);
  }

  sederberg(converged = true): number {
    return this.mod._femton_sederberg(converged ? 1 : 0);
  }

  randomize(): void {
    this.mod._femton_randomize();
  }

  automata(): void {
    this.mod._femton_automata();
  }

  process(): void {
    this.mod._femton_process();
  }

  setProcessFlags(refracture: boolean, decimate: boolean, sederberg: boolean, colorMix: boolean): void {
    this.mod._femton_set_process_flags(
      refracture ? 1 : 0,
      decimate ? 1 : 0,
      sederberg ? 1 : 0,
      colorMix ? 1 : 0
    );
  }

  setFastAutomata(enabled: boolean): void {
    this.mod._femton_set_fast_automata(enabled ? 1 : 0);
  }

  setDelaunayMode(mode: 0 | 1 | 2): void {
    this.mod._femton_set_delaunay_mode(mode);
  }

  getDelaunayMode(): 0 | 1 | 2 {
    const v = this.mod._femton_get_delaunay_mode();
    return (v === 0 ? 0 : v === 2 ? 2 : 1) as 0 | 1 | 2;
  }

  getIterationCount(): number {
    return this.mod._femton_get_iteration_count();
  }

  setLineBlend2(v: number): void {
    this.mod._femton_set_line_blend_2(v);
  }

  getLineBlend2(): number {
    return this.mod._femton_get_line_blend_2();
  }

  setLineBlend1(v: number): void {
    this.mod._femton_set_line_blend_1(v);
  }

  getLineBlend1(): number {
    return this.mod._femton_get_line_blend_1();
  }

  setLineBlend3(v: number): void {
    this.mod._femton_set_line_blend_3(v);
  }

  getLineBlend3(): number {
    return this.mod._femton_get_line_blend_3();
  }

  setNonlineBlend1(v: number): void {
    this.mod._femton_set_nonline_blend_1(v);
  }

  getNonlineBlend1(): number {
    return this.mod._femton_get_nonline_blend_1();
  }

  setNonlineBlend2(v: number): void {
    this.mod._femton_set_nonline_blend_2(v);
  }

  getNonlineBlend2(): number {
    return this.mod._femton_get_nonline_blend_2();
  }

  setNonlineBlend3(v: number): void {
    this.mod._femton_set_nonline_blend_3(v);
  }

  getNonlineBlend3(): number {
    return this.mod._femton_get_nonline_blend_3();
  }

  setLineBlendSplit(n: number): void {
    this.mod._femton_set_line_blend_split(n);
  }

  getLineBlendSplit(): number {
    return this.mod._femton_get_line_blend_split();
  }

  setLineBlendSplit2(n: number): void {
    this.mod._femton_set_line_blend_split_2(n);
  }

  getLineBlendSplit2(): number {
    return this.mod._femton_get_line_blend_split_2();
  }

  setHarmonicContrast(v: number): void {
    this.mod._femton_set_harmonic_contrast(v);
  }

  getHarmonicContrast(): number {
    return this.mod._femton_get_harmonic_contrast();
  }

  setHarmonicStarWeld(v: number): void {
    this.mod._femton_set_harmonic_star_weld(v);
  }

  getHarmonicStarWeld(): number {
    return this.mod._femton_get_harmonic_star_weld();
  }

  setHarmonicLaplace(v: number): void {
    this.mod._femton_set_harmonic_laplace(v);
  }

  getHarmonicLaplace(): number {
    return this.mod._femton_get_harmonic_laplace();
  }

  setHarmonicLaplaceInner(v: number): void {
    this.mod._femton_set_harmonic_laplace_inner(v);
  }

  getHarmonicLaplaceInner(): number {
    return this.mod._femton_get_harmonic_laplace_inner();
  }

  setHarmonicLaplaceMask(mask: number): void {
    this.mod._femton_set_harmonic_laplace_mask(mask & 15);
  }

  getHarmonicLaplaceMask(): number {
    return this.mod._femton_get_harmonic_laplace_mask() & 15;
  }

  setHarmonicLaplaceWeight(mode: 0 | 1 | 2 | 3): void {
    this.mod._femton_set_harmonic_laplace_weight(mode);
  }

  getHarmonicLaplaceWeight(): 0 | 1 | 2 | 3 {
    const m = this.mod._femton_get_harmonic_laplace_weight();
    return (m === 1 ? 1 : m === 2 ? 2 : m === 3 ? 3 : 0) as 0 | 1 | 2 | 3;
  }

  setHarmonicWeightMode(mode: 0 | 1): void {
    this.mod._femton_set_harmonic_weight_mode(mode);
  }

  getHarmonicWeightMode(): 0 | 1 {
    return this.mod._femton_get_harmonic_weight_mode() === 1 ? 1 : 0;
  }

  setHarmonicContrastMode(mode: 0 | 1 | 2): void {
    this.mod._femton_set_harmonic_contrast_mode(mode);
  }

  getHarmonicContrastMode(): 0 | 1 | 2 {
    const m = this.mod._femton_get_harmonic_contrast_mode();
    return (m === 1 ? 1 : m === 2 ? 2 : 0) as 0 | 1 | 2;
  }

  setHarmonicContrastLen(v: number): void {
    this.mod._femton_set_harmonic_contrast_len(v);
  }

  getHarmonicContrastLen(): number {
    return this.mod._femton_get_harmonic_contrast_len();
  }

  setHarmonicContrastLenMode(mode: 0 | 1 | 2 | 3): void {
    this.mod._femton_set_harmonic_contrast_len_mode(mode);
  }

  getHarmonicContrastLenMode(): 0 | 1 | 2 | 3 {
    const m = this.mod._femton_get_harmonic_contrast_len_mode();
    return (m === 1 ? 1 : m === 2 ? 2 : m === 3 ? 3 : 0) as 0 | 1 | 2 | 3;
  }

  setHarmonicColor(enabled: boolean): void {
    this.mod._femton_set_harmonic_color(enabled ? 1 : 0);
  }

  getHarmonicColor(): boolean {
    return this.mod._femton_get_harmonic_color() !== 0;
  }

  setColorSpace(space: 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7): void {
    this.mod._femton_set_color_space(space);
  }

  getColorSpace(): 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 {
    return this.mod._femton_get_color_space() as 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7;
  }

  setColorMetric(metric: ColorMetric): void {
    this.mod._femton_set_color_metric(colorMetrics.indexOf(metric));
  }

  getColorMetric(): ColorMetric {
    return colorMetrics[this.mod._femton_get_color_metric()];
  }

  setSphereWalk(v: number): void {
    this.mod._femton_set_sphere_walk(v);
  }

  getSphereWalk(): number {
    return this.mod._femton_get_sphere_walk();
  }

  setSphereSeed(seed: number): void {
    this.mod._femton_set_sphere_seed((seed >>> 0));
  }

  getSphereSeed(): number {
    return this.mod._femton_get_sphere_seed() >>> 0;
  }

  getContourCount(): number {
    return this.mod._femton_get_contour_count();
  }

  setTipMode(mode: 0 | 1 | 2 | 3): void {
    this.mod._femton_set_tip_mode(mode);
  }

  getTipMode(): 0 | 1 | 2 | 3 {
    return this.mod._femton_get_tip_mode() as 0 | 1 | 2 | 3;
  }

  setAutomataLinePred(pred: 0 | 1 | 2): void {
    this.mod._femton_set_automata_line_pred(pred);
  }

  getAutomataLinePred(): 0 | 1 | 2 {
    return this.mod._femton_get_automata_line_pred() as 0 | 1 | 2;
  }

  setBoidsMode(enabled: boolean): void {
    this.mod._femton_set_boids_mode(enabled ? 1 : 0);
  }

  getBoidsMode(): boolean {
    return this.mod._femton_get_boids_mode() !== 0;
  }

  setBoidsM(m: number): void {
    this.mod._femton_set_boids_m(m);
  }

  getBoidsM(): number {
    return this.mod._femton_get_boids_m();
  }

  setBoidsSpeed(v: number): void {
    this.mod._femton_set_boids_speed(v);
  }

  getBoidsSpeed(): number {
    return this.mod._femton_get_boids_speed();
  }

  setBoidsAlign(v: number): void {
    this.mod._femton_set_boids_align(v);
  }

  getBoidsAlign(): number {
    return this.mod._femton_get_boids_align();
  }

  setBoidsCohesion(v: number): void {
    this.mod._femton_set_boids_cohesion(v);
  }

  getBoidsCohesion(): number {
    return this.mod._femton_get_boids_cohesion();
  }

  setBoidsSeparation(v: number): void {
    this.mod._femton_set_boids_separation(v);
  }

  getBoidsSeparation(): number {
    return this.mod._femton_get_boids_separation();
  }

  setBoidsSepR(v: number): void {
    this.mod._femton_set_boids_sep_r(v);
  }

  getBoidsSepR(): number {
    return this.mod._femton_get_boids_sep_r();
  }

  setBoidsNbrMode(mode: 0 | 1 | 2): void {
    this.mod._femton_set_boids_nbr_mode(mode);
  }

  getBoidsNbrMode(): 0 | 1 | 2 {
    return this.mod._femton_get_boids_nbr_mode() as 0 | 1 | 2;
  }

  setBoidsTieMode(mode: 0 | 1 | 2): void {
    this.mod._femton_set_boids_tie_mode(mode);
  }

  getBoidsTieMode(): 0 | 1 | 2 {
    return this.mod._femton_get_boids_tie_mode() as 0 | 1 | 2;
  }

  setBoidsBfs(enabled: boolean): void {
    this.mod._femton_set_boids_bfs(enabled ? 1 : 0);
  }

  getBoidsBfs(): boolean {
    return this.mod._femton_get_boids_bfs() !== 0;
  }

  setBoidsBfsWeight(v: number): void {
    this.mod._femton_set_boids_bfs_weight(v);
  }

  getBoidsBfsWeight(): number {
    return this.mod._femton_get_boids_bfs_weight();
  }

  setBoidsBfsVel(enabled: boolean): void {
    this.mod._femton_set_boids_bfs_vel(enabled ? 1 : 0);
  }

  getBoidsBfsVel(): boolean {
    return this.mod._femton_get_boids_bfs_vel() !== 0;
  }

  setBoidsVelBalance(v: number): void {
    this.mod._femton_set_boids_vel_balance(v);
  }

  getBoidsVelBalance(): number {
    return this.mod._femton_get_boids_vel_balance();
  }

  setBoidsVelBalMode(mode: 0 | 1): void {
    this.mod._femton_set_boids_vel_bal_mode(mode);
  }

  getBoidsVelBalMode(): 0 | 1 {
    return this.mod._femton_get_boids_vel_bal_mode() === 1 ? 1 : 0;
  }

  setBoidsZeroMean(enabled: boolean): void {
    this.mod._femton_set_boids_zero_mean(enabled ? 1 : 0);
  }

  getBoidsZeroMean(): boolean {
    return this.mod._femton_get_boids_zero_mean() !== 0;
  }

  purge(): void {
    this.mod._femton_purge();
  }

  setMergeCosThresh(v: number): void {
    this.mod._femton_set_merge_cos_thresh(v);
  }

  getMergeCosThresh(): number {
    return this.mod._femton_get_merge_cos_thresh();
  }

  setMergeColorDistTh(v: number): void {
    this.mod._femton_set_merge_color_dist_th(v);
  }

  getMergeColorDistTh(): number {
    return this.mod._femton_get_merge_color_dist_th();
  }

  setColorDistTh(v: number): void {
    this.mod._femton_set_color_dist_th(v);
  }

  getColorDistTh(): number {
    return this.mod._femton_get_color_dist_th();
  }

  setEvQuantScale(v: number): void {
    this.mod._femton_set_ev_quant_scale(v);
  }

  getEvQuantScale(): number {
    return this.mod._femton_get_ev_quant_scale();
  }

  setColorZScale(v: number): void {
    this.mod._femton_set_color_z_scale(v);
  }

  getColorZScale(): number {
    return this.mod._femton_get_color_z_scale();
  }

  setRefractLen(v: number): void {
    this.mod._femton_set_refract_len(v);
  }

  getRefractLen(): number {
    return this.mod._femton_get_refract_len();
  }

  setLineNormal(enabled: boolean): void {
    this.mod._femton_set_line_normal(enabled ? 1 : 0);
  }

  getLineNormal(): boolean {
    return this.mod._femton_get_line_normal() !== 0;
  }

  setNormSplit(enabled: boolean): void {
    this.mod._femton_set_norm_split(enabled ? 1 : 0);
  }

  getNormSplit(): boolean {
    return this.mod._femton_get_norm_split() !== 0;
  }

  setRefractCosThresh(v: number): void {
    this.mod._femton_set_refract_cos_thresh(v);
  }

  getRefractCosThresh(): number {
    return this.mod._femton_get_refract_cos_thresh();
  }

  setMinEdgeLen(v: number): void {
    this.mod._femton_set_min_edge_len(v);
  }

  getMinEdgeLen(): number {
    return this.mod._femton_get_min_edge_len();
  }

  setBlendLen(v: number): void {
    this.mod._femton_set_blend_len(v);
  }

  getBlendLen(): number {
    return this.mod._femton_get_blend_len();
  }

  setMixLen(v: number): void {
    this.mod._femton_set_mix_len(v);
  }

  getMixLen(): number {
    return this.mod._femton_get_mix_len();
  }

  setMixGuard(mask: number): void {
    this.mod._femton_set_mix_guard(mask & 3);
  }

  getMixGuard(): number {
    return this.mod._femton_get_mix_guard() & 3;
  }

  setAutomataNgh(v: number): void {
    this.mod._femton_set_automata_ngh(v);
  }

  getAutomataNgh(): number {
    return this.mod._femton_get_automata_ngh();
  }

  setAutomataNgh2(v: number): void {
    this.mod._femton_set_automata_ngh2(v);
  }

  getAutomataNgh2(): number {
    return this.mod._femton_get_automata_ngh2();
  }

  setAutomataBfsExactM(enabled: boolean): void {
    this.mod._femton_set_automata_bfs_exact_m(enabled ? 1 : 0);
  }

  getAutomataBfsExactM(): boolean {
    return this.mod._femton_get_automata_bfs_exact_m() !== 0;
  }

  setAutomataV3_1(v: number): void {
    this.mod._femton_set_automata_v3_1(v);
  }

  getAutomataV3_1(): number {
    return this.mod._femton_get_automata_v3_1();
  }

  setAutomataV3_2(v: number): void {
    this.mod._femton_set_automata_v3_2(v);
  }

  getAutomataV3_2(): number {
    return this.mod._femton_get_automata_v3_2();
  }

  setAutomataV3_3(v: number): void {
    this.mod._femton_set_automata_v3_3(v);
  }

  getAutomataV3_3(): number {
    return this.mod._femton_get_automata_v3_3();
  }

  setAutomataV0Scale(v: number): void {
    this.mod._femton_set_automata_v0_scale(v);
  }

  getAutomataV0Scale(): number {
    return this.mod._femton_get_automata_v0_scale();
  }

  setAutomataDamp(v: number): void {
    this.mod._femton_set_automata_damp(v);
  }

  getAutomataDamp(): number {
    return this.mod._femton_get_automata_damp();
  }

  setAutomataRadialPush(v: number): void {
    this.mod._femton_set_automata_radial_push(v);
  }

  getAutomataRadialPush(): number {
    return this.mod._femton_get_automata_radial_push();
  }

  setAutomataRadialField(field: 0 | 1 | 2): void {
    this.mod._femton_set_automata_radial_field(field);
  }

  getAutomataRadialField(): 0 | 1 | 2 {
    return this.mod._femton_get_automata_radial_field() as 0 | 1 | 2;
  }

  setAutomataRadialMode(mode: 0 | 1): void {
    this.mod._femton_set_automata_radial_mode(mode);
  }

  getAutomataRadialMode(): 0 | 1 {
    return this.mod._femton_get_automata_radial_mode() as 0 | 1;
  }

  setAutomataRadialFalloff(v: number): void {
    this.mod._femton_set_automata_radial_falloff(v);
  }

  getAutomataRadialFalloff(): number {
    return this.mod._femton_get_automata_radial_falloff();
  }

  setAutomataDriftX(v: number): void {
    this.mod._femton_set_automata_drift_x(v);
  }

  getAutomataDriftX(): number {
    return this.mod._femton_get_automata_drift_x();
  }

  setAutomataDriftY(v: number): void {
    this.mod._femton_set_automata_drift_y(v);
  }

  getAutomataDriftY(): number {
    return this.mod._femton_get_automata_drift_y();
  }

  setColorRenderMode(mode: 0 | 1 | 2): void {
    this.mod._femton_set_color_render_mode(mode);
  }

  getColorRenderMode(): 0 | 1 | 2 {
    return this.mod._femton_get_color_render_mode() as 0 | 1 | 2;
  }

  prepareFrame(): void {
    this.mod._femton_prepare_frame();
  }

  getPreparedFrame(): {
    surfaceBytes: Uint8Array;
    surfaceVertexCount: number;
    edgesBytes: Uint8Array;
    edgesVertexCount: number;
    contourBytes: Uint8Array;
    contourCount: number;
  } {
    const sCount = this.mod._femton_get_surface_vertex_count();
    const sPtr = this.mod._femton_get_surface_ptr();
    const eCount = this.mod._femton_get_edges_vertex_count();
    const ePtr = this.mod._femton_get_edges_ptr();
    const cCount = this.mod._femton_get_contour_seg_count();
    const cPtr = this.mod._femton_get_contour_seg_ptr();

    const heap = this.mod.HEAPU8;
    const surfaceBytes = sCount > 0 && sPtr ? heap.subarray(sPtr, sPtr + sCount * SURFACE_VERTEX_STRIDE) : new Uint8Array(0);
    const edgesBytes = eCount > 0 && ePtr ? heap.subarray(ePtr, ePtr + eCount * EDGE_VERTEX_STRIDE) : new Uint8Array(0);
    const contourBytes = cCount > 0 && cPtr ? heap.subarray(cPtr, cPtr + cCount * CONTOUR_SEG_STRIDE) : new Uint8Array(0);
    return { surfaceBytes, surfaceVertexCount: sCount, edgesBytes, edgesVertexCount: eCount, contourBytes, contourCount: cCount };
  }

  getStats(): MeshStats {
    this.mod._femton_get_stats(this.scratchPtr);
    const u = this.mod.HEAPU32;
    const off = this.scratchPtr >> 2;
    return { nodes: u[off + 0], trigons: u[off + 1] };
  }

  // Replaces this instance's mesh. Run only on a fresh worker engine.
  fitImage(rgba: Uint8Array, w: number, h: number, cell: number, steps: number,
           progress: (step: number, triangles: number) => void): Uint8Array {
    if (rgba.length !== 4 * w * h) throw new Error('Invalid image dimensions');
    const ptr = this.mod._malloc(rgba.length);
    let triangles: number;
    try {
      this.mod.HEAPU8.set(rgba, ptr);
      triangles = this.mod._femton_fit_begin(ptr, w, h, cell, steps, 0, 0);
    } finally {
      this.mod._free(ptr);
    }
    if (!triangles) throw new Error('Could not build the initial grid');
    progress(0, triangles);
    for (let i = 1; i <= steps; i++) {
      const loss = this.mod._femton_fit_step();
      if (!Number.isFinite(loss) || loss < -1e-5) throw new Error('Invalid fit');
      progress(i, triangles);
    }
    const bytes = this.exportQua();
    if (!bytes) throw new Error('Could not export fitted mesh');
    return bytes;
  }

  loadImage(rgba: Uint8Array, w: number, h: number, mode: 0 | 1 = 0): boolean {
    const ptr = this.mod._malloc(rgba.byteLength);
    try {
      this.mod.HEAPU8.set(rgba, ptr);
      return this.mod._femton_load_image(ptr, w, h, mode) !== 0;
    } finally {
      this.mod._free(ptr);
    }
  }

  loadQua(data: Uint8Array): boolean {
    const ptr = this.mod._malloc(data.byteLength);
    try {
      this.mod.HEAPU8.set(data, ptr);
      return this.mod._femton_load_qua(ptr, data.byteLength) !== 0;
    } finally {
      this.mod._free(ptr);
    }
  }

  exportQua(): Uint8Array | null {
    const len = this.mod._femton_export_qua();
    if (len <= 0) return null;
    const ptr = this.mod._femton_get_export_ptr();
    if (!ptr) return null;
    return new Uint8Array(this.mod.HEAPU8.subarray(ptr, ptr + len));
  }

  isTorus(): boolean {
    return this.mod._femton_is_torus() !== 0;
  }

  stitchToTorus(): boolean {
    return this.mod._femton_stitch_to_torus() !== 0;
  }

  newOctaveTorus(octaves: number, cols: number): boolean {
    return this.mod._femton_new_octave_torus(octaves, cols) !== 0;
  }

  newBwTorus(subdivide: boolean): boolean {
    return this.mod._femton_new_bw_torus(subdivide ? 1 : 0) !== 0;
  }

  newBoidsTorus(count: number): boolean {
    return this.mod._femton_new_boids_torus(count) !== 0;
  }

  newKhalimskyTorus(count: number): boolean {
    return this.mod._femton_new_khalimsky_torus(count) !== 0;
  }

  setTorusColorUniform(uniform: boolean): void {
    this.mod._femton_set_torus_color_uniform(uniform ? 1 : 0);
  }

  getTorusColorUniform(): boolean {
    return this.mod._femton_get_torus_color_uniform() !== 0;
  }

  setTorusColorStd(v: number): void {
    this.mod._femton_set_torus_color_std(v);
  }

  getTorusColorStd(): number {
    return this.mod._femton_get_torus_color_std();
  }

  setTorusRefract(enabled: boolean): void {
    this.mod._femton_set_torus_refract(enabled ? 1 : 0);
  }

  getTorusRefract(): boolean {
    return this.mod._femton_get_torus_refract() !== 0;
  }

  refractToSaturation(): boolean {
    return this.mod._femton_refract_to_saturation() !== 0;
  }
}
