#include "Vehicles/DetailedWheelMesh.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <tuple>

namespace wm=latebrake::wheelmesh;
void Check(bool value,const char* message)
{
    if(!value){std::cerr<<message<<'\n';std::exit(EXIT_FAILURE);}
}
using Point=std::tuple<long long,long long,long long>;
Point Weld(wm::Vec p)
{
    return {std::llround(p.X*1000000),std::llround(p.Y*1000000),std::llround(p.Z*1000000)};
}
// Each individual closed solid contributes two oppositely oriented faces
// per welded edge. Intersecting cosmetic solids need not form one manifold.
void ClosedEdges(const wm::Section& s)
{
    std::map<std::pair<Point,Point>,std::pair<int,int>> edges;
    for(std::size_t i=0;i<s.Indices.size();i+=3)
    {
        for(int j=0;j<3;++j)
        {
            auto a=Weld(s.Vertices[s.Indices[i+static_cast<std::size_t>(j)]].Position);
            auto b=Weld(s.Vertices[s.Indices[i+static_cast<std::size_t>((j+1)%3)]].Position);
            Check(a!=b,"no collapsed welded edge");
            const int sign=a<b?1:-1;
            if(sign<0)std::swap(a,b);
            auto& count=edges[{a,b}]; ++count.first; count.second+=sign;
        }
    }
    for(const auto& item:edges)
        Check(item.second.first==2&&item.second.second==0,"closed, consistently wound solid");
}
int main()
{
    std::size_t previous=0;
    for(auto quality:{wm::Quality::Compact,wm::Quality::Standard,wm::Quality::Detail})
    {
        const auto mesh=wm::Build(quality);
        Check(mesh.Valid&&wm::Validate(mesh),"all quality meshes validate");
        Check(mesh.Triangles>previous,"triangle count grows with quality");
        previous=mesh.Triangles;
        const auto again=wm::Build(quality);
        Check(mesh.Vertices==again.Vertices&&mesh.Triangles==again.Triangles,"repeatable counts");
        for(std::size_t k=0;k<wm::SectionCount;++k)
        {
            const auto& s=mesh.Sections[k];
            Check(s.Indices==again.Sections[k].Indices,"repeatable indices");
            for(std::size_t i=0;i<s.Vertices.size();++i)
                Check(wm::Length(s.Vertices[i].Position-again.Sections[k].Vertices[i].Position)==0,
                    "repeatable geometry");
            ClosedEdges(s);
        }
        const auto& tire=mesh.Sections[0];
        double maxR=0,maxZ=0,minZ=0;
        for(const auto& v:tire.Vertices)
        {
            maxR=std::max(maxR,std::hypot(v.Position.X,v.Position.Y));
            maxZ=std::max(maxZ,v.Position.Z);minZ=std::min(minZ,v.Position.Z);
        }
        Check(std::abs(maxR-wm::RadiusCm)<1e-8&&maxZ==wm::HalfWidthCm&&minZ==-wm::HalfWidthCm,
            "preserve exact tire envelope and symmetric width");
        const auto stride=static_cast<std::size_t>(wm::RadialSegments(quality)+1)*2;
        for(std::size_t i=0;i<tire.Vertices.size();i+=stride)
            for(std::size_t row=0;row<2;++row)
            {
                const auto& a=tire.Vertices[i+row];
                const auto& b=tire.Vertices[i+stride-2+row];
                Check(wm::Length(a.Position-b.Position)==0&&wm::Length(a.Normal-b.Normal)==0&&
                    a.U==0&&b.U==1,"exact seamless geometry and normals with UV split");
            }
        auto corrupt=mesh;corrupt.Sections[0].Indices[0]=std::numeric_limits<std::uint32_t>::max();
        Check(!wm::Validate(corrupt),"invalid index rejected");
        corrupt=mesh;corrupt.Sections[0].Vertices[0].Normal={0,0,0};
        Check(!wm::Validate(corrupt),"zero normal rejected");
        corrupt=mesh;corrupt.Sections[0].Vertices[0].Position.X=std::numeric_limits<double>::infinity();
        Check(!wm::Validate(corrupt),"nonfinite position rejected");
        corrupt=mesh;std::swap(corrupt.Sections[0].Indices[0],corrupt.Sections[0].Indices[1]);
        Check(!wm::Validate(corrupt),"backward face rejected");
        corrupt=mesh;corrupt.Sections[0].Vertices[0].U=-1;
        Check(!wm::Validate(corrupt),"out-of-range UV rejected");
        corrupt=mesh;corrupt.Sections[0].Vertices[0].Position.Z=13;
        Check(!wm::Validate(corrupt),"oversized envelope rejected");
        corrupt=mesh;corrupt.Triangles++;
        Check(!wm::Validate(corrupt),"wrong accounting rejected");
        std::cout<<"quality "<<wm::RadialSegments(quality)<<": "<<mesh.Vertices<<" vertices, "
                 <<mesh.Triangles<<" triangles\n";
    }
    Check(!wm::Build(static_cast<wm::Quality>(-1)).Valid,"invalid quality rejected");
    std::cout<<"Detailed wheel mesh topology, bounds, seam and mutation tests passed\n";
}
