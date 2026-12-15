#include "state.h"
#include "common/common.h"
#include "camera.h"
#include <iomanip>
#include <sstream>
#include <iostream>
#include <cstring>
#include "util.h"

#include "globals.h"

bool State::export_to(Complex const& cmplx, std::string file) {
    State state(cmplx);
    return state.export_to(file);
}

Complex* State::load_from(std::string file) {
	State state;
    if(state.import_from(file)) {
        return state.load();
	}
    return 0;
}

State::State(std::string const& file) {
    import_from(file);
}

State::State(Complex const& cmplx) {
    save(cmplx);
}

void State::save(Complex const& cmplx) {

	//used to associate each node's memory address with the node's index in the list
    std::unordered_map<Node*, uint32_t> node_index_map;
    std::unordered_map<Tri*, uint32_t> trigon_index_map; //same for trigons

	//complex.waste(); //Not necessary.

	nodes.clear();
    nodes.reserve(cmplx.nodes.size()); //potentially dead nodes also counted
	trigons.clear();
    trigons.reserve(cmplx.trigons.size()); //potentially dead trigons also counted
    edge_colors.clear();
    edge_colors.reserve(cmplx.trigons.size());
    edge_shifts.clear();
    if (cmplx.torus_mode) edge_shifts.reserve(cmplx.trigons.size());

	//set up trigon address-index map first
	uint32_t index = 0;
    for(Trigons::const_iterator i = cmplx.trigons.begin(); i != cmplx.trigons.end(); ++i) {
		Tri* t = *i;
		if(t->status == Tri::Dead) continue;
		trigon_index_map[t] = index;
		++index;
	}

	//write node and set up address-index map
	index = 0;
    for(Nodes::const_iterator i = cmplx.nodes.begin(); i != cmplx.nodes.end(); ++i) {
        Node& n = **i;
        if(n.status == Node::Dead) continue;
        node_index_map[&n] = index;
        Edge* e = n.entry();
        nodes.push_back(File::Node(n.cp.x, n.cp.y, n.pp.x, n.pp.y, (uint8_t)n.type, trigon_index_map[(n.entry())->t], (uint8_t)e->t->label(e), n.color.to32(), n.w_, n.contrast));
		++index;
	}

	index = 0;
    for(Trigons::const_iterator i = cmplx.trigons.begin(); i != cmplx.trigons.end(); ++i) {
		Tri& t = **i;
		if(t.status == Tri::Dead) continue;

		uint32_t aji, bji, cji;
		Tri::Label ajl, bjl, cjl;

		aji = bji = cji = -1; //default
		ajl = bjl = cjl = Tri::None; //default

		if(t.a.j) {
			aji = trigon_index_map[t.a.j->t];
			ajl = t.a.j->t->label(t.a.j);

		}
		if(t.b.j) {
			bji = trigon_index_map[t.b.j->t];
			bjl = t.b.j->t->label(t.b.j);
		}
		if(t.c.j) {
			cji = trigon_index_map[t.c.j->t];
			cjl = t.c.j->t->label(t.c.j);
		}

        trigons.push_back(File::Tri(index, t.type, t.color.to32(),
                node_index_map[t.a.n], node_index_map[t.b.n], node_index_map[t.c.n],
                aji, bji, cji,
                ajl, bjl, cjl,
                t.a.w, t.b.w, t.c.w));
        edge_colors.push_back(File::EdgeColors(t.a.c.to32(), t.b.c.to32(), t.c.c.to32()));
        if (cmplx.torus_mode) {
            edge_shifts.push_back(File::EdgeShifts(t.a.sx, t.a.sy, t.b.sx, t.b.sy, t.c.sx, t.c.sy));
        }
		++index;
	}

    header = File::Header(cmplx.torus_mode ? 5 : 4, (uint32_t)nodes.size(), (uint32_t)trigons.size(), cmplx._canvas);

    ready_to_load = true;
}

