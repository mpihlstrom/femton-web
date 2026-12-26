import { colorMetrics, type ColorMetric, MoveMode, ToolId, type MoveModeValue, type ToolIdValue } from './wasm/engine';

export type BrushActionName =
  | 'blend'
  | 'mix'
  | 'drop'
  | 'rub'
  | 'push'
  | 'timer'
  | 'contrast'
  | 'blur'
  | 'smooth'
  | 'rule';

export interface FemtonConfig {
  load?: string;
  brush?: {
    tool?: 'brush' | 'pincers' | 'camera' | 'colorpicker';
    color?: string;
    blending?: number;
    blend_q?: number;
    mix?: number;
    mix_contour?: number;
    smooth?: number;
    rule?: number;
    diffuse?: number;
    radius?: number;
    strength?: number;
    timer_hz?: number;
    norm_smooth?: boolean;
    actions?: Partial<Record<BrushActionName, boolean>>;
  };
  triangulation?: {
    fast_automata?: boolean;
    move_mode?: 'concur' | 'consec';
    reverse_flow?: boolean;
    tip_mode?: 'free' | 'pin' | 'grow' | 'retract';
    automata_line_pred?: 'default' | 'quasi' | 'full';
    color_space?: 'cielab' | 'oklab_sphere' | 'cielab_rel' | 'rgb_sphere' | 'rgb_wall' | 'oklab_wall' | 'cielab_sphere' | 'cielab_sphere_rel';
    color_metric?: ColorMetric;
    sphere_walk?: number;
    sphere_seed?: number;
    line_blend_split?: number;
    line_blend_split_2?: number;
    line_blend_1?: number;
    line_blend_2?: number;
    line_blend_3?: number;
    nonline_blend_1?: number;
    nonline_blend_2?: number;
    nonline_blend_3?: number;
    harmonic_contrast?: number;
    harmonic_contrast_len?: number;
    harmonic_contrast_len_mode?: 'linear_sector' | 'linear_sym' | 'power_sector' | 'power_sym';
    harmonic_star_weld?: number;
    harmonic_laplace?: number;
    harmonic_laplace_along?: boolean;
    harmonic_laplace_inner?: number | boolean;
    harmonic_laplace_contrast?: boolean;
    harmonic_laplace_free?: boolean;
    harmonic_laplace_weight?: 'mean_value' | 'cotangent' | 'beltrami_5d' | 'area';
    harmonic_color?: boolean;
    harmonic_weight?: 'angle' | 'area';
    harmonic_contrast_mode?: 'sector' | 'cos' | 'cos_half';
    process?: {
      refract?: boolean;
      decimate?: boolean;
      sederberg?: boolean;
      color_mix?: boolean;
      // Legacy aliases
      delaunay?: boolean;
      mix?: boolean;
    };
    delaunay_mode?: 'unconstrained' | 'constrained' | 'none';
    save_frames?: boolean;
    save_video?: boolean;
    video_fps?: number;
    video_crf?: number;
    video_speed?: number;
    video_blend?: boolean;
    run_frames?: number;
    automata_max_hz?: number;
    png_size?: number;
    png_width?: number;
    png_height?: number;
    contour_delta_e?: number;
    merge_delta_e?: number;
    merge_cos?: number;
    ev_quant_scale?: number;
    color_z_q?: number;
    refract_q?: number;
    line_normal?: boolean;
    norm_split?: boolean;
    refract_cos?: number;
    min_edge_q?: number;
    blend_q?: number;
    mix_q?: number;
    mix_guard?: 'none' | 'length' | 'merge_clamp' | 'both';
    // Legacy aliases (converted via * 5.0 when loading older config.json files)
    refract_len_px?: number;
    min_edge_px?: number;
    blend_len_px?: number;
    automata_ngh?: number;
    automata_ngh2?: number;
    automata_bfs_exact_m?: boolean;
    automata_v3_1?: number;
    automata_v3_2?: number;
    automata_v3_3?: number;
    // Legacy single-tier alias (broadcast to automata_v3_1/2/3 when loading older config.json files)
    automata_v3_scale?: number;
    automata_v0_scale?: number;
    automata_damp?: number;
    automata_radial_push?: number;
    automata_radial_field?: 'point_2d' | 'wave_y' | 'ring_sin';
    automata_radial_mode?: 'exponential' | 'gravity';
    automata_radial_falloff?: number;
    automata_drift_x?: number;
    automata_drift_y?: number;
    boids_mode?: boolean;
    // Legacy alias
    automata_mode?: 'bfs' | 'boids' | 'harmonic';
    boids_n?: number;
    torus_color_uniform?: boolean;
    torus_color_std?: number;
    torus_refract?: boolean;
    boids_m?: number;
    boids_speed?: number;
    boids_align?: number;
    boids_cohesion?: number;
    boids_separation?: number;
    boids_sep_r?: number;
    boids_nbr_mode?: 'all' | 'line' | 'not_line';
    boids_tie_mode?: 'velocity' | 'consensus' | 'shortest';
    boids_bfs?: boolean;
    boids_bfs_weight?: number;
    boids_bfs_vel?: boolean;
    boids_vel_balance?: number;
    boids_vel_bal_mode?: 'active' | 'moving';
    boids_zero_mean?: boolean;
    // Legacy Boids-specific aliases (unified into triangulation.process / delaunay_mode)
    boids_delaunay?: 'unconstrained' | 'constrained' | 'off';
    boids_refract?: boolean;
    boids_decimate?: boolean;
    boids_sederberg?: boolean;
    boids_color_mix?: boolean;
  };
  layers?: {
    color_mode?: 'node' | 'edge' | 'tri';
    projection?: 'planar' | 'log_polar';
    frame_aspect?: '1:1' | '9:16' | '4:5' | '16:9';
    tile_torus?: boolean;
    tile_n?: number;
    tile_rhombus?: boolean;
    log_polar_sectors?: number;
    log_polar_rings?: number;
    log_polar_twist?: number;
    log_polar_fit?: 'crop' | 'radial' | 'stretch';
    log_polar_fit_pow?: number;
    log_polar_octaves?: number;
    log_polar_cols?: number;
    surface?: boolean;
    gaussian?: boolean;
    painting?: boolean;
    nodes?: boolean;
    edges?: boolean;
    mesh?: boolean;
    contrast?: number;
    blur_size?: number;
    line_width?: number;
    point_size?: number;
  };
  image_import?: {
    max_dim?: number;
    mesh_mode?: 'pixel_quads' | 'pixel_centers' | 'optimized';
    fit_cell?: number;
    fit_steps?: number;
  };
}

