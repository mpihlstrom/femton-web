import { defineConfig } from 'vite';
import path from 'node:path';
import fs from 'node:fs';

export default defineConfig({
  base: './',
  plugins: [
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
