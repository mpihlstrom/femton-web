import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const root = path.resolve(__dirname, '..');
const wasmSrc = path.join(root, 'wasm', 'src');
const wasmInc = path.join(root, 'wasm', 'include');
const outDir = path.join(root, 'public');
fs.mkdirSync(outDir, { recursive: true });

const cliArgs = new Set(process.argv.slice(2));
const fastMode = cliArgs.has('--fast');
const watchMode = cliArgs.has('--watch');
const cleanMode = cliArgs.has('--clean');

const optFlag = fastMode ? '-O1' : '-O3';
const profileName = `${fastMode ? 'o1' : 'o3'}-${process.platform}`;
const objRoot = path.join(root, '.wasm-build', profileName);

const relSources = [
  'common/color.cpp',
  'common/common.cpp',
  'complex/canvas.cpp',
  'complex/complex.cpp',
  'complex/config.cpp',
  'complex/contour.cpp',
  'complex/edge.cpp',
  'complex/equations.cpp',
  'complex/image_mesh.cpp',
  'complex/image_fit.cpp',
  'complex/moveconcur.cpp',
  'complex/moveconsec.cpp',
  'complex/node.cpp',
  'complex/trigon.cpp',
  'camera.cpp',
  'state.cpp',
  'util.cpp',
  'tool/tools.cpp',
  'globals.cpp',
  'wasm_api.cpp',
];

const outJs = path.join(outDir, 'femton.js');
const outWasm = path.join(outDir, 'femton.wasm');

const compileFlags = [
  optFlag,
  ...(!fastMode ? ['-flto'] : []),
  '-std=c++17',
  `-I${wasmSrc}`,
  `-I${wasmInc}`,
  '-DWASM_BUILD',
  '-Wno-unused-variable',
  '-Wno-unused-but-set-variable',
  '-Wno-sign-compare',
];

const linkFlags = [
  optFlag,
  ...(!fastMode ? ['-flto'] : []),
  '-sMODULARIZE=1',
  '-sEXPORT_ES6=1',
  '-sEXPORT_NAME=createFemtonModule',
  '-sALLOW_MEMORY_GROWTH=1',
  '-sINITIAL_MEMORY=134217728',
  "-sEXPORTED_FUNCTIONS=['_malloc','_free']",
  "-sEXPORTED_RUNTIME_METHODS=['HEAPU8','HEAPF32','HEAP32','HEAPU32']",
  '-o',
  outJs,
];

