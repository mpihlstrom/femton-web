#pragma once

#include <cstdint>
#include "complex/complex.h"

namespace image_mesh {

// Construct a Khalimsky triangulation from a W x H RGBA pixel image.
//   mode == 0 (PixelQuads):
//     W x H pixel quads ((W + 1) x (H + 1) nodes); all 6 half-edges of pixel (px, py)
//     carry pixel(px, py) so Edge::c has sharp pixel boundaries immediately at Iter 0.
//   mode == 1 (PixelCenters):
//     (W + 1) x (H + 1) cells ((W + 2) x (H + 2) nodes); interior nodes (1..W, 1..H) sit
//     at pixel centers with Node::color = pixel(gx-1, gy-1) and Edge::c = e->n->color,
//     so Node rendering and Edge rendering are identical at Iter 0.
enum ImageMeshMode {
    PixelQuads = 0,
    PixelCenters = 1
};

Complex* build_khalimsky_pixel_mesh(const uint8_t* rgba, int W, int H, int mode = PixelQuads,
                                    int targetWidth = 0, int targetHeight = 0, bool alignPixels = false);

} // namespace image_mesh