// --- Exponential slider forward & inverse mappings ---

export function expColorThreshold(sliderVal: number): number {
  const u = sliderVal / 1000.0;
  return u <= 0 ? 0.0 : 0.1 * Math.pow(1000.0, u);
}

export function invColorThreshold(v: number): number {
  if (!Number.isFinite(v) || v <= 0) return 0;
  const clamped = Math.max(0.1, Math.min(100.0, v));
  const u = Math.log(clamped / 0.1) / Math.log(1000.0);
  return Math.max(1, Math.min(1000, Math.round(u * 1000)));
}

export function fmtColorThreshold(v: number): string {
  if (v === 0) return '0.00';
  if (v < 10) return v.toFixed(2);
  return v.toFixed(1);
}

export function expMergeCos(sliderVal: number): number {
  const u = sliderVal / 1000.0;
  return u >= 1.0 ? 1.0 : 1.0 - 1e-4 * Math.pow(3000.0, 1.0 - u);
}

export function invMergeCos(v: number): number {
  if (!Number.isFinite(v)) return 539;
  if (v >= 1.0) return 1000;
  const diff = Math.max(1e-4, Math.min(0.3, 1.0 - v));
  const u = 1.0 - Math.log(diff / 1e-4) / Math.log(3000.0);
  return Math.max(0, Math.min(999, Math.round(u * 1000)));
}

export function fmtMergeCos(v: number): string {
  return v >= 0.99 ? v.toFixed(4) : v.toFixed(3);
}

// Refract normal cosine threshold: 0.000 (90°) .. 1.0000 (0°), log-spaced in (1 - cos)
export function expRefractCos(sliderVal: number): number {
  const u = sliderVal / 1000.0;
  return u >= 1.0 ? 1.0 : 1.0 - 1e-4 * Math.pow(10000.0, 1.0 - u);
}

