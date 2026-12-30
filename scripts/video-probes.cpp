// Emit the same triangles and admissible diagonal trials for each observation
// model. video-probes.py reads these native arrays from stdout on the same host.
#include "complex/image_observations.h"
#include "state.h"
#include <iostream>

template<class T> void send(const T &v) {
    std::cout.write(reinterpret_cast<const char *>(&v), sizeof(v));
}

void face(Edge *e, Points p) {
    observations::Face f(e, p, true);
    for (auto v : p) {
        send(v.x);
        send(v.y);
    }
    send(int(f.rows.size()));
    for (auto &row : f.rows) {
        send(row.id);
        send(row.w);
        send(int(observations::ownsCenter(p, row.id)));
    }
}

int main(int argc, char **argv) {
    if (argc != 4) return 1;
    Tri::Cross::Root::init_mpzs();
    view = new Camera();
    W = std::stoi(argv[1]);
    H = std::stoi(argv[2]);
    observations::model = observations::Average;
    com = State::load_from(argv[3]);
    if (!com) return 2;
    unit = 2. * com->canvas().x / W;
    std::unordered_map<Tri *, int> index;
    int count = 0;
    for (auto t : com->ts) index.emplace(t, count++);
    send(count);
    for (auto t : com->ts) face(&t->a, corners(t));
    for (auto t : com->ts)
        for (auto e : *t) {
            if (!e->first_half() || jpadding(e)) continue;
            Edge *j = e->j;
            Vec2 a = pos(e->n), b = pos(j->n), c = pos(e->prv->n), d = pos(j->prv->n);
            if (cross({a,d,c}) < 3 || cross({b,c,d}) < 3) continue;
            send(index.at(t));
            send(index.at(j->t));
            face(e, {a,d,c});
            face(j, {b,c,d});
        }
    delete com;
}