Complex* State::load() {

    if(!ready_to_load) return 0;

    Complex* cmplx = new Complex();

    // Upscale legacy low-Units .qua files by an exact integer factor so all scenes
    // have high subpixel precision (>= Complex::Units = 262,144 half-canvas) with zero rounding error.
    int64_t max_half = std::max(header.canvas.x, header.canvas.y);
    int64_t up = (max_half > 0 && max_half < cmplx->Units)
        ? ((cmplx->Units + max_half - 1) / max_half)
        : 1;
    cmplx->_canvas = header.canvas * up;
    if (header.version >= 5) {
        cmplx->torus_mode = true;
        cmplx->period_x = 2 * cmplx->_canvas.x;
        cmplx->period_y = 2 * cmplx->_canvas.y;
    } else {
        cmplx->torus_mode = false;
        cmplx->period_x = 0;
        cmplx->period_y = 0;
    }

	//associate each node's index with the node's memory address in the list
    std::vector<Node*> index_node_map(header.num_nodes);
    std::vector<Tri*> index_trigon_map(header.num_trigons);

	for(uint32_t i = 0; i < header.num_nodes; ++i) {
        File::Node const& fn = nodes[i];
        Node* n = new Node(Vec2i(fn.x * up, fn.y * up), (Node::Type)fn.type, Col(fn.color));
        n->pp = Vec2i(fn.px * up, fn.py * up);
        n->w_ = fn.w;
        n->contrast = fn.ctrst;
        cmplx->nodes.push_back(n);
        index_node_map[i] = n;
	}

	for(uint32_t i = 0; i < header.num_trigons; ++i) {
        File::Tri const& ft = trigons[i];
        Tri* t = new Tri(index_node_map[ft.node_a], index_node_map[ft.node_b], index_node_map[ft.node_c], (Tri::Type)ft.type, Col(ft.color));
        if (header.version >= 4 && i < edge_colors.size()) {
            t->a.c = Col(edge_colors[i].ac);
            t->b.c = Col(edge_colors[i].bc);
            t->c.c = Col(edge_colors[i].cc);
        }
        if (header.version >= 5 && i < edge_shifts.size()) {
            t->a.sx = edge_shifts[i].asx; t->a.sy = edge_shifts[i].asy;
            t->b.sx = edge_shifts[i].bsx; t->b.sy = edge_shifts[i].bsy;
            t->c.sx = edge_shifts[i].csx; t->c.sy = edge_shifts[i].csy;
        }
        cmplx->trigons.push_back(t);
        index_trigon_map[i] = t;
	}

	//link trigons with its adjacent trigons
	for(uint32_t i = 0; i < header.num_trigons; ++i) {
		Tri& t = *index_trigon_map[i];
        File::Tri& ft = trigons[i];
        t.a.j = ft.aj_index == (uint32_t)-1? 0 : index_trigon_map[ft.aj_index]->edge((Tri::Label)ft.aj_label);
        t.b.j = ft.bj_index == (uint32_t)-1? 0 : index_trigon_map[ft.bj_index]->edge((Tri::Label)ft.bj_label);
        t.c.j = ft.cj_index == (uint32_t)-1? 0 : index_trigon_map[ft.cj_index]->edge((Tri::Label)ft.cj_label);

        t.a.w = ft.aw;
        t.b.w = ft.bw;
        t.c.w = ft.cw;
    }

	//link the nodes' entry edges
	for(uint32_t i = 0; i < header.num_nodes; ++i) {
		Node& n = *index_node_map[i];
        File::Node filenode = nodes[i];
		n.setentry(index_trigon_map[filenode.entry_ti]->edge((Tri::Label)filenode.entry_label));
	}

    std::vector<Tri*> ts;
    for(auto t : cmplx->ts)
        ts.push_back(t);
    if(ts.size() > 0) cmplx->cola = ts[0]->color;
    if(ts.size() > 1) cmplx->colb = ts[1]->color;
    if(ts.size() > 3) cmplx->colc = ts[3]->color;

    return cmplx;
}

bool State::import_from_memory(const uint8_t* data, size_t len) {
    if (!data || len < sizeof(File::Header)) return false;
    std::memcpy(&header, data, sizeof(File::Header));
    size_t nodes_bytes = static_cast<size_t>(header.num_nodes) * sizeof(File::Node);
    size_t tris_bytes  = static_cast<size_t>(header.num_trigons) * sizeof(File::Tri);
    if (len < sizeof(File::Header) + nodes_bytes + tris_bytes) return false;

    nodes.resize(header.num_nodes);
    trigons.resize(header.num_trigons);
    edge_colors.clear();
    edge_shifts.clear();
    if (nodes_bytes > 0)
        std::memcpy(nodes.data(), data + sizeof(File::Header), nodes_bytes);
    if (tris_bytes > 0)
        std::memcpy(trigons.data(), data + sizeof(File::Header) + nodes_bytes, tris_bytes);
    size_t offset = sizeof(File::Header) + nodes_bytes + tris_bytes;
    if (header.version >= 4) {
        size_t ec_bytes = static_cast<size_t>(header.num_trigons) * sizeof(File::EdgeColors);
        if (len >= offset + ec_bytes) {
            edge_colors.resize(header.num_trigons);
            if (ec_bytes > 0)
                std::memcpy(edge_colors.data(), data + offset, ec_bytes);
            offset += ec_bytes;
        }
    }
    if (header.version >= 5) {
        size_t es_bytes = static_cast<size_t>(header.num_trigons) * sizeof(File::EdgeShifts);
        if (len >= offset + es_bytes) {
            edge_shifts.resize(header.num_trigons);
            if (es_bytes > 0)
                std::memcpy(edge_shifts.data(), data + offset, es_bytes);
        }
    }

    return ready_to_load = true;
}