export function invRefractCos(v: number): number {
  if (!Number.isFinite(v)) return 250;
  if (v >= 1.0) return 1000;
  const diff = Math.max(1e-4, Math.min(1.0, 1.0 - v));
  const u = 1.0 - Math.log(diff / 1e-4) / Math.log(10000.0);
  return Math.max(0, Math.min(999, Math.round(u * 1000)));
}

export function fmtRefractCos(v: number): string {
  const cosStr = v >= 0.99 ? v.toFixed(4) : v.toFixed(3);
  const deg = Math.acos(Math.max(-1, Math.min(1, v))) * (180 / Math.PI);
  const degStr = deg < 10 ? deg.toFixed(1) : Math.round(deg).toString();
  return `${cosStr} (${degStr}°)`;
}

export function expEvQuantScale(sliderVal: number): number {
  const u = sliderVal / 1000.0;
  // 0.15x .. 6.00x (u=0.514 -> 1.00x)
  return 0.15 * Math.pow(40.0, u);
}

export function invEvQuantScale(v: number): number {
  if (!Number.isFinite(v)) return 514;
  const clamped = Math.max(0.15, Math.min(6.0, v));
  const u = Math.log(clamped / 0.15) / Math.log(40.0);
  return Math.max(0, Math.min(1000, Math.round(u * 1000)));
}

export function expColorZScale(sliderVal: number): number {
  const u = sliderVal / 1000.0;
  // 0.50 q .. 100.0 q (multiples of ev_quant; u=0.434 -> 5.00 q)
  return 0.5 * Math.pow(200.0, u);
}

export function invColorZScale(v: number): number {
  if (!Number.isFinite(v)) return 434;
  const clamped = Math.max(0.5, Math.min(100.0, v));
  const u = Math.log(clamped / 0.5) / Math.log(200.0);
  return Math.max(0, Math.min(1000, Math.round(u * 1000)));
}

export function fmtColorZScale(v: number): string {
  return v < 10 ? `${v.toFixed(2)} q` : `${v.toFixed(1)} q`;
}

export function expBlendLen(sliderVal: number): number {
  const u = sliderVal / 1000.0;
  // 2.0 q .. 100.0 q (multiples of ev_quant; u=0.692 -> 30.0 q)
  return 2.0 * Math.pow(50.0, u);
}

export function invBlendLen(v: number): number {
  if (!Number.isFinite(v)) return 692;
  const clamped = Math.max(2.0, Math.min(100.0, v));
  const u = Math.log(clamped / 2.0) / Math.log(50.0);
  return Math.max(0, Math.min(1000, Math.round(u * 1000)));
}

export function expRefractLen(sliderVal: number): number {
  const u = sliderVal / 1000.0;
  // 1.0 q .. 50.0 q (multiples of ev_quant; u=0.589 -> 10.0 q == C:\femton default)
  return 1.0 * Math.pow(50.0, u);
}

export function invRefractLen(v: number): number {
  if (!Number.isFinite(v)) return 589;
  const clamped = Math.max(1.0, Math.min(50.0, v));
  const u = Math.log(clamped / 1.0) / Math.log(50.0);
  return Math.max(0, Math.min(1000, Math.round(u * 1000)));
}

export function expMinEdge(sliderVal: number): number {
  const u = sliderVal / 1000.0;
  // 0.00 q .. 15.0 q (multiples of ev_quant; u=0 -> 0, (0,1] -> 0.02 * 750^u, u=0.486 -> 0.50 q)
  return u <= 0 ? 0.0 : 0.02 * Math.pow(750.0, u);
}

export function invMinEdge(v: number): number {
  if (!Number.isFinite(v) || v <= 0) return 0;
  const clamped = Math.max(0.02, Math.min(15.0, v));
  const u = Math.log(clamped / 0.02) / Math.log(750.0);
  return Math.max(1, Math.min(1000, Math.round(u * 1000)));
}

export function fmtMinEdge(v: number): string {
  const fmt = v === 0 ? '0.00' : v < 0.1 ? v.toFixed(3) : v < 10 ? v.toFixed(2) : v.toFixed(1);
  return `${fmt} q`;
}

export function expSignedContrast(sliderVal: number): number {
  const u = Math.max(-1, Math.min(1, sliderVal / 1000.0));
  if (u === 0) return 0.0;
  const mag = (Math.pow(10000.0, Math.abs(u)) - 1.0) / 9999.0;
  return u < 0 ? -mag : mag;
}

