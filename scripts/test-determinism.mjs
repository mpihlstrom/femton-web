// Run node scripts/test-determinism.mjs after npm run build:wasm.
import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFileSync } from 'node:fs'
import create from '../public/femton.js'

const m = await create()
m._femton_init()
const data = readFileSync(new URL('../public/presets/rand20.qua', import.meta.url))
const ptr = m._malloc(data.length)
m.HEAPU8.set(data, ptr)
m._femton_set_color_space(1)
m._femton_set_process_flags(1, 1, 1, 1, 1)
m._femton_set_line_blend_2(-0.01)
m._femton_set_line_blend_3(0.015)
// Keep the mesh small and force frequent excursions outside the sphere.
m._femton_set_refract_len(55)
m._femton_set_mix_intensity(-0.18)

function run({ torus = 1, move = 0, rule = 0, walk = 1, seed = 0, perturb = false }) {
  m._femton_set_move_mode(move)
  m._femton_set_automata_mode(rule)
  m._femton_set_sphere_walk(walk)
  m._femton_set_sphere_seed(seed)
  assert.ok(m._femton_load_qua(ptr, data.length, torus))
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
    for (const rule of [0, 1, 2, 3]) {
      const options = { torus, move, rule }
      assert.deepEqual(run(options), run({ ...options, perturb: true }), JSON.stringify(options))
    }
  }
}
assert.deepEqual(run({ walk: 0 }), run({ walk: 0, seed: 42 }))
assert.notDeepEqual(run({ seed: 42 }), run({ seed: 0 }))
m._free(ptr)
console.log('Repeated .qua exports match across topologies, motion modes and automata rules.')
