import type { Plugin } from 'vite';
import { execFile, spawn } from 'node:child_process';
import { randomUUID } from 'node:crypto';
import { createWriteStream } from 'node:fs';
import { mkdir, readdir, rm, statfs } from 'node:fs/promises';
import { pipeline } from 'node:stream/promises';
import { promisify } from 'node:util';
import { estimatedBytes, sampling, type Source, type Options } from '../src/video/settings';

const run = promisify(execFile);
const cache = '.wasm-build/video-sources';
const formats = [
  '-protocol_whitelist',
  'file,pipe',
  '-format_whitelist',
  'mov,matroska,webm,avi,mpeg,mpegts,flv,ogg,asf',
];
const sourcePath = (id: string) => (id === 'example' ? 'data/yellelk.mp4' : cache + '/' + id);

async function probe(id: string): Promise<Source> {
  const { stdout } = await run(
    'ffprobe',
    [
      '-v',
      'error',
      ...formats,
      '-select_streams',
      'v:0',
      '-show_entries',
      'stream=width,height,duration:stream_side_data=rotation:format=duration',
      '-of',
      'json',
      sourcePath(id),
    ],
    { timeout: 30000 },
  );
  const info = JSON.parse(stdout);
  const stream = info.streams?.[0];
  const duration = Number(stream?.duration || info.format?.duration);
  if (!stream?.width || !stream.height || !Number.isFinite(duration) || duration <= 0)
    throw Error('No video stream with a known duration.');
  let { width, height } = stream;
  if (stream.side_data_list?.some((data: any) => data.rotation % 180)) [width, height] = [height, width];
  return { id, width, height, duration };
}