export function invSignedContrast(v: number): number {
  if (!Number.isFinite(v) || v === 0) return 0;
  const clamped = Math.max(-1.0, Math.min(1.0, v));
  const u = Math.log(1.0 + 9999.0 * Math.abs(clamped)) / Math.log(10000.0);
  const s = Math.max(0, Math.min(1000, Math.round(u * 1000)));
  return clamped < 0 ? -s : s;
}

export function fmtSignedContrast(v: number): string {
  if (v === 0) return '0.0000';
  const a = Math.abs(v);
  if (a < 0.01) return v.toFixed(4);
  return v.toFixed(3);
}

// Boids cruising speed: slider 0 = 0, 1..1000 = log-spaced 0.001 q .. 15.0 q
export function expBoidsSpeed(sliderVal: number): number {
  if (sliderVal <= 0) return 0.0;
  const u = (sliderVal - 1) / 999.0;
  return 0.001 * Math.pow(15000.0, u);
}

export function invBoidsSpeed(v: number): number {
  if (!Number.isFinite(v) || v <= 0) return 0;
  const clamped = Math.max(0.001, Math.min(15.0, v));
  const u = Math.log(clamped / 0.001) / Math.log(15000.0);
  return Math.max(1, Math.min(1000, Math.round(1 + u * 999)));
}

export function fmtBoidsSpeed(v: number): string {
  if (v <= 0) return '0 q';
  if (v < 0.1) return `${v.toFixed(3)} q`;
  if (v < 1.0) return `${v.toFixed(2)} q`;
  return `${v.toFixed(1)} q`;
}

// Sphere walk drift scale: slider 0 = 0, 1..1000 = log-spaced 0.001 .. 4.00
export function expSphereWalk(sliderVal: number): number {
  if (sliderVal <= 0) return 0.0;
  const u = (sliderVal - 1) / 999.0;
  return 0.001 * Math.pow(4000.0, u);
}

export function invSphereWalk(v: number): number {
  if (!Number.isFinite(v) || v <= 0) return 0;
  const clamped = Math.max(0.001, Math.min(4.0, v));
  const u = Math.log(clamped / 0.001) / Math.log(4000.0);
  return Math.max(1, Math.min(1000, Math.round(1 + u * 999)));
}

export function fmtSphereWalk(v: number): string {
  if (v <= 0) return '0.000';
  if (v < 0.1) return v.toFixed(4);
  if (v < 1.0) return v.toFixed(3);
  return v.toFixed(2);
}

// Torus generator Gaussian color std around neutral gray in Oklab Sphere:
// slider 0 = 0 (pure neutral gray), 1..1000 = log-spaced 0.001 .. 4.00 (~99.6% saturated surface)
export function expTorusColorStd(sliderVal: number): number {
  if (sliderVal <= 0) return 0.0;
  const u = (sliderVal - 1) / 999.0;
  return 0.001 * Math.pow(4000.0, u);
}

export function invTorusColorStd(v: number): number {
  if (!Number.isFinite(v) || v <= 0) return 0;
  const clamped = Math.max(0.001, Math.min(4.0, v));
  const u = Math.log(clamped / 0.001) / Math.log(4000.0);
  return Math.max(1, Math.min(1000, Math.round(1 + u * 999)));
}

export function fmtTorusColorStd(v: number): string {
  if (v <= 0) return '0.000 (gray)';
  if (v < 0.1) return v.toFixed(4);
  if (v < 1.0) return v.toFixed(3);
  return v.toFixed(2);
}

// Brush radial strength h in [0, 1] (mirrored log-spaced gamma in [10, 0]):
// h = 0.000 -> gamma = 10.0 (narrowest), h = 0.250 -> gamma = 1.0 (linear), h = 1.000 -> gamma = 0.0 (flat 1x everywhere)
export function brushStrengthToGamma(h: number): number {
  if (!Number.isFinite(h)) return 1.0;
  const clamped = Math.max(0.0, Math.min(1.0, h));
  const invSlider = Math.round((1.0 - clamped) * 1000);
  if (invSlider <= 0) return 0.0;
  const u = (invSlider - 1) / 999.0;
  return 0.001 * Math.pow(10000.0, u);
}

