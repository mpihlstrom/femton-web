// Run after npm run build:wasm. See HANDOVER_OPTIMIZATION.md for examples.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { parseArgs } from 'node:util';

const { values: args } = parseArgs({ options: {
  config: { type: 'string', default: 'public/config.json' },
  mesh: { type: 'string' },
  mode: { type: 'string' },
  steps: { type: 'string', default: '100' },
  warmup: { type: 'string', default: '5' },
  module: { type: 'string', default: 'public/femton.js' },
  reference: { type: 'string' },
  profile: { type: 'boolean' },
  fast: { type: 'boolean' },
  'no-fast': { type: 'boolean' },
  seed: { type: 'string' },
  metrics: { type: 'boolean' },
  activity: { type: 'string' },
  walk: { type: 'string' },
  space: { type: 'string' },
  metric: { type: 'string' },
  'verify-each': { type: 'boolean' },
} });
const config = JSON.parse(readFileSync(args.config, 'utf8'));
const t = config.triangulation;
assert(!(args.fast && args['no-fast']), 'Pick one automata mode');
const fast = args.fast ?? (!args['no-fast'] && t.fast_automata === true);
if (args.seed !== undefined) {
  t.sphere_seed = Number(args.seed);
  assert(Number.isInteger(t.sphere_seed) && t.sphere_seed >= 0 && t.sphere_seed <= 0xffffffff);
}
if (args.space !== undefined) t.color_space = args.space;
if (args.metric !== undefined) t.color_metric = args.metric;
if (args.walk !== undefined) {
  t.sphere_walk = Number(args.walk);
  assert(t.sphere_walk >= 0 && t.sphere_walk <= 10);
}
const interval = Number(args.activity ?? 0);
assert(Number.isInteger(interval) && interval >= 0);
const mesh = args.mesh ?? config.load;
const mode = args.mode ?? t.move_mode;
const steps = Number(args.steps);
const warmup = Number(args.warmup);
assert(Number.isInteger(steps) && steps > 0 && Number.isInteger(warmup) && warmup >= 0);
assert(['concur', 'consec'].includes(mode));

// Canonical config strings in WASM enum order. Fail on unknown settings so
// changes to the reference workload cannot silently select different defaults.
const enums = {
  color_metric: ['same', 'cielab', 'oklab', 'oklab_sphere', 'rgb_sphere', 'rgb', 'cielab_sphere'],
  color_space: ['cielab', 'oklab_sphere', 'cielab_rel', 'rgb_sphere', 'rgb_wall', 'oklab_wall', 'cielab_sphere', 'cielab_sphere_rel'],
  tip_mode: ['free', 'pin', 'grow', 'retract'],
  automata_line_pred: ['default', 'quasi', 'full'],
  harmonic_weight: ['angle', 'area'],
  harmonic_contrast_mode: ['sector', 'cos', 'cos_half'],
  harmonic_contrast_len_mode: ['linear_sector', 'linear_sym', 'power_sector', 'power_sym'],
  harmonic_laplace_weight: ['mean_value', 'cotangent', 'beltrami_5d', 'area'],
  delaunay_mode: ['unconstrained', 'constrained', 'none'],
  mix_guard: ['none', 'length', 'merge_clamp', 'both'],
  automata_radial_field: ['point_2d', 'wave_y', 'ring_sin'],
  automata_radial_mode: ['exponential', 'gravity'],
  boids_nbr_mode: ['all', 'line', 'not_line'],
  boids_tie_mode: ['velocity', 'consensus', 'shortest'],
  boids_vel_bal_mode: ['active', 'moving'],
};
const setters = {
  harmonic_weight: 'harmonic_weight_mode', contour_delta_e: 'color_dist_th',
  merge_delta_e: 'merge_color_dist_th', merge_cos: 'merge_cos_thresh',
  color_z_q: 'color_z_scale', refract_q: 'refract_len', refract_cos: 'refract_cos_thresh',
  min_edge_q: 'min_edge_len', mix_q: 'mix_len',
};

