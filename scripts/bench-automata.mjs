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
} });
const config = JSON.parse(readFileSync(args.config, 'utf8'));
const t = config.triangulation;
const mesh = args.mesh ?? config.load;
const mode = args.mode ?? t.move_mode;
const steps = Number(args.steps);
const warmup = Number(args.warmup);
assert(Number.isInteger(steps) && steps > 0 && Number.isInteger(warmup) && warmup >= 0);
assert(['concur', 'consec'].includes(mode));

// Canonical config strings in WASM enum order. Fail on unknown settings so
// changes to the reference workload cannot silently select different defaults.
const enums = {
  color_space: ['cielab', 'oklab_sphere', 'cielab_rel'],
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
    if (['move_mode', 'process', 'harmonic_laplace_along', 'harmonic_laplace_free',
      'harmonic_laplace_contrast', 'boids_n', 'run_frames', 'save_frames', 'png_size'].includes(key)) continue;
    const v = enums[key] ? enums[key].indexOf(value) : Number(value);
    assert(Number.isFinite(v) && (!enums[key] || v >= 0), key);
    m['_femton_set_' + (setters[key] ?? key)](v);
  }
  m._femton_set_color_render_mode(1);
  if (mesh === 'small' || mesh === 'large' || mesh === 'khalimsky_torus') {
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

function checkSurface(m, ptr) {
  m._femton_verify_mesh(ptr);
  const badArea = m.HEAP32[ptr / 4];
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
  return { badArea, minAlpha, surface: hash(surface) };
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
  let elapsed = 0;
  for (let i = -warmup; i < steps; ++i) {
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
    if (args.reference) history.push(snapshot(m, ptr));
  }
  const final = { ...snapshot(m, ptr), ...checkSurface(m, ptr) };
  m._free(ptr);
  const mean = ms => +(ms / steps).toFixed(3);
  const phaseMs = profile ? Object.fromEntries(phases.map((name, j) => [name, mean(totals[j])])) : undefined;
  console.log(JSON.stringify({ path, mesh, mode, warmup, steps, initialNodes: initial.nodes,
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