export function gammaToBrushStrength(gamma: number): number {
  if (!Number.isFinite(gamma) || gamma <= 0) return 1.0;
  const clamped = Math.max(0.001, Math.min(10.0, gamma));
  const u = Math.log(clamped / 0.001) / Math.log(10000.0);
  const invSlider = Math.max(1, Math.min(1000, Math.round(1 + u * 999)));
  return (1000 - invSlider) / 1000.0;
}

// --- Enum / string conversions ---

export function toolToString(id: ToolIdValue): 'brush' | 'pincers' | 'camera' | 'colorpicker' {
  if (id === ToolId.Pincers) return 'pincers';
  if (id === ToolId.Camera) return 'camera';
  if (id === ToolId.Colorpicker) return 'colorpicker';
  return 'brush';
}

export function parseTool(s: unknown): ToolIdValue | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'brush': return ToolId.Brush;
    case 'pincers': return ToolId.Pincers;
    case 'camera': return ToolId.Camera;
    case 'colorpicker':
    case 'picker': return ToolId.Colorpicker;
    default: return undefined;
  }
}

export function moveModeToString(mode: MoveModeValue): 'concur' | 'consec' {
  if (mode === MoveMode.Concur) return 'concur';
  return 'consec';
}

export function parseMoveMode(s: unknown): MoveModeValue | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'concur': return MoveMode.Concur;
    case 'consec':
    case 'conseq': return MoveMode.Consec;
    default: return undefined;
  }
}

export function tipModeToString(mode: 0 | 1 | 2 | 3): 'free' | 'pin' | 'grow' | 'retract' {
  if (mode === 1) return 'pin';
  if (mode === 2) return 'grow';
  if (mode === 3) return 'retract';
  return 'free';
}

export function parseTipMode(s: unknown): 0 | 1 | 2 | 3 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'free': return 0;
    case 'pin': return 1;
    case 'grow': return 2;
    case 'retract': return 3;
    default: return undefined;
  }
}

export function linePredToString(pred: 0 | 1 | 2): 'default' | 'quasi' | 'full' {
  if (pred === 1) return 'quasi';
  if (pred === 2) return 'full';
  return 'default';
}

export function parseLinePred(s: unknown): 0 | 1 | 2 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'default':
    case 'directed':
    case 'line': return 0;
    case 'quasi':
    case 'quasi_line': return 1;
    case 'full':
    case 'full_line': return 2;
    default: return undefined;
  }
}

export function delaunayModeToString(mode: 0 | 1 | 2): 'unconstrained' | 'constrained' | 'none' {
  if (mode === 0) return 'unconstrained';
  if (mode === 2) return 'none';
  return 'constrained';
}

export function parseDelaunayMode(s: unknown): 0 | 1 | 2 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'unconstrained':
    case 'free':
    case 'full': return 0;
    case 'constrained':
    case 'coplanar': return 1;
    case 'none':
    case 'off': return 2;
    default: return undefined;
  }
}

export function boidsDelaunayToString(mode: 0 | 1 | 2): 'unconstrained' | 'constrained' | 'off' {
  if (mode === 0) return 'unconstrained';
  if (mode === 2) return 'off';
  return 'constrained';
}

export function parseBoidsDelaunay(s: unknown): 0 | 1 | 2 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'unconstrained':
    case 'free':
    case 'full': return 0;
    case 'constrained':
    case 'coplanar': return 1;
    case 'off':
    case 'none': return 2;
    default: return undefined;
  }
}

export function boidsNbrModeToString(mode: 0 | 1 | 2): 'all' | 'line' | 'not_line' {
  if (mode === 1) return 'line';
  if (mode === 2) return 'not_line';
  return 'all';
}

export function parseBoidsNbrMode(s: unknown): 0 | 1 | 2 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'all':
    case 'mesh': return 0;
    case 'line':
    case 'e->line':
    case 'directed': return 1;
    case 'not_line':
    case '!line':
    case '!e->line':
    case 'non_line': return 2;
    default: return undefined;
  }
}

export function boidsTieModeToString(mode: 0 | 1 | 2): 'velocity' | 'consensus' | 'shortest' {
  if (mode === 1) return 'consensus';
  if (mode === 2) return 'shortest';
  return 'velocity';
}

export function boidsVelBalModeToString(mode: 0 | 1): 'active' | 'moving' {
  return mode === 1 ? 'moving' : 'active';
}

