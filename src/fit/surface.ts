import { createProgram } from '../renderer/gl';
import type { Frame } from './protocol';

// The .qua stores a separate 8-bit RGB value at every triangle corner.
// Interpolate those values directly at display resolution, as in Edge view.
export function surfacePreview(canvas: HTMLCanvasElement) {
  const gl = canvas.getContext('webgl2', { alpha: false, antialias: false, depth: false });
  if (!gl) return null;
  const program = createProgram(gl, `#version 300 es
    layout(location=0) in vec2 xy;
    layout(location=1) in vec3 rgb;
    uniform vec2 size;
    out vec3 color;
    void main() {
      gl_Position = vec4((xy / size - 0.5) * vec2(2., -2.), 0., 1.);
      color = rgb;
    }`, `#version 300 es
    precision highp float;
    in vec3 color;
    out vec4 result;
    void main() { result = vec4(color, 1.); }`);
  gl.useProgram(program);
  const size = gl.getUniformLocation(program, 'size');
  const positions = gl.createBuffer(), colors = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, positions);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
  gl.enableVertexAttribArray(0);
  gl.bindBuffer(gl.ARRAY_BUFFER, colors);
  gl.vertexAttribPointer(1, 3, gl.UNSIGNED_BYTE, true, 0, 0);
  gl.enableVertexAttribArray(1);
  return (frame: Frame, width: number, height: number) => {
    const w = Math.max(1, Math.round(canvas.clientWidth * devicePixelRatio));
    const h = Math.max(1, Math.round(canvas.clientHeight * devicePixelRatio));
    if (canvas.width !== w || canvas.height !== h) {
      canvas.width = w;
      canvas.height = h;
    }
    gl.viewport(0, 0, w, h);
    gl.uniform2f(size, width, height);
    gl.bindBuffer(gl.ARRAY_BUFFER, positions);
    gl.bufferData(gl.ARRAY_BUFFER, frame.xy, gl.STREAM_DRAW);
    gl.bindBuffer(gl.ARRAY_BUFFER, colors);
    gl.bufferData(gl.ARRAY_BUFFER, frame.cornerRGB, gl.STREAM_DRAW);
    gl.drawArrays(gl.TRIANGLES, 0, frame.xy.length / 2);
  };
}