function configure(m) {
  m._femton_init();
  const b = config.brush;
  m._femton_set_rule_scale(b.rule);
  m._femton_set_smooth_scale(b.smooth);
  m._femton_set_diffuse_rate(b.diffuse);
  m._femton_set_mix_intensity(b.mix);
  m._femton_set_mix_contour(b.mix_contour);
  m._femton_set_norm_smooth(b.norm_smooth);
  m._femton_set_blend_len(b.blend_q);
  m._femton_set_move_mode(mode === 'concur' ? 0 : 2);
  const p = t.process;
  m._femton_set_process_flags(p.refract, p.decimate, p.sederberg, p.color_mix);
  m._femton_set_harmonic_laplace_mask(t.harmonic_laplace_along |
    (t.harmonic_laplace_free << 2) | (t.harmonic_laplace_contrast << 3));
  for (const [key, value] of Object.entries(t)) {
    if (['move_mode', 'fast_automata', 'process', 'harmonic_laplace_along', 'harmonic_laplace_free',
      'harmonic_laplace_contrast', 'boids_n', 'run_frames', 'save_frames', 'save_video', 'video_fps', 'video_crf',
      'video_speed', 'video_blend', 'png_size', 'png_width', 'png_height', 'automata_max_hz'].includes(key)) continue;
    const v = enums[key] ? enums[key].indexOf(value) : Number(value);
    assert(Number.isFinite(v) && (!enums[key] || v >= 0), key);
    m['_femton_set_' + (setters[key] ?? key)](v);
  }
  if (fast) m._femton_set_fast_automata(1);
  m._femton_set_color_render_mode(1);
  if (mesh === 'boids_torus') {
    assert(m._femton_new_boids_torus(t.boids_n));
  } else if (mesh === 'small' || mesh === 'large' || mesh === 'khalimsky_torus') {
    // The generator caps the initial grid at 1600. Refine only at creation,
    // then restore the configured split threshold for every measured step.
    if (mesh === 'large') m._femton_set_refract_len(3);
    assert(m._femton_new_khalimsky_torus(mesh === 'large' ? 1600 : mesh === 'small' ? 100 : t.boids_n));
    if (mesh === 'large') m._femton_set_refract_len(t.refract_q);
  } else {
    const data = readFileSync(mesh);
    const ptr = m._malloc(data.length);
    m.HEAPU8.set(data, ptr);
    assert(m._femton_load_qua(ptr, data.length));
    m._free(ptr);
  }
}

function hash(data) {
  return createHash('sha256').update(data).digest('hex');
}

function snapshot(m, ptr) {
  const len = m._femton_export_qua();
  assert(len > 0);
  const start = m._femton_get_export_ptr();
  const qua = hash(m.HEAPU8.subarray(start, start + len));
  m._femton_get_stats(ptr);
  m._femton_get_flip_stats(ptr + 8);
  const [nodes, triangles, ...flips] = m.HEAP32.slice(ptr / 4, ptr / 4 + 6);
  return { nodes, triangles, flips, qua };
}

// Summarize the rendered edge colors once per triangle, ignoring seam copies.
// Weight each corner by one third of the triangle area. Gradient measures
// within-triangle color variation, separate from jumps at contour edges.
function visualMetrics(m, surface, ptr) {
  const ids = new Uint32Array(surface.buffer, surface.byteOffset, surface.length);
  const seen = new Set();
  let area = 0, brightness = 0, chroma = 0, poles = 0, gradient = 0;
  for (let i = 0; i < surface.length; i += 54) {
    if (seen.has(ids[i])) continue;
    seen.add(ids[i]);
    const ux = surface[i + 20] - surface[i + 2], uy = surface[i + 21] - surface[i + 3];
    const vx = surface[i + 38] - surface[i + 2], vy = surface[i + 39] - surface[i + 3];
    const w = Math.abs(ux * vy - uy * vx);
    area += w;
    for (let k = 0; k < 3; ++k) {
      const j = i + k * 18 + 12, next = i + ((k + 1) % 3) * 18 + 12;
      const r = surface[j], g = surface[j + 1], b = surface[j + 2];
      const min = Math.min(r, g, b), max = Math.max(r, g, b);
      brightness += w * (r + g + b) / 3;
      chroma += w * (max - min);
      if (max < 0.02 || min > 0.98) poles += w;
      gradient += w * Math.hypot(r - surface[next], g - surface[next + 1], b - surface[next + 2]);
    }
  }
  assert(area > 0);
  // Only count segments starting in the fundamental tile on a torus.
  const torus = m._femton_is_torus();
  m._femton_get_camera(ptr);
  const x = m.HEAPF32[ptr / 4 + 4], y = m.HEAPF32[ptr / 4 + 5];
  const start = m._femton_get_contour_seg_ptr() / 4;
  const end = start + 9 * m._femton_get_contour_seg_count();
  const seg = m.HEAPF32;
  let length = 0;
  for (let i = start; i < end; i += 9) {
    if (torus && (seg[i] < -x || seg[i] >= x || seg[i + 1] < -y || seg[i + 1] >= y)) continue;
    length += Math.hypot(seg[i + 2] - seg[i], seg[i + 3] - seg[i + 1]);
  }
  const mean = sum => +(sum / (3 * area)).toFixed(6);
  return { brightness: mean(brightness), chroma: mean(chroma), poles: mean(poles),
    gradient: mean(gradient), contourLength: +length.toFixed(2) };
}