export function parseBoidsVelBalMode(s: unknown): 0 | 1 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'active':
    case 'm>0':
    case 'm': return 0;
    case 'moving':
    case 'v>0':
    case 'vel': return 1;
    default: return undefined;
  }
}

export function parseBoidsTieMode(s: unknown): 0 | 1 | 2 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'velocity':
    case 'fov':
    case 'vel':
    case 'n->v': return 0;
    case 'consensus':
    case 'mean':
    case 'avg':
    case 'e->v': return 1;
    case 'shortest':
    case 'nearest':
    case 'euclidean':
    case 'dist': return 2;
    default: return undefined;
  }
}

export function mixGuardToString(mask: number): 'none' | 'length' | 'merge_clamp' | 'both' {
  const m = mask & 3;
  if (m === 3) return 'both';
  if (m === 2) return 'merge_clamp';
  if (m === 1) return 'length';
  return 'none';
}

export function parseMixGuard(s: unknown): number | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'none':
    case 'off': return 0;
    case 'length':
    case 'length_split':
    case 'split': return 1;
    case 'merge_clamp':
    case 'merge_delta_e':
    case 'merge':
    case 'clamp': return 2;
    case 'both':
    case 'all':
    case 'length+merge_clamp': return 3;
    default: return undefined;
  }
}

export function colorSpaceToString(
  space: 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7
): 'cielab' | 'oklab_sphere' | 'cielab_rel' | 'rgb_sphere' | 'rgb_wall' | 'oklab_wall' | 'cielab_sphere' | 'cielab_sphere_rel' {
  if (space === 1) return 'oklab_sphere';
  if (space === 2) return 'cielab_rel';
  if (space === 3) return 'rgb_sphere';
  if (space === 4) return 'rgb_wall';
  if (space === 5) return 'oklab_wall';
  if (space === 6) return 'cielab_sphere';
  if (space === 7) return 'cielab_sphere_rel';
  return 'cielab';
}

export function colorMixRuleToString(rule: 0 | 1): 'line_splits' | 'harmonic_star' {
  return rule === 1 ? 'harmonic_star' : 'line_splits';
}

export function parseColorMixRule(s: unknown): 0 | 1 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'line_splits':
    case 'splits':
    case 'line': return 0;
    case 'harmonic_star':
    case 'harmonic':
    case 'star': return 1;
    default: return undefined;
  }
}

export function harmonicWeightToString(mode: 0 | 1): 'angle' | 'area' {
  return mode === 1 ? 'area' : 'angle';
}

export function parseHarmonicWeight(s: unknown): 0 | 1 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'angle':
    case 'theta': return 0;
    case 'area': return 1;
    default: return undefined;
  }
}

export function harmonicContrastModeToString(mode: 0 | 1 | 2): 'sector' | 'cos' | 'cos_half' {
  if (mode === 1) return 'cos';
  if (mode === 2) return 'cos_half';
  return 'sector';
}

export function harmonicContrastLenModeToString(
  mode: 0 | 1 | 2 | 3,
): 'linear_sector' | 'linear_sym' | 'power_sector' | 'power_sym' {
  if (mode === 1) return 'linear_sym';
  if (mode === 2) return 'power_sector';
  if (mode === 3) return 'power_sym';
  return 'linear_sector';
}

export function parseHarmonicContrastLenMode(s: unknown): 0 | 1 | 2 | 3 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'linear_sector':
    case 'linear': return 0;
    case 'linear_sym': return 1;
    case 'power_sector':
    case 'power': return 2;
    case 'power_sym': return 3;
    default: return undefined;
  }
}

export function parseHarmonicContrastMode(s: unknown): 0 | 1 | 2 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'sector':
    case 'uniform': return 0;
    case 'cos':
    case 'cos_phi':
    case '90': return 1;
    case 'cos_half':
    case 'cos_phi_2':
    case '180': return 2;
    default: return undefined;
  }
}

export function harmonicLaplaceWeightToString(mode: 0 | 1 | 2 | 3): 'mean_value' | 'cotangent' | 'beltrami_5d' | 'area' {
  if (mode === 1) return 'cotangent';
  if (mode === 2) return 'beltrami_5d';
  if (mode === 3) return 'area';
  return 'mean_value';
}

