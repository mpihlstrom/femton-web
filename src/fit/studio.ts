import { surfacePreview } from './surface';
import { Zip, ZipPassThrough } from 'fflate';
import { initialGrid, maxNodes, type Frame, type Job, type Mode, type Result } from './protocol';

const el = (id: string) => document.getElementById(id)!;
const input = (id: string) => el(id) as HTMLInputElement;
const select = (id: string) => el(id) as HTMLSelectElement;
const number = (id: string) => input(id).valueAsNumber;
const status = el('status'), progress = el('progress') as HTMLProgressElement;
const source = document.createElement('canvas'), output = document.createElement('canvas');
const view = el('view') as HTMLCanvasElement, lines = el('lines') as HTMLCanvasElement;
const surface = el('surface') as HTMLCanvasElement;
const drawSurface = surfacePreview(surface);
const surfaceTab = input('surface-tab');
if (!drawSurface) surfaceTab.title = 'WebGL 2 is required for the .qua view';
type Preview = 'surface-tab' | 'result' | 'original';
let preview: Preview = 'original';
const format = (n: number) => n.toLocaleString('en-US');
const selectedModel = () => Number(select('model').value);
const mode = () => select('mode').value as Mode;
let image: ImageBitmap | undefined, frame: Frame | undefined;
let mesh: Blob | undefined, archive: Blob | undefined;
let worker: Worker | undefined;
let paused = false, waiting = false, finishing = false;
let run = '', validation = '';
let autoBatch = 1;

if (!import.meta.env.DEV) select('record').options[0].remove();

function describeMetric(alpha: number) {
  el('peak-label').textContent = alpha ? 'Max weighted error' : 'Max local RMSE';
  const weighting = alpha ? ` × area^${(alpha / 2).toFixed(3)} (px²)` : '';
  el('metric').textContent = select('model').selectedOptions[0].textContent +
    ` · Local error = triangle RMSE${weighting}. Model errors use unrounded colors.`;
}

function parameters() {
  const width = number('width'), height = number('height'), cell = number('cell');
  const { cells, nodes: count } = initialGrid(width, height, cell);
  const target = number('target');
  const current = mode();
  const grid = current === 'grid';
  el('grid-row').hidden = !grid;
  el('relax-row').hidden = grid;
  el('model-hint').textContent = [
    '',
    'Fit one RGB sample at each pixel center. Triangles with no centers have zero local error.',
    'Fit the mean RGB of each pixel. Triangles share its squared error in proportion to coverage.',
    'Fit a uniform color across each input pixel. Variation inside the pixel adds error.',
  ][selectedModel()];
  el('batch-row').hidden = input('batch').disabled = grid;
  const refining = current === 'refine' || current === 'adaptive';
  autoBatch = current === 'fixed' ? Math.max(1, Math.floor(cells / 12))
    : refining ? maxNodes
    : Math.ceil(Math.max(count, current === 'target' ? target : 0) / 10);
  input('batch').placeholder = refining ? 'All' : `Auto · ${autoBatch}`;
  const bounded = refining || current === 'decimate';
  el('target-row').hidden = input('target').disabled = current !== 'target';
  el('threshold-row').hidden = input('threshold').disabled = !bounded;
  el('tolerance-row').hidden = input('tolerance').disabled = current !== 'adaptive';
  el('weight-row').hidden = !bounded;
  const alpha = bounded ? number('area-weight') : 0;
  el('alpha').textContent = alpha.toFixed(2);
  el('error-label').textContent = refining ? (alpha ? 'Max local error' : 'Max local RMSE') : 'Tolerance';
  if (!frame) describeMetric(alpha);
  el('wire-row').hidden = select('record').value === 'off';
  el('estimate').textContent = Number.isFinite(count)
    ? `${format(count)} nodes · ${format(2 * cells)} triangles` : '';
  el('hint').textContent = {
    grid: 'Keep the initial nodes. Test each diagonal against the resized image after refitting colors on both sides.',
    fixed: 'Replace low-impact nodes where they improve the fit. Keep the node count constant.',
    target: target === count ? 'The grid already has this many nodes.' :
      target > count ? `Add ${format(target - count)} nodes where they reduce error most.` :
        `Remove ${format(count - target)} nodes at the lowest cost.`,
    adaptive: 'Refine above the limit. Collapse only where the new triangles meet the lower tolerance.',
    refine: 'Split edges along pixel boundaries until every triangle meets the limit.',
    decimate: 'Remove nodes while all triangles stay within tolerance. Start at 1 px for an exact fit.',
  }[current];
  validation = !image ? 'Choose an image' :
    !(el('settings') as HTMLFormElement).checkValidity() ? 'Check the input values' :
    current === 'adaptive' && number('tolerance') > number('threshold') ? 'Collapse tolerance must not exceed the refinement limit' :
    width * height > 4194304 ? 'Resize to at most 4,194,304 pixels' :
    count > maxNodes ? 'Grid exceeds 320,000 nodes · increase cell size' : '';
  input('start').disabled = !!validation;
  if (!worker) status.textContent = validation || (frame ? 'Ready for another fit' : 'Ready to fit');
}

