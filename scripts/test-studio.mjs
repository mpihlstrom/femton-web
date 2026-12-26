// Exercise the same worker APIs used by fit.html after npm run build:wasm.
import assert from 'node:assert/strict'
import create from '../public/femton.js'

const m = await create()
m._femton_init()
const w = 31, h = 21
const rgba = Uint8Array.from({ length: 4 * w * h }, (_, i) =>
  i % 4 === 3 ? 255 : (i * 13 + Math.floor(i / 83) * 55) % 256)
const input = m._malloc(rgba.length), output = m._malloc(rgba.length)
const stats = m._malloc(12)
m.HEAPU8.set(rgba, input)
function geometry() {
  m._femton_verify_mesh(stats)
  assert.equal(m.HEAP32[stats / 4], 0)
  m._femton_get_stats(stats)
  return [...m.HEAP32.subarray(stats / 4, stats / 4 + 2)]
}
function start(cell, align = false) {
  const size = m._femton_fit_begin(input, w, h, cell, 200, +align)
  assert(size > 0)
  assert.equal(geometry()[1], size)
  return geometry()[0]
}
function checkExact() {
  assert.equal(m._femton_fit_peak(), 0)
  const coords = m._malloc(geometry()[1] * 24)
  m._femton_fit_render(output, coords)
  assert.deepEqual(m.HEAPU8.slice(output, output + rgba.length), rgba)
  m._free(coords)
}
function roundTrip() {
  const before = geometry()
  m._femton_fit_finish()
  const size = m._femton_export_qua()
  assert(size > 0 && m._femton_load_qua(m._femton_get_export_ptr(), size))
  assert.deepEqual(geometry(), before)
}

// Same target, approached from both directions without overshoot.
for (const cell of [2, 8]) {
  const target = 100
  let nodes = start(cell)
  for (let i = 0; nodes !== target && i < 100; ++i) {
    const changes = m._femton_fit_adapt(1, target, 0, 17, 1)
    assert(changes > 0 && changes <= Math.min(17, Math.abs(nodes - target)))
    nodes += Math.sign(target - nodes) * changes
    assert.equal(geometry()[0], nodes)
  }
  assert.equal(nodes, target)
  roundTrip()
}
start(6, true)
assert(m._femton_fit_peak() > 0)
for (let i = 0; i < 100 && m._femton_fit_peak() > 0; ++i) {
  assert(m._femton_fit_adapt(2, 4, 0, 100, 0) > 0)
  geometry()
}
checkExact()
roundTrip()
start(1)
checkExact()
let removed = 0
for (let i = 0; i < 100; ++i) {
  const changes = m._femton_fit_adapt(3, 4, 28, 90, 0)
  assert(changes >= 0)
  removed += changes
  assert(m._femton_fit_peak() <= 28)
  assert.equal(geometry()[0], (w + 1) * (h + 1) - removed)
  if (!changes) break
}
assert(removed > 0 && removed < w * h)
roundTrip()
const n = start(4)
assert.equal(m._femton_fit_adapt(3, 4, 0, 100, 0), -2)
assert.equal(geometry()[0], n)
let error = m._femton_fit_rmse()
for (let i = 0; i < 4; ++i) {
  assert(m._femton_fit_adapt(0, 4, 0, 10, 1) >= 0)
  assert.equal(geometry()[0], n)
  assert(m._femton_fit_rmse() <= error + 1e-6)
  error = m._femton_fit_rmse()
}
roundTrip()
for (const ptr of [input, output, stats]) m._free(ptr)
console.log('Mesh Studio modes, geometry, exact pixel rendering and .qua round trips OK')
