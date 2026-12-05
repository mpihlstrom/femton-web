import { defineConfig } from 'vite';
import path from 'node:path';

export default defineConfig({
  base: './',
  plugins: [
    {
      name: 'reload-on-wasm-rebuild',
      configureServer(server) {
        const wasmPath = path.resolve(__dirname, 'public/femton.wasm');
        server.watcher.add(wasmPath);
        server.watcher.on('change', (file) => {
          if (path.resolve(file) === wasmPath) {
            server.ws.send({ type: 'full-reload' });
          }
        });
      },
    },
  ],
  server: {
    port: 5173,
    open: false,
  },
});
