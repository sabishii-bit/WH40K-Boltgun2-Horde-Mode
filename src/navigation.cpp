#include "navigation.hpp"
#include "surfaces.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <ostream>
#include <set>
#include <stdexcept>

namespace bg {
bool collidable(std::string_view name) {
    if (name.starts_with("M_GodRay") || name.starts_with("OG_Cube_corner")) return false;
    if (name.find("Door")!=name.npos && name.find("Doorway")==name.npos) return false;
    for (auto piece:{"Plane","Decal","Purity","ShellSmall","SkullE","Rubble",
                     "Paper","Chain","Candle","Banner","GearSmall","Parchment","PipeSmall"})
        if (name.find(piece)!=name.npos) return false;
    return true;
}

namespace {
constexpr int spacing=160;
constexpr float radius=39.f, step=46.f, height=178.f;
struct Point {
    float x,y,z;
    Point operator+(Point b) const { return {x+b.x,y+b.y,z+b.z}; }
    Point operator-(Point b) const { return {x-b.x,y-b.y,z-b.z}; }
    Point operator*(float scale) const { return {x*scale,y*scale,z*scale}; }
    float dot(Point b) const { return x*b.x+y*b.y+z*b.z; }
};

std::array<Point,3> rotation(const Placement& p) {
    constexpr auto rad=std::numbers::pi_v<float>/180;
    const float cp=std::cos(p.pitch*rad),sp=std::sin(p.pitch*rad);
    const float cy=std::cos(p.yaw*rad),sy=std::sin(p.yaw*rad);
    const float cr=std::cos(p.roll*rad),sr=std::sin(p.roll*rad);
    return {Point{cp*cy,cp*sy,sp},Point{sr*sp*cy-cr*sy,sr*sp*sy+cr*cy,-sr*cp},
            Point{-cr*sp*cy-sr*sy,sr*cy-cr*sp*sy,cr*cp}};
}

struct Solid {
    Point center;
    std::array<Point,3> axes;
    std::array<float,3> extent,expanded;
    float dx=0,dy=0;

    explicit Solid(const Placement& p) : center{p.x,p.y,p.z}, axes(rotation(p)),
                                         extent{50*p.sx,50*p.sy,50*p.sz} {
        for (int i=0;i<3;i++) {
            const Point a=axes[i];
            dx+=extent[i]*std::abs(a.x);
            dy+=extent[i]*std::abs(a.y);
            // Enlarge each slab by the projection of a standing cylinder.
            expanded[i]=extent[i]+radius*std::hypot(a.x,a.y)+.5f*(height-step)*std::abs(a.z);
        }
    }

    // Clip a line to the three pairs of parallel box faces.
    bool hit(Point origin,Point direction,const std::array<float,3>& sizes,
             float lo,float& hi,float& normal_z) const {
        const auto local=origin-center;
        for (int i=0;i<3;i++) {
            const float s=axes[i].dot(local),v=axes[i].dot(direction);
            if (std::abs(v)<1e-6f) {
                if (std::abs(s)>sizes[i]+.01f) return false;
                continue;
            }
            const float a=(-sizes[i]-s)/v,b=(sizes[i]-s)/v;
            lo=std::max(lo,std::min(a,b));
            if (const float top=std::max(a,b);top<hi) {
                hi=top;
                normal_z=std::abs(axes[i].z);
            }
            if (lo>hi) return false;
        }
        return true;
    }
    bool floor(float x,float y,float& z) const {
        if (std::abs(x-center.x)>dx+.01f || std::abs(y-center.y)>dy+.01f) return false;
        float nz=0;
        z=100000;
        return hit({x,y,0},{0,0,1},extent,-100000,z,nz) && nz>.75f;
    }
    bool obstructs(Point a,Point b) const {
        auto direction=b-a;
        a.z+=.5f*(height+step);
        float end=1,unused=0;
        return hit(a,direction,expanded,0,end,unused);
    }
};

// Boxes find potential floors cheaply. Test the resulting routes against the
// same triangles as the procedural collision, including railings and trim.
struct Triangle {
    Point a,b,c,lo,hi;
    uint32_t door;
    bool support;

    Triangle(Point p,Point q,Point r,uint32_t id)
        : a(p), b(q), c(r),
          lo{std::min({p.x,q.x,r.x}),std::min({p.y,q.y,r.y}),std::min({p.z,q.z,r.z})},
          hi{std::max({p.x,q.x,r.x}),std::max({p.y,q.y,r.y}),std::max({p.z,q.z,r.z})},
          door(id) {
        const auto u=b-a,v=c-a;
        const Point n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
        support=!door && n.z*n.z>.75f*.75f*n.dot(n);
    }

    // A shallow sill can cover an otherwise valid floor. Recover the height
    // on the sloping face rather than treating it as a vertical obstacle.
    float sill(Point p) const {
        if (!support || p.x<lo.x || p.x>hi.x || p.y<lo.y || p.y>hi.y ||
            hi.z<=p.z || lo.z>p.z+60) return p.z;
        const auto u=b-a,v=c-a,d=p-a;
        const float det=u.x*v.y-u.y*v.x;
        if (std::abs(det)<.001f) return p.z;
        const float s=(d.x*v.y-d.y*v.x)/det,t=(u.x*d.y-u.y*d.x)/det;
        if (s<0 || t<0 || s+t>1) return p.z;
        const float z=a.z+s*u.z+t*v.z;
        return z>p.z && z<=p.z+60 ? z : p.z;
    }