function drawMesh(ctx: CanvasRenderingContext2D, xy: Float32Array, scale: number) {
  ctx.save();
  ctx.scale(scale, scale);
  ctx.strokeStyle = 'rgba(125,255,215,.68)';
  ctx.lineWidth = 0.9 / scale;
  for (let i = 0; i < xy.length; i += 6) {
    if (i % 12000 === 0) ctx.beginPath();
    ctx.moveTo(xy[i], xy[i + 1]);
    ctx.lineTo(xy[i + 2], xy[i + 3]);
    ctx.lineTo(xy[i + 4], xy[i + 5]);
    ctx.closePath();
    if ((i + 6) % 12000 === 0 || i + 6 === xy.length) ctx.stroke();
  }
  ctx.restore();
}

function layout() {
  const stage = el('stage');
  const scale = Math.min((stage.clientWidth - 16) / view.width, (stage.clientHeight - 16) / view.height);
  el('picture').style.width = `${view.width * scale}px`;
  el('picture').style.height = `${view.height * scale}px`;
  lines.width = Math.round(view.width * scale);
  lines.height = Math.round(view.height * scale);
  if (frame && !surface.hidden) drawSurface?.(frame, view.width, view.height);
  if (frame && input('overlay').checked) drawMesh(lines.getContext('2d')!, frame.xy, scale);
}
new ResizeObserver(layout).observe(el('stage'));

function show(next: Preview = preview) {
  preview = next;
  for (const id of ['original', 'result', 'surface-tab'])
    el(id).setAttribute('aria-pressed', String(id === preview));
  surfaceTab.disabled = !drawSurface || !frame;
  surface.hidden = preview !== 'surface-tab' || surfaceTab.disabled;
  view.hidden = !surface.hidden;
  if (view.hidden) {
    el('resolution').textContent = 'Edge · display size';
  } else {
    view.getContext('2d')!.drawImage(preview === 'original' || !frame ? source : output, 0, 0);
    el('resolution').textContent = `${view.width} × ${view.height} px`;
  }
  layout();
}
el('original').onclick = () => show('original');
el('result').onclick = () => show('result');
surfaceTab.onclick = () => show('surface-tab');
input('overlay').onchange = layout;

function clearFit() {
  frame = mesh = archive = undefined;
  input('qua').disabled = input('png').disabled = el('zip').hidden = true;
  el('render-error').textContent = '';
  el('edits').textContent = el('path').textContent = el('counter').textContent = '';
  for (const id of ['nodes', 'faces', 'peak', 'rmse']) el(id).textContent = '—';
  progress.value = 0;
}

function resize() {
  parameters();
  if (!image || !input('width').validity.valid || !input('height').validity.valid ||
      number('width') * number('height') > 4194304) return;
  clearFit();
  source.width = view.width = output.width = number('width');
  source.height = view.height = output.height = number('height');
  const ctx = source.getContext('2d')!;
  ctx.fillStyle = '#000';
  ctx.fillRect(0, 0, source.width, source.height);
  ctx.imageSmoothingEnabled = true;
  ctx.imageSmoothingQuality = 'high';
  ctx.drawImage(image, 0, 0, source.width, source.height);
  el('resolution').textContent = `${source.width} × ${source.height} px`;
  show('original');
  parameters();
}

