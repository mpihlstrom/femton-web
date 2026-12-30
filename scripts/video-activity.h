// Restrict optional optimization to the support of changed source pixels.
// A face is the smallest indivisible color patch. Moving a vertex or
// collapsing it edits its whole star, including adjacent unchanged faces.
namespace activity {
std::vector<unsigned char> previous, changed;
bool enabled = false;

void update(const std::vector<unsigned char> &data) {
    if (!previous.empty()) {
        changed.resize(W*H);
        for (int i=0; i<W*H; ++i)
            changed[i] = !std::equal(data.begin()+3*i, data.begin()+3*i+3, previous.begin()+3*i);
        enabled = true;
    }
    previous = data;
}

bool face(const Face &f) {
    if (!enabled)
        return true;
    for (auto &row : f.rows)
        if (changed[row.id])
            return true;
    return false;
}

bool triangle(Tri *t) {
    return !enabled || face(current(&t->a));
}

bool star(Node *node) {
    if (!enabled)
        return true;
    for (auto e : *node)
        if (triangle(e->t))
            return true;
    return false;
}
} // namespace activity
