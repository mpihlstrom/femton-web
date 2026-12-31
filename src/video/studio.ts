import { estimatedBytes, sampling, type Growth, type Options, type Source } from './settings';

const el = (id: string) => document.getElementById(id)!;
const input = (id: string) => el(id) as HTMLInputElement;
const num = (id: string) => input(id).valueAsNumber;
const set = (id: string, value: string) => {
  el(id).textContent = value;
};
const seek = input('seek');
const canvas = document.querySelector('canvas')!;
const ctx = canvas.getContext('2d')!;
const tabs = Array.from(document.querySelectorAll<HTMLButtonElement>('[data-view]'));
const progress = document.querySelector('progress')!;
const fieldset = document.querySelector('fieldset')!;
const api = '/api/mesh-video/';
interface Job {
  id: string;
  dir: string;
  active: boolean;
  phase: string;
  count: number;
  done: number;
  error: string;
}
interface Birth {
  x: number;
  y: number;
  destX: number;
  destY: number;
  jump: number;
  angle: number;
  early: boolean;
  temporal: boolean;
  tear: boolean;
  interior: boolean;
  opening: boolean;
  pruned: boolean;
  gain: number | null;
}
interface Result {
  dir: string;
  count: number;
  w: number;
  h: number;
  fps: number;
  start: number;
  births: Map<number, Birth[]>;
  nodes: number;
  counts?: number[];
  retention: number;
  motion: string[];
}
let source: Source | undefined;
let result: Result | undefined;
let active = false;
let view = 'preview';
let previewTime = 0;
let frame = 0;
let timer = 0;
let request = 0;

async function call<T>(path: string, body?: BodyInit): Promise<T> {
  const response = await fetch(
    api + path,
    body === undefined ? {} : { method: 'POST', headers: { 'X-Video-Studio': '1' }, body },
  );
  if (!response.headers.get('content-type')?.includes('application/json'))
    throw Error('Video Studio requires the local server. Run npm run dev and open localhost.');
  const data = await response.json();
  if (!response.ok) throw Error(data.error);
  return data;
}

function options(): Options {
  const motion = Number(input('refract').value) === 7;
  const motionOnly = motion && input('motion-only').value === '1';
  const clip = {
    start: num('start'),
    end: num('end'),
    fps: num('fps'),
    nodes: num('nodes'),
    size: num('size'),
    crop: input('crop').value as Options['crop'],
  };
  if (input('population').value === 'free') {
    const policy = input('growth').value as Growth['policy'];
    const contours = input('contours').value as Growth['contours'];
    const interior = input('interior').value as Growth['interior'];
    const rule = input('rule').value as Growth['rule'];
    return {
      ...clip,
      retention: 0, luma: 0, crossings: true, correction: 0, coherence: 0, motionOnly: false,
      unified: true, voteWeight: 0.15, veto: false, nodeSplit: input('mitosis').value === 'off' ? 0 : 2,
      points: true, changedOnly: false, motionFloor: 0.05, density: 4, refract: 7, expansion: 0,
      growth: {
        policy, contours, interior, rule,
        splitScore: input('mitosis').value === 'normal' ? 2.6 : 0,
        tears: policy === 'custom' ? num('max-tears') : 0,
        edges: policy === 'custom' ? num('max-edges') : 0,
        faces: policy === 'custom' ? num('max-faces') : 0,
        length: contours === 'off' ? 8 : num('edge-length'),
        colorJump: ['mixed', 'color'].includes(contours) && (input('color-jump').value || input('color-jump').validity.badInput)
          ? num('color-jump') : undefined,
        mergeJump: rule === 'paired' ? num('merge-jump') : undefined,
        mergeMean: rule === 'star' ? num('merge-mean') : undefined,
        mergeSpeed: ['paired', 'star'].includes(rule) ? num('merge-speed') : undefined,
        mergeAngle: rule === 'star' ? num('merge-angle') : undefined,
        jump: ['mixed', 'motion'].includes(contours) ? num('jump') : 0.75,
        rgb: ['both', 'rgb'].includes(interior) ? num('rgb') : 12,
        speed: ['both', 'flow'].includes(interior) ? num('speed') : 0.2,
        lossRGB: rule === 'observed' ? num('loss-rgb') : 12,
        lossMotion: rule === 'observed' ? num('loss-motion') : 0.2,
      },
    };
  }
  return {
    ...clip,
    retention: num('retention'),
    luma: num('luma'),
    crossings: input('crossings').checked,
    correction: Number(input('correction').value),
    coherence: motion ? num('coherence') : 0,
    motionOnly,
    unified: motion && input('unified').checked,
    voteWeight: motion && !motionOnly ? num('vote-weight') : 0.15,
    veto: motion && !motionOnly && input('veto').checked,
    nodeSplit: motion && input('unified').checked ? Number(input('node-split').value) : 0,
    points: motion && input('velocity-model').value === 'point',
    changedOnly: motion && input('changed-only').checked,
    motionFloor: motion ? num('motion-floor') : 0,
    density: motion && !num('expansion') ? Number(input('density').value) : 1,
    refract: Number(input('refract').value),
    expansion: Number(input('refract').value) ? num('expansion') : 0,
  };
}

