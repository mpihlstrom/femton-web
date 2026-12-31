// These tests operate on the mesh alone. The caller supplies the colour
// and velocity fields. In particular, no test needs access to a raster.
namespace attributeRule {
struct Color {
    static constexpr int size=3;
    static RGB value(Edge *e) {
        RGB a;
        e->c.to_metric(a[0],a[1],a[2]);
        for(auto &x:a) x*=Col::metric_scale();
        return a;
    }
    static double scale() { return .01*com->color_z_q*com->ev_quant/unit; }
};
struct Motion {
    static constexpr int size=2;
    static RGB value(Edge *e) { return {e->motion.x,e->motion.y,0}; }
    static double scale() { return 1.; }
};
inline RGB diff(RGB a,RGB b) {
    for(int k=0;k<3;k++) a[k]-=b[k];
    return a;
}
template<class Field>
bool jumps(Node *n,double limit) {
    for(auto e:*n) {
        auto a=diff(Field::value(e),Field::value(e->j->nxt));
        auto b=diff(Field::value(e->nxt),Field::value(e->j));
        if(metric::norm2(a)>limit*limit ||
           metric::norm2(a)+std::inner_product(a.begin(),a.end(),b.begin(),0.)+metric::norm2(b)>3*limit*limit)
            return false;
    }
    return true;
}
inline double weight(Edge *e) { return double(e->t->area())+double(e->sprv()->t->area()); }
template<class Field>
bool centered(Node *n,double limit) {
    RGB avg{};
    double mass=0;
    for(auto e:*n) {
        auto v=Field::value(e);
        double w=weight(e);
        mass+=w;
        for(int k=0;k<Field::size;k++) avg[k]+=w*v[k];
    }
    for(auto &x:avg) x/=mass;
    for(auto e:*n) if(metric::norm2(diff(Field::value(e),avg))>limit*limit) return false;
    return true;
}
template<class Field>
bool smooth(Node *n) {
    auto normal=[](Edge *e,int k) {
        auto a=Field::value(e), b=Field::value(e->nxt), c=Field::value(e->prv);
        Vec3 u(pos(e->nxt->n)-pos(e->n), (b[k]-a[k])*Field::scale());
        Vec3 v(pos(e->prv->n)-pos(e->n), (c[k]-a[k])*Field::scale());
        auto r=u^v;
        return r/r.length();
    };
    for(int k=0;k<Field::size;k++) {
        Vec3 sum(0.);
        std::vector<Vec3> rays;
        for(auto e:*n) {
            Vec3 v=normal(e,k)+normal(e->sprv(),k);
            if(!(v.length()>1e-12)) return false;
            v=v/v.length();
            rays.push_back(v);
            sum+=v*weight(e);
        }
        if(!(sum.length()>1e-12)) return false;
        Vec3 avg=sum/sum.length();
        for(auto v:rays) if(v.dot(avg)<com->merge_cos_thresh) return false;
    }
    return true;
}
}