export function videoStudio(): Plugin {
  return {
    name: 'video-studio',
    configureServer(server) {
      const sources = new Map<string, Source>();
      let job:
        | {
            id: string;
            dir: string;
            sourceId: string;
            phase: string;
            error: string;
            active: boolean;
            cancel?: () => void;
          }
        | undefined;
      server.httpServer?.once('close', () => {
        job?.cancel?.();
        for (const id of sources.keys()) if (id !== 'example') void rm(sourcePath(id), { force: true });
      });
      server.middlewares.use('/api/mesh-video', async (req, res) => {
        res.setHeader('Cache-Control', 'no-store');
        const send = (data: unknown, status = 200) => {
          res.statusCode = status;
          res.setHeader('Content-Type', 'application/json');
          res.end(JSON.stringify(data));
        };
        try {
          const host = req.headers.host;
          if (
            !host ||
            !/^(localhost|127\.0\.0\.1|\[::1\])(:\d+)?$/.test(host) ||
            !['127.0.0.1', '::1', '::ffff:127.0.0.1'].includes(req.socket.remoteAddress || '') ||
            (req.headers.origin && new URL(req.headers.origin).host !== host) ||
            (req.method === 'POST' && req.headers['x-video-studio'] !== '1')
          )
            return send({ error: 'Open Video Studio on localhost.' }, 403);
          const { pathname, searchParams } = new URL(req.url!, 'http://localhost');
          const id = searchParams.get('id') || 'example';
          const source = sources.get(id);
          if (req.method === 'GET') {
            if (pathname === '/status') {
              if (!job) return send(null);
              const current = job;
              const dir = current.dir;
              const stage = current.phase;
              const folder = stage === 'Tracking' ? 'qua' : stage === 'Sampling' ? 'source' : 'mesh';
              const done = (await readdir(dir + '/' + folder).catch(() => [])).length;
              const count = (await readdir(dir + '/source').catch(() => [])).length;
              return send({ ...current, done, count });
            }
            if (pathname === '/example') {
              const example = await probe('example');
              sources.set('example', example);
              return send(example);
            }
            if (pathname === '/preview' && source) {
              const t = Number(searchParams.get('time'));
              if (!Number.isFinite(t) || t < 0 || t >= source.duration)
                throw Error('Invalid preview time.');
              const { stdout } = await run(
                'ffmpeg',
                [
                  '-v',
                  'error',
                  '-ss',
                  String(t),
                  ...formats,
                  '-i',
                  sourcePath(id),
                  '-map',
                  '0:v:0',
                  '-frames:v',
                  '1',
                  '-vf',
                  'scale=1280:960:force_original_aspect_ratio=decrease',
                  '-f',
                  'image2pipe',
                  '-vcodec',
                  'mjpeg',
                  'pipe:1',
                ],
                { encoding: 'buffer', timeout: 15000, maxBuffer: 8000000 },
              );
              res.setHeader('Content-Type', 'image/jpeg');
              return res.end(stdout);
            }
          }
          if (req.method === 'POST') {
            if (pathname === '/cancel' && job?.id === id) {
              job.cancel?.();
              return send(true);
            }
            if (pathname === '/release' && source && id !== 'example') {
              if (job?.active && job.sourceId === id) throw Error('Source is in use.');
              sources.delete(id);
              await rm(sourcePath(id), { force: true });
              return send(true);
            }
            if (pathname === '/upload') {
              const key = randomUUID();
              await mkdir(cache, { recursive: true });
              try {
                await pipeline(req, createWriteStream(sourcePath(key), { flags: 'wx' }));
                const result = await probe(key);
                sources.set(key, result);
                return send(result);
              } catch (e) {
                await rm(sourcePath(key), { force: true });
                throw e;
              }
            }
            if (pathname === '/start' && source) {
              let raw = '';
              for await (const chunk of req) {
                raw += chunk;
                if (raw.length > 4096) throw Error('Invalid settings.');
              }
              const options: Options = JSON.parse(raw);
              const { width, height, frames } = sampling(source, options);
              const { nodes, fps, start, end, crop, growth: g } = options;
              const disk = await statfs('.');
              if (estimatedBytes(width, height, frames, options) > disk.bavail * disk.bsize)
                throw Error(
                  'Insufficient free space for this estimate. Shorten the clip or reduce sampling.',
                );
              if (job?.active) throw Error('Another run is active.');
              const key = randomUUID();
              const dir = 'data/video-studio/' + key;
              const proc = spawn(
                'bash',
                [
                  'scripts/fit-video.sh',
                  sourcePath(id),
                  dir,
                  ...[
                    width,
                    height,
                    nodes,
                    fps,
                    start.toFixed(6),
                    (end - start).toFixed(6),
                    crop,
                    0, // Reserved positional argument.
                    options.retention,
                    options.refract,
                    options.expansion,
                    options.luma,
                    Number(options.crossings),
                    options.correction,
                    0, // Reserved for older runs.
                    options.density,
                    options.coherence,
                    Number(options.motionOnly),
                    options.motionFloor,
                    Number(options.unified),
                    options.voteWeight,
                    Number(options.veto),
                    Number(options.changedOnly),
                    Number(options.points),
                    options.nodeSplit,
                    ...(g ? [
                      'free', g.policy, g.tears, g.edges, g.faces, g.contours, g.length, g.jump,
                      g.interior, g.rgb, g.speed, g.rule, g.lossRGB, g.lossMotion, g.splitScore,
                      g.colorJump ?? 'auto', g.mergeJump ?? 6, g.mergeMean ?? 5,
                      g.mergeSpeed ?? 1.5, g.mergeAngle ?? 10,
                    ] : []),
                  ].map(String),
                ],
                { detached: true },
              );
              const current = {
                id: key,
                dir,
                sourceId: id,
                phase: 'Starting',
                active: true,
                error: '',
                cancel: () => {
                  if (current.active && proc.pid) {
                    current.phase = 'Stopping';
                    try {
                      process.kill(-proc.pid, 'SIGTERM');
                    } catch {
                      /* Already exited. */
                    }
                  }
                },
              };
              job = current;
              let log = '';
              proc.stdout.on('data', (chunk) => {
                if (current.phase !== 'Stopping') current.phase = chunk.toString().trim().split('\n').pop();
              });
              proc.stderr.on('data', (chunk) => {
                log = (log + chunk).slice(-1800);
              });
              proc.on('error', (e) => {
                log = e.message;
              });
              proc.on('close', (code) => {
                current.active = false;
                if (current.phase === 'Stopping') current.phase = 'Cancelled';
                else if (code === 0) current.phase = 'Complete';
                else {
                  current.phase = 'Failed';
                  current.error = log || 'Video processing failed.';
                }
              });
              return send(current);
            }
          }
          send({ error: 'Source unavailable. Please reopen the file.' }, 404);
        } catch (e) {
          send({ error: String(e) }, 400);
        }
      });
    },
  };
}