function originalSize(scale = 1) {
  if (!image) return;
  input('width').valueAsNumber = Math.max(1, Math.round(image.width * scale));
  input('height').valueAsNumber = Math.max(1, Math.round(image.height * scale));
  resize();
}
function syncSize(fromWidth: boolean) {
  if (!image) return;
  const from = fromWidth ? 'width' : 'height', to = fromWidth ? 'height' : 'width';
  if (input('lock').checked && input(from).validity.valid) {
    input(to).valueAsNumber = Math.max(1, Math.round(number(from) * image[to] / image[from]));
  }
  resize();
}
input('width').oninput = () => syncSize(true);
input('height').oninput = () => syncSize(false);
input('lock').onchange = () => syncSize(true);
el('reset').onclick = () => originalSize();
el('settings').oninput = parameters;

let loadId = 0;
async function load(file: File | undefined) {
  const id = ++loadId;
  input('start').disabled = true;
  try {
    const next = await createImageBitmap(file ?? await (await fetch('./images/eclipse.jpg')).blob());
    if (id !== loadId || worker) return next.close();
    image?.close();
    image = next;
    el('filename').textContent = file?.name ?? 'eclipse.jpg';
    el('reset').title = `${image.width} × ${image.height}`;
    originalSize(Math.min(1, 1024 / Math.max(image.width, image.height)));
  } catch {
    parameters();
    status.textContent = 'Could not decode image';
  }
}
el('open').onclick = () => input('file').click();
input('file').onchange = () => {
  const file = input('file').files?.[0];
  if (file) void load(file);
  input('file').value = '';
};
window.ondragover = event => event.preventDefault();
window.ondrop = event => {
  event.preventDefault();
  const file = event.dataTransfer?.files[0];
  if (file && !worker) void load(file);
};
void load(undefined);

function download(blob: Blob, name: string) {
  const link = document.createElement('a');
  link.href = URL.createObjectURL(blob);
  link.download = name;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 5000);
}
function png(canvas: HTMLCanvasElement) {
  return new Promise<Blob>((resolve, reject) => canvas.toBlob(b => b ? resolve(b) : reject(new Error('PNG encoding failed'))));
}
el('png').onclick = async () => download(await png(output), `${run}.png`);
el('qua').onclick = () => mesh && download(mesh, `${run}.qua`);
el('zip').onclick = () => archive && download(archive, `${run}.zip`);

class Sequence {
  readonly destination = select('record').value;
  readonly name = run;
  readonly parts: Blob[] = [];
  readonly zip = this.destination === 'zip' ? new Zip((error, chunk) => {
    if (error) throw error;
    this.parts.push(new Blob([chunk.slice()]));
  }) : undefined;

  async save(f: Frame) {
    if (this.destination === 'off') return;
    let canvas = output;
    if (input('wire').checked) {
      canvas = document.createElement('canvas');
      canvas.width = output.width;
      canvas.height = output.height;
      const ctx = canvas.getContext('2d')!;
      ctx.drawImage(output, 0, 0);
      drawMesh(ctx, f.xy, 1);
    }
    const blob = await png(canvas);
    const name = `frame_${String(f.step).padStart(5, '0')}.png`;
    if (this.zip) {
      const file = new ZipPassThrough(name);
      this.zip.add(file);
      file.push(new Uint8Array(await blob.arrayBuffer()), true);
    } else {
      const response = await fetch(`./api/save-frame?run=${this.name}&name=${name}`, { method: 'POST', body: blob });
      if (!response.ok || !(await response.json()).ok) throw new Error('PNG write failed');
    }
    if (this.name === run) el('path').textContent = this.zip
      ? `${f.step + 1} PNGs in ZIP` : `data/frames/${this.name}/${name}`;
  }
  close() {
    if (!this.zip) return;
    this.zip.end();
    archive = new Blob(this.parts, { type: 'application/zip' });
    el('zip').hidden = false;
  }
}

