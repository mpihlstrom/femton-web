import { spawnSync } from 'node:child_process';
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

const sources = [
  'common/color.cpp',
  'common/common.cpp',
  'complex/canvas.cpp',
  'complex/complex.cpp',
  'complex/config.cpp',
  'complex/contour.cpp',
  'complex/edge.cpp',
  'complex/equations.cpp',
  'complex/image_mesh.cpp',
  'complex/moveconcur.cpp',
  'complex/moveconsec.cpp',
  'complex/movekinetic.cpp',
  'complex/node.cpp',
  'complex/trigon.cpp',
  'camera.cpp',
  'state.cpp',
  'util.cpp',
  'tool/tools.cpp',
  'globals.cpp',
  'wasm_api.cpp',
].map((rel) => path.join(wasmSrc, rel));

const outJs = path.join(outDir, 'femton.js');

const flags = [
  '-O3',
  '-std=c++17',
  `-I${wasmSrc}`,
  `-I${wasmInc}`,
  '-DWASM_BUILD',
  '-Wno-unused-variable',
  '-Wno-unused-but-set-variable',
  '-Wno-sign-compare',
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

function runWindowsCmd(exe, args, env = process.env) {
  const cmdLine = [winQuote(exe), ...args.map(winQuote)].join(' ');
  return spawnSync('cmd.exe', ['/d', '/s', '/c', cmdLine], {
    stdio: 'inherit',
    windowsVerbatimArguments: true,
    env,
  });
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
      const emppPath = process.platform === 'win32'
        ? path.join(dir, 'upstream', 'emscripten', 'em++.bat')
        : path.join(dir, 'upstream', 'emscripten', 'em++');
      if (fs.existsSync(envScript) || fs.existsSync(emppPath)) {
        return { dir, envScript, emppPath };
      }
    }
  }
  return null;
}

function shellQuote(arg) {
  return `'${arg.replace(/'/g, `'\\''`)}'`;
}

console.log('Compiling femton WASM core...');

if (commandWorks('em++')) {
  const res = process.platform === 'win32'
    ? runWindowsCmd('em++', [...sources, ...flags])
    : spawnSync('em++', [...sources, ...flags], { stdio: 'inherit' });
  if (res.status !== 0) {
    process.exit(res.status ?? 1);
  }
} else {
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
    const empp = fs.existsSync(emsdk.emppPath) ? emsdk.emppPath : 'em++';
    const env = { ...process.env };
    env.EMSDK = emsdk.dir;
    env.PATH = `${emsdk.dir};${envDir};${env.PATH || ''}`;
    const res = runWindowsCmd(empp, [...sources, ...flags], env);
    if (res.status !== 0) {
      process.exit(res.status ?? 1);
    }
  } else {
    // Source emsdk_env.sh cleanly in bash on Linux / WSL / macOS
    const emppCmd = ['em++', ...sources, ...flags].map(shellQuote).join(' ');
    const bashCmd = fs.existsSync(emsdk.envScript)
      ? `EMSDK_QUIET=1 source ${shellQuote(emsdk.envScript)} && ${emppCmd}`
      : `${shellQuote(emsdk.emppPath)} ${[...sources, ...flags].map(shellQuote).join(' ')}`;
    const res = spawnSync('bash', ['-c', bashCmd], { stdio: 'inherit' });
    if (res.status !== 0) {
      process.exit(res.status ?? 1);
    }
  }
}

console.log(`Built ${outJs} and femton.wasm successfully.`);