function update() {
  const opts = options();
  const g = opts.growth;
  el('free-settings').hidden = !g;
  el('fixed-tracking').hidden = el('fixed-experiments').hidden = !!g;
  set('node-label', g ? 'Initial nodes' : 'Fixed node count');
  if (g) {
    el('caps').hidden = g.policy !== 'custom';
    el('length-row').hidden = g.contours === 'off';
    el('color-jump-row').hidden = !['mixed', 'color'].includes(g.contours);
    el('merge-jump-row').hidden = g.rule !== 'paired';
    el('merge-mean-row').hidden = el('merge-angle-row').hidden = g.rule !== 'star';
    el('merge-speed-row').hidden = !['paired', 'star'].includes(g.rule);
    el('jump-row').hidden = !['mixed', 'motion'].includes(g.contours);
    el('rgb-row').hidden = !['both', 'rgb'].includes(g.interior);
    el('speed-row').hidden = !['both', 'flow'].includes(g.interior);
    el('loss').hidden = g.rule !== 'observed';
    el('growth-note').classList.toggle('warning', g.policy === 'unlimited');
    set('growth-note', {
      auto: 'Motion sets a budget of 4–24 new nodes per frame. Up to half for node splits, a quarter for Refract and the rest for triangle splits.',
      custom: 'Independent limits per frame. Set a limit to zero to disable that operation.',
      unlimited: 'No split quotas. Try a short clip first. Runtime and disk usage can grow rapidly.',
    }[g.policy]);
  }
  el('coherence-settings').hidden = opts.refract !== 7;
  el('node-split-row').hidden = !opts.unified;
  el('vote-settings').hidden = opts.motionOnly;
  el('density-row').hidden = !!opts.expansion;
  set('coherence-value', opts.coherence + '%');
  el('expansion-settings').hidden = !opts.refract;
  input('expansion').max = String(Math.min(100, Math.floor(opts.nodes / 2)));
  set('luma-value', opts.luma + '%');
  set('retained', opts.retention + '%');
  const budget = Math.floor((opts.nodes * (100 - opts.retention)) / 100);
  set(
    'budget',
    opts.retention
      ? 'Move first. Refit up to ' +
          budget +
          ' existing nodes per frame. New nodes can change freely. Flips and merges may still alter colors.'
      : 'Original fit. All corners can change color before and after motion correction.',
  );
  input('run').disabled = true;
  if (!source) return;
  try {
    const { width, height, frames } = sampling(source, opts);
    const gb = estimatedBytes(width, height, frames, opts) / 1e9;
    set(
      'estimate',
      width +
        ' × ' +
        height +
        ' px · ≈ ' +
        frames +
        ' frames · allow ' +
        Math.max(0.01, gb).toFixed(2) +
        (g ? ' GB at initial density' : ' GB'),
    );
    input('run').disabled = active || fieldset.disabled;
  } catch (e) {
    set('estimate', (e as Error).message);
  }
}

function resize() {
  const stage = el('stage');
  const scale = Math.min((stage.clientWidth - 2) / canvas.width, (stage.clientHeight - 2) / canvas.height);
  el('picture').style.width = canvas.width * scale + 'px';
  el('picture').style.height = canvas.height * scale + 'px';
}
new ResizeObserver(resize).observe(el('stage'));