export function parseHarmonicLaplaceWeight(s: unknown): 0 | 1 | 2 | 3 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'mean_value':
    case 'mvc':
    case 'floater': return 0;
    case 'cotangent':
    case 'cot':
    case '2d': return 1;
    case 'beltrami_5d':
    case 'beltrami':
    case '5d': return 2;
    case 'area': return 3;
    default: return undefined;
  }
}

export function radialModeToString(mode: 0 | 1): 'exponential' | 'gravity' {
  return mode === 1 ? 'gravity' : 'exponential';
}

export function radialFieldToString(field: 0 | 1 | 2): 'point_2d' | 'wave_y' | 'ring_sin' {
  if (field === 1) return 'wave_y';
  if (field === 2) return 'ring_sin';
  return 'point_2d';
}

export function parseRadialField(s: unknown): 0 | 1 | 2 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'point_2d':
    case 'point':
    case '2d': return 0;
    case 'wave_y':
    case 'wave':
    case '1d_wave': return 1;
    case 'ring_sin':
    case 'ring':
    case 'sin':
    case '1d_ring': return 2;
    default: return undefined;
  }
}

export function parseRadialMode(s: unknown): 0 | 1 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'exponential':
    case 'exp': return 0;
    case 'gravity':
    case 'gravity_well':
    case 'well': return 1;
    default: return undefined;
  }
}

export function parseColorMetric(s: unknown): ColorMetric {
  const name = typeof s === 'string' ? s.trim().toLowerCase() : '';
  return colorMetrics.find(metric => metric === name) ?? 'same';
}

export function parseColorSpace(s: unknown): 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'cielab':
    case 'lab': return 0;
    case 'oklab_sphere':
    case 'sphere':
    case 'oklab': return 1;
    case 'cielab_rel':
    case 'lab_rel': return 2;
    case 'rgb_sphere': return 3;
    case 'rgb_wall': return 4;
    case 'oklab_wall': return 5;
    case 'cielab_sphere':
    case 'lab_sphere': return 6;
    case 'cielab_sphere_rel':
    case 'lab_sphere_rel': return 7;
    default: return undefined;
  }
}

export function colorModeToString(mode: 0 | 1 | 2): 'node' | 'edge' | 'tri' {
  if (mode === 0) return 'node';
  if (mode === 2) return 'tri';
  return 'edge';
}

export function parseColorMode(s: unknown): 0 | 1 | 2 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'node': return 0;
    case 'edge': return 1;
    case 'tri':
    case 'trigon': return 2;
    default: return undefined;
  }
}

export function parseProjection(s: unknown): 'planar' | 'log_polar' | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'planar':
    case 'flat': return 'planar';
    case 'log_polar':
    case 'log-polar':
    case 'logpolar':
    case 'polar': return 'log_polar';
    default: return undefined;
  }
}

export type FrameAspect = '1:1' | '9:16' | '4:5' | '16:9';

export function parseFrameAspect(s: unknown): FrameAspect | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case '1:1':
    case 'square': return '1:1';
    case '9:16':
    case 'vertical': return '9:16';
    case '4:5':
    case 'portrait': return '4:5';
    case '16:9':
    case 'landscape': return '16:9';
    default: return undefined;
  }
}

export function frameAspectRatio(aspect: FrameAspect): number {
  switch (aspect) {
    case '9:16': return 9 / 16;
    case '4:5': return 4 / 5;
    case '16:9': return 16 / 9;
    default: return 1.0;
  }
}

export function parseLogPolarFit(s: unknown): 'crop' | 'radial' | 'stretch' | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'crop':
    case 'circular': return 'crop';
    case 'radial':
    case 'blend': return 'radial';
    case 'stretch':
    case 'uniform': return 'stretch';
    default: return undefined;
  }
}

export function meshModeToString(mode: number): 'pixel_quads' | 'pixel_centers' | 'optimized' {
  if (mode === 2) return 'optimized';
  return mode === 1 ? 'pixel_centers' : 'pixel_quads';
}

export function parseMeshMode(s: unknown): 0 | 1 | 2 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'optimized': return 2;
    case 'pixel_quads':
    case 'quads': return 0;
    case 'pixel_centers':
    case 'centers': return 1;
    default: return undefined;
  }
}

/**
 * Normalize a parsed JSON object into FemtonConfig, also accepting flat top-level
 * keys from the original C++/Qt `config.json` (e.g. `move_mode`, `surface`, `control net`,
 * `gaussian_size`, `contrast_scale`, `line width`, `point size`).
 */
