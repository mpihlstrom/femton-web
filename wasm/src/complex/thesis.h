#pragma once
// Thesis methods (Max Pihlström, 2015: "Visual representation by triangulation"):
// - Khalimsky plane pixel-image mesh reconstruction (Sec 3.1, Fig 5)
// - Data Dependent Triangulation: Delaunay, SSC (eq 7), ASC (eq 9) with LOP (Sec 3.5) & NOP (Sec 3.6)
// - Vertex neighborhood feature measures: EM (eq 11), RM (eq 15), REM (eq 17)
// - Discrete surface flows: Umbrella (eq 18), DDT flow (Sec 3.10), Curvature flow (eq 19-20),
//   Anisotropic diffusion (Desbrun soft eq 24, Thresholded T(m, a, w) eq 25)
// - REM-guided mesh decimation via EPT (Sec 3.14, Fig 19)

#include <cstdint>
#include <vector>
#include "complex.h"

namespace thesis {

constexpr int SUBPIXEL_SCALE = 64; // 64 integer units per pixel for smooth sub-pixel flow motion

enum CostType {
    Cost_Delaunay = 0,
    Cost_SSC = 1,
    Cost_ASC = 2
};

enum OptProc {
    Opt_LOP = 0,
    Opt_NOP = 1
};

enum MeasureType {
    Measure_EM = 0,
    Measure_RM = 1,
    Measure_REM = 2
};

enum FlowType {
    Flow_Umbrella = 0,
    Flow_DDT = 1,
    Flow_Curvature = 2,
    Flow_Thresholded = 3,
    Flow_SoftAnisotropic = 4
};

struct DdtStats {
    int flips = 0;
    double cost_before = 0.0;
    double cost_after = 0.0;
};

struct FlowParams {
    FlowType flow_type = Flow_Umbrella;
    CostType ddt_cost = Cost_ASC;
    OptProc ddt_opt = Opt_LOP;
    MeasureType measure = Measure_REM;
    double step_size = 0.5;
    double color_scale = 1.0;
    double z_scale = 1.0;
    double threshold = 0.005;
    double sharpen_w = 0.0;
    double gamma = 4.0;
};

// Build a Khalimsky triangulation directly from an RGBA image (top-down row order).
Complex* build_khalimsky_mesh(const uint8_t* rgba, int width, int height, bool grayscale);

// Compute feature measure (EM / RM / REM) for every live node; stored in Node::w_.
// Returns max measure value across the mesh (useful for visualization normalization).
double compute_measures(Complex& com, MeasureType measure, double z_scale);

// Run DDT optimization (Delaunay, SSC, or ASC) using LOP or NOP.
DdtStats run_ddt(Complex& com, CostType cost, OptProc proc, double z_scale, int max_passes = 1);

// Execute a single explicit Euler step of the selected surface flow,
// moving vertices via EPT (Consec or Concur depending on com.move_mode).
// Returns number of vertices moved.
int step_flow(Complex& com, const FlowParams& params);

// Execute one pass of measure-guided mesh decimation via EPT (Consec or Concur).
// Collapses Floating vertices with measure < threshold (or shortest edge < min_edge_px)
// onto their nearest neighbor along the shortest incident edge.
// Returns number of collapsed vertices.
int step_decimate(Complex& com, MeasureType measure, double threshold, double min_edge_px, double z_scale);

} // namespace thesis