function draw() {
  window.clearTimeout(timer);
  const ticket = ++request;
  const preview = view === 'preview';
  const img = new Image();
  let url: string;
  let w: number, h: number;
  let points: Birth[] = [];
  el('stats').textContent = '';
  if (preview) {
    if (!source) return;
    const square = input('crop').value === 'square';
    w = square ? Math.min(source.width, source.height) : source.width;
    h = square ? w : source.height;
    const t = Math.min(previewTime, Math.max(0, source.duration - 0.001)).toFixed(6);
    url = api + 'preview?id=' + source.id + '&time=' + t;
    set('counter', previewTime.toFixed(3) + ' s');
    set('resolution', w + ' × ' + h + ' source');
    img.onerror = () => {
      if (ticket !== request) return;
      img.onerror = null;
      img.src = api + 'preview?id=' + source!.id + '&time=' + Math.max(0, Number(t) - 0.15);
    };
  } else {
    if (!result) return;
    const key = String(frame).padStart(4, '0');
    w = result.w;
    h = result.h;
    url = result.dir + '/' + view + '/' + key + '.png';
    (el('qua') as HTMLAnchorElement).href = result.dir + '/qua/' + key + '.qua';
    set('counter', key + ' · ' + (result.start + frame / result.fps).toFixed(3) + ' s');
    set('resolution', w + ' × ' + h + ' sample');
    points = result.births.get(frame) || [];
    const edges = points.filter((p) => !p.temporal);
    const average = (key: 'jump' | 'angle') => edges.reduce((s, p) => s + p[key], 0) / edges.length;
    const early = points.filter((p) => p.early);
    const measured = early.filter((p) => p.gain !== null);
    const helpful = measured.filter((p) => p.gain! > 0).length;
    set(
      'stats',
      result.counts
        ? result.counts[frame] + ' nodes · ' + (result.motion[frame] || '') +
          points.filter(p => !p.tear && !p.interior).length + ' Refract · ' +
          points.filter(p => p.tear).length + ' node splits · ' +
          points.filter(p => p.interior).length + ' triangle splits'
        : result.nodes +
        ' nodes · ' +
        result.retention +
        '% retention · ' +
        (result.motion[frame] || '') +
        points.length +
        ' splits' +
        (early.some((p) => p.temporal)
          ? ' · ' + early.filter((p) => p.tear).length + ' node splits · ' + early.filter((p) => !p.tear).length + ' temporal triangle splits'
          : early.length
          ? ' · ' +
            early.length +
            ' early · ' +
            helpful +
            '/' +
            measured.length +
            ' measured bends improved fit'
          : '') +
        (edges.length
          ? ' · mean RGB jump ' +
            average('jump').toFixed(1) +
            ' · normal angle ' +
            average('angle').toFixed(1) +
            '°'
          : ''),
    );
  }
  img.onload = () => {
    if (ticket !== request) return;
    const side = Math.min(img.width, img.height);
    const x = preview && w === h ? side : img.width;
    const y = preview && w === h ? side : img.height;
    canvas.width = x;
    canvas.height = y;
    ctx.drawImage(img, (img.width - x) / 2, (img.height - y) / 2, x, y, 0, 0, x, y);
    if (input('markers').checked)
      for (const { x: a, y: b, destX: c, destY: d, early, tear, opening, pruned } of points) {
        const radius = Math.max(2, Math.max(x, y) / 105);
        ctx.beginPath();
        ctx.arc((a * x) / w, (b * y) / h, radius, 0, Math.PI * 2);
        ctx.moveTo((a * x) / w, (b * y) / h);
        ctx.lineTo((c * x) / w, (d * y) / h);
        ctx.lineWidth = radius * 0.62;
        ctx.strokeStyle = '#14191b';
        ctx.stroke();
        ctx.lineWidth = radius * 0.32;
        ctx.strokeStyle = pruned ? '#ff8662' : tear ? '#ff7bce' : early ? '#5cf2ff' : opening ? '#ff7bce' : '#ffcc52';
        ctx.stroke();
      }
    resize();
  };
  timer = window.setTimeout(
    () => {
      img.src = url;
    },
    preview ? 100 : 0,
  );
}

