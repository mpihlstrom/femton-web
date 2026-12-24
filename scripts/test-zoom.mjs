// Run after npm run build:wasm. Pass a step count for a longer stress test.
import assert from 'node:assert/strict'
import create from '../public/femton.js'

const m = await create()
m._femton_init()
const ptr = m._malloc(8)
const steps = Number(process.argv[2] ?? 8)
assert.ok(Number.isInteger(steps) && steps >= 2)
function counts() {
  m._femton_get_stats(ptr)
  return Array.from(m.HEAP32.subarray(ptr / 4, ptr / 4 + 2))
}
function snapshot() {
  const size = m._femton_export_qua()
  const start = m._femton_get_export_ptr()
  assert.equal(m.HEAPU8[start], m._femton_zoom_octaves() === 1 && m._femton_zoom_side() === 20 ? 6 : 7)
  return m.HEAPU8.slice(start, start + size)
}
function reload() {
  const before = counts()
  const bands = m._femton_zoom_octaves()
  const side = m._femton_zoom_side()
  const bytes = snapshot()
  const data = m._malloc(bytes.length)
  m.HEAPU8.set(bytes, data)
  m._femton_new_canvas()
  assert.equal(m._femton_zoom(), 0)
  assert.equal(m._femton_load_qua(data, bytes.length - 1, 0), 0)
  assert.ok(m._femton_load_qua(data, bytes.length, 0))
  m._free(data)
  assert.ok(m._femton_zoom())
  assert.equal(m._femton_zoom_octaves(), bands)
  assert.equal(m._femton_zoom_side(), side)
  assert.deepEqual(counts(), before)
  assert.ok(m._femton_validate_periodic())
}

m._femton_set_process_flags(1, 1, 1, 1, 1)
m._femton_set_mix_intensity(0)
m._femton_set_mix_contour(0)
m._femton_set_line_blend_2(-0.01)
m._femton_set_line_blend_3(0.015)
for (const [bands, side] of [[1, 20], [3, 20], [8, 4], [2, 64]]) {
  assert.ok(m._femton_new_zoom(bands, side))
  const n = 4 * side * Math.max(3, Math.round(0.3 * side)) * bands
  assert.deepEqual(counts(), [n, n * 2])
  assert.ok(m._femton_validate_periodic())
  reload()
}
assert.equal(m._femton_new_zoom(9, 20), 0)
assert.equal(m._femton_new_zoom(3, 0), 0)

let initial
for (const rule of [0, 1, 2, 3]) {
  assert.ok(m._femton_new_zoom(3, 10))
  assert.deepEqual(counts(), [360, 720])
  if (!initial) {
    initial = snapshot()
    // Version 7 adds two settings bytes and an octave index per vertex.
    const faces = counts()[1]
    const colors = new Uint32Array(initial.buffer, initial.byteLength - counts()[0] - 2 - faces * (12 + 32), faces * 3)
    assert.equal(new Set(colors).size, faces * 3, 'each half-edge has its own color')
  } else assert.deepEqual(snapshot(), initial)
  m._femton_set_move_mode(0)
  assert.equal(m._femton_get_move_mode(), 2)
  m._femton_set_automata_mode(rule)
  for (let step = 1; step <= steps; step++) {
    m._femton_automata()
    assert.ok(m._femton_validate_periodic(), JSON.stringify({ rule, step }))
    if (step === Math.floor(steps / 2)) reload()
  }
  console.log('Zoom rule', rule, 'passed', steps, 'steps, nodes and triangles', counts())
}
m._free(ptr)
