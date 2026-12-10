import { MoveMode, ToolId, type MoveModeValue, type ToolIdValue } from './wasm/engine';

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
    mix?: number;
    mix_contour?: number;
    smooth?: number;
    rule?: number;
    diffuse?: number;
    radius?: number;
    norm_smooth?: boolean;
    actions?: Partial<Record<BrushActionName, boolean>>;
  };
  triangulation?: {
    move_mode?: 'concur' | 'consec' | 'delaunay' | 'hybrid';
    automata_mode?: 'bfs' | 'wall' | 'chaos';
    reverse_flow?: boolean;
    tip_mode?: 'free' | 'pin' | 'grow' | 'retract';
    process?: {
      refract?: boolean;
      blend?: boolean;
      decimate?: boolean;
      delaunay?: boolean;
      sederberg?: boolean;
      mix?: boolean;
    };
    save_frames?: boolean;
    contour_delta_e?: number;
    merge_delta_e?: number;
    merge_cos?: number;
    refract_len_px?: number;
    min_edge_px?: number;
  };
  layers?: {
    color_mode?: 'node' | 'edge' | 'tri';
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
    mesh_mode?: 'pixel_quads' | 'pixel_centers';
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

export function expRefractLen(sliderVal: number): number {
  const u = sliderVal / 1000.0;
  return 0.1 * Math.pow(100.0, u);
}

export function invRefractLen(v: number): number {
  if (!Number.isFinite(v)) return 651;
  const clamped = Math.max(0.1, Math.min(10.0, v));
  const u = Math.log(clamped / 0.1) / Math.log(100.0);
  return Math.max(0, Math.min(1000, Math.round(u * 1000)));
}

export function expMinEdge(sliderVal: number): number {
  const u = sliderVal / 1000.0;
  return u <= 0 ? 0.0 : 0.002 * Math.pow(1500.0, u);
}

export function invMinEdge(v: number): number {
  if (!Number.isFinite(v) || v <= 0) return 0;
  const clamped = Math.max(0.002, Math.min(3.0, v));
  const u = Math.log(clamped / 0.002) / Math.log(1500.0);
  return Math.max(1, Math.min(1000, Math.round(u * 1000)));
}

export function fmtMinEdge(v: number): string {
  const fmt = v === 0 ? '0.000' : v < 0.01 ? v.toFixed(4) : v < 0.1 ? v.toFixed(3) : v.toFixed(2);
  return `${fmt} px`;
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

export function moveModeToString(mode: MoveModeValue): 'concur' | 'consec' | 'delaunay' | 'hybrid' {
  if (mode === MoveMode.Concur) return 'concur';
  if (mode === MoveMode.KineticDelaunay) return 'delaunay';
  if (mode === MoveMode.Hybrid) return 'hybrid';
  return 'consec';
}

export function parseMoveMode(s: unknown): MoveModeValue | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'concur': return MoveMode.Concur;
    case 'consec':
    case 'conseq': return MoveMode.Consec;
    case 'delaunay':
    case 'kinetic_delaunay': return MoveMode.KineticDelaunay;
    case 'hybrid': return MoveMode.Hybrid;
    default: return undefined;
  }
}

export function automataModeToString(mode: 0 | 1 | 2): 'bfs' | 'wall' | 'chaos' {
  if (mode === 1) return 'wall';
  if (mode === 2) return 'chaos';
  return 'bfs';
}

export function parseAutomataMode(s: unknown): 0 | 1 | 2 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
    case 'bfs': return 0;
    case 'wall': return 1;
    case 'chaos': return 2;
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

export function meshModeToString(mode: 0 | 1): 'pixel_quads' | 'pixel_centers' {
  return mode === 1 ? 'pixel_centers' : 'pixel_quads';
}

export function parseMeshMode(s: unknown): 0 | 1 | undefined {
  if (typeof s !== 'string') return undefined;
  switch (s.trim().toLowerCase()) {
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
