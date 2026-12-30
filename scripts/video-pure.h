// Controlled comparison. A uses constant RGB over each pixel intersection.
// E uses the Center rows and bounded affine solver from Mesh Studio.
namespace pure {
bool enabled = false;
bool flat() { return enabled && !unified; }

double area(const observations::Row &r) {
    return r.w[0] + r.w[1] + r.w[2];
}

void mean(Face &f) {
    RGB sum{};
    double mass = 0;
    for (auto &row : f.rows) {
        double a = area(row);
        mass += a;
        for (int k = 0; k < 3; ++k)
            sum[k] += a * image[row.id][k];
    }
    if (mass <= 0) throw std::runtime_error("empty triangle");
    for (auto &c : sum) c /= mass;
    f.color.fill(sum);
}

// In A, the shared pixel residual is useful for measuring visible change,
// but regression must charge both sides separately wherever an edge cuts a pixel.
double error(const Face &f) {
    double sum = 0;
    for (auto &r : f.rows) {
        if (flat()) {
            double e = 0;
            for (int k = 0; k < 3; ++k) {
                double d = f.color[0][k] - image[r.id][k];
                e += d*d;
            }
            sum += area(r) * e;
        } else {
            sum += metric::norm2(residual[r.id]);
        }
    }
    return sum;
}
} // namespace pure