// Compare consecutive steps on the same triangle corners only. A pointer
// can survive a flip, so require all three node IDs and skip periodic copies.
function colorActivity(m, previous) {
  m._femton_prepare_frame();
  const start = m._femton_get_surface_ptr();
  const size = m._femton_get_surface_vertex_count() * 18;
  const v = new Float32Array(m.HEAPU8.buffer, start, size);
  const ids = new Uint32Array(v.buffer, start, size);
  const current = new Map();
  const bins = new Float64Array(512);
  const bin = x => Math.min(7, Math.max(0, Math.floor(8 * x)));
  let total = 0, near = 0, matched = 0, changing = 0, largeChanges = 0;
  for (let i = 0; i < size; i += 54) {
    if (current.has(ids[i])) continue;
    const key = [ids[i + 1], ids[i + 19], ids[i + 37]];
    const last = previous?.get(ids[i]);
    const same = last && key.every((id, k) => id === last[k]);
    const w = Math.abs((v[i + 20] - v[i + 2]) * (v[i + 39] - v[i + 3]) -
                       (v[i + 38] - v[i + 2]) * (v[i + 21] - v[i + 3]));
    for (let j = i + 12; j < i + 54; j += 18) {
      const r = v[j], g = v[j + 1], b = v[j + 2];
      if (same) {
        const k = key.length;
        matched += w;
        const delta = Math.max(Math.abs(r - last[k]), Math.abs(g - last[k + 1]), Math.abs(b - last[k + 2]));
        if (delta > 1 / 255) changing += w;
        if (delta > 0.1) largeChanges += w;
      }
      key.push(r, g, b);
      total += w;
      if (Math.max(Math.min(r, 1 - r), Math.min(g, 1 - g), Math.min(b, 1 - b)) < 0.05) near += w;
      bins[64 * bin(r) + 8 * bin(g) + bin(b)] += w;
    }
    current.set(ids[i], key);
  }
  if (!previous) return current;
  assert(total > 0);
  let entropy = 0;
  for (const w of bins) if (w > 0) entropy -= (w / total) * Math.log(w / total);
  return { corners: near / total, effectiveBins: Math.exp(entropy), matched: matched / total,
    changing: matched ? changing / matched : null, largeChanges: matched ? largeChanges / matched : null };
}

function checkSurface(m, ptr) {
  m._femton_verify_mesh(ptr);
  const [badArea, nonContourViolations, delaunayViolations] = m.HEAP32.slice(ptr / 4, ptr / 4 + 3);
  assert.equal(badArea, 0, 'Invalid areas or torus shifts');
  m._femton_prepare_frame();
  const start = m._femton_get_surface_ptr() / 4;
  const count = m._femton_get_surface_vertex_count();
  assert(count > 0);
  const surface = m.HEAPF32.subarray(start, start + count * 18);
  let minAlpha = 1;
  for (let i = 0; i < surface.length; i += 18) {
    // SurfaceVertex stores integer IDs at 0, 1, 11 and corner RGBA at 12..15.
    for (let j = 2; j < 18; ++j) {
      if (j === 11) continue;
      const v = surface[i + j];
      assert(Number.isFinite(v));
      if (j >= 12 && j <= 15) assert(v >= 0 && v <= 1);
    }
    minAlpha = Math.min(minAlpha, surface[i + 15]);
  }
  assert(minAlpha > 0, 'Zero alpha in opaque workload');
  return { badArea, nonContourViolations, delaunayViolations, minAlpha, surface: hash(surface),
    metrics: args.metrics ? visualMetrics(m, surface, ptr) : undefined };
}

const phases = ['contours', 'steering', 'motion', 'color', 'decimate', 'refract', 'delaunay', 'sederberg', 'waste'];
async function run(path, profile) {
  const { default: create } = await import(pathToFileURL(resolve(path)));
  const m = await create();
  configure(m);
  const ptr = m._malloc(phases.length * 8);
  const initial = snapshot(m, ptr);
  const totals = new Float64Array(phases.length);
  const history = [];
  const activity = interval ? [] : undefined;
  let elapsed = 0;
  for (let i = -warmup; i < steps; ++i) {
    const sample = interval && i >= 0 && (i + 1) % interval === 0;
    const previous = sample && colorActivity(m);
    const start = performance.now();
    if (profile) m._femton_profile_automata(ptr);
    else m._femton_automata();
    const ms = performance.now() - start;
    if (i >= 0) {
      elapsed += ms;
      if (profile) {
        const times = new Float64Array(m.HEAPU8.buffer, ptr, phases.length);
        for (let j = 0; j < phases.length; ++j) totals[j] += times[j];
      }
    }
    if (sample) activity.push({ step: i + 1, ...colorActivity(m, previous) });
    if (args.reference) history.push(snapshot(m, ptr));
    if (args['verify-each'] && i < steps - 1) checkSurface(m, ptr);
  }
  const final = { ...snapshot(m, ptr), ...checkSurface(m, ptr) };
  m._free(ptr);
  const mean = ms => +(ms / steps).toFixed(3);
  const phaseMs = profile ? Object.fromEntries(phases.map((name, j) => [name, mean(totals[j])])) : undefined;
  console.log(JSON.stringify({ path, mesh, mode, seed: t.sphere_seed, fast, space: t.color_space, metric: t.color_metric ?? 'same', walk: t.sphere_walk, activity,
    warmup, steps, initialNodes: initial.nodes,
    msPerStep: mean(elapsed), phaseMs, ...final }));
  return { initial, history, final };
}

const reference = args.reference && await run(args.reference, false);
const result = await run(args.module, args.profile);
if (reference) {
  assert.deepEqual(result.initial, reference.initial);
  result.history.forEach((state, i) => assert.deepEqual(state, reference.history[i], 'Step ' + (i + 1)));
  assert.deepEqual(result.final, reference.final);
  console.log('Matched every .qua export and flip count, and the final surface buffer.');
}
