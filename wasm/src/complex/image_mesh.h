#pragma once

#include <cstdint>
#include "complex/complex.h"

namespace image_mesh {

// Construct a Khalimsky triangulation from a W x H RGBA pixel image.
// The mesh has (W + 1) x (H + 1) grid vertices so that every pixel (px, py)
// becomes a quad split into 2 triangles (with alternating Khalimsky diagonal
// (px + py) & 1), where all 6 half-edges of the two triangles carry that
// pixel's color. Zooming in therefore looks like crisp nearest-neighbor
// pixels, while each triangle retains 3 independent half-edge colors ready
// for Principle of Visual Retention linear interpolation during flips.
Complex* build_khalimsky_pixel_mesh(const uint8_t* rgba, int W, int H);

} // namespace image_mesh
