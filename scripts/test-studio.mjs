// Exercise the same worker APIs used by fit.html after npm run build:wasm.
import assert from 'node:assert/strict'
import create from '../public/femton.js'

const m = await create()
m._femton_init()
const w = 31, h = 21
const rgba = Uint8Array.from({ length: 4 * w * h }, (_, i) =>
  i % 4 === 3 ? 255 : (i * 13 + Math.floor(i / 83) * 55) % 256)
const input = m._malloc(rgba.length), output = m._malloc(rgba.length)
const stats = m._malloc(16)
m.HEAPU8.set(rgba, input)
function geometry() {
  m._femton_verify_mesh(stats)
  assert.equal(m.HEAP32[stats / 4], 0)
  m._femton_get_stats(stats)
  return [...m.HEAP32.subarray(stats / 4, stats / 4 + 2)]
}
function start(cell, align = false, alpha = 0) {
  const size = m._femton_fit_begin(input, w, h, cell, 200, +align, alpha)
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
// Both Studio previews must survive the 8-bit .qua round trip, including
// colors at corners that a pixel average alone could hide.
function previews(triangles) {
  const coords = m._malloc(triangles * 33)
  m._femton_fit_render(output, coords, coords + triangles * 24)
  const result = [m.HEAPU8.slice(output, output + rgba.length),
    m.HEAPU8.slice(coords, coords + triangles * 33)]
  m._free(coords)
  return result
}
function roundTrip() {
  const before = geometry()
  const original = previews(before[1])
  m._femton_fit_finish()
  const size = m._femton_export_qua()
  assert(size > 0 && m._femton_load_qua(m._femton_get_export_ptr(), size))
  assert.deepEqual(geometry(), before)
  assert.deepEqual(previews(before[1]), original)
}

// A single cell gives two triangles of identical area, so their peak
// scales by exactly A^(alpha/2), independently of the color solution.
const area = w * h / 2
start(32)
const baseline = m._femton_fit_peak(), globalError = m._femton_fit_rmse()
for (const alpha of [0.25, 0.5, 0.75, 1]) {
  start(32, false, alpha)
  assert(Math.abs(m._femton_fit_peak() - baseline * area ** (alpha / 2)) < 1e-8)
  assert.equal(m._femton_fit_rmse(), globalError)
}
assert(m._femton_fit_peak() > 300)
assert.equal(m._femton_fit_adapt(3, 4, 300, 10, 1, 0), -2)
assert(m._femton_fit_adapt(2, 4, 300, 10, 1, 0) > 0)
for (const alpha of [-1, 1.01, NaN])
  assert.equal(m._femton_fit_begin(input, w, h, 8, 10, 0, alpha), 0)

// Triangles smaller than a pixel have less influence at full weight.
start(1, false, 1)
checkExact()
for (let i = 0; i < 10; ++i) {
  const count = m._femton_fit_adapt(3, 4, 80, 40, 1, 0)
  assert(i ? count >= 0 : count > 0)
  assert(m._femton_fit_peak() <= 80 + 1e-6)
  geometry()
  if (!count) break
}
roundTrip()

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
// Exercise all sampling/strategy combinations and both directions of target.
for (const model of [1, 2]) {
  for (const [mode, cell, goal] of [[0, 4], [1, 8, 70], [1, 2, 100], [2, 6], [3, 1], [4, 5]]) {
    let count = start(cell, mode === 2 || mode === 4, mode >= 2 ? .5 : 0)
    assert(m._femton_fit_observations(model, 1))
    let previous = m._femton_fit_rmse()
    let within = m._femton_fit_peak() <= 38
    let total = 0
    for (let i = 0; i < (mode === 0 ? 4 : 40); ++i) {
      const changes = m._femton_fit_adapt(mode, goal ?? 4, 38, 40, 1, 28)
      assert(changes >= 0, 'model '+model+' mode '+mode+' i '+i+' code '+changes)
      m._femton_fit_edits(stats)
      const [added, removed] = m.HEAP32.subarray(stats / 4, stats / 4 + 2)
      if (mode === 0) {
        assert.equal(added, removed)
        assert(m._femton_fit_rmse() <= previous + 1e-5)
      }
      count += added - removed
      total += changes
      assert.equal(geometry()[0], count)
      previous = m._femton_fit_rmse()
      if (mode >= 2 && within) assert(m._femton_fit_peak() <= 38 + 1e-6)
      within = m._femton_fit_peak() <= 38 + 1e-6
      if (goal === count || (!changes && mode !== 0)) break
    }
    if (goal) assert.equal(count, goal)
    if (mode >= 2) assert(within)
    assert(total > 0)
    roundTrip()
  }
}
// A flat left half offers cheap collapses while the textured right half
// requires subdivision. Both can occur even when the net count is unchanged.
for (let y = 0; y < h; ++y)
  rgba.fill(255, 4 * y * w, 4 * (y * w + 15))
m.HEAPU8.set(rgba, input)
for (const [relax, alpha] of [[0, 0], [1, 0], [1, 0.5], [1, 1]]) {
  let nodes = start(4, true, alpha)
  assert.equal(m._femton_fit_adapt(4, 4, 40, 30, relax, 41), -1)
  let simultaneous = false, moves = 0, flips = 0, within = false
  for (let i = 0; i < 100; ++i) {
    const changes = m._femton_fit_adapt(4, 4, 40, 30, relax, 24)
    assert(changes >= 0 && changes <= 30)
    m._femton_fit_edits(stats)
    const [added, removed, moved, swapped] = m.HEAP32.subarray(stats / 4, stats / 4 + 4)
    assert.equal(changes, added + removed)
    simultaneous ||= added > 0 && removed > 0
    nodes += added - removed
    moves += moved
    flips += swapped
    assert.equal(geometry()[0], nodes)
    if (within) assert(m._femton_fit_peak() <= 40 + 1e-6)
    within = m._femton_fit_peak() <= 40
    if (!changes) break
  }
  assert(within && simultaneous)
  assert.equal(moves > 0, !!relax)
  assert.equal(flips > 0, !!relax)
  roundTrip()
}
for (const mode of [2, 3]) {
  start(mode === 2 ? 6 : 1, mode === 2)
  let moves = 0, flips = 0
  for (let i = 0; i < 50; ++i) {
    const changes = m._femton_fit_adapt(mode, 4, 40, 50, 1, 0)
    assert(changes >= 0)
    m._femton_fit_edits(stats)
    moves += m.HEAP32[stats / 4 + 2]
    flips += m.HEAP32[stats / 4 + 3]
    geometry()
    if (mode === 3) assert(m._femton_fit_peak() <= 40 + 1e-6)
    if (!changes || (mode === 2 && m._femton_fit_peak() <= 40)) break
  }
  assert(moves && flips)
  assert(m._femton_fit_peak() <= 40 + 1e-6)
  roundTrip()
}
// Observation models use identical geometry at step zero. Pixel centers
// on grid diagonals must be counted exactly once, including at 1 px.
for (const model of [1, 2, 3]) {
  start(1, true)
  assert(m._femton_fit_observations(model, 0))
  assert(m._femton_fit_rmse() < 1e-5)
  checkExact()
  const nodes = start(5)
  let previous = Infinity
  for (let i = 0; i <= 8; ++i) {
    assert(m._femton_fit_observations(model, 1))
    assert.equal(geometry()[0], nodes)
    const error = m._femton_fit_rmse()
    assert(error <= previous + 1e-6)
    previous = error
    if (model === 2) {
      // The independent area renderer rounds corners and then pixels.
      const coords = m._malloc(geometry()[1] * 24)
      m._femton_fit_render(output, coords)
      m._free(coords)
      let sum = 0
      for (let j = 0; j < rgba.length; ++j)
        if (j % 4 !== 3) sum += (m.HEAPU8[output+j] - rgba[j]) ** 2
      assert(Math.abs(Math.sqrt(sum / (3*w*h)) - error) <= 1.001)
    }
  }
  roundTrip()
}

// A diagonal change can improve B without moving or replacing any nodes.
start(5)
assert(m._femton_fit_observations(2, 2))
const beforeFlips = m._femton_fit_rmse()
let gridFlips = 0
for (let i = 0; i < 4; ++i) {
  assert(m._femton_fit_observations(2, 2))
  m._femton_fit_edits(stats)
  assert.deepEqual([...m.HEAP32.subarray(stats / 4, stats / 4 + 3)], [0, 0, 0])
  gridFlips += m.HEAP32[stats / 4 + 3]
  geometry()
}
assert(gridFlips > 0 && m._femton_fit_rmse() < beforeFlips)

// A global affine ramp should be recovered by A and B on a single quad.
// C penalizes the slope within each constant pixel and retains positive loss.
for (let i = 0; i < w*h; ++i)
  rgba.fill(30 + 3*(i%w) + 2*Math.floor(i/w), 4*i, 4*i+3)
m.HEAPU8.set(rgba, input)
for (const model of [1, 2, 3]) {
  start(32)
  for (let i = 0; i < 5; ++i) assert(m._femton_fit_observations(model, 0))
  const error = m._femton_fit_rmse()
  assert(model === 3 ? error > 1 : error < 1e-4, String(error))
}
for (const ptr of [input, output, stats]) m._free(ptr)
console.log('Mesh Studio modes, geometry, exact pixel rendering and .qua round trips OK')
