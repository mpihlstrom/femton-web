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
    if (cmplx.zoom && (cmplx.octaves != 1 || cmplx.zoomSide != 20))
        zoomData = {uint8_t(cmplx.octaves), uint8_t(cmplx.zoomSide)};
    edge_colors.reserve(cmplx.trigons.size());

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
        if (!zoomData.empty()) zoomData.push_back(n.octave);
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
        if (cmplx.zoom) periods.push_back({t.a.shift.level, 0, t.b.shift.level, 0});
        else if (cmplx.periodic) periods.push_back({t.a.shift.offset.x, t.a.shift.offset.y, t.b.shift.offset.x, t.b.shift.offset.y});
        edge_colors.push_back(File::EdgeColors(t.a.c.to32(), t.b.c.to32(), t.c.c.to32()));
		++index;
	}

    header = File::Header(!zoomData.empty() ? 7 : cmplx.zoom ? 6 : cmplx.periodic ? 5 : 4, (uint32_t)nodes.size(), (uint32_t)trigons.size(), cmplx._canvas);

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

	//associate each node's index with the node's memory address in the list
    std::vector<Node*> index_node_map(header.num_nodes);
    std::vector<Tri*> index_trigon_map(header.num_trigons);

	for(uint32_t i = 0; i < header.num_nodes; ++i) {
        File::Node const& fn = nodes[i];
        Node* n = new Node(Vec2i(fn.x * up, fn.y * up), (Node::Type)fn.type, Col(fn.color));
        n->pp = Vec2i(fn.px * up, fn.py * up);
        if (header.version == 7) n->octave = zoomData[2 + i];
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

        if (header.version >= 5) {
            if (header.version >= 6) {
                t.a.shift.level = periods[i].abx;
                t.b.shift.level = periods[i].bcx;
            } else {
                t.a.shift = Vec2i(periods[i].abx, periods[i].aby) * up;
                t.b.shift = Vec2i(periods[i].bcx, periods[i].bcy) * up;
            }
            t.c.shift = (t.a.shift + t.b.shift) * -1;
        }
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

    if (header.version >= 5) {
        cmplx->periodic = true;
        cmplx->zoom = header.version >= 6;
        if (header.version == 7) {
            cmplx->octaves = zoomData[0];
            cmplx->zoomSide = zoomData[1];
        }
        if (!cmplx->validPeriodic()) {
            delete cmplx;
            return nullptr;
        }
    }
    return cmplx;
}

