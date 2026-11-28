#include "globals.h"
#include "state.h"

Complex* com = nullptr;
Camera* view = nullptr;

Void void_selection;

Size init_scr_sz(800, 800);
Size scr_sz(800, 800);
double pixelratio = 1.0;

Vec2 cursor;
Tool* mousetool = nullptr;

Brush brush;
Cameratool cameratool;
Selecttool selecttool;
Colorpicker colorpicker;

std::unordered_map<unsigned int, Class const*> selectable;

unsigned int gid = 0;

bool interpolate_move = true;
double manual_curt = 1.0;
bool set_buffers = true;
bool mesh_dirty = true;

Col brush_color(1.0, 1.0, 1.0, 1.0);

std::stringstream debug_strstr;

std::vector<uint8_t> g_blend_rgba;
int g_blend_w = 0;
int g_blend_h = 0;

uint32_t g_pick_id = 0;
Vec2 g_pick_coord(0.3333, 0.3333);
Col g_pick_color(1.0, 1.0, 1.0, 1.0);

bool Tool::left = false;
bool Tool::right = false;

void request_redraw() {
    mesh_dirty = true;
}

void set_tool(Tool* mt) {
    if (mousetool) mousetool->reset();
    mousetool = mt;
    request_redraw();
}
