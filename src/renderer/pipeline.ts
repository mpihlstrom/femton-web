import { createModelViewMatrix, createOrthoMatrix, createProgram } from './gl';
import { MESH_FRAG, MESH_VERT } from './shaders';
import { FemtonEngine, MESH_VERTEX_STRIDE } from '../wasm/engine';

export const ViewMode = {
  Interpolated: 0,
  Original: 1,
  Difference: 2,
  FeatureMap: 3,
} as const;
export type ViewModeValue = (typeof ViewMode)[keyof typeof ViewMode];

export interface RenderSettings {
  viewMode: ViewModeValue;
  showWireframe: boolean;
  wireColor: [number, number, number];
  wireOpacity: number;
  wireThickness: number;
  diffGain: number;
  measureGain: number;
}

export class ThesisRenderer {
  private gl: WebGL2RenderingContext;
  private prog: WebGLProgram;
  private vbo: WebGLBuffer;
  private vao: WebGLVertexArrayObject;
  private origTex: WebGLTexture;
  private vertexCount = 0;
  private width = 1;
  private height = 1;

  // Offscreen FBO at image resolution for exact MSE calculation (like Fig. 16)
  private mseFbo: WebGLFramebuffer | null = null;
  private mseTex: WebGLTexture | null = null;
  private mseW = 0;
  private mseH = 0;