bool State::import_from_memory(const uint8_t* data, size_t len) {
    if (!data || len < sizeof(File::Header)) return false;
    std::memcpy(&header, data, sizeof(File::Header));
    periods.clear();
    zoomData.clear();
    if (header.version > 7) return false;
    if (header.version >= 5) {
        uint64_t required = sizeof(header) + uint64_t(header.num_nodes) * sizeof(File::Node)
            + uint64_t(header.num_trigons) * (sizeof(File::Tri) + sizeof(File::EdgeColors) + sizeof(Periods));
        if (header.version == 7) required += uint64_t(header.num_nodes) + 2;
        if (required != len || !header.num_nodes || header.num_trigons != 2 * header.num_nodes) return false;
    }
    size_t nodes_bytes = static_cast<size_t>(header.num_nodes) * sizeof(File::Node);
    size_t tris_bytes  = static_cast<size_t>(header.num_trigons) * sizeof(File::Tri);
    if (len < sizeof(File::Header) + nodes_bytes + tris_bytes) return false;

    if (header.num_nodes > len / sizeof(File::Node) || header.num_trigons > len / sizeof(File::Tri)) return false;
    nodes.resize(header.num_nodes);
    trigons.resize(header.num_trigons);
    edge_colors.clear();
    if (nodes_bytes > 0)
        std::memcpy(nodes.data(), data + sizeof(File::Header), nodes_bytes);
    if (tris_bytes > 0)
        std::memcpy(trigons.data(), data + sizeof(File::Header) + nodes_bytes, tris_bytes);
    if (header.version >= 4) {
        size_t ec_bytes = static_cast<size_t>(header.num_trigons) * sizeof(File::EdgeColors);
        if (len >= sizeof(File::Header) + nodes_bytes + tris_bytes + ec_bytes) {
            edge_colors.resize(header.num_trigons);
            if (ec_bytes > 0)
                std::memcpy(edge_colors.data(), data + sizeof(File::Header) + nodes_bytes + tris_bytes, ec_bytes);
        }
    }

    if (header.version >= 5) {
        size_t pos = sizeof(header) + nodes_bytes + tris_bytes + edge_colors.size() * sizeof(File::EdgeColors);
        if (header.version == 7) {
            len -= nodes.size() + 2;
            zoomData.assign(data + len, data + len + nodes.size() + 2);
            if (zoomData[0] < 1 || zoomData[0] > 8 || zoomData[1] < 4 || zoomData[1] > 64) return false;
            for (size_t i = 2; i < zoomData.size(); ++i)
                if (zoomData[i] >= zoomData[0]) return false;
        }
        if (edge_colors.size() != trigons.size() || len - pos != trigons.size() * sizeof(Periods)) return false;
        periods.resize(trigons.size());
        std::memcpy(periods.data(), data + pos, len - pos);
        // Bound geometry before integer area calculations and tile enumeration.
        const int64_t w = header.canvas.x, h = header.canvas.y;
        if (w <= 0 || h <= 0 || w > (1LL << 25) || h > (1LL << 25)) return false;
        auto bounded = [](int64_t x, int64_t half) { return x >= -8 * half && x <= 8 * half; };
        for (const auto& p : periods)
            if (!bounded(p.abx, w) || !bounded(p.aby, h) ||
                !bounded(p.bcx, w) || !bounded(p.bcy, h)) return false;
        if (header.version >= 6) {
            if (w != h || w > (1LL << 20)) return false;
            for (const auto& p : periods)
                if (p.aby || p.bcy || std::abs(p.abx) > 2 || std::abs(p.bcx) > 2 ||
                    std::abs(p.abx + p.bcx) > 2) return false;
        }
        // Check all indices before following adjacency pointers in load().
        auto validEdge = [&](uint32_t i, uint8_t label) {
            return i < trigons.size() && label >= Tri::A && label <= Tri::C;
        };
        for (const auto& n : nodes)
            if (n.type != Node::Floating || !validEdge(n.entry_ti, n.entry_label) ||
                n.x < -w || n.x >= w || n.y < -h || n.y >= h ||
                !bounded(n.px, w) || !bounded(n.py, h)) return false;
        for (const auto& t : trigons)
            if (t.type != Tri::Regular || t.node_a >= nodes.size() || t.node_b >= nodes.size() ||
                t.node_c >= nodes.size() || !validEdge(t.aj_index, t.aj_label) ||
                !validEdge(t.bj_index, t.bj_label) || !validEdge(t.cj_index, t.cj_label)) return false;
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
    size_t pos = sizeof(File::Header) + nodes_bytes + tris_bytes + ec_bytes;
    out.resize(pos + periods.size() * sizeof(Periods));
    out.insert(out.end(), zoomData.begin(), zoomData.end());
    if (!periods.empty()) std::memcpy(out.data() + pos, periods.data(), periods.size() * sizeof(Periods));
    std::memcpy(out.data(), &header, sizeof(File::Header));
    if (nodes_bytes > 0)
        std::memcpy(out.data() + sizeof(File::Header), nodes.data(), nodes_bytes);
    if (tris_bytes > 0)
        std::memcpy(out.data() + sizeof(File::Header) + nodes_bytes, trigons.data(), tris_bytes);
    if (ec_bytes > 0)
        std::memcpy(out.data() + sizeof(File::Header) + nodes_bytes + tris_bytes, edge_colors.data(), ec_bytes);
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

    std::vector<uint8_t> bytes;
    if (!export_to_memory(bytes)) return false;
    return bool(outfile.write(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

bool State::import_from(std::string const& filename) {
    std::ifstream input(filename, std::ios::binary);
    if (!input) return false;
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
    return import_from_memory(bytes.data(), bytes.size());
}