function controls() {
  const busy = !!worker;
  (el('controls') as HTMLFieldSetElement).disabled = busy;
  el('start').hidden = busy;
  el('pause').hidden = el('finish').hidden = !busy || finishing;
  el('cancel').hidden = !busy;
  el('pause').textContent = paused ? 'Resume' : 'Pause';
  el('next').hidden = !busy || !paused || finishing;
  input('next').disabled = !waiting;
}
function stop(message: string) {
  worker?.terminate();
  worker = undefined;
  controls();
  status.textContent = message;
}
function advance() {
  if (waiting) {
    waiting = false;
    worker?.postMessage(finishing ? 'finish' : 'next');
    status.textContent = finishing ? 'Finishing…' : 'Fitting…';
  }
  controls();
}
el('pause').onclick = () => {
  paused = !paused;
  if (!paused) advance();
  else status.textContent = 'Pausing after this frame…';
  controls();
};
el('next').onclick = advance;
el('finish').onclick = () => { finishing = true; advance(); };
el('cancel').onclick = () => stop('Cancelled');

el('settings').onsubmit = event => {
  event.preventDefault();
  parameters();
  if (worker || validation) return;
  clearFit();
  show(drawSurface ? 'surface-tab' : 'result');
  run = 'fit-' + Date.now();
  const sequence = new Sequence();
  const width = source.width, height = source.height;
  const rgba = source.getContext('2d')!.getImageData(0, 0, width, height).data;
  const job: Job = {
    rgba, width, height, baseUrl: new URL(import.meta.env.BASE_URL, location.href).href,
    mode: mode(), model: selectedModel(),
    cell: number('cell'), steps: number('steps'), batch: number('batch') || autoBatch,
    target: mode() === 'target' ? number('target') : 4,
    areaWeight: input('threshold').disabled ? 0 : number('area-weight'),
    tolerance: mode() === 'adaptive' ? number('tolerance') : 0,
    threshold: input('threshold').disabled ? 0 : number('threshold'),
    relax: mode() === 'grid' ? Number(select('grid-geometry').value) : Number(input('relax').checked),
  };
  describeMetric(job.areaWeight);
  paused = finishing = waiting = false;
  const active = worker = new Worker(new URL('./studio.worker.ts', import.meta.url), { type: 'module' });
  controls();
  status.textContent = 'Building grid…';
  progress.max = Math.max(1, job.steps);
  active.onerror = e => { if (worker === active) stop(e.message || 'Worker failed'); };
  active.onmessage = async ({ data }: MessageEvent<Result>) => {
    if (worker !== active) return;
    try {
      if ('error' in data) return stop(data.error);
      if ('mesh' in data) {
        sequence.close();
        mesh = new Blob([data.mesh], { type: 'application/octet-stream' });
        input('qua').disabled = false;
        return stop(data.reason);
      }
      frame = data.frame;
      output.getContext('2d')!.putImageData(new ImageData(frame.pixels, width, height), 0, 0);
      input('png').disabled = false;
      show();
      el('nodes').textContent = format(frame.nodes);
      el('faces').textContent = format(frame.triangles);
      el('peak').textContent = frame.peak.toFixed(3);
      el('rmse').textContent = frame.rmse.toFixed(2);
      el('render-error').textContent = `Render RMSE ${frame.rendered.toFixed(2)} · area-averaged 8-bit preview`;
      el('counter').textContent = `Iteration ${frame.step} / ${job.steps}`;
      const [added, removed, moved, flipped] = frame.edits.map(format);
      el('edits').textContent = frame.step
        ? `This step · ${added} added · ${removed} removed · ${moved} moved · ${flipped} flips` : '';
      progress.value = frame.step;
      await sequence.save(frame);
      if (worker !== active) return;
      waiting = true;
      if (finishing || !paused) advance();
      else {
        status.textContent = 'Paused';
        controls();
      }
    } catch (error) {
      if (worker === active) stop(String(error));
    }
  };
  active.postMessage(job, [rgba.buffer]);
};