function select(mode: string) {
  view = mode;
  const preview = view === 'preview';
  for (const tab of tabs) {
    tab.setAttribute('aria-pressed', String(tab.dataset.view === mode));
    tab.disabled = tab.dataset.view === 'preview' ? !source : !result;
  }
  el('overlay').hidden = preview;
  el('in').hidden = el('out').hidden = !preview || active;
  el('qua').hidden = preview;
  seek.disabled = preview ? !source : !result;
  seek.max = String(preview ? source?.duration || 0 : (result?.count || 1) - 1);
  seek.step = preview ? 'any' : '1';
  seek.value = String(preview ? previewTime : frame);
  draw();
}
for (const tab of tabs) tab.onclick = () => select(tab.dataset.view!);
seek.oninput = () => {
  if (view === 'preview') previewTime = num('seek');
  else frame = num('seek');
  draw();
};
function step(n: number) {
  seek.value = String(num('seek') + n * (view === 'preview' ? 1 / (num('fps') || 30) : 1));
  seek.dispatchEvent(new Event('input'));
}
el('back').onclick = () => step(-1);
el('forward').onclick = () => step(1);
input('markers').onchange = draw;
el('in').onclick = () => {
  input('start').value = seek.value;
  update();
};
el('out').onclick = () => {
  input('end').value = seek.value;
  update();
};
fieldset.oninput = update;
input('crop').onchange = () => select('preview');
input('start').onchange = () => {
  if (source && num('start') >= 0 && num('start') < source.duration) {
    previewTime = num('start');
    select('preview');
  }
};

async function openSource(file?: File) {
  fieldset.disabled = true;
  update();
  set('error', '');
  const previous = source;
  set('metadata', file ? 'Copying to local runner…' : 'Reading example…');
  try {
    source = await call<Source>(file ? 'upload' : 'example', file);
    if (previous && previous.id !== 'example') void call('release?id=' + previous.id, '').catch(() => {});
    set('filename', file?.name || 'yellelk.mp4');
    set('metadata', source.width + ' × ' + source.height + ' · ' + source.duration.toFixed(3) + ' s');
    previewTime = file ? 0 : Math.min(3, source.duration / 2);
    input('start').value = String(previewTime);
    input('end').value = String(source.duration);
    select('preview');
  } catch (e) {
    set('error', String(e));
    set('metadata', 'Could not open source. Choose another video.');
    if (!previous) set('filename', 'Choose video');
  } finally {
    fieldset.disabled = active;
    update();
  }
}
el('example').onclick = () => openSource();
el('open').onclick = () => input('file').click();
input('file').onchange = () => {
  const file = input('file').files?.[0];
  if (file) void openSource(file);
  input('file').value = '';
};

