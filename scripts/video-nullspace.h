// Secondary RGB objective in the null space of the pixel-centre observations.
// Work per channel, keeping the primary solver's actual predictions fixed.
namespace nullspace {
const bool enabled = std::getenv("VIDEO_NULLSPACE") != nullptr;
double dot(const RGB &a, const RGB &b) {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
double sum(const RGB &a) { return a[0]+a[1]+a[2]; }
RGB along(RGB x, const RGB &d, double t) {
    for (int i=0;i<3;i++) x[i]+=t*d[i];
    return x;
}
// The integrated Gram matrix, after dividing by area/12, is I + 11'.
double cost(const RGB &x,const RGB &b) {
    return dot(x,x)+sum(x)*sum(x)-2*dot(b,x);
}
RGB inverse(RGB v) {
    double s=sum(v)/4;
    for (auto &x:v) x-=s;
    return v;
}
RGB line(const RGB &x,const RGB &d,const RGB &b) {
    double lo=-unbounded,hi=unbounded;
    for(int i=0;i<3;i++) if(d[i]!=0) {
        double a=-x[i]/d[i], z=(1-x[i])/d[i];
        lo=std::max(lo,std::min(a,z));
        hi=std::min(hi,std::max(a,z));
    }
    if(lo>hi) return x; // infeasible candidate on a box face
    double t=(dot(d,b)-dot(d,x)-sum(d)*sum(x))/(dot(d,d)+sum(d)*sum(d));
    return along(x,d,std::clamp(t,lo,hi));
}
RGB plane(const RGB &x,const RGB &w,const RGB &b) {
    auto u=inverse(b),v=inverse(w);
    double target=dot(w,x);
    auto y=along(u,v,(target-dot(w,u))/dot(w,v));
    auto inside=[](RGB c) {
        return std::all_of(c.begin(),c.end(),[](double a){return a>=-1e-12 && a<=1+1e-12;});
    };
    if(inside(y)) return y;
    // The minimum is on an edge of the plane/cube intersection.
    RGB best=x;
    for(int i=0;i<3;i++) {
        int j=(i+1)%3,k=(i+2)%3;
        if(std::abs(w[j])<std::abs(w[k])) std::swap(j,k);
        if(w[j]==0) continue;
        for(double bound:{0.,1.}) {
            RGB a{},d{};
            a[i]=bound;
            a[j]=(target-w[i]*bound)/w[j];
            d[j]=-w[k]/w[j]; d[k]=1;
            auto p=line(a,d,b);
            if(inside(p) && cost(p,b)<cost(best,b)) best=p;
        }
    }
    return best;
}
void refine(Face &f) {
    // Collinearity is exact on the integer pixel grid, including >2 samples.
    if(f.rows.size()>2) {
        int a=f.rows.front().id, b=f.rows.back().id;
        for(auto &r:f.rows)
            if((b%W-a%W)*(r.id/W-a/W)!=(b/W-a/W)*(r.id%W-a%W)) return;
    }
    RGB rhs[3];
    auto surface=fit(f.p,false,rhs);
    if(f.rows.empty()) {
        std::copy_n(surface.c,3,f.color.begin());
        return;
    }
    auto w=f.rows.front().w, v=f.rows.back().w;
    RGB d{w[1]*v[2]-w[2]*v[1],w[2]*v[0]-w[0]*v[2],w[0]*v[1]-w[1]*v[0]};
    for(int k=0;k<3;k++) {
        RGB x{f.color[0][k],f.color[1][k],f.color[2][k]};
        auto y=f.rows.size()==1 ? plane(x,w,rhs[k]) : line(x,d,rhs[k]);
        for(int i=0;i<3;i++) y[i]=std::clamp(y[i],0.,1.);
        if(!(cost(y,rhs[k])<=cost(x,rhs[k])+1e-9)) throw std::runtime_error("surface loss increased");
        for(auto &r:f.rows)
            if(std::abs(dot(r.w,y)-dot(r.w,x))>1e-9) throw std::runtime_error("point prediction changed");
        for(int i=0;i<3;i++) f.color[i][k]=y[i];
    }
}
}