function winQuote(arg) {
  return /[\s"&|<>^()]/.test(arg) ? `"${arg.replace(/"/g, '\\"')}"` : arg;
}

function shellQuote(arg) {
  return `'${arg.replace(/'/g, `'\\''`)}'`;
}

function commandWorks(cmd, args = ['--version']) {
  const res = process.platform === 'win32'
    ? spawnSync('cmd.exe', ['/d', '/s', '/c', `${cmd} ${args.join(' ')}`], { stdio: 'ignore' })
    : spawnSync(cmd, args, { stdio: 'ignore' });
  return res.status === 0;
}

function findEmsdkDir() {
  const candidates = [];
  if (process.env.EMSDK) candidates.push(process.env.EMSDK);
  if (process.platform === 'win32') {
    candidates.push('C:\\emsdk', path.join(os.homedir(), 'emsdk'));
  } else {
    candidates.push(path.join(os.homedir(), 'emsdk'), '/opt/emsdk', '/usr/local/emsdk');
  }
  for (const dir of candidates) {
    if (dir && fs.existsSync(dir)) {
      const envScript = process.platform === 'win32'
        ? path.join(dir, 'emsdk_env.bat')
        : path.join(dir, 'emsdk_env.sh');
      const emppCandidates = process.platform === 'win32'
        ? [
            path.join(dir, 'upstream', 'emscripten', 'em++.exe'),
            path.join(dir, 'upstream', 'emscripten', 'em++.bat'),
          ]
        : [path.join(dir, 'upstream', 'emscripten', 'em++')];
      const emppPath = emppCandidates.find((p) => fs.existsSync(p)) || emppCandidates[0];
      if (fs.existsSync(envScript) || fs.existsSync(emppPath)) {
        return { dir, envScript, emppPath };
      }
    }
  }
  return null;
}

function prependPath(env, dirs) {
  const sep = process.platform === 'win32' ? ';' : ':';
  const pathKey = Object.keys(env).find((k) => k.toLowerCase() === 'path') || 'PATH';
  const existing = env[pathKey] || '';
  env[pathKey] = [...dirs.filter((d) => d && fs.existsSync(d)), existing].filter(Boolean).join(sep);
}

function resolveToolchain() {
  if (commandWorks('em++')) {
    return { exe: 'em++', useCmd: process.platform === 'win32', env: { ...process.env } };
  }
  const emsdk = findEmsdkDir();
  if (!emsdk) {
    console.error('Error: em++ not found in PATH and no emsdk installation detected.');
    console.error('Install Emscripten:');
    if (process.platform === 'win32') {
      console.error('  https://emscripten.org/docs/getting_started/downloads.html (e.g. C:\\emsdk)');
    } else {
      console.error('  git clone https://github.com/emscripten-core/emsdk.git ~/emsdk');
      console.error('  cd ~/emsdk && ./emsdk install latest && ./emsdk activate latest');
      console.error('  (or: sudo apt install emscripten)');
    }
    process.exit(1);
  }

  if (process.platform === 'win32') {
    const envDir = path.join(emsdk.dir, 'upstream', 'emscripten');
    const binDir = path.join(emsdk.dir, 'upstream', 'bin');
    const exe = fs.existsSync(emsdk.emppPath) ? emsdk.emppPath : 'em++';
    const env = { ...process.env };
    env.EMSDK = emsdk.dir;
    prependPath(env, [emsdk.dir, envDir, binDir]);
    const useCmd = !exe.toLowerCase().endsWith('.exe');
    return { exe, useCmd, env };
  }

  // On Linux / WSL / macOS, extract env from emsdk_env.sh once
  if (fs.existsSync(emsdk.envScript)) {
    const res = spawnSync('bash', ['-c', `EMSDK_QUIET=1 source ${shellQuote(emsdk.envScript)} && env -0`], {
      encoding: 'utf8',
    });
    if (res.status === 0 && res.stdout) {
      const env = { ...process.env };
      for (const entry of res.stdout.split('\0')) {
        const idx = entry.indexOf('=');
        if (idx > 0) {
          env[entry.slice(0, idx)] = entry.slice(idx + 1);
        }
      }
      return { exe: 'em++', useCmd: false, env };
    }
  }

  return { exe: emsdk.emppPath, useCmd: false, env: { ...process.env } };
}

function runEmppAsync(toolchain, args) {
  return new Promise((resolve) => {
    let child;
    if (toolchain.useCmd) {
      const cmdLine = [winQuote(toolchain.exe), ...args.map(winQuote)].join(' ');
      child = spawn('cmd.exe', ['/d', '/s', '/c', cmdLine], {
        stdio: 'inherit',
        windowsVerbatimArguments: true,
        env: toolchain.env,
      });
    } else {
      child = spawn(toolchain.exe, args, {
        stdio: 'inherit',
        env: toolchain.env,
      });
    }
    child.on('close', (code, signal) => {
      if (code !== 0) {
        console.error(`[em++] exited with code=${code} signal=${signal ?? 'none'} (exe=${toolchain.exe})`);
      }
      resolve(code ?? 1);
    });
    child.on('error', (err) => {
      console.error(`[em++] failed to spawn ${toolchain.exe}:`, err);
      resolve(1);
    });
  });
}

function parseDepFile(depPath) {
  if (!fs.existsSync(depPath)) return null;
  const raw = fs.readFileSync(depPath, 'utf8');
  // Join line continuations ("\\\r?\n")
  const joined = raw.replace(/\\\r?\n/g, ' ');
  // Match ": " (not Windows drive letter "C:\")
  const sepMatch = /:\s+/.exec(joined);
  if (!sepMatch) return null;
  const rhs = joined.slice(sepMatch.index + sepMatch[0].length).trim();
  const deps = [];
  let cur = '';
  for (let i = 0; i < rhs.length; i++) {
    const ch = rhs[i];
    if (ch === '\\' && i + 1 < rhs.length && rhs[i + 1] === ' ') {
      cur += ' ';
      i++;
    } else if (/\s/.test(ch)) {
      if (cur) {
        deps.push(cur);
        cur = '';
      }
    } else {
      cur += ch;
    }
  }
  if (cur) deps.push(cur);
  return deps;
}

function getMtimeMs(filePath) {
  try {
    return fs.statSync(filePath).mtimeMs;
  } catch {
    return -1;
  }
}

function needsRecompile(srcPath, objPath, depPath) {
  const objMtime = getMtimeMs(objPath);
  if (objMtime < 0) return true;
  if (getMtimeMs(srcPath) > objMtime) return true;

  const deps = parseDepFile(depPath);
  if (!deps) return true;
  for (const dep of deps) {
    const depMtime = getMtimeMs(dep);
    if (depMtime < 0 || depMtime > objMtime) return true;
  }
  return false;
}

async function runPool(items, concurrency, worker) {
  let nextIdx = 0;
  let failed = false;
  const runners = Array.from({ length: Math.min(concurrency, items.length) }, async () => {
    while (!failed) {
      const idx = nextIdx++;
      if (idx >= items.length) break;
      const ok = await worker(items[idx]);
      if (!ok) failed = true;
    }
  });
  await Promise.all(runners);
  return !failed;
}

const toolchain = resolveToolchain();

async function buildOnce({ forceClean = false } = {}) {
  const t0 = Date.now();
  if (forceClean && fs.existsSync(objRoot)) {
    fs.rmSync(objRoot, { recursive: true, force: true });
  }
  fs.mkdirSync(objRoot, { recursive: true });

  const units = relSources.map((rel) => {
    const srcPath = path.join(wasmSrc, rel);
    const objPath = path.join(objRoot, rel.replace(/\.cpp$/, '.o'));
    const depPath = objPath + '.d';
    return { rel, srcPath, objPath, depPath };
  });

  const dirty = units.filter((u) => needsRecompile(u.srcPath, u.objPath, u.depPath));

  if (dirty.length > 0) {
    const label = dirty.length <= 4
      ? dirty.map((u) => u.rel).join(', ')
      : `${dirty.length} / ${units.length} files`;
    console.log(`Compiling (${optFlag}): ${label}...`);

    const jobs = Math.max(1, Math.min(os.cpus().length, 8));
    const ok = await runPool(dirty, jobs, async (u) => {
      fs.mkdirSync(path.dirname(u.objPath), { recursive: true });
      const args = [
        '-c',
        u.srcPath,
        '-MMD',
        '-MF',
        u.depPath,
        ...compileFlags,
        '-o',
        u.objPath,
      ];
      const code = await runEmppAsync(toolchain, args);
      return code === 0;
    });
    if (!ok) {
      console.error('WASM compilation failed.');
      return false;
    }
  }

  // Check if linking is needed
  const outJsMtime = getMtimeMs(outJs);
  const outWasmMtime = getMtimeMs(outWasm);
  const outMtime = Math.min(outJsMtime, outWasmMtime);
  const maxObjMtime = Math.max(...units.map((u) => getMtimeMs(u.objPath)));
  const needsLink = dirty.length > 0 || outMtime < 0 || maxObjMtime > outMtime;

  if (!needsLink) {
    console.log(`WASM (${optFlag}) up to date (${Date.now() - t0} ms).`);
    return true;
  }

  console.log(`Linking (${optFlag}) -> public/femton.wasm...`);
  const linkArgs = [...units.map((u) => u.objPath), ...linkFlags];
  const linkCode = await runEmppAsync(toolchain, linkArgs);
  if (linkCode !== 0) {
    console.error('WASM linking failed.');
    return false;
  }

  const elapsed = ((Date.now() - t0) / 1000).toFixed(2);
  console.log(`Built public/femton.js + femton.wasm (${optFlag}) in ${elapsed}s.`);
  return true;
}

const initialOk = await buildOnce({ forceClean: cleanMode });
if (!watchMode) {
  process.exit(initialOk ? 0 : 1);
}

console.log(`Watching wasm/src and wasm/include for changes (${optFlag})... Press Ctrl+C to stop.`);

let timer = null;
let building = false;
let rerunQueued = false;

const triggerRebuild = async () => {
  if (building) {
    rerunQueued = true;
    return;
  }
  building = true;
  try {
    await buildOnce();
  } finally {
    building = false;
    if (rerunQueued) {
      rerunQueued = false;
      void triggerRebuild();
    }
  }
};

const onFsChange = (_eventType, filename) => {
  if (!filename) return;
  if (!/\.(cpp|cc|c|h|hpp)$/i.test(String(filename))) return;
  if (timer) clearTimeout(timer);
  timer = setTimeout(() => {
    timer = null;
    void triggerRebuild();
  }, 150);
};

for (const dir of [wasmSrc, wasmInc]) {
  if (fs.existsSync(dir)) {
    fs.watch(dir, { recursive: true }, onFsChange);
  }
}