async function inspect(job: Job) {
  const dir = '/' + job.dir;
  const [params, csv, track] = await Promise.all(
    ['params.txt', 'births.csv', 'track.csv'].map(async (name) => (await fetch(dir + '/' + name)).text()),
  );
  const [w, h, nodes, , fps, start, , , retention = 0] = params.trim().split(/\s+/).map(Number);
  const free = params.trim().split(/\s+/)[25] === 'free';
  el('counts-log').hidden = el('merge-log').hidden = !free;
  let counts: number[] | undefined;
  const removals = new Map<number, string>();
  if (free) {
    const [pop, log] = await Promise.all(['counts.txt', 'decimation.csv'].map(async name =>
      (await fetch(dir + '/' + name)).text()));
    counts = pop.trim().split(/\s+/).map(Number);
    for (const line of log.trim().split('\n').slice(1)) {
      const [index, short, , , , removed] = line.split(',').map(Number);
      removals.set(index, removed + ' decimated · ' + short + ' short merges · ');
    }
  }
  const mode = Number(params.trim().split(/\s+/)[13] ?? 0);
  el('sliced-log').hidden = mode < 3;
  el('velocity-log').hidden = Number(params.trim().split(/\s+/)[9]) !== 7;
  el('motion-tab').hidden = el('velocity-log').hidden;
  el('vector-log').hidden = mode < 2;
  const births = new Map<number, Birth[]>();
  for (const line of csv.trim().split('\n').slice(1)) {
    const fields = line.split(',');
    const [index, x, y, destX, destY, jump, angle] = fields.slice(0, 7).map(Number);
    if (!births.has(index)) births.set(index, []);
    births.get(index)!.push({
      x,
      y,
      interior: fields[9] === 'interior',
      destX: fields[9] === 'interior' ? x : destX,
      destY: fields[9] === 'interior' ? y : destY,
      jump,
      angle,
      early: ['flow', 'temporal', 'tear'].includes(fields[9]),
      temporal: ['temporal', 'tear'].includes(fields[9]),
      tear: fields[9] === 'tear',
      opening: fields[9] === 'opening',
      pruned: fields[15] === '0',
      gain: fields[14] ? Number(fields[14]) : null,
    });
  }
  const [header, ...rows] = track.trim().split('\n');
  const columns = header.split(',');
  const motion = rows.map((row, index) => {
    const values = row.split(',');
    const read = (key: string) => Number(values[columns.indexOf(key)]);
    const moved = read('moved_nodes'),
      extra = read('extra_nodes');
    const growth = extra
      ? nodes +
        extra +
        ' → ' +
        nodes +
        ' · ' +
        read('kept_after_prune') +
        '/' +
        extra +
        ' early nodes kept · '
      : '';
    const metrics =
      read('rgb_rmse') >= 0
        ? 'RGB RMSE ' + read('rgb_rmse').toFixed(2) + ' · Luma RMSE ' + read('luma_rmse').toFixed(2) + ' · '
        : '';
    if (free) return metrics + (removals.get(index) || "");
    const transport =
      mode >= 3 && index > 0
        ? read('transport_moves')
          ? 'Global step accepted · '
          : 'Global step rejected · '
        : read('transport_moves')
          ? read('transport_moves') + ' transport moves · '
          : '';
    const flips = read('transport_flips') + read('correction_flips');
    return (
      metrics +
      (read('track_fraction') > 0
        ? 'Change RMSE ' + read('change_rmse').toFixed(2) + ' on ' +
          (100 * read('track_fraction')).toFixed(0) + '% · '
        : '') +
      (read('motion_enabled') > 0 || read('motion_vetoed') > 0
        ? 'Motion enabled ' + read('motion_enabled') + ' flips, blocked ' + read('motion_vetoed') + ' · '
        : '') +
      transport +
      (flips ? flips + ' correction flips · ' : '') +
      growth +
      (moved ? read('unchanged_moved') + '/' + moved + ' moved nodes kept colors · ' : '')
    );
  });
  result = { dir, count: job.count, w, h, fps, start, nodes, counts, births, retention, motion };
  frame = births.keys().next().value ?? 0;
  for (const a of document.querySelectorAll<HTMLAnchorElement>('#links a:not(#qua)')) {
    a.href = dir + '/' + a.href.split('/').pop();
  }
  el('links').hidden = false;
  select('mesh');
}

function lock(value: boolean) {
  active = fieldset.disabled = value;
  progress.hidden = el('cancel').hidden = !value;
  el('in').hidden = el('out').hidden = value || view !== 'preview';
  update();
}

async function poll(restore = false) {
  try {
    const job = await call<Job | null>('status');
    lock(!!job?.active);
    if (!job) return set('status', 'Ready · Runs locally and saves to data/video-studio/');
    const measurable = ['Tracking', 'Rendering'].includes(job.phase) && job.count;
    progress.removeAttribute('value');
    if (measurable) {
      progress.max = job.count;
      progress.value = job.done;
    }
    set('status', job.phase + (measurable ? ' ' + job.done + ' / ' + job.count : '') + ' · ' + job.dir);
    el('cancel').onclick = () => call('cancel?id=' + job.id, '').catch((e) => set('error', String(e)));
    if (job.active) window.setTimeout(() => poll(), 700);
    else if (job.error) set('error', job.error);
    else if (job.phase === 'Complete') {
      await inspect(job);
      if (restore && source) select('preview');
    }
  } catch (e) {
    lock(false);
    set('error', String(e));
  }
}
document.querySelector('form')!.onsubmit = async (event) => {
  event.preventDefault();
  if (!source || input('run').disabled) return;
  lock(true);
  set('error', '');
  result = undefined;
  el('links').hidden = true;
  select('preview');
  set('status', 'Starting…');
  try {
    await call('start?id=' + source.id, JSON.stringify(options()));
    await poll();
  } catch (e) {
    lock(false);
    set('error', String(e));
  }
};
void openSource().then(() => poll(true));
