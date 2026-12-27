// Run node scripts/test-determinism.mjs after npm run build:wasm.
import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFileSync } from 'node:fs'
import create from '../public/femton.js'

const m = await create()
m._femton_init()
const meshes = ['rand20.qua', 'rand20_torus.qua'].map(name =>
  readFileSync(new URL('../public/presets/' + name, import.meta.url)))
const ptr = m._malloc(Math.max(...meshes.map(data => data.length)))
m._femton_set_color_space(1)
m._femton_set_process_flags(1, 1, 1, 1)
m._femton_set_line_blend_2(-0.01)
m._femton_set_line_blend_3(0.015)
// Keep the mesh small and force frequent excursions outside the sphere.
m._femton_set_refract_len(55)
m._femton_set_mix_intensity(-0.18)

function run({ torus = 1, move = 0, boids = 0, harmonic = 1, walk = 1, seed = 0, perturb = false }) {
  m._femton_set_move_mode(move)
  m._femton_set_boids_mode(boids)
  m._femton_set_harmonic_color(harmonic)
  m._femton_set_sphere_walk(walk)
  m._femton_set_sphere_seed(seed)
  const data = meshes[torus]
  m.HEAPU8.set(data, ptr)
  assert.ok(m._femton_load_qua(ptr, data.length))
  const hashes = []
  for (let step = 0; step < 5; step++) {
    // Change the allocator history and consume unrelated randomness.
    if (perturb) {
      m._femton_random_brush_color()
      m._femton_prepare_frame()
    }
    m._femton_automata()
    const len = m._femton_export_qua()
    assert.ok(len > 0)
    const start = m._femton_get_export_ptr()
    hashes.push(createHash('sha256').update(m.HEAPU8.subarray(start, start + len)).digest('hex'))
  }
  return hashes
}

for (const torus of [0, 1]) {
  for (const move of [0, 2]) {
    for (const boids of [0, 1]) for (const harmonic of [0, 1]) {
      const options = { torus, move, boids, harmonic }
      assert.deepEqual(run(options), run({ ...options, perturb: true }), JSON.stringify(options))
    }
  }
}
assert.deepEqual(run({ walk: 0 }), run({ walk: 0, seed: 42 }))
assert.notDeepEqual(run({ seed: 42 }), run({ seed: 0 }))
// Both CIELAB walk policies have identical distances. Explicit matching
// metrics must reproduce the automatic setting, including the guard.
m._femton_set_mix_guard(2)
m._femton_set_fast_automata(1)
for (const [space, metric] of [[0, 1], [1, 3], [2, 1], [3, 4], [4, 5], [5, 2], [6, 6], [7, 6], [8, 1], [9, 1]]) {
  m._femton_set_color_space(space)
  m._femton_set_color_metric(0)
  const expected = run({})
  m._femton_set_color_metric(metric)
  assert.deepEqual(run({}), expected)
}

for (const space of [3, 4, 5, 6, 7, 8, 9]) {
  m._femton_set_color_space(space)
  m._femton_set_color_metric(1)
  for (const harmonic of [0, 1]) {
    assert.deepEqual(run({ harmonic }), run({ harmonic, perturb: true }))
  }
}

// The contour buffer must depend only on the metric on a frozen mesh.
function contours(space, metric) {
  m._femton_set_color_space(space)
  m._femton_set_color_metric(metric)
  assert.equal(m._femton_get_color_metric(), metric)
  m._femton_prepare_frame()
  const start = m._femton_get_contour_seg_ptr()
  const size = m._femton_get_contour_seg_count() * 9 * 4
  assert.ok(size > 0)
  return createHash('sha256').update(m.HEAPU8.subarray(start, start + size)).digest('hex')
}
m._femton_set_color_dist_th(35)
const lab = contours(2, 0)
assert.equal(contours(6, 1), lab)
assert.equal(contours(7, 1), lab)
assert.equal(contours(8, 0), lab)
assert.equal(contours(9, 0), lab)
assert.equal(contours(6, 0), contours(7, 0))
assert.equal(contours(6, 0), contours(1, 6))
assert.equal(contours(5, 1), lab)
assert.equal(contours(5, 0), contours(1, 2))
assert.equal(contours(4, 1), lab)
assert.equal(contours(3, 1), lab)
assert.equal(contours(1, 1), lab)
assert.notEqual(contours(3, 0), lab)
assert.equal(contours(4, 0), contours(1, 5))
assert.equal(contours(1, 0), contours(3, 3))
assert.equal(contours(1, 2), contours(3, 2))

// With all color updates off, switching just the mix space must leave
// movement, contour thresholds, merge decisions and normal tests intact.
m._femton_set_process_flags(1, 1, 1, 0)
m._femton_set_color_metric(1)
m._femton_set_color_space(2)
const geometry = run({})
m._femton_set_color_space(3)
assert.deepEqual(run({}), geometry)
m._femton_set_color_space(4)
assert.deepEqual(run({}), geometry)
m._femton_set_color_space(5)
assert.deepEqual(run({}), geometry)
m._femton_set_color_space(6)
assert.deepEqual(run({}), geometry)
m._femton_set_color_space(7)
assert.deepEqual(run({}), geometry)
m._femton_set_color_space(8)
assert.deepEqual(run({}), geometry)
m._femton_set_color_space(9)
assert.deepEqual(run({}), geometry)
m._free(ptr)
console.log('Determinism, color metrics and independent contour and geometry checks passed.')
