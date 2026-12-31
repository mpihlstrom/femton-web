export interface Source {
  id: string;
  width: number;
  height: number;
  duration: number;
}

export interface Growth {
  policy: 'auto' | 'custom' | 'unlimited';
  splitScore: number;
  tears: number;
  edges: number;
  faces: number;
  contours: 'mixed' | 'color' | 'motion' | 'off';
  length: number;
  jump: number;
  colorJump?: number;
  mergeJump?: number;
  mergeMean?: number;
  mergeSpeed?: number;
  mergeAngle?: number;
  interior: 'both' | 'rgb' | 'flow' | 'off';
  rgb: number;
  speed: number;
  rule: 'off' | 'observed' | 'paired' | 'star';
  lossRGB: number;
  lossMotion: number;
}

export interface Options {
  growth?: Growth;
  start: number;
  end: number;
  fps: number;
  size: number;
  nodes: number;
  retention: number;
  refract: number;
  expansion: number;
  luma: number;
  crossings: boolean;
  correction: number;
  density: number;
  coherence: number;
  motionOnly: boolean;
  motionFloor: number;
  unified: boolean;
  voteWeight: number;
  veto: boolean;
  changedOnly: boolean;
  points: boolean;
  nodeSplit: number;
  crop: 'square' | 'full';
}

export function estimatedBytes(width: number, height: number, frames: number, options: Options) {
  const motion = options.refract === 7;
  return frames * (width * height * (motion ? 60 : 40) + options.nodes * (motion ? 520 : 200));
}

export function sampling(source: Source, options: Options) {
  const { size, crop, fps, start, end, nodes } = options;
  const even = (n: number) => 2 * Math.round(n / 2);
  const scale = size / Math.max(source.width, source.height);
  const width = crop === 'square' ? size : even(source.width * scale);
  const height = crop === 'square' ? size : even(source.height * scale);
  const frames = Math.round((end - start) * fps);
  const integer = (n: number, min: number, max: number) => Number.isInteger(n) && n >= min && n <= max;
  if (![start, end, fps].every(Number.isFinite) || start < 0 || end <= start || end > source.duration)
    throw Error('Choose a start and end within the source video.');
  if (fps < 1 || fps > 120 || frames < 1 || frames > 100000)
    throw Error('Choose 1–120 fps and a clip of 1–100,000 frames.');
  if (
    !integer(size, 32, 2048) ||
    size % 2 ||
    !['square', 'full'].includes(crop) ||
    Math.min(width, height) < 32
  )
    throw Error('Choose an even size up to 2048 px. Both sides must be at least 32 px.');
  const limit = Math.min(20000, (width * height) / 2);
  if (!integer(nodes, 16, limit)) throw Error('Choose 16–' + limit + ' nodes at this resolution.');
  if (!integer(options.retention, 0, 100)) throw Error('Choose a color retention from 0 to 100.');
  if (!integer(options.refract, 0, 7)) throw Error('Choose a refract mode.');
  const motion = options.refract === 7;
  if (
    !Number.isFinite(options.motionFloor) || options.motionFloor < 0 ||
    typeof options.unified !== 'boolean' || typeof options.veto !== 'boolean' ||
    typeof options.points !== 'boolean' || (options.points && !motion) ||
    typeof options.changedOnly !== 'boolean' || (options.veto && options.motionOnly) ||
    !Number.isFinite(options.voteWeight) || options.voteWeight < 0 || options.voteWeight > 10 ||
    (!motion && (options.motionFloor !== 0 || options.unified || options.veto || options.changedOnly)) ||
    typeof options.motionOnly !== 'boolean' || (options.motionOnly && !motion) ||
    !integer(options.density, 1, motion && !options.expansion ? 4 : 1) ||
    !integer(options.coherence, 0, motion ? 90 : 0)
  )
    throw Error('Invalid motion contour settings.');
  if (!integer(options.nodeSplit, 0, motion && options.unified ? 2 : 0))
    throw Error('Node splitting requires affine motion contours.');
  const g = options.growth;
  if (g !== undefined) {
    if (!g || !motion || !options.points || !options.unified || options.expansion ||
        options.correction || !options.crossings || options.density !== 4 ||
        ![0, 2.6].includes(g.splitScore) ||
        !['auto', 'custom', 'unlimited'].includes(g.policy) ||
        !['mixed', 'color', 'motion', 'off'].includes(g.contours) ||
        !['both', 'rgb', 'flow', 'off'].includes(g.interior) ||
        !['off', 'observed', 'paired', 'star'].includes(g.rule))
      throw Error('Invalid free tracking mode.');
    if (![g.tears, g.edges, g.faces].every(n => integer(n, 0, 2147483647)))
      throw Error('Use whole, nonnegative split limits.');
    if (![g.length, g.rgb, g.speed].every(n => Number.isFinite(n) && n > 0))
      throw Error('Refract length and triangle error thresholds must be positive.');
    if (![g.colorJump, g.mergeJump, g.mergeMean, g.mergeAngle].every(
      n => n === undefined || (Number.isFinite(n) && n >= 0)) ||
      (g.mergeAngle !== undefined && g.mergeAngle > 180) ||
      (g.mergeSpeed !== undefined && (!Number.isFinite(g.mergeSpeed) || g.mergeSpeed <= 0)))
      throw Error('Use nonnegative color thresholds, positive motion tolerance and an angle from 0 to 180°.');
    if (![g.jump, g.lossRGB, g.lossMotion].every(n => Number.isFinite(n) && n >= 0))
      throw Error('Motion jump and decimation tolerances must be nonnegative.');
  }
  const maxExtra = options.refract ? Math.min(100, Math.floor(nodes / 2)) : 0;
  if (!integer(options.expansion, 0, maxExtra)) throw Error('Choose 0–' + maxExtra + ' temporary nodes.');
  if (
    !integer(options.luma, 0, 95) ||
    !integer(options.correction, 0, 5) ||
    typeof options.crossings !== 'boolean'
  )
    throw Error('Invalid tracking options.');
  return { width, height, frames };
}
