import {
  createModelViewMatrix,
  createOrthoMatrix,
  createProgram,
  createTexture2D,
} from './gl';
import {
  ACCUM_FRAG,
  COMPOSITION_FRAG,
  CONTROLNET_FRAG,
  CONTROLNET_VERT,
  EDGES_FRAG,
  EDGES_VERT,
  FULLSCREEN_VERT,
  GAUSSIAN_FRAG,
  NODES_FRAG,
  NODES_VERT,
  PAINTING_FRAG,
  SURFACE_FRAG,
  SURFACE_VERT,
} from './shaders';
import {
  CONTOUR_SEG_STRIDE,
  EDGE_VERTEX_STRIDE,
  FemtonEngine,
  SURFACE_VERTEX_STRIDE,
  ToolId,
} from '../wasm/engine';

export interface RenderSettings {
  surface: boolean;
  gaussian: boolean;
  painting: boolean;
  nodes: boolean;
  edges: boolean;
  controlNet: boolean;
  lineWidth: number;
  pointSize: number;
  gaussianSize: number;
  minGaussianQ: number;
  contrastScale: number;
  drawCursor: boolean;
  projection: 'planar' | 'log_polar';
  logPolarSectors: number;
  logPolarRings: number;
  logPolarTwist: number;
  logPolarFit: 'crop' | 'radial' | 'stretch';
  logPolarFitPow: number;
  tileTorus: boolean;
  tileN: number;
  tileRhombus: boolean;
}

interface PassFbo {
  fbo: WebGLFramebuffer;
  color: WebGLTexture;
  id?: WebGLTexture;
  coord?: WebGLTexture;
  color2?: WebGLTexture;
  depth?: WebGLRenderbuffer;
}

export class FemtonRenderer {
  private gl: WebGL2RenderingContext;
  private width = 1;
  private height = 1;
  private renderCounter = 0;

  private surfaceProg: WebGLProgram;
  private nodesProg: WebGLProgram;
  private edgesProg: WebGLProgram;
  private controlNetProg: WebGLProgram;
  private gaussianProg: WebGLProgram;
  private paintingProg: WebGLProgram;
  private compositionProg: WebGLProgram;
  private accumProg: WebGLProgram;

  private surfaceVbo: WebGLBuffer;
  private edgesVbo: WebGLBuffer;
  private contourVbo: WebGLBuffer;
  private capsuleQuadVbo: WebGLBuffer;
  private quadVbo: WebGLBuffer;

  private surfaceVao: WebGLVertexArrayObject;
  private nodesVao: WebGLVertexArrayObject;
  private edgesVao: WebGLVertexArrayObject;
  private controlNetVao: WebGLVertexArrayObject;
  private quadVao: WebGLVertexArrayObject;

  private surfaceVertexCount = 0;
  private edgesVertexCount = 0;
  private contourCount = 0;

  private surfaceFbo!: PassFbo;
  private nodesFbo!: PassFbo;
  private edgesFbo!: PassFbo;
  private controlNetFbo!: PassFbo;
  private gaussianHFbo!: PassFbo;
  private gaussianVFbo!: PassFbo;
  private paintingFbo!: PassFbo;

  private maxTexSize = 4096;
  private anisoExt: EXT_texture_filter_anisotropic | null = null;
  private floatBufExt: unknown = null;
  private maxAniso = 1;
  private lpW = 0;
  private lpH = 0;
  private lpDepth: WebGLRenderbuffer | null = null;
  private lpSurfaceFbo?: PassFbo;
  private lpEdgesFbo?: PassFbo;
  private lpControlNetFbo?: PassFbo;
  private lpNodesFbo?: PassFbo;
  private accumSrcFbo?: PassFbo;
  private accumFbo0?: PassFbo;
  private accumFbo1?: PassFbo;
  private accumPing = 0;

  private u32ReadBuf = new Uint32Array(4);
  private u16ReadBuf = new Uint16Array(4);
  private u8ReadBuf = new Uint8Array(4);

  constructor(canvas: HTMLCanvasElement) {
    const gl = canvas.getContext('webgl2', {
      antialias: false,
      depth: true,
      alpha: false,
      preserveDrawingBuffer: true,
    });
    if (!gl) {
      throw new Error('WebGL 2 is not supported by this browser.');
    }
    this.gl = gl;
    this.maxTexSize = (gl.getParameter(gl.MAX_TEXTURE_SIZE) as number) || 4096;
    this.anisoExt = gl.getExtension('EXT_texture_filter_anisotropic');
    this.floatBufExt = gl.getExtension('EXT_color_buffer_float');
    if (this.anisoExt) {
      this.maxAniso = Math.min(16, (gl.getParameter(this.anisoExt.MAX_TEXTURE_MAX_ANISOTROPY_EXT) as number) || 1);
    }

    this.surfaceProg = createProgram(gl, SURFACE_VERT, SURFACE_FRAG);
    this.nodesProg = createProgram(gl, NODES_VERT, NODES_FRAG);
    this.edgesProg = createProgram(gl, EDGES_VERT, EDGES_FRAG);
    this.controlNetProg = createProgram(gl, CONTROLNET_VERT, CONTROLNET_FRAG);
    this.gaussianProg = createProgram(gl, FULLSCREEN_VERT, GAUSSIAN_FRAG);
    this.paintingProg = createProgram(gl, FULLSCREEN_VERT, PAINTING_FRAG);
    this.compositionProg = createProgram(gl, FULLSCREEN_VERT, COMPOSITION_FRAG);
    this.accumProg = createProgram(gl, FULLSCREEN_VERT, ACCUM_FRAG);

    this.surfaceVbo = gl.createBuffer()!;
    this.edgesVbo = gl.createBuffer()!;
    this.contourVbo = gl.createBuffer()!;
    this.capsuleQuadVbo = gl.createBuffer()!;
    this.quadVbo = gl.createBuffer()!;

    // Unit capsule quad corners: (side_u, ext_u, side_v) for 2 triangles
    const capsuleQuadVerts = new Float32Array([
      0, -1, -1,
      1,  1, -1,
      1,  1,  1,
      0, -1, -1,
      1,  1,  1,
      0, -1,  1,
    ]);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.capsuleQuadVbo);
    gl.bufferData(gl.ARRAY_BUFFER, capsuleQuadVerts, gl.STATIC_DRAW);

