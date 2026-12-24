// Run after npm run build:wasm with node scripts/test-torus.mjs.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import create from '../public/femton.js'

const m = await create()
m._femton_init()
m._femton_set_screen_size(800, 800)
const data = readFileSync(new URL('../public/presets/rand20.qua', import.meta.url))
const ptr = m._malloc(data.length)
const counts = m._malloc(8)
m.HEAPU8.set(data, ptr)
function stats() {
  m._femton_get_stats(counts)
  return Array.from(m.HEAP32.subarray(counts / 4, counts / 4 + 2))
}
function load(periodic) {
  assert.ok(m._femton_load_qua(ptr, data.length, Number(periodic)))
  assert.equal(Boolean(m._femton_periodic()), periodic)
  assert.deepEqual(stats(), [periodic ? 400 : 441, 800])
}
function roundTrip() {
  const before = stats()
  const length = m._femton_export_qua()
  const buffer = m._femton_get_export_ptr()
  assert.ok(length > 0)
  assert.equal(m._femton_load_qua(buffer, length - 1, 0), 0)
  assert.ok(m._femton_load_qua(buffer, length, 0))
  assert.ok(m._femton_validate_periodic())
  assert.deepEqual(stats(), before)
}

load(false)
for (const move of [0, 2]) {
  for (const rule of [0, 1, 2, 3]) {
    load(true)
    m._femton_set_move_mode(move)
    m._femton_set_automata_mode(rule)
    for (let step = 1; step <= 4; step++) {
      m._femton_automata()
      assert.ok(m._femton_validate_periodic(), JSON.stringify({ move, rule, step }))
      if (step === 2) roundTrip()
    }
  }
}

load(true)
m._femton_set_cursor_radius(0.18)
for (const action of [1 << 3, 1 << 1]) { // Push, Drop
  m._femton_toggle_brush_action(m._femton_get_brush_actions() ^ action)
  m._femton_pointer_down(0, 3, 403, 0, 0, 0)
  m._femton_pointer_move(5, 405, 2, 2)
  m._femton_pointer_up(0, 5, 405)
  assert.ok(m._femton_validate_periodic())
}
assert.ok(stats()[0] > 400, 'Drop should split triangles across the left seam')
roundTrip()
load(false)
m._free(counts)
m._free(ptr)
console.log('rand20 plane, torus, automata, brush and .qua tests passed')
