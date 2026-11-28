#pragma once

#include <unordered_map>
#include <sstream>
#include <vector>
#include <cstdint>

#include "camera.h"
#include "complex/complex.h"
#include "tool/tools.h"

extern Camera* view;
extern Complex* com;

extern Void void_selection;

extern Size init_scr_sz;
extern Size scr_sz;
extern double pixelratio;

extern Vec2 cursor;
extern Tool* mousetool;
extern Brush brush;
extern Cameratool cameratool;
extern Selecttool selecttool;
extern Colorpicker colorpicker;

extern std::unordered_map<unsigned int, Class const*> selectable;

extern unsigned int gid;

extern bool interpolate_move;
extern double manual_curt;
extern bool set_buffers;
extern bool mesh_dirty;

extern Col brush_color;

extern std::stringstream debug_strstr;

// Host-provided FBO readback state for Brush::blend, Colorpicker, and Selecttool
extern std::vector<uint8_t> g_blend_rgba;
extern int g_blend_w;
extern int g_blend_h;

extern uint32_t g_pick_id;
extern Vec2 g_pick_coord;
extern Col g_pick_color;

void set_tool(Tool* mt);
void request_redraw();
