import { loadFemtonModule } from '../wasm/engine';
import { maxNodes, type Job, type Result } from './protocol';

function send(result: Result, transfer: Transferable[] = []) {
  self.postMessage(result, { transfer });
}

async function run(job: Job) {
  const { baseUrl, width, height, rgba, mode, cell, steps, target, threshold, batch, relax } = job;
  const m = await loadFemtonModule(baseUrl);
  m._femton_init();
  const ptr = m._malloc(rgba.length);
  m.HEAPU8.set(rgba, ptr);
  const refining = mode === 'refine' || mode === 'adaptive';
  const initial = m._femton_fit_begin(ptr, width, height, cell, steps, Number(refining), job.areaWeight);
  if (!initial) throw new Error('Grid is too large. Reduce the image size or increase cell size.');
  const stats = m._malloc(16);
  const method = { fixed: 0, target: 1, refine: 2, decimate: 3, adaptive: 4 }[mode];
  let reason = '';
  let changes = 0;
  for (let step = 0; ; ++step) {
    if (step) {
      changes = m._femton_fit_adapt(method, target, threshold, batch, Number(relax), job.tolerance);
      if (changes < 0) throw new Error('Invalid mesh update. Try a smaller batch.');
    }
    m._femton_get_stats(stats);
    const [nodes, triangles] = m.HEAP32.subarray(stats / 4, stats / 4 + 2);
    m._femton_fit_edits(stats);
    const edits = Array.from(m.HEAP32.subarray(stats / 4, stats / 4 + 4));
    const peak = m._femton_fit_peak(), rmse = m._femton_fit_rmse();
    if (!Number.isFinite(peak + rmse)) throw new Error('Invalid fit error.');
    const coords = m._malloc(triangles * 24);
    m._femton_fit_render(ptr, coords);
    const pixels = new Uint8ClampedArray(m.HEAPU8.buffer, ptr, rgba.length).slice();
    const xy = m.HEAPF32.slice(coords / 4, coords / 4 + triangles * 6);
    m._free(coords);
    // Back pressure keeps the mesh and the frame writer in lockstep.
    const action = await new Promise<string>(resolve => {
      self.onmessage = event => resolve(event.data);
      send({ frame: { step, edits, nodes, triangles, peak, rmse, pixels, xy } }, [pixels.buffer, xy.buffer]);
    });
    if (action === 'finish') reason = 'Stopped at the current mesh';
    else if (mode === 'target' && nodes === target) reason = 'Node target reached';
    else if (mode === 'refine' && peak <= threshold && (step || !relax || !steps)) reason = 'All triangles within limit';
    else if (mode === 'refine' && nodes >= maxNodes) reason = 'Node cap reached · limit unmet';
    else if (mode === 'decimate' && peak > threshold + 1e-6)
      reason = 'Initial error exceeds tolerance · try 1 px cells';
    else if (mode !== 'fixed' && step && !changes) {
      if (mode === 'adaptive' && peak <= threshold) reason = 'Within limit · no further collapses this step';
      else if (mode === 'decimate') reason = 'Within tolerance · no further collapses this step';
      else reason = nodes >= maxNodes ? 'Node cap reached · limit unmet' : 'No valid edits left · goal unmet';
    }
    else if (step === steps)
      reason = mode === 'fixed' ? 'Fit complete' : 'Iteration limit reached';
    if (reason) break;
  }
  m._femton_fit_finish();
  m._femton_verify_mesh(stats);
  if (m.HEAP32[stats / 4]) throw new Error('Invalid mesh geometry.');
  const size = m._femton_export_qua();
  const at = m._femton_get_export_ptr();
  if (!at || size <= 0) throw new Error('Mesh export failed.');
  const mesh = m.HEAPU8.slice(at, at + size);
  send({ mesh, reason }, [mesh.buffer]);
}

self.onmessage = event => run(event.data).catch(error => send({ error: String(error) }));