    // Each horizontal cut adds at most one vertex to a convex polygon.
    using Polygon=std::array<Point,5>;
    static int clip(const Polygon& in,int n,Polygon& out,float h,bool above) {
        int count=0;
        for (int i=0;i<n;++i) {
            const Point p=in[i],q=in[(i+1)%n];
            const bool keep=above?p.z>=h:p.z<=h;
            if (keep) out[count++]=p;
            if (keep!=(above?q.z>=h:q.z<=h))
                out[count++]=p+(q-p)*((h-p.z)/(q.z-p.z));
        }
        return count;
    }

    bool intersects(Point p,float r,float bottom,float top) const {
        if (p.x<lo.x-r || p.x>hi.x+r || p.y<lo.y-r || p.y>hi.y+r ||
            p.z+bottom>hi.z || p.z+top<lo.z) return false;
        Polygon poly{a,b,c},tmp;
        const int n=clip(poly,3,tmp,p.z+bottom,true);
        const int count=clip(tmp,n,poly,p.z+top,false);
        // Intersect the clipped polygon with a horizontal disk. A vertical
        // triangle can project to a line, so test the edges as well.
        bool inside=false;
        for (int i=0;i<count;++i) {
            const Point u=poly[i]-p,v=poly[(i+1)%count]-p,d=v-u;
            const float len2=d.x*d.x+d.y*d.y;
            const float t=len2>0?std::clamp(-(u.x*d.x+u.y*d.y)/len2,0.f,1.f):0.f;
            const Point nearest=u+d*t;
            if (nearest.x*nearest.x+nearest.y*nearest.y<=r*r) return true;
            if ((u.y>0)!=(v.y>0) && u.x-u.y*d.x/d.y>0) inside=!inside;
        }
        return inside;
    }
};

struct Node {
    Point pos;
    std::vector<int> adjacent;
    std::vector<uint32_t> gates;
};
struct Cell {
    std::vector<const Solid*> solids;
    std::vector<int> nodes;
    std::vector<uint32_t> triangles;
    bool walkable(const std::vector<Triangle>& mesh,Point p,std::vector<uint32_t>& gates) const {
        bool floor=false;
        for (auto id:triangles) {
            const auto& tri=mesh[id];
            if (tri.intersects(p,radius,step,height)) {
                if (!tri.door) return false;
                if (std::find(gates.begin(),gates.end(),tri.door)==gates.end()) gates.push_back(tri.door);
            }
            if (!floor && tri.support && tri.intersects(p,12,-step,step)) floor=true;
        }
        return floor;
    }
    bool clear(Point start,Point finish) const {
        for (auto s:solids) if (s->obstructs(start,finish)) return false;
        return true;
    }
    bool connected(Point a,Point b) const {
        return std::abs(a.z-b.z)<=spacing*.8f && clear(a,b);
    }
};

std::vector<Node> navigation(const std::vector<Placement>& blocks,const Pak& pak,
                             const std::vector<Placement>& objects) {
    std::vector<Solid> solids;
    float x0=100000,y0=x0,x1=-x0,y1=-x0;
    for (const auto& b:blocks) {
        const auto& s=solids.emplace_back(b);
        x0=std::min(x0,b.x-s.dx); x1=std::max(x1,b.x+s.dx);
        y0=std::min(y0,b.y-s.dy); y1=std::max(y1,b.y+s.dy);
    }
    if (blocks.empty() || !(x0>=-100000 && x1<=100000 && y0>=-100000 && y1<=100000))
        throw std::runtime_error("Invalid arena bounds");
    const auto first=[](float x) { return static_cast<int>(std::floor(x/spacing)); };
    const int left=first(x0),top=first(y0),width=first(x1)-left+1,rows=first(y1)-top+1;
    if (width<=0 || rows<=0 || width*rows>100000) throw std::runtime_error("Arena grid too large");
    std::vector<Cell> cells(width*rows);
    auto cell=[&](int x,int y)->Cell& { return cells[(y-top)*width+x-left]; };
    // Pad by two cells so each neighborhood covers diagonal sweeps too.
    for (const auto& s:solids) {
        for (int y=std::max(top,first(s.center.y-s.dy)-2);y<=std::min(top+rows-1,first(s.center.y+s.dy)+2);++y)
            for (int x=std::max(left,first(s.center.x-s.dx)-2);x<=std::min(left+width-1,first(s.center.x+s.dx)+2);++x)
                cell(x,y).solids.push_back(&s);
    }
    const auto meshes=surfaces(pak,objects);
    std::vector<Triangle> triangles;
    std::vector<Point> vertices;
    for (const auto& p:objects) {
        if (p.kind!="mesh" || (!p.door && !collidable(p.name))) continue;
        const auto& mesh=meshes.at(p.name);
        const auto axes=rotation(p);
        vertices.clear();
        for (const auto& v:mesh.vertices) {
            const Point q=Point{p.x,p.y,p.z}+axes[0]*(v.x*p.sx)+axes[1]*(v.y*p.sy)+axes[2]*(v.z*p.sz);
            if (!(std::abs(q.x)<1e7f && std::abs(q.y)<1e7f && std::abs(q.z)<1e7f))
                throw std::runtime_error("Invalid navigation triangle");
            vertices.push_back(q);
        }
        const auto& ids=mesh.indices;
        for (std::size_t i=0;i<ids.size();i+=3) {
            const auto id=static_cast<uint32_t>(triangles.size());
            const auto& t=triangles.emplace_back(vertices[ids[i]],vertices[ids[i+1]],vertices[ids[i+2]],p.door);
            // Expand in XY so a query needs just the cell containing its center.
            const int xMin=std::max(left,first(t.lo.x-radius)),xMax=std::min(left+width-1,first(t.hi.x+radius));
            const int yMin=std::max(top,first(t.lo.y-radius)),yMax=std::min(top+rows-1,first(t.hi.y+radius));
            for (int y=yMin;y<=yMax;y++) for (int x=xMin;x<=xMax;x++) cell(x,y).triangles.push_back(id);
        }
    }

    std::vector<Node> graph;
    auto link=[&](int a,int b) {
        auto& from=graph[a];
        auto& to=graph[b];
        // Sample every 20 cm (28 cm diagonally). If a thin door lies between
        // two nodes, mark the nearer endpoint so no route can cross it early.
        std::vector<uint32_t> nearFrom,nearTo;
        for (int k=1;k<8;k++) {
            const auto p=from.pos+(to.pos-from.pos)*(k/8.f);
            if (!cell(first(p.x),first(p.y)).walkable(triangles,p,k<=4?nearFrom:nearTo)) return;
        }
        from.gates.insert(from.gates.end(),nearFrom.begin(),nearFrom.end());
        to.gates.insert(to.gates.end(),nearTo.begin(),nearTo.end());
        from.adjacent.push_back(b);
        to.adjacent.push_back(a);
    };
    for (int y=top;y<top+rows;y++) for (int x=left;x<left+width;x++) {
        auto& c=cell(x,y);
        Point p{(x+.5f)*spacing,(y+.5f)*spacing,0};
        for (const auto* s:c.solids) {
            if (!s->floor(p.x,p.y,p.z) || !c.clear(p,p)) continue;
            const Point base=p;
            for (auto id:c.triangles) p.z=std::max(p.z,triangles[id].sill(base));
            bool duplicate=false;
            for (int j:c.nodes) if (std::abs(graph[j].pos.z-p.z)<=step) duplicate=true;
            if (duplicate) continue;
            Node node{p,{},{}};
            if (!c.walkable(triangles,p,node.gates)) continue;
            const auto id=static_cast<int>(graph.size());
            c.nodes.push_back(id);
            graph.push_back(std::move(node));
            for (int dy=-1;dy<=0;++dy) for (int dx=-1;dx<=(dy?1:-1);++dx) {
                if (x+dx<left || x+dx>=left+width || y+dy<top) continue;
                for (int j:cell(x+dx,y+dy).nodes) if (c.connected(p,graph[j].pos)) link(id,j);
            }
        }
    }
    return graph;
}

std::vector<int> largest_component(const std::vector<Node>& graph) {
    std::vector<bool> seen(graph.size());
    std::vector<int> largest;
    for (int start=0;start<static_cast<int>(graph.size());start++) {
        if (seen[start]) continue;
        seen[start]=true;
        std::vector<int> component{start};
        for (std::size_t head=0;head<component.size();head++) {
            for (int j:graph[component[head]].adjacent) if (!seen[j]) {
                seen[j]=true;
                component.push_back(j);
            }
        }
        if (component.size()>largest.size()) largest=std::move(component);
    }
    return largest;
}
} // namespace

void write_navigation(std::ostream& out,const std::vector<Placement>& blocks,
                      const Pak& pak,const std::vector<Placement>& objects) {
    const auto graph=navigation(blocks,pak,objects);
    const auto component=largest_component(graph);
    if (component.empty() || component.size()>7000) throw std::runtime_error("Unsupported arena graph size");
    std::vector<int> index(graph.size());
    for (std::size_t i=0;i<component.size();i++) index[component[i]]=static_cast<int>(i+1);
    std::map<uint32_t,std::set<int>> gates;
    out<<"arena.nodes={\n";
    for (int i:component) {
        const auto& node=graph[i];
        for (auto gate:node.gates) gates[gate].insert(index[i]);
        out<<"{"<<std::lround(node.pos.x)<<","<<std::lround(node.pos.y)<<","<<std::lround(node.pos.z);
        for (int j:node.adjacent) out<<","<<index[j];
        out<<"},\n";
    }
    out<<"}\narena.gates={\n";
    for (const auto& [gate,nodes]:gates) {
        out<<"["<<gate<<"]={";
        for (int node:nodes) out<<node<<",";
        out<<"},\n";
    }
    out<<"}\n";
}
} // namespace bg
