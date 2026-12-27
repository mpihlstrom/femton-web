// Run after npm run build:wasm. No external images needed.
import assert from 'node:assert/strict'
import create from '../public/femton.js'

const m = await create()
m._femton_init()
const ptr = m._malloc(12)

function checkMesh(nodes, triangles) {
  m._femton_verify_mesh(ptr)
  assert.equal(m.HEAP32[ptr / 4], 0)
  m._femton_get_stats(ptr)
  assert.deepEqual([...m.HEAP32.slice(ptr / 4, ptr / 4 + 2)], [nodes, triangles])
}

// Odd dimensions exercise non-square grid cells. Top red, bottom blue.
const w = 67, h = 47, rgba = new Uint8Array(4 * w * h)
for (let y = 0; y < h; ++y) {
  for (let x = 0; x < w; ++x) {
    rgba.set([y < h / 2 ? 255 : 0, (x * y) % 211, y < h / 2 ? 0 : 255, 255], 4 * (y * w + x))
  }
}
const input = m._malloc(rgba.length)
m.HEAPU8.set(rgba, input)
for (const steps of [0, 5]) {
  assert.equal(m._femton_fit_begin(input, w, h, 8, steps, 0, 0), 96)
  let loss = Infinity
  for (let i = 0; i < steps; i++) {
    const next = m._femton_fit_step()
    assert(next >= 0 && next <= loss + 1e-5)
    loss = next
    checkMesh(63, 96)
  }
  assert.equal(m._femton_fit_step(), -1)
  const size = m._femton_export_qua()
  assert(size > 0 && m._femton_load_qua(m._femton_get_export_ptr(), size))
  checkMesh(63, 96)
  for (const mode of [0, 1, 2]) {
    m._femton_set_color_render_mode(mode)
    m._femton_prepare_frame()
    const n = m._femton_get_surface_vertex_count()
    const v = new Float32Array(m.HEAPU8.buffer, m._femton_get_surface_ptr(), 18 * n)
    let xmax = 0, ymax = 0, redTop = 0, blueBottom = 0
    for (let i = 0; i < v.length; i += 18) {
      xmax = Math.max(xmax, v[i + 2])
      ymax = Math.max(ymax, v[i + 3])
      const diff = v[i + 12] - v[i + 14]
      if (v[i + 3] > 0) redTop += diff
      else blueBottom -= diff
    }
    assert(Math.abs(xmax / ymax - w / h) < 1e-6)
    assert(redTop > 0 && blueBottom > 0)
  }
}
m._femton_set_color_render_mode(1)
m._femton_automata()
m._femton_verify_mesh(ptr)
assert.equal(m.HEAP32[ptr / 4], 0)
m._free(input)
m._free(ptr)
console.log('Web image fit, round trip and automata OK')