export function normalizeConfig(raw: unknown): FemtonConfig {
  if (!raw || typeof raw !== 'object' || Array.isArray(raw)) {
    throw new Error('Config JSON must be a top-level object');
  }
  const obj = raw as Record<string, unknown>;
  const cfg: FemtonConfig = {};

  if (typeof obj.load === 'string') {
    cfg.load = obj.load;
  }
  if (obj.brush && typeof obj.brush === 'object' && !Array.isArray(obj.brush)) {
    cfg.brush = { ...(obj.brush as FemtonConfig['brush']) };
  }
  if (obj.triangulation && typeof obj.triangulation === 'object' && !Array.isArray(obj.triangulation)) {
    cfg.triangulation = { ...(obj.triangulation as FemtonConfig['triangulation']) };
  }
  // Older config files stored the brush length alongside triangulation settings.
  if (cfg.triangulation && cfg.brush?.blend_q === undefined) {
    const { blend_q, blend_len_px } = cfg.triangulation;
    const length = blend_q ?? (typeof blend_len_px === 'number' ? blend_len_px * 5 : undefined);
    if (typeof length === 'number' && Number.isFinite(length)) {
      cfg.brush = { ...cfg.brush, blend_q: length };
    }
  }
  if (obj.layers && typeof obj.layers === 'object' && !Array.isArray(obj.layers)) {
    cfg.layers = { ...(obj.layers as FemtonConfig['layers']) };
  }
  if (obj.image_import && typeof obj.image_import === 'object' && !Array.isArray(obj.image_import)) {
    cfg.image_import = { ...(obj.image_import as FemtonConfig['image_import']) };
  }

  // Legacy C++/Qt flat top-level compatibility
  if (typeof obj.move_mode === 'string') {
    cfg.triangulation = { ...(cfg.triangulation ?? {}), move_mode: obj.move_mode as any };
  }
  const legacyLayers: NonNullable<FemtonConfig['layers']> = { ...(cfg.layers ?? {}) };
  let hasLegacyLayer = false;
  if (typeof obj.surface === 'boolean' && legacyLayers.surface === undefined) {
    legacyLayers.surface = obj.surface;
    hasLegacyLayer = true;
  }
  if (typeof obj.gaussian === 'boolean' && legacyLayers.gaussian === undefined) {
    legacyLayers.gaussian = obj.gaussian;
    hasLegacyLayer = true;
  }
  if (typeof obj.painting === 'boolean' && legacyLayers.painting === undefined) {
    legacyLayers.painting = obj.painting;
    hasLegacyLayer = true;
  }
  if (typeof obj.nodes === 'boolean' && legacyLayers.nodes === undefined) {
    legacyLayers.nodes = obj.nodes;
    hasLegacyLayer = true;
  }
  if (typeof obj.edges === 'boolean' && legacyLayers.edges === undefined) {
    legacyLayers.edges = obj.edges;
    hasLegacyLayer = true;
  }
  if (typeof obj['control net'] === 'boolean' && legacyLayers.mesh === undefined) {
    legacyLayers.mesh = obj['control net'];
    hasLegacyLayer = true;
  }
  if (typeof obj.contrast_scale === 'number' && legacyLayers.contrast === undefined) {
    legacyLayers.contrast = obj.contrast_scale;
    hasLegacyLayer = true;
  }
  if (typeof obj.gaussian_size === 'number' && legacyLayers.blur_size === undefined) {
    legacyLayers.blur_size = obj.gaussian_size;
    hasLegacyLayer = true;
  }
  if (typeof obj['line width'] === 'number' && legacyLayers.line_width === undefined) {
    legacyLayers.line_width = obj['line width'];
    hasLegacyLayer = true;
  }
  if (typeof obj['point size'] === 'number' && legacyLayers.point_size === undefined) {
    legacyLayers.point_size = obj['point size'];
    hasLegacyLayer = true;
  }
  if (hasLegacyLayer) {
    cfg.layers = legacyLayers;
  }

  return cfg;
}

export function roundNum(v: number, digits = 6): number {
  if (!Number.isFinite(v)) return 0;
  const p = Math.pow(10, digits);
  return Math.round(v * p) / p;
}
