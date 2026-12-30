import { videoStudio } from './scripts/video-server';
import { defineConfig } from 'vite';
import path from 'node:path';
import fs from 'node:fs';
import { spawn, type ChildProcess } from 'node:child_process';
import { once } from 'node:events';

interface VideoSession {
  id: string;
  proc: ChildProcess;
  width: number;
  height: number;
  expectedBytes: number;
  frameBuf: Buffer;
  frames: number;
  outPath: string;
  relPath: string;
  stderr: string;
  closed: boolean;
  exitCode: number | null;
  spawnError: string | null;
  closePromise: Promise<number | null>;
}

export default defineConfig({
  base: './',
  build: { rollupOptions: { input: ['index.html', 'fit.html', 'video.html'] } },
  plugins: [
    videoStudio(),
    {
      name: 'reload-on-wasm-rebuild',
      configureServer(server) {
        const wasmPath = path.resolve(__dirname, 'public/femton.wasm');
        server.watcher.add(path.resolve(__dirname, 'public'));
        const onWasmChange = (file: string) => {
          if (path.resolve(file) === wasmPath) {
            server.ws.send({ type: 'full-reload' });
          }
        };
        server.watcher.on('change', onWasmChange);
        server.watcher.on('add', onWasmChange);

        // Dev-server endpoint to save Run frames directly to data/frames/<run>/<name> without browser download prompts
        server.middlewares.use('/api/save-frame', (req, res, next) => {
          if (req.method !== 'POST') {
            next();
            return;
          }
          try {
            const url = new URL(req.url || '/', 'http://localhost');
            const safeRun = (url.searchParams.get('run') || 'run').replace(/[^a-zA-Z0-9._-]/g, '_');
            const safeName = (url.searchParams.get('name') || 'frame.png').replace(/[^a-zA-Z0-9._-]/g, '_');
            if (!safeRun || !safeName || safeRun.includes('..') || safeName.includes('..')) {
              res.statusCode = 400;
              res.end(JSON.stringify({ ok: false, error: 'Invalid path parameters' }));
              return;
            }
            const chunks: Buffer[] = [];
            req.on('data', (chunk: Buffer) => chunks.push(chunk));
            req.on('end', () => {
              try {
                const outDir = path.resolve(__dirname, 'data', 'frames', safeRun);
                fs.mkdirSync(outDir, { recursive: true });
                const outPath = path.join(outDir, safeName);
                fs.writeFileSync(outPath, Buffer.concat(chunks));
                res.statusCode = 200;
                res.setHeader('Content-Type', 'application/json');
                res.end(JSON.stringify({ ok: true, path: `data/frames/${safeRun}/${safeName}` }));
              } catch (err) {
                res.statusCode = 500;
                res.setHeader('Content-Type', 'application/json');
                res.end(JSON.stringify({ ok: false, error: String(err) }));
              }
            });
          } catch (err) {
            res.statusCode = 500;
            res.end(JSON.stringify({ ok: false, error: String(err) }));
          }
        });

        // Dev-server endpoint to stream raw RGBA frames directly into a persistent ffmpeg MP4 encoder
        // (zero PNG files on disk, zero browser PNG encoding overhead).
        let activeVideo: VideoSession | null = null;

        const finishVideoSession = async (session: VideoSession) => {
          if (activeVideo === session) activeVideo = null;
          if (!session.closed && session.proc.stdin && !session.proc.stdin.destroyed) {
            try {
              session.proc.stdin.end();
            } catch {
              // ignore
            }
          }
          const code = await session.closePromise;
          if (session.spawnError) {
            return { ok: false, error: session.spawnError, stderr: session.stderr };
          }
          if (code !== 0) {
            return { ok: false, error: `ffmpeg exited with code ${code}`, stderr: session.stderr };
          }
          let bytes = 0;
          try {
            bytes = fs.statSync(session.outPath).size;
          } catch {
            // ignore
          }
          return { ok: true, path: session.relPath, frames: session.frames, bytes };
        };

        server.httpServer?.on('close', () => {
          if (activeVideo) {
            void finishVideoSession(activeVideo);
          }
        });

        server.middlewares.use('/api/video/start', (req, res, next) => {
          if (req.method !== 'POST') {
            next();
            return;
          }
          const chunks: Buffer[] = [];
          req.on('data', (chunk: Buffer) => chunks.push(chunk));
          req.on('end', async () => {
            try {
              const body = JSON.parse(Buffer.concat(chunks).toString('utf8') || '{}');
              const safeRun = String(body.run || 'run').replace(/[^a-zA-Z0-9._-]/g, '_');
              const width = Math.floor(Number(body.width));
              const height = Math.floor(Number(body.height));
              const fps = Math.max(1, Math.min(240, Math.round(Number(body.fps) || 60)));
              const crf = Math.max(0, Math.min(51, Math.round(Number.isFinite(Number(body.crf)) ? Number(body.crf) : 14)));
              const allowedPresets = ['ultrafast', 'superfast', 'veryfast', 'faster', 'fast', 'medium', 'slow'];
              const preset = allowedPresets.includes(String(body.preset)) ? String(body.preset) : 'veryfast';

              if (!safeRun || safeRun.includes('..') || !Number.isInteger(width) || !Number.isInteger(height) ||
                  width < 2 || height < 2 || width > 8192 || height > 8192) {
                res.statusCode = 400;
                res.setHeader('Content-Type', 'application/json');
                res.end(JSON.stringify({ ok: false, error: 'Invalid video dimensions or run name' }));
                return;
              }
              if ((width & 1) !== 0 || (height & 1) !== 0) {
                res.statusCode = 400;
                res.setHeader('Content-Type', 'application/json');
                res.end(JSON.stringify({ ok: false, error: `MP4 (yuv420p) requires even Width and Height (got ${width}×${height})` }));
                return;
              }

              if (activeVideo) {
                await finishVideoSession(activeVideo);
              }

              const outDir = path.resolve(__dirname, 'data', 'videos');
              fs.mkdirSync(outDir, { recursive: true });
              const fileName = `${safeRun}.mp4`;
              const outPath = path.join(outDir, fileName);
              const relPath = `data/videos/${fileName}`;

              const isLossless = crf === 0;
              const outPixFmt = isLossless ? 'yuv444p' : 'yuv420p';
              const ffArgs = [
                '-y',
                '-hide_banner',
                '-loglevel', 'error',
                '-f', 'rawvideo',
                '-pix_fmt', 'rgba',
                '-s', `${width}x${height}`,
                '-r', String(fps),
                '-i', 'pipe:0',
                '-vf', `vflip,scale=out_color_matrix=bt709:out_range=tv,format=${outPixFmt}`,
                '-c:v', 'libx264',
                '-preset', preset,
                '-crf', String(crf),
                ...(isLossless ? [] : ['-profile:v', 'high']),
                '-x264-params', 'colorprim=bt709:transfer=bt709:colormatrix=bt709',
                '-colorspace', 'bt709',
                '-color_primaries', 'bt709',
                '-color_trc', 'bt709',
                '-color_range', 'tv',
                '-movflags', '+faststart',
                outPath,
              ];

              const proc = spawn('ffmpeg', ffArgs, { stdio: ['pipe', 'ignore', 'pipe'] });
              const id = `${Date.now().toString(36)}-${Math.random().toString(36).slice(2, 8)}`;

              let resolveClose!: (code: number | null) => void;
              const closePromise = new Promise<number | null>((resolve) => { resolveClose = resolve; });

              const expectedBytes = width * height * 4;
              const session: VideoSession = {
                id,
                proc,
                width,
                height,
                expectedBytes,
                frameBuf: Buffer.allocUnsafe(expectedBytes),
                frames: 0,
                outPath,
                relPath,
                stderr: '',
                closed: false,
                exitCode: null,
                spawnError: null,
                closePromise,
              };

              proc.stderr?.on('data', (d: Buffer) => {
                session.stderr = (session.stderr + d.toString('utf8')).slice(-4096);
              });
              proc.stdin?.on('error', () => {
                // Handled via close/error events
              });
              proc.on('error', (err: Error) => {
                session.spawnError = `Failed to start ffmpeg: ${err.message}`;
                session.closed = true;
                resolveClose(-1);
              });
              proc.on('close', (code: number | null) => {
                session.closed = true;
                session.exitCode = code;
                resolveClose(code);
              });

              // Brief tick to catch immediate ENOENT spawn errors before returning ok
              await new Promise((r) => setTimeout(r, 15));
              if (session.spawnError || (session.closed && session.exitCode !== 0)) {
                res.statusCode = 500;
                res.setHeader('Content-Type', 'application/json');
                res.end(JSON.stringify({ ok: false, error: session.spawnError || session.stderr || 'ffmpeg failed to start' }));
                return;
              }

              activeVideo = session;
              res.statusCode = 200;
              res.setHeader('Content-Type', 'application/json');
              res.end(JSON.stringify({ ok: true, id, path: relPath, width, height, fps, crf }));
            } catch (err) {
              res.statusCode = 500;
              res.setHeader('Content-Type', 'application/json');
              res.end(JSON.stringify({ ok: false, error: String(err) }));
            }
          });
        });

        server.middlewares.use('/api/video/frame', (req, res, next) => {
          if (req.method !== 'POST') {
            next();
            return;
          }
          const url = new URL(req.url || '/', 'http://localhost');
          const id = url.searchParams.get('id') || '';
          const session = activeVideo;
          if (!session || session.id !== id || session.closed || !session.proc.stdin || session.proc.stdin.destroyed) {
            res.statusCode = 409;
            res.setHeader('Content-Type', 'application/json');
            res.end(JSON.stringify({ ok: false, error: session?.stderr || 'No active video session' }));
            return;
          }
          let offset = 0;
          let overflow = false;
          req.on('data', (chunk: Buffer) => {
            if (offset + chunk.length > session.expectedBytes) {
              overflow = true;
              return;
            }
            chunk.copy(session.frameBuf, offset);
            offset += chunk.length;
          });
          req.on('end', async () => {
            try {
              if (overflow || offset !== session.expectedBytes) {
                res.statusCode = 400;
                res.setHeader('Content-Type', 'application/json');
                res.end(JSON.stringify({ ok: false, error: `Expected ${session.expectedBytes} bytes, got ${overflow ? '>' + session.expectedBytes : offset}` }));
                return;
              }
              if (session.closed || !session.proc.stdin || session.proc.stdin.destroyed) {
                res.statusCode = 409;
                res.setHeader('Content-Type', 'application/json');
                res.end(JSON.stringify({ ok: false, error: session.stderr || 'Video encoder closed unexpectedly' }));
                return;
              }
              const ok = session.proc.stdin.write(session.frameBuf);
              if (!ok) {
                await Promise.race([once(session.proc.stdin, 'drain'), session.closePromise]);
              }
              if (session.closed && session.exitCode !== 0) {
                res.statusCode = 500;
                res.setHeader('Content-Type', 'application/json');
                res.end(JSON.stringify({ ok: false, error: session.stderr || `ffmpeg exited with code ${session.exitCode}` }));
                return;
              }
              session.frames += 1;
              res.statusCode = 200;
              res.setHeader('Content-Type', 'application/json');
              res.end(JSON.stringify({ ok: true, frames: session.frames }));
            } catch (err) {
              res.statusCode = 500;
              res.setHeader('Content-Type', 'application/json');
              res.end(JSON.stringify({ ok: false, error: String(err) }));
            }
          });
        });

        server.middlewares.use('/api/video/finish', (req, res, next) => {
          if (req.method !== 'POST') {
            next();
            return;
          }
          const url = new URL(req.url || '/', 'http://localhost');
          const id = url.searchParams.get('id') || '';
          const session = activeVideo;
          if (!session || (id && session.id !== id)) {
            res.statusCode = 200;
            res.setHeader('Content-Type', 'application/json');
            res.end(JSON.stringify({ ok: true, alreadyClosed: true }));
            return;
          }
          void finishVideoSession(session).then((result) => {
            res.statusCode = result.ok ? 200 : 500;
            res.setHeader('Content-Type', 'application/json');
            res.end(JSON.stringify(result));
          });
        });

        // Dev-server endpoint to save panel settings directly to public/config.json
        server.middlewares.use('/api/save-config', (req, res, next) => {
          if (req.method !== 'POST') {
            next();
            return;
          }
          const chunks: Buffer[] = [];
          req.on('data', (chunk: Buffer) => chunks.push(chunk));
          req.on('end', () => {
            try {
              const rawText = Buffer.concat(chunks).toString('utf8');
              const parsed = JSON.parse(rawText);
              const pretty = JSON.stringify(parsed, null, 2) + '\n';
              const outPath = path.resolve(__dirname, 'public', 'config.json');
              fs.writeFileSync(outPath, pretty, 'utf8');
              res.statusCode = 200;
              res.setHeader('Content-Type', 'application/json');
              res.end(JSON.stringify({ ok: true, path: 'public/config.json' }));
            } catch (err) {
              res.statusCode = 400;
              res.setHeader('Content-Type', 'application/json');
              res.end(JSON.stringify({ ok: false, error: String(err) }));
            }
          });
        });
      },
    },
  ],
  server: {
    port: 5173,
    open: false,
    watch: {
      usePolling: true,
      interval: 250,
      ignored: [
        path.resolve(__dirname, 'data'),
        path.resolve(__dirname, '.wasm-build'),
        path.resolve(__dirname, 'wasm'),
        path.resolve(__dirname, 'dist'),
        path.resolve(__dirname, '.git'),
        path.resolve(__dirname, 'node_modules'),
      ],
    },
  },
});
