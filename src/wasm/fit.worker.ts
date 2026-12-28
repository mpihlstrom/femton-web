import { FemtonEngine } from './engine';

self.onmessage = async ({ data }) => {
  const { baseUrl, rgba, width, height, cell, steps } = data;
  try {
    const engine = await FemtonEngine.create(baseUrl);
    const bytes = engine.fitImage(rgba, width, height, cell, steps, (step, triangles) => {
      self.postMessage({ step, triangles });
    });
    self.postMessage({ bytes }, { transfer: [bytes.buffer] });
  } catch (error) {
    self.postMessage({ error: String(error) });
  }
};
