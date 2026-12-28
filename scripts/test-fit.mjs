// Reload offline outputs through the web engine after npm run build:wasm.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import create from '../public/femton.js'

const files = process.argv.slice(2)
assert(files.length, 'Pass one or more fitted .qua files')
const m = await create()
m._femton_init()
m._femton_set_color_render_mode(1)
const ptr = m._malloc(12)
for (const file of files) {
  const data = readFileSync(file)
  const at = m._malloc(data.length)
  m.HEAPU8.set(data, at)
  assert.ok(m._femton_load_qua(at, data.length), file)
  m._free(at)
  m._femton_verify_mesh(ptr)
  assert.equal(m.HEAP32[ptr / 4], 0, 'Nonpositive area or invalid periodic shift')
  m._femton_prepare_frame()
  const n = m._femton_get_surface_vertex_count()
  assert(n > 0 && n % 3 === 0)
  const v = new Float32Array(m.HEAPU8.buffer, m._femton_get_surface_ptr(), 18 * n)
  for (let i = 0; i < v.length; i += 18) {
    assert(Number.isFinite(v[i + 2]) && Number.isFinite(v[i + 3]))
    for (let j = 12; j < 15; j++) assert(v[i + j] >= 0 && v[i + j] <= 1)
    assert.equal(v[i + 15], 1)
  }
  m._femton_get_stats(ptr)
  const [nodes, triangles] = m.HEAP32.slice(ptr / 4, ptr / 4 + 2)
  assert.equal(triangles, n / 3)
  console.log(file, nodes, 'nodes,', triangles, 'triangles OK')
}
m._free(ptr)