bool State::export_to_memory(std::vector<uint8_t>& out) const {
    if (!ready_to_load) return false;
    size_t nodes_bytes = nodes.size() * sizeof(File::Node);
    size_t tris_bytes  = trigons.size() * sizeof(File::Tri);
    size_t ec_bytes    = (header.version >= 4 && edge_colors.size() == trigons.size())
                         ? edge_colors.size() * sizeof(File::EdgeColors)
                         : 0;
    size_t es_bytes    = (header.version >= 5 && edge_shifts.size() == trigons.size())
                         ? edge_shifts.size() * sizeof(File::EdgeShifts)
                         : 0;
    out.resize(sizeof(File::Header) + nodes_bytes + tris_bytes + ec_bytes + es_bytes);
    size_t offset = 0;
    std::memcpy(out.data() + offset, &header, sizeof(File::Header)); offset += sizeof(File::Header);
    if (nodes_bytes > 0) { std::memcpy(out.data() + offset, nodes.data(), nodes_bytes); offset += nodes_bytes; }
    if (tris_bytes > 0)  { std::memcpy(out.data() + offset, trigons.data(), tris_bytes); offset += tris_bytes; }
    if (ec_bytes > 0)    { std::memcpy(out.data() + offset, edge_colors.data(), ec_bytes); offset += ec_bytes; }
    if (es_bytes > 0)    { std::memcpy(out.data() + offset, edge_shifts.data(), es_bytes); offset += es_bytes; }
    return true;
}

Complex* State::load_from_memory(const uint8_t* data, size_t len) {
    State state;
    if (state.import_from_memory(data, len)) {
        return state.load();
    }
    return nullptr;
}

bool State::export_to_memory(Complex const& cmplx, std::vector<uint8_t>& out) {
    State state(cmplx);
    return state.export_to_memory(out);
}

bool State::export_to(std::string const& filename) {

    if(!ready_to_load) return false;

    std::ofstream outfile(filename, std::ofstream::binary);
    if(!outfile.is_open()) {
        std::cout << "Could not open file \"" << filename << "\"" << std::endl;
		return false;
	}

    outfile.write((char*)&header, sizeof(header));
    outfile.write((char*)&nodes[0], sizeof(File::Node)*nodes.size());
    outfile.write((char*)&trigons[0], sizeof(File::Tri)*trigons.size());
    if (header.version >= 4 && edge_colors.size() == trigons.size() && !edge_colors.empty()) {
        outfile.write((char*)&edge_colors[0], sizeof(File::EdgeColors)*edge_colors.size());
    }
    if (header.version >= 5 && edge_shifts.size() == trigons.size() && !edge_shifts.empty()) {
        outfile.write((char*)&edge_shifts[0], sizeof(File::EdgeShifts)*edge_shifts.size());
    }

    return true;
}

bool State::import_from(std::string const& filename) {

    std::ifstream infile(filename, std::ifstream::binary);
	infile.read((char*)&header, sizeof(header));
	if(!infile.is_open()) return false;

	nodes.resize(header.num_nodes);
	trigons.resize(header.num_trigons);
    edge_colors.clear();
    edge_shifts.clear();

    //This data is read into a buffer as it will be used multiple times in different iterations.
    infile.read((char*)&nodes[0], sizeof(File::Node)*header.num_nodes);
    infile.read((char*)&trigons[0], sizeof(File::Tri)*header.num_trigons);
    if (header.version >= 4 && header.num_trigons > 0) {
        edge_colors.resize(header.num_trigons);
        infile.read((char*)&edge_colors[0], sizeof(File::EdgeColors)*header.num_trigons);
    }
    if (header.version >= 5 && header.num_trigons > 0) {
        edge_shifts.resize(header.num_trigons);
        infile.read((char*)&edge_shifts[0], sizeof(File::EdgeShifts)*header.num_trigons);
    }
	
    return ready_to_load = true;
}