  constructor(canvas: HTMLCanvasElement) {
    const gl = canvas.getContext('webgl2', {
      antialias: true,
      depth: false,
      alpha: false,
      preserveDrawingBuffer: true,
    });
    if (!gl) throw new Error('WebGL 2 is not supported by this browser.');
    this.gl = gl;

    this.prog = createProgram(gl, MESH_VERT, MESH_FRAG);
    this.vbo = gl.createBuffer()!;
    this.vao = gl.createVertexArray()!;

    gl.bindVertexArray(this.vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.vbo);
    // 0: position (vec2, offset 0)
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, MESH_VERTEX_STRIDE, 0);
    // 1: color (vec3, offset 8)
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 3, gl.FLOAT, false, MESH_VERTEX_STRIDE, 8);
    // 2: measure (float, offset 20)
    gl.enableVertexAttribArray(2);
    gl.vertexAttribPointer(2, 1, gl.FLOAT, false, MESH_VERTEX_STRIDE, 20);

    gl.bindVertexArray(null);
    gl.bindBuffer(gl.ARRAY_BUFFER, null);

    this.origTex = gl.createTexture()!;
    gl.bindTexture(gl.TEXTURE_2D, this.origTex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([0, 0, 0, 255]));
    gl.bindTexture(gl.TEXTURE_2D, null);

    this.resize(Math.max(1, canvas.width), Math.max(1, canvas.height));
  }

  resize(width: number, height: number): void {
    this.width = Math.max(1, Math.floor(width));
    this.height = Math.max(1, Math.floor(height));
  }

  uploadOriginalImage(rgba: Uint8Array, w: number, h: number, grayscale: boolean): void {
    const gl = this.gl;
    let pixels = rgba;
    if (grayscale) {
      pixels = new Uint8Array(rgba.length);
      for (let i = 0; i < rgba.length; i += 4) {
        const lum = Math.round(0.21267 * rgba[i] + 0.71516 * rgba[i + 1] + 0.07217 * rgba[i + 2]);
        pixels[i] = pixels[i + 1] = pixels[i + 2] = lum;
        pixels[i + 3] = 255;
      }
    }
    gl.bindTexture(gl.TEXTURE_2D, this.origTex);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
    gl.bindTexture(gl.TEXTURE_2D, null);

    this.ensureMseFbo(w, h);
  }

  private ensureMseFbo(w: number, h: number): void {
    if (this.mseFbo && this.mseW === w && this.mseH === h) return;
    const gl = this.gl;
    if (this.mseFbo) gl.deleteFramebuffer(this.mseFbo);
    if (this.mseTex) gl.deleteTexture(this.mseTex);
    this.mseW = w;
    this.mseH = h;
    this.mseTex = gl.createTexture()!;
    gl.bindTexture(gl.TEXTURE_2D, this.mseTex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    this.mseFbo = gl.createFramebuffer()!;
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.mseFbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, this.mseTex, 0);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.bindTexture(gl.TEXTURE_2D, null);
  }

  uploadMesh(meshBytes: Uint8Array, vertexCount: number): void {
    const gl = this.gl;
    this.vertexCount = vertexCount;
    gl.bindBuffer(gl.ARRAY_BUFFER, this.vbo);
    gl.bufferData(gl.ARRAY_BUFFER, meshBytes, gl.DYNAMIC_DRAW);
    gl.bindBuffer(gl.ARRAY_BUFFER, null);
  }

  render(engine: FemtonEngine, settings: RenderSettings): void {
    const gl = this.gl;
    const cam = engine.getCamera();
    const proj = createOrthoMatrix(-cam.canvasX, cam.canvasX, -cam.canvasY, cam.canvasY, -100, 100);
    const mv = createModelViewMatrix(cam.posX, cam.posY, cam.rotzDeg, cam.zoom);

    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.viewport(0, 0, this.width, this.height);
    gl.clearColor(0.06, 0.06, 0.08, 1.0);
    gl.clear(gl.COLOR_BUFFER_BIT);

    if (this.vertexCount === 0) return;

    gl.useProgram(this.prog);
    gl.uniformMatrix4fv(gl.getUniformLocation(this.prog, 'modelview'), false, mv);
    gl.uniformMatrix4fv(gl.getUniformLocation(this.prog, 'projection'), false, proj);
    gl.uniform2f(gl.getUniformLocation(this.prog, 'canvas_half'), cam.canvasX, cam.canvasY);
    gl.uniform2f(gl.getUniformLocation(this.prog, 'img_size'), Math.max(1, this.mseW), Math.max(1, this.mseH));

    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, this.origTex);
    gl.uniform1i(gl.getUniformLocation(this.prog, 'orig_tex'), 0);

    gl.uniform1i(gl.getUniformLocation(this.prog, 'view_mode'), settings.viewMode);
    gl.uniform1i(gl.getUniformLocation(this.prog, 'show_wireframe'), settings.showWireframe ? 1 : 0);
    gl.uniform3f(
      gl.getUniformLocation(this.prog, 'wire_color'),
      settings.wireColor[0],
      settings.wireColor[1],
      settings.wireColor[2]
    );
    gl.uniform1f(gl.getUniformLocation(this.prog, 'wire_opacity'), settings.wireOpacity);
    gl.uniform1f(gl.getUniformLocation(this.prog, 'wire_thickness'), settings.wireThickness);
    gl.uniform1f(gl.getUniformLocation(this.prog, 'diff_gain'), settings.diffGain);
    gl.uniform1f(gl.getUniformLocation(this.prog, 'measure_gain'), settings.measureGain);

    gl.bindVertexArray(this.vao);
    gl.drawArrays(gl.TRIANGLES, 0, this.vertexCount);
    gl.bindVertexArray(null);
  }

  // Compute grayscale MSE on 0..255 scale against original image (matching Fig. 16 in thesis)
  computeMse(engine: FemtonEngine, origRgba: Uint8Array, _grayscale: boolean): number {
    if (!this.mseFbo || this.vertexCount === 0 || this.mseW <= 1 || this.mseH <= 1) return 0;
    const gl = this.gl;
    const cam = engine.getCamera();
    // Expand ortho bounds by ~0.42 pixel on each side so mesh vertices gx=0..W-1
    // align with FBO pixel centers (0.5..W-0.5) while keeping the outer edges
    // strictly outside the 0.5 / W-0.5 center lines (avoiding WebGL top-left
    // fill-rule dropout on the right/top border row/column).
    const halfW = cam.canvasX * ((this.mseW - 0.16) / (this.mseW - 1));
    const halfH = cam.canvasY * ((this.mseH - 0.16) / (this.mseH - 1));
    const proj = createOrthoMatrix(-halfW, halfW, -halfH, halfH, -100, 100);
    const mv = createModelViewMatrix(0, 0, 0, 1.0);

    gl.bindFramebuffer(gl.FRAMEBUFFER, this.mseFbo);
    gl.viewport(0, 0, this.mseW, this.mseH);
    gl.clearColor(0, 0, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);

    gl.useProgram(this.prog);
    gl.uniformMatrix4fv(gl.getUniformLocation(this.prog, 'modelview'), false, mv);
    gl.uniformMatrix4fv(gl.getUniformLocation(this.prog, 'projection'), false, proj);
    gl.uniform2f(gl.getUniformLocation(this.prog, 'canvas_half'), cam.canvasX, cam.canvasY);
    gl.uniform2f(gl.getUniformLocation(this.prog, 'img_size'), Math.max(1, this.mseW), Math.max(1, this.mseH));
    gl.uniform1i(gl.getUniformLocation(this.prog, 'view_mode'), ViewMode.Interpolated);
    gl.uniform1i(gl.getUniformLocation(this.prog, 'show_wireframe'), 0);

    gl.bindVertexArray(this.vao);
    gl.drawArrays(gl.TRIANGLES, 0, this.vertexCount);
    gl.bindVertexArray(null);

    const rendered = new Uint8Array(this.mseW * this.mseH * 4);
    gl.readPixels(0, 0, this.mseW, this.mseH, gl.RGBA, gl.UNSIGNED_BYTE, rendered);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);

    let sumSq = 0;
    const n = this.mseW * this.mseH;
    for (let y = 0; y < this.mseH; ++y) {
      const glRow = (this.mseH - 1 - y) * this.mseW;
      const imgRow = y * this.mseW;
      for (let x = 0; x < this.mseW; ++x) {
        const gi = (glRow + x) * 4;
        const oi = (imgRow + x) * 4;
        const l1 = 0.21267 * rendered[gi] + 0.71516 * rendered[gi + 1] + 0.07217 * rendered[gi + 2];
        const l2 = 0.21267 * origRgba[oi] + 0.71516 * origRgba[oi + 1] + 0.07217 * origRgba[oi + 2];
        const d = l1 - l2;
        sumSq += d * d;
      }
    }
    return sumSq / Math.max(1, n);
  }
}