    // Fullscreen quad (2 triangles)
    const quadVerts = new Float32Array([
      -1, -1, -1, 1, 1, -1,
      1, 1, 1, -1, -1, 1,
    ]);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.quadVbo);
    gl.bufferData(gl.ARRAY_BUFFER, quadVerts, gl.STATIC_DRAW);

    // Setup VAOs
    this.surfaceVao = this.buildSurfaceVao();
    this.nodesVao = this.buildNodesVao();
    this.edgesVao = this.buildEdgesVao();
    this.controlNetVao = this.buildControlNetVao();
    this.quadVao = this.buildQuadVao();

    gl.bindVertexArray(null);
    gl.bindBuffer(gl.ARRAY_BUFFER, null);

    this.resize(Math.max(1, canvas.width), Math.max(1, canvas.height));
  }

  private buildSurfaceVao(): WebGLVertexArrayObject {
    const gl = this.gl;
    const vao = gl.createVertexArray()!;
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.surfaceVbo);
    const S = SURFACE_VERTEX_STRIDE;

    // 0: tri_id (uint, offset 0)
    gl.enableVertexAttribArray(0);
    gl.vertexAttribIPointer(0, 1, gl.UNSIGNED_INT, S, 0);
    // 1: position (vec3, offset 8)
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 3, gl.FLOAT, false, S, 8);
    // 2: nc (vec4, offset 20)
    gl.enableVertexAttribArray(2);
    gl.vertexAttribPointer(2, 4, gl.FLOAT, false, S, 20);
    // 3: weight (float, offset 36)
    gl.enableVertexAttribArray(3);
    gl.vertexAttribPointer(3, 1, gl.FLOAT, false, S, 36);
    // 4: contrast (float, offset 40)
    gl.enableVertexAttribArray(4);
    gl.vertexAttribPointer(4, 1, gl.FLOAT, false, S, 40);
    // 5: label (uint, offset 44)
    gl.enableVertexAttribArray(5);
    gl.vertexAttribIPointer(5, 1, gl.UNSIGNED_INT, S, 44);
    // 6: tc (vec4, offset 48)
    gl.enableVertexAttribArray(6);
    gl.vertexAttribPointer(6, 4, gl.FLOAT, false, S, 48);
    // 7: g (vec2, offset 64)
    gl.enableVertexAttribArray(7);
    gl.vertexAttribPointer(7, 2, gl.FLOAT, false, S, 64);

    return vao;
  }

  private buildNodesVao(): WebGLVertexArrayObject {
    const gl = this.gl;
    const vao = gl.createVertexArray()!;
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.surfaceVbo);
    const S = SURFACE_VERTEX_STRIDE;

    // 0: node_id (uint, offset 4)
    gl.enableVertexAttribArray(0);
    gl.vertexAttribIPointer(0, 1, gl.UNSIGNED_INT, S, 4);
    // 1: position (vec3, offset 8)
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 3, gl.FLOAT, false, S, 8);
    // 2: nc (vec4, offset 20)
    gl.enableVertexAttribArray(2);
    gl.vertexAttribPointer(2, 4, gl.FLOAT, false, S, 20);
    // 3: weight (float, offset 36)
    gl.enableVertexAttribArray(3);
    gl.vertexAttribPointer(3, 1, gl.FLOAT, false, S, 36);
    // 4: contrast (float, offset 40)
    gl.enableVertexAttribArray(4);
    gl.vertexAttribPointer(4, 1, gl.FLOAT, false, S, 40);
    // 5: g (vec2, offset 64)
    gl.enableVertexAttribArray(5);
    gl.vertexAttribPointer(5, 2, gl.FLOAT, false, S, 64);

    return vao;
  }

  private buildEdgesVao(): WebGLVertexArrayObject {
    const gl = this.gl;
    const vao = gl.createVertexArray()!;
    gl.bindVertexArray(vao);

    // 0: quad_corner (per-vertex, divisor 0)
    gl.bindBuffer(gl.ARRAY_BUFFER, this.capsuleQuadVbo);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 12, 0);
    gl.vertexAttribDivisor(0, 0);

    // 1..5: ContourSegment per-instance attributes (stride 36 bytes, divisor 1)
    gl.bindBuffer(gl.ARRAY_BUFFER, this.contourVbo);
    const S = CONTOUR_SEG_STRIDE;
    // 1: p0 (vec2, offset 0)
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 2, gl.FLOAT, false, S, 0);
    gl.vertexAttribDivisor(1, 1);
    // 2: p1 (vec2, offset 8)
    gl.enableVertexAttribArray(2);
    gl.vertexAttribPointer(2, 2, gl.FLOAT, false, S, 8);
    gl.vertexAttribDivisor(2, 1);
    // 3: alphas (vec2, offset 16)
    gl.enableVertexAttribArray(3);
    gl.vertexAttribPointer(3, 2, gl.FLOAT, false, S, 16);
    gl.vertexAttribDivisor(3, 1);
    // 4: colors (uvec2, offset 24)
    gl.enableVertexAttribArray(4);
    gl.vertexAttribIPointer(4, 2, gl.UNSIGNED_INT, S, 24);
    gl.vertexAttribDivisor(4, 1);
    // 5: id (uint, offset 32)
    gl.enableVertexAttribArray(5);
    gl.vertexAttribIPointer(5, 1, gl.UNSIGNED_INT, S, 32);
    gl.vertexAttribDivisor(5, 1);

    return vao;
  }

  private buildControlNetVao(): WebGLVertexArrayObject {
    const gl = this.gl;
    const vao = gl.createVertexArray()!;
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.edgesVbo);
    const S = EDGE_VERTEX_STRIDE;

    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 3, gl.FLOAT, false, S, 4);
    gl.enableVertexAttribArray(2);
    gl.vertexAttribPointer(2, 4, gl.FLOAT, false, S, 16);
    gl.enableVertexAttribArray(3);
    gl.vertexAttribIPointer(3, 1, gl.UNSIGNED_INT, S, 32);
    gl.enableVertexAttribArray(4);
    gl.vertexAttribPointer(4, 3, gl.FLOAT, false, S, 36);
    gl.enableVertexAttribArray(5);
    gl.vertexAttribPointer(5, 3, gl.FLOAT, false, S, 48);
    gl.enableVertexAttribArray(6);
    gl.vertexAttribPointer(6, 3, gl.FLOAT, false, S, 60);

    return vao;
  }

  private buildQuadVao(): WebGLVertexArrayObject {
    const gl = this.gl;
    const vao = gl.createVertexArray()!;
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.quadVbo);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
    return vao;
  }

  private destroyFbo(pass?: PassFbo): void {
    if (!pass) return;
    const gl = this.gl;
    gl.deleteFramebuffer(pass.fbo);
    gl.deleteTexture(pass.color);
    if (pass.id) gl.deleteTexture(pass.id);
    if (pass.coord) gl.deleteTexture(pass.coord);
    if (pass.color2) gl.deleteTexture(pass.color2);
    if (pass.depth) gl.deleteRenderbuffer(pass.depth);
  }

  private createPassFbo(opts: {
    id?: boolean;
    coord?: boolean;
    color2?: boolean;
    color2AtLoc1?: boolean;
    depth?: boolean;
  }): PassFbo {
    const gl = this.gl;
    const w = this.width;
    const h = this.height;
    const fbo = gl.createFramebuffer()!;
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);

    const color = createTexture2D(gl, w, h, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, gl.NEAREST);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, color, 0);

    const pass: PassFbo = { fbo, color };

    if (opts.id) {
      pass.id = createTexture2D(gl, w, h, gl.R32UI, gl.RED_INTEGER, gl.UNSIGNED_INT, gl.NEAREST);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT1, gl.TEXTURE_2D, pass.id, 0);
    }
    if (opts.coord) {
      pass.coord = createTexture2D(gl, w, h, gl.RG16UI, gl.RG_INTEGER, gl.UNSIGNED_SHORT, gl.NEAREST);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT2, gl.TEXTURE_2D, pass.coord, 0);
    }
    if (opts.color2) {
      pass.color2 = createTexture2D(gl, w, h, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, gl.NEAREST);
      const attachment = opts.color2AtLoc1 ? gl.COLOR_ATTACHMENT1 : gl.COLOR_ATTACHMENT3;
      gl.framebufferTexture2D(gl.FRAMEBUFFER, attachment, gl.TEXTURE_2D, pass.color2, 0);
    }
    if (opts.depth) {
      pass.depth = gl.createRenderbuffer()!;
      gl.bindRenderbuffer(gl.RENDERBUFFER, pass.depth);
      gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH_COMPONENT24, w, h);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, pass.depth);
      gl.bindRenderbuffer(gl.RENDERBUFFER, null);
    }

    const status = gl.checkFramebufferStatus(gl.FRAMEBUFFER);
    if (status !== gl.FRAMEBUFFER_COMPLETE) {
      throw new Error(`Incomplete WebGL2 framebuffer: 0x${status.toString(16)}`);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return pass;
  }

  private destroyLogPolarFbos(): void {
    const gl = this.gl;
    const drop = (p?: PassFbo) => {
      if (!p) return;
      gl.deleteFramebuffer(p.fbo);
      gl.deleteTexture(p.color);
    };
    drop(this.lpSurfaceFbo);
    drop(this.lpEdgesFbo);
    drop(this.lpControlNetFbo);
    drop(this.lpNodesFbo);
    this.lpSurfaceFbo = undefined;
    this.lpEdgesFbo = undefined;
    this.lpControlNetFbo = undefined;
    this.lpNodesFbo = undefined;
    if (this.lpDepth) {
      gl.deleteRenderbuffer(this.lpDepth);
      this.lpDepth = null;
    }
    this.lpW = 0;
    this.lpH = 0;
  }

  private createLogPolarFbo(w: number, h: number): PassFbo {
    const gl = this.gl;
    if (!this.lpDepth) {
      this.lpDepth = gl.createRenderbuffer()!;
      gl.bindRenderbuffer(gl.RENDERBUFFER, this.lpDepth);
      gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH_COMPONENT24, w, h);
      gl.bindRenderbuffer(gl.RENDERBUFFER, null);
    }
    const fbo = gl.createFramebuffer()!;
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    const color = createTexture2D(gl, w, h, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, gl.LINEAR);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, color, 0);
    gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, this.lpDepth);
    const status = gl.checkFramebufferStatus(gl.FRAMEBUFFER);
    if (status !== gl.FRAMEBUFFER_COMPLETE) {
      throw new Error(`Incomplete WebGL2 log-polar framebuffer: 0x${status.toString(16)}`);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return { fbo, color };
  }

  private ensureLogPolarSize(torusAspect: number, isLogPolar: boolean): { w: number; h: number } {
    // Log-polar supersamples up to 4x along circumference (corners ~4.44*W);
    // Planar torus tiling supersamples 2x (up to 4096) with mipmaps + aniso for crisp NxN and 45° rhombus tiles.
    const a = Math.max(0.05, Math.min(2.0, torusAspect));
    const maxDim = Math.max(this.width, this.height);
    const targetW = isLogPolar
      ? Math.min(this.maxTexSize, 4096, Math.max(2048, Math.ceil(maxDim * 4)))
      : Math.min(this.maxTexSize, 4096, Math.max(1024, Math.ceil(maxDim * 2)));
    const targetH = Math.max(128, Math.min(this.maxTexSize, 4096, Math.round(targetW * a)));
    if (this.lpW !== targetW || this.lpH !== targetH) {
      this.destroyLogPolarFbos();
      this.lpW = targetW;
      this.lpH = targetH;
    }
    return { w: this.lpW, h: this.lpH };
  }

  resize(width: number, height: number): void {
    const w = Math.max(1, Math.floor(width));
    const h = Math.max(1, Math.floor(height));
    if (w === this.width && h === this.height && this.surfaceFbo) return;

    this.width = w;
    this.height = h;

    this.destroyFbo(this.surfaceFbo);
    this.destroyFbo(this.nodesFbo);
    this.destroyFbo(this.edgesFbo);
    this.destroyFbo(this.controlNetFbo);
    this.destroyFbo(this.gaussianHFbo);
    this.destroyFbo(this.gaussianVFbo);
    this.destroyFbo(this.paintingFbo);

    this.surfaceFbo = this.createPassFbo({ id: true, coord: true, color2: true, depth: true });
    this.nodesFbo = this.createPassFbo({ id: true, depth: true });
    this.edgesFbo = this.createPassFbo({ id: true, depth: true });
    this.controlNetFbo = this.createPassFbo({ depth: true });
    this.gaussianHFbo = this.createPassFbo({ color2: true, color2AtLoc1: true });
    this.gaussianVFbo = this.createPassFbo({ color2: true, color2AtLoc1: true });
    this.paintingFbo = this.createPassFbo({});
    this.destroyLogPolarFbos();
    this.destroyAccumFbos();
  }

  private destroyAccumFbos(): void {
    this.destroyFbo(this.accumSrcFbo);
    this.destroyFbo(this.accumFbo0);
    this.destroyFbo(this.accumFbo1);
    this.accumSrcFbo = undefined;
    this.accumFbo0 = undefined;
    this.accumFbo1 = undefined;
  }

  private createFloatAccumFbo(): PassFbo {
    const gl = this.gl;
    const fbo = gl.createFramebuffer()!;
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    const color = createTexture2D(gl, this.width, this.height, gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT, gl.NEAREST);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, color, 0);
    const status = gl.checkFramebufferStatus(gl.FRAMEBUFFER);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    if (status !== gl.FRAMEBUFFER_COMPLETE) {
      gl.deleteFramebuffer(fbo);
      gl.deleteTexture(color);
      throw new Error(`Incomplete RGBA16F accum framebuffer: 0x${status.toString(16)}`);
    }
    return { fbo, color };
  }

  supportsGpuAccum(): boolean {
    return Boolean(this.floatBufExt);
  }

  // Renders one sub-frame into a GPU RGBA16F running-sum accumulator.
  // On stepIndex === totalSteps - 1, resolves the exact 1/totalSteps average
  // directly into the default framebuffer (ready for a single readPixels).
  renderAccumulateStep(
    engine: FemtonEngine,
    settings: RenderSettings,
    stepIndex: number,
    totalSteps: number,
    frameAspectOverride?: number
  ): boolean {
    if (!this.floatBufExt) return false;
    try {
      this.accumSrcFbo ??= this.createPassFbo({});
      this.accumFbo0 ??= this.createFloatAccumFbo();
      this.accumFbo1 ??= this.createFloatAccumFbo();
    } catch {
      this.floatBufExt = null;
      this.destroyAccumFbos();
      return false;
    }

    this.render(engine, settings, false, frameAspectOverride, this.accumSrcFbo.fbo);

    const gl = this.gl;
    const isFirst = stepIndex === 0;
    const isLast = stepIndex >= totalSteps - 1;
    if (isFirst) this.accumPing = 0;

    const prevFbo = this.accumPing === 0 ? this.accumFbo0 : this.accumFbo1;
    const nextFbo = this.accumPing === 0 ? this.accumFbo1 : this.accumFbo0;

    gl.bindFramebuffer(gl.FRAMEBUFFER, isLast ? null : nextFbo.fbo);
    gl.viewport(0, 0, this.width, this.height);
    gl.disable(gl.DEPTH_TEST);
    gl.useProgram(this.accumProg);
    this.bindTex(this.accumProg, 'prev_accum', 0, prevFbo.color);
    this.bindTex(this.accumProg, 'curr_frame', 1, this.accumSrcFbo.color);
    gl.uniform1i(gl.getUniformLocation(this.accumProg, 'is_first'), isFirst ? 1 : 0);
    gl.uniform1f(gl.getUniformLocation(this.accumProg, 'scale'), isLast ? (1.0 / totalSteps) : 1.0);
    gl.bindVertexArray(this.quadVao);
    gl.drawArrays(gl.TRIANGLES, 0, 6);
    gl.bindVertexArray(null);

    if (!isLast) this.accumPing ^= 1;
    return true;
  }

  uploadMesh(
    surfaceBytes: Uint8Array,
    surfaceVertexCount: number,
    edgesBytes: Uint8Array,
    edgesVertexCount: number,
    contourBytes: Uint8Array,
    contourCount: number
  ): void {
    const gl = this.gl;
    this.surfaceVertexCount = surfaceVertexCount;
    this.edgesVertexCount = edgesVertexCount;
    this.contourCount = contourCount;

    gl.bindBuffer(gl.ARRAY_BUFFER, this.surfaceVbo);
    gl.bufferData(gl.ARRAY_BUFFER, surfaceBytes, gl.DYNAMIC_DRAW);

    gl.bindBuffer(gl.ARRAY_BUFFER, this.edgesVbo);
    gl.bufferData(gl.ARRAY_BUFFER, edgesBytes, gl.DYNAMIC_DRAW);

    gl.bindBuffer(gl.ARRAY_BUFFER, this.contourVbo);
    gl.bufferData(gl.ARRAY_BUFFER, contourBytes, gl.DYNAMIC_DRAW);

    gl.bindBuffer(gl.ARRAY_BUFFER, null);
  }

  render(
    engine: FemtonEngine,
    settings: RenderSettings,
    includeCursor = true,
    frameAspectOverride?: number,
    targetFbo: WebGLFramebuffer | null = null
  ): void {
    const gl = this.gl;
    const cam = engine.getCamera();
    const isLogPolar = settings.projection === 'log_polar';
    const isTiled = !isLogPolar && settings.tileTorus && engine.isTorus();
    const useTorusFbo = isLogPolar || isTiled;
    const outAspect = this.width / this.height;
    const frameAsp = (frameAspectOverride && frameAspectOverride > 0) ? frameAspectOverride : outAspect;
    const cropScaleX = outAspect < frameAsp ? outAspect / frameAsp : 1.0;
    const cropScaleY = outAspect > frameAsp ? frameAsp / outAspect : 1.0;
    const frameHalfW = Math.max(cam.canvasX, cam.canvasY * frameAsp);
    const frameHalfH = frameHalfW / frameAsp;
    const halfWidth = useTorusFbo ? cam.canvasX : frameHalfW * cropScaleX;
    const halfHeight = useTorusFbo ? cam.canvasY : frameHalfH * cropScaleY;
    const proj = createOrthoMatrix(-halfWidth, halfWidth, -halfHeight, halfHeight, -cam.canvasX * 10, cam.canvasX * 10);
    const mv = useTorusFbo
      ? createModelViewMatrix(0, 0, 0, 1.0)
      : createModelViewMatrix(cam.posX, cam.posY, cam.rotzDeg, cam.zoom);

    const torusAspect = cam.canvasX > 0 ? cam.canvasY / cam.canvasX : 1.0;
    const lpDim = useTorusFbo ? this.ensureLogPolarSize(torusAspect, isLogPolar) : { w: this.width, h: this.height };
    const passW = lpDim.w;
    const passH = lpDim.h;
    const tileFboScale = isTiled ? passW / Math.max(1, Math.min(this.width, this.height)) : 1.0;
    gl.viewport(0, 0, passW, passH);

    // 1. Surface pass
    let surfTex = this.surfaceFbo.color;
    if (settings.surface) {
      if (useTorusFbo) {
        this.lpSurfaceFbo ??= this.createLogPolarFbo(passW, passH);
        surfTex = this.lpSurfaceFbo.color;
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.lpSurfaceFbo.fbo);
        gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
        gl.enable(gl.DEPTH_TEST);
        gl.clearBufferfv(gl.COLOR, 0, [0, 0, 0, 0]);
        gl.clear(gl.DEPTH_BUFFER_BIT);
      } else {
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.surfaceFbo.fbo);
        gl.drawBuffers([
          gl.COLOR_ATTACHMENT0,
          gl.COLOR_ATTACHMENT1,
          gl.COLOR_ATTACHMENT2,
          gl.COLOR_ATTACHMENT3,
        ]);
        gl.enable(gl.DEPTH_TEST);
        gl.clearBufferfv(gl.COLOR, 0, [0, 0, 0, 0]);
        gl.clearBufferuiv(gl.COLOR, 1, [0, 0, 0, 0]);
        gl.clearBufferuiv(gl.COLOR, 2, [0, 0, 0, 0]);
        gl.clearBufferfv(gl.COLOR, 3, [0, 0, 0, 0]);
        gl.clear(gl.DEPTH_BUFFER_BIT);
      }

      gl.useProgram(this.surfaceProg);
      gl.uniformMatrix4fv(gl.getUniformLocation(this.surfaceProg, 'modelview'), false, mv);
      gl.uniformMatrix4fv(gl.getUniformLocation(this.surfaceProg, 'projection'), false, proj);
      gl.bindVertexArray(this.surfaceVao);
      gl.drawArrays(gl.TRIANGLES, 0, this.surfaceVertexCount);
    }

    // 2. Edges pass (contour lines)
    let edgesTex = this.edgesFbo.color;
    if (settings.edges) {
      if (useTorusFbo) {
        this.lpEdgesFbo ??= this.createLogPolarFbo(passW, passH);
        edgesTex = this.lpEdgesFbo.color;
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.lpEdgesFbo.fbo);
        gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
        gl.enable(gl.DEPTH_TEST);
        gl.clearBufferfv(gl.COLOR, 0, [0, 0, 0, 0]);
        gl.clear(gl.DEPTH_BUFFER_BIT);
      } else {
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.edgesFbo.fbo);
        gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1]);
        gl.enable(gl.DEPTH_TEST);
        gl.clearBufferfv(gl.COLOR, 0, [0, 0, 0, 0]);
        gl.clearBufferuiv(gl.COLOR, 1, [0, 0, 0, 0]);
        gl.clear(gl.DEPTH_BUFFER_BIT);
      }

      if (this.contourCount > 0) {
        gl.depthFunc(gl.LESS);
        gl.useProgram(this.edgesProg);
        gl.uniformMatrix4fv(gl.getUniformLocation(this.edgesProg, 'modelview'), false, mv);
        gl.uniformMatrix4fv(gl.getUniformLocation(this.edgesProg, 'projection'), false, proj);
        gl.uniform1i(gl.getUniformLocation(this.edgesProg, 'W'), passW);
        gl.uniform1i(gl.getUniformLocation(this.edgesProg, 'H'), passH);
        gl.uniform1f(gl.getUniformLocation(this.edgesProg, 'line_width'), settings.lineWidth * tileFboScale);
        gl.bindVertexArray(this.edgesVao);
        gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, this.contourCount);
      }
    }

    // 3. Control net pass (wireframe mesh)
    let controlNetTex = this.controlNetFbo.color;
    if (settings.controlNet) {
      if (useTorusFbo) {
        this.lpControlNetFbo ??= this.createLogPolarFbo(passW, passH);
        controlNetTex = this.lpControlNetFbo.color;
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.lpControlNetFbo.fbo);
      } else {
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.controlNetFbo.fbo);
      }
      gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
      gl.enable(gl.DEPTH_TEST);
      gl.clearBufferfv(gl.COLOR, 0, [0, 0, 0, 0]);
      gl.clear(gl.DEPTH_BUFFER_BIT);

      gl.useProgram(this.controlNetProg);
      gl.uniformMatrix4fv(gl.getUniformLocation(this.controlNetProg, 'modelview'), false, mv);
      gl.uniformMatrix4fv(gl.getUniformLocation(this.controlNetProg, 'projection'), false, proj);
      gl.uniform1i(gl.getUniformLocation(this.controlNetProg, 'W'), passW);
      gl.uniform1i(gl.getUniformLocation(this.controlNetProg, 'H'), passH);
      gl.uniform1f(gl.getUniformLocation(this.controlNetProg, 'screen_scale_x'), 1.0);
      gl.uniform1f(gl.getUniformLocation(this.controlNetProg, 'screen_scale_y'), 1.0);
      gl.uniform1f(gl.getUniformLocation(this.controlNetProg, 'zoom'), useTorusFbo ? 1.0 : cam.zoom);
      gl.uniform1f(gl.getUniformLocation(this.controlNetProg, 'line_width'), 1.0 * tileFboScale);
      gl.bindVertexArray(this.controlNetVao);
      gl.drawArrays(gl.TRIANGLES, 0, this.edgesVertexCount);
    }

    // 4. Nodes pass
    let nodesTex = this.nodesFbo.color;
    if (settings.nodes) {
      if (useTorusFbo) {
        this.lpNodesFbo ??= this.createLogPolarFbo(passW, passH);
        nodesTex = this.lpNodesFbo.color;
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.lpNodesFbo.fbo);
        gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
        gl.enable(gl.DEPTH_TEST);
        gl.clearBufferfv(gl.COLOR, 0, [0, 0, 0, 0]);
        gl.clear(gl.DEPTH_BUFFER_BIT);
      } else {
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.nodesFbo.fbo);
        gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1]);
        gl.enable(gl.DEPTH_TEST);
        gl.clearBufferfv(gl.COLOR, 0, [0, 0, 0, 0]);
        gl.clearBufferuiv(gl.COLOR, 1, [0, 0, 0, 0]);
        gl.clear(gl.DEPTH_BUFFER_BIT);
      }

      gl.useProgram(this.nodesProg);
      gl.uniformMatrix4fv(gl.getUniformLocation(this.nodesProg, 'modelview'), false, mv);
      gl.uniformMatrix4fv(gl.getUniformLocation(this.nodesProg, 'projection'), false, proj);
      const ptScale = useTorusFbo ? passW / Math.max(1, Math.min(this.width, this.height)) : 1.0;
      gl.uniform1f(gl.getUniformLocation(this.nodesProg, 'point_size'), Math.max(4.0, settings.pointSize * 5.0 * ptScale));
      gl.bindVertexArray(this.nodesVao);
      gl.drawArrays(gl.POINTS, 0, this.surfaceVertexCount);
    }

    gl.disable(gl.DEPTH_TEST);

    // 5. Gaussian H & V passes (planar non-tiled only)
    if (!useTorusFbo && settings.surface && settings.gaussian) {
      this.renderGaussian(this.surfaceFbo, this.gaussianHFbo, 0, cam.zoom, settings);
      this.renderGaussian(this.gaussianHFbo, this.gaussianVFbo, 1, cam.zoom, settings);
    }

    // 6. Painting pass (planar non-tiled only)
    if (!useTorusFbo && settings.surface && settings.painting) {
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.paintingFbo.fbo);
      gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
      gl.clearBufferfv(gl.COLOR, 0, [0, 0, 0, 0]);

      gl.useProgram(this.paintingProg);
      this.bindTex(this.paintingProg, 'surface_buffer', 0, this.surfaceFbo.color);
      this.bindTex(this.paintingProg, 'surface_id_buffer', 1, this.surfaceFbo.id!);
      this.bindTex(this.paintingProg, 'surface_color2_buffer', 2, this.surfaceFbo.color2!);
      this.bindTex(this.paintingProg, 'gaussian_v_buffer', 3, this.gaussianVFbo.color);
      this.bindTex(this.paintingProg, 'gaussian_v_color2_buffer', 4, this.gaussianVFbo.color2!);

      gl.uniform1i(gl.getUniformLocation(this.paintingProg, 'W'), this.width);
      gl.uniform1i(gl.getUniformLocation(this.paintingProg, 'H'), this.height);
      gl.uniform1f(gl.getUniformLocation(this.paintingProg, 'screen_scale_x'), 1.0);
      gl.uniform1f(gl.getUniformLocation(this.paintingProg, 'screen_scale_y'), 1.0);
      gl.uniform1f(gl.getUniformLocation(this.paintingProg, 'zoom'), cam.zoom);
      gl.uniform1i(gl.getUniformLocation(this.paintingProg, 'dir'), 0);
      gl.uniform1i(gl.getUniformLocation(this.paintingProg, 'draw_gaussian_v'), settings.gaussian ? 1 : 0);
      gl.uniform1f(gl.getUniformLocation(this.paintingProg, 'gaussian_size'), settings.gaussianSize);
      gl.uniform1f(gl.getUniformLocation(this.paintingProg, 'min_gaussian_q'), settings.minGaussianQ);
      gl.uniform1f(gl.getUniformLocation(this.paintingProg, 'contrast_scale'), settings.contrastScale);

      gl.bindVertexArray(this.quadVao);
      gl.drawArrays(gl.TRIANGLES, 0, 6);
    }

    // 7. Composition pass to screen
    if (settings.surface) this.configureSampling(surfTex, useTorusFbo);
    if (settings.controlNet) this.configureSampling(controlNetTex, useTorusFbo);
    if (settings.edges) this.configureSampling(edgesTex, useTorusFbo);
    if (settings.nodes) this.configureSampling(nodesTex, useTorusFbo);
    if (!useTorusFbo && settings.surface && settings.gaussian) this.configureSampling(this.gaussianVFbo.color, false);
    if (!useTorusFbo && settings.surface && settings.painting) this.configureSampling(this.paintingFbo.color, false);

    gl.bindFramebuffer(gl.FRAMEBUFFER, targetFbo);
    gl.viewport(0, 0, this.width, this.height);
    gl.clearColor(0.06, 0.06, 0.07, 1.0);
    gl.clear(gl.COLOR_BUFFER_BIT);

    gl.useProgram(this.compositionProg);
    this.bindTex(this.compositionProg, 'surface_buffer', 0, surfTex);
    this.bindTex(this.compositionProg, 'surface_id_buffer', 1, this.surfaceFbo.id!);
    this.bindTex(this.compositionProg, 'control_net_buffer', 2, controlNetTex);
    this.bindTex(this.compositionProg, 'edges_buffer', 3, edgesTex);
    this.bindTex(this.compositionProg, 'nodes_buffer', 4, nodesTex);
    this.bindTex(this.compositionProg, 'gaussian_v_buffer', 5, this.gaussianVFbo.color);
    this.bindTex(this.compositionProg, 'painting_buffer', 6, this.paintingFbo.color);

    const [curX, curY] = engine.getCursorUni();
    const btns = engine.getMouseButtons();

    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'draw_surface'), settings.surface ? 1 : 0);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'draw_control_net'), settings.controlNet ? 1 : 0);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'draw_edges'), settings.edges ? 1 : 0);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'draw_nodes'), settings.nodes ? 1 : 0);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'draw_painting'), !useTorusFbo && settings.painting ? 1 : 0);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'draw_gaussian_v'), !useTorusFbo && settings.gaussian ? 1 : 0);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'draw_cursor'), includeCursor && settings.drawCursor && !isLogPolar ? 1 : 0);

    const sectors = Math.max(1, Math.min(16, Math.round(settings.logPolarSectors || 1)));
    const rings = Math.max(0.25, Math.min(8.0, settings.logPolarRings || 1.0));
    const twist = Math.max(-4, Math.min(4, Math.round(settings.logPolarTwist || 0)));
    const twoPi = 2 * Math.PI;
    const safeAspect = Math.max(0.01, torusAspect);
    const logPolarZoom = -Math.log(Math.max(cam.zoom, 0.001)) * ((sectors * rings) / (twoPi * safeAspect));
    const logPolarRot = -((cam.rotzDeg * Math.PI) / 180) * (sectors / twoPi);
    const tileN = Math.max(1, Math.min(16, Math.round(settings.tileN || 1)));
    const tilePosX = cam.canvasX > 0 ? cam.posX / cam.canvasX : 0;
    const tilePosY = cam.canvasY > 0 ? cam.posY / cam.canvasY : 0;
    const lpFitMode = settings.logPolarFit === 'stretch' ? 2 : (settings.logPolarFit === 'radial' ? 1 : 0);
    const lpFitPow = Math.max(0.05, Math.min(8.0, settings.logPolarFitPow || 1.0));
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'projection_mode'), isLogPolar ? 1 : (isTiled ? 2 : 0));
    gl.uniform1f(gl.getUniformLocation(this.compositionProg, 'frame_aspect'), frameAsp);
    gl.uniform2f(gl.getUniformLocation(this.compositionProg, 'crop_scale'), cropScaleX, cropScaleY);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'log_polar_sectors'), sectors);
    gl.uniform1f(gl.getUniformLocation(this.compositionProg, 'log_polar_rings'), rings);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'log_polar_twist'), twist);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'log_polar_fit'), lpFitMode);
    gl.uniform1f(gl.getUniformLocation(this.compositionProg, 'log_polar_fit_pow'), lpFitPow);
    gl.uniform1f(gl.getUniformLocation(this.compositionProg, 'log_polar_zoom'), logPolarZoom);
    gl.uniform1f(gl.getUniformLocation(this.compositionProg, 'log_polar_rot'), logPolarRot);
    gl.uniform1f(gl.getUniformLocation(this.compositionProg, 'torus_aspect'), safeAspect);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'tile_n'), tileN);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'tile_rhombus'), settings.tileRhombus ? 1 : 0);
    gl.uniform2f(gl.getUniformLocation(this.compositionProg, 'tile_cam_pos'), tilePosX, tilePosY);
    gl.uniform1f(gl.getUniformLocation(this.compositionProg, 'tile_cam_zoom'), Math.max(cam.zoom, 0.001));
    gl.uniform1f(gl.getUniformLocation(this.compositionProg, 'tile_cam_rot'), (cam.rotzDeg * Math.PI) / 180);

    gl.uniform2f(gl.getUniformLocation(this.compositionProg, 'cursor'), curX, curY);
    gl.uniform3f(gl.getUniformLocation(this.compositionProg, 'bg_color'), 0.08, 0.08, 0.09);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'render_counter'), ++this.renderCounter);
    gl.uniform1f(gl.getUniformLocation(this.compositionProg, 'cursor_radius'), engine.getCursorRadius());
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'W'), this.width);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'H'), this.height);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'mousetool'), engine.getTool() === ToolId.Camera ? 1 : 0);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'mouse_left'), btns.left ? 1 : 0);
    gl.uniform1i(gl.getUniformLocation(this.compositionProg, 'mouse_right'), btns.right ? 1 : 0);

    gl.bindVertexArray(this.quadVao);
    gl.drawArrays(gl.TRIANGLES, 0, 6);
    gl.bindVertexArray(null);
  }

  private renderGaussian(
    inPass: PassFbo,
    outPass: PassFbo,
    dir: number,
    zoom: number,
    settings: RenderSettings
  ): void {
    const gl = this.gl;
    gl.bindFramebuffer(gl.FRAMEBUFFER, outPass.fbo);
    gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1]);
    gl.clearBufferfv(gl.COLOR, 0, [0, 0, 0, 0]);
    gl.clearBufferfv(gl.COLOR, 1, [0, 0, 0, 0]);

    gl.useProgram(this.gaussianProg);
    this.bindTex(this.gaussianProg, 'in_buffer', 0, inPass.color);
    this.bindTex(this.gaussianProg, 'in_color2_buffer', 1, inPass.color2!);
    this.bindTex(this.gaussianProg, 'surface_color2_buffer', 2, this.surfaceFbo.color2!);
    this.bindTex(this.gaussianProg, 'surface_id_buffer', 3, this.surfaceFbo.id!);

    gl.uniform1i(gl.getUniformLocation(this.gaussianProg, 'W'), this.width);
    gl.uniform1i(gl.getUniformLocation(this.gaussianProg, 'H'), this.height);
    gl.uniform1f(gl.getUniformLocation(this.gaussianProg, 'screen_scale_x'), 1.0);
    gl.uniform1f(gl.getUniformLocation(this.gaussianProg, 'screen_scale_y'), 1.0);
    gl.uniform1f(gl.getUniformLocation(this.gaussianProg, 'zoom'), zoom);
    gl.uniform1i(gl.getUniformLocation(this.gaussianProg, 'dir'), dir);
    gl.uniform1f(gl.getUniformLocation(this.gaussianProg, 'gaussian_size'), settings.gaussianSize);
    gl.uniform1f(gl.getUniformLocation(this.gaussianProg, 'min_gaussian_q'), settings.minGaussianQ);

    gl.bindVertexArray(this.quadVao);
    gl.drawArrays(gl.TRIANGLES, 0, 6);
  }

  private configureSampling(tex: WebGLTexture, isLogPolar: boolean): void {
    const gl = this.gl;
    gl.bindTexture(gl.TEXTURE_2D, tex);
    if (isLogPolar) {
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.REPEAT);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
      if (this.anisoExt && this.maxAniso > 1) {
        gl.texParameterf(gl.TEXTURE_2D, this.anisoExt.TEXTURE_MAX_ANISOTROPY_EXT, this.maxAniso);
      }
      gl.generateMipmap(gl.TEXTURE_2D);
    } else {
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    }
    gl.bindTexture(gl.TEXTURE_2D, null);
  }

  private bindTex(prog: WebGLProgram, name: string, unit: number, tex: WebGLTexture): void {
    const gl = this.gl;
    gl.activeTexture(gl.TEXTURE0 + unit);
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.uniform1i(gl.getUniformLocation(prog, name), unit);
  }

  // 1x1 picking from nodes FBO (if visible) and surface FBO
  pickAt(x: number, y: number, settings: RenderSettings): { id: number; coordU: number; coordV: number } {
    const gl = this.gl;
    const px = Math.max(0, Math.min(this.width - 1, Math.round(x)));
    const py = Math.max(0, Math.min(this.height - 1, this.height - 1 - Math.round(y)));

    let id = 0;

    if (settings.nodes) {
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.nodesFbo.fbo);
      gl.readBuffer(gl.COLOR_ATTACHMENT0);
      gl.readPixels(px, py, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, this.u8ReadBuf);
      if (this.u8ReadBuf[3] > 0) {
        gl.readBuffer(gl.COLOR_ATTACHMENT1);
        gl.readPixels(px, py, 1, 1, gl.RED_INTEGER, gl.UNSIGNED_INT, this.u32ReadBuf);
        id = this.u32ReadBuf[0];
      }
    }

    let coordU = 0.3333;
    let coordV = 0.3333;

    gl.bindFramebuffer(gl.FRAMEBUFFER, this.surfaceFbo.fbo);
    if (id === 0) {
      gl.readBuffer(gl.COLOR_ATTACHMENT1);
      gl.readPixels(px, py, 1, 1, gl.RED_INTEGER, gl.UNSIGNED_INT, this.u32ReadBuf);
      id = this.u32ReadBuf[0];
    }
    gl.readBuffer(gl.COLOR_ATTACHMENT2);
    gl.readPixels(px, py, 1, 1, gl.RG_INTEGER, gl.UNSIGNED_SHORT, this.u16ReadBuf);
    coordU = this.u16ReadBuf[0] / 65535.0;
    coordV = this.u16ReadBuf[1] / 65535.0;

    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return { id, coordU, coordV };
  }

  pickColorAt(x: number, y: number, settings: RenderSettings): [number, number, number, number] {
    const gl = this.gl;
    const px = Math.max(0, Math.min(this.width - 1, Math.round(x)));
    const py = Math.max(0, Math.min(this.height - 1, this.height - 1 - Math.round(y)));

    const fbo = settings.painting
      ? this.paintingFbo.fbo
      : settings.gaussian
        ? this.gaussianVFbo.fbo
        : this.surfaceFbo.fbo;

    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.readBuffer(gl.COLOR_ATTACHMENT0);
    gl.readPixels(px, py, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, this.u8ReadBuf);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);

    return [
      this.u8ReadBuf[0] / 255.0,
      this.u8ReadBuf[1] / 255.0,
      this.u8ReadBuf[2] / 255.0,
      this.u8ReadBuf[3] / 255.0,
    ];
  }

  readBlendBufferInto(target: Uint8Array, settings: RenderSettings): void {
    const gl = this.gl;
    const fbo = settings.painting
      ? this.paintingFbo.fbo
      : settings.gaussian
        ? this.gaussianVFbo.fbo
        : this.surfaceFbo.fbo;

    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.readBuffer(gl.COLOR_ATTACHMENT0);
    gl.readPixels(0, 0, this.width, this.height, gl.RGBA, gl.UNSIGNED_BYTE, target);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  }

  readDefaultFramebufferInto(target: Uint8Array): void {
    const gl = this.gl;
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.readPixels(0, 0, this.width, this.height, gl.RGBA, gl.UNSIGNED_BYTE, target);
  }

  getSize(): { width: number; height: number } {
    return { width: this.width, height: this.height };
  }
}
