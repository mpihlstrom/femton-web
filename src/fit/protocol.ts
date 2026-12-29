export const maxNodes = 320_000;
export function initialGrid(width: number, height: number, cell: number) {
  const cols = Math.max(1, Math.round(width / cell));
  const rows = Math.max(1, Math.round(height / cell));
  return { cells: cols * rows, nodes: (cols + 1) * (rows + 1) };
}
export type Mode = 'fixed' | 'target' | 'refine' | 'decimate' | 'adaptive' | 'grid';
export interface Job {
  baseUrl: string;
  width: number;
  height: number;
  rgba: Uint8ClampedArray;
  mode: Mode;
  model: number;
  cell: number;
  steps: number;
  target: number;
  areaWeight: number;
  threshold: number;
  tolerance: number;
  batch: number;
  relax: number;
}
export interface Frame {
  step: number;
  edits: number[];
  nodes: number;
  triangles: number;
  peak: number;
  rendered: number;
  rmse: number;
  pixels: Uint8ClampedArray<ArrayBuffer>;
  xy: Float32Array;
  cornerRGB: Uint8Array<ArrayBuffer>;
}
export type Result = { frame: Frame } | { error: string } | { mesh: Uint8Array<ArrayBuffer>; reason: string };
