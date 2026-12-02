#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace latebrake::wheelmesh
{
// Original decorative wheel geometry. Centimeters; spindle is local +Z,
// matching the existing animated cylinder. No tire contact or force model.
inline constexpr double Pi = 3.1415926535897932384626433832795;
inline constexpr double RadiusCm = 29.0;
inline constexpr double HalfWidthCm = 12.5;
inline constexpr std::size_t SectionCount = 3;
inline constexpr std::size_t MaxVertices = 8000;
inline constexpr std::size_t MaxTriangles = 12000;

enum class Surface : std::size_t { Rubber, Alloy, Rotor };
enum class Quality { Compact, Standard, Detail };
struct Vec final { double X=0, Y=0, Z=0; };
inline Vec operator+(Vec a, Vec b) noexcept { return {a.X+b.X,a.Y+b.Y,a.Z+b.Z}; }
inline Vec operator-(Vec a, Vec b) noexcept { return {a.X-b.X,a.Y-b.Y,a.Z-b.Z}; }
inline Vec operator*(Vec a, double s) noexcept { return {a.X*s,a.Y*s,a.Z*s}; }
inline double Dot(Vec a, Vec b) noexcept { return a.X*b.X+a.Y*b.Y+a.Z*b.Z; }
inline Vec Cross(Vec a, Vec b) noexcept
{
    return {a.Y*b.Z-a.Z*b.Y,a.Z*b.X-a.X*b.Z,a.X*b.Y-a.Y*b.X};
}
inline double Length(Vec a) noexcept { return std::sqrt(Dot(a,a)); }
inline Vec Unit(Vec a) noexcept
{
    const double length=Length(a);
    return std::isfinite(length) && length>1e-12 ? a*(1.0/length) : Vec{};
}
inline bool Finite(Vec a) noexcept
{
    return std::isfinite(a.X)&&std::isfinite(a.Y)&&std::isfinite(a.Z);
}
struct Vertex final
{
    Vec Position{}, Normal{}, Tangent{};
    double U=0, V=0;
};
struct Section final
{
    std::vector<Vertex> Vertices;
    std::vector<std::uint32_t> Indices;
};
struct Mesh final
{
    std::array<Section,SectionCount> Sections;
    std::size_t Vertices=0, Triangles=0;
    bool Valid=false;
};
struct ProfilePoint final { double R, Z; };

inline int RadialSegments(Quality quality) noexcept
{
    switch(quality)
    {
    case Quality::Compact: return 24;
    case Quality::Standard: return 40;
    case Quality::Detail: return 64;
    default: return 0;
    }
}

// A closed radial cross section, in outward winding order. The crown and
// shoulders curve progressively rather than using a solid flat cylinder.
inline constexpr std::array<ProfilePoint,14> TireProfile{{
    {20.1,-10.0},{20.8,-11.8},{23.0,-12.5},{25.7,-12.1},
    {27.7,-10.4},{28.7,-7.0},{29.0,-2.5},{29.0,2.5},
    {28.7,7.0},{27.7,10.4},{25.7,12.1},{23.0,12.5},
    {20.8,11.8},{20.1,10.0}
}};
inline constexpr std::array<ProfilePoint,8> RimProfile{{
    {17.9,-10.1},{19.8,-11.4},{21.0,-11.4},{21.0,-9.5},
    {21.0,9.5},{21.0,11.4},{19.8,11.4},{17.9,10.1}
}};
// Brake rotor is visible through the openings between the alloy spokes.
// It rotates with the hub; a fixed caliper is intentionally a later phase.
inline constexpr std::array<ProfilePoint,4> RotorProfile{{
    {6.0,-3.0},{17.0,-3.0},{17.0,3.0},{6.0,3.0}
}};
inline constexpr std::array<ProfilePoint,8> HubProfile{{
    {1.0,-10.9},{5.4,-10.9},{6.8,-9.5},{7.0,-7.5},
    {7.0,7.5},{6.8,9.5},{5.4,10.9},{1.0,10.9}
}};

// Closed lathe with a duplicated UV seam. Smooth tyre normals are based on
// adjacent cross-section tangents. Metal surfaces keep sharp edge normals.
template<std::size_t N>
void Lathe(Section& out,const std::array<ProfilePoint,N>& profile,
           int segments,bool smooth,Vec offset={})
{
    static_assert(N>=3);
    const auto edge=[&](std::size_t i)
    {
        const auto a=profile[i], b=profile[(i+1)%N];
        return Unit({b.Z-a.Z,0,a.R-b.R});
    };
    for(std::size_t ring=0;ring<N;++ring)
    {
        const auto next=(ring+1)%N;
        const auto base=static_cast<std::uint32_t>(out.Vertices.size());
        const auto face=edge(ring);
        const auto first=smooth?Unit(edge((ring+N-1)%N)+face):face;
        const auto last=smooth?Unit(face+edge(next)):face;
        for(int i=0;i<=segments;++i)
        {
            const double u=static_cast<double>(i)/segments;
            // Exactly coincident seam, not a nearly equal 2*pi sample.
            const double angle=i==segments?0.0:2.0*Pi*u;
            const double c=std::cos(angle), s=std::sin(angle);
            for(int row=0;row<2;++row)
            {
                const auto p=row==0?profile[ring]:profile[next];
                const auto n=row==0?first:last;
                out.Vertices.push_back({offset+Vec{p.R*c,p.R*s,p.Z},
                    {n.X*c,n.X*s,n.Z},{-s,c,0},u,
                    static_cast<double>(ring+static_cast<std::size_t>(row))/N});
            }
        }
        for(int i=0;i<segments;++i)
        {
            const auto a=base+static_cast<std::uint32_t>(i*2);
            out.Indices.insert(out.Indices.end(),{a,a+2,a+1,a+2,a+3,a+1});
        }
    }
}

// Flat shaded quads for the machined spoke faces, with consistent winding
// selected from the solid's center rather than a side-specific index guess.
inline void Quad(Section& out,std::array<Vec,4> corners,Vec center)
{
    auto normal=Unit(Cross(corners[1]-corners[0],corners[2]-corners[0]));
    const auto faceCenter=(corners[0]+corners[1]+corners[2]+corners[3])*0.25;
    if(Dot(normal,faceCenter-center)<0)
    {
        std::swap(corners[1],corners[3]);
        normal=Unit(Cross(corners[1]-corners[0],corners[2]-corners[0]));
    }
    const auto tangent=Unit(corners[1]-corners[0]);
    const auto base=static_cast<std::uint32_t>(out.Vertices.size());
    for(std::size_t i=0;i<corners.size();++i)
        out.Vertices.push_back({corners[i],normal,tangent,
            (i==1||i==2)?1.0:0.0,i>=2?1.0:0.0});
    out.Indices.insert(out.Indices.end(),{base,base+1,base+2,base,base+2,base+3});
}

inline void Spoke(Section& out,double angle,double side)
{
    const Vec radial{std::cos(angle),std::sin(angle),0};
    const Vec across{-radial.Y,radial.X,0};
    // Five tapered, swept spokes; two complete faces for either car side.
    // Narrow the root slightly and widen the rim connection.
    const auto point=[&](double r,double width,double z)
    {return radial*r+across*width+Vec{0,0,z*side};};
    const std::array<Vec,8> p{{
        point(5.8,-1.35,7.4),point(18.8,-1.95,7.4),
        point(18.8,2.6,7.4),point(5.8,1.35,7.4),
        point(5.8,-1.35,10.2),point(18.8,-1.95,10.2),
        point(18.8,2.6,10.2),point(5.8,1.35,10.2)
    }};
    Vec center{};
    for(const auto& v:p) center=center+v*(1.0/8.0);
    constexpr std::array<std::array<std::size_t,4>,6> faces{{
        {{0,1,2,3}},{{4,5,6,7}},{{0,1,5,4}},
        {{1,2,6,5}},{{2,3,7,6}},{{3,0,4,7}}
    }};
    for(const auto& f:faces) Quad(out,{p[f[0]],p[f[1]],p[f[2]],p[f[3]]},center);
}

inline bool Validate(const Mesh& mesh) noexcept
{
    std::size_t vertices=0, triangles=0;
    for(const auto& section:mesh.Sections)
    {
        if(section.Vertices.empty()||section.Indices.empty()||section.Indices.size()%3!=0 ||
           section.Vertices.size()>MaxVertices||section.Indices.size()/3>MaxTriangles)
            return false;
        vertices+=section.Vertices.size(); triangles+=section.Indices.size()/3;
        if(vertices>MaxVertices||triangles>MaxTriangles) return false;
        for(const auto& v:section.Vertices)
        {
            if(!Finite(v.Position)||!Finite(v.Normal)||!Finite(v.Tangent)||
               std::hypot(v.Position.X,v.Position.Y)>RadiusCm+1e-8||
               std::abs(v.Position.Z)>HalfWidthCm+1e-8||
               std::abs(Length(v.Normal)-1)>1e-8||std::abs(Length(v.Tangent)-1)>1e-8||
               std::abs(Dot(v.Normal,v.Tangent))>1e-8||
               !std::isfinite(v.U)||!std::isfinite(v.V)||v.U<0||v.U>1||v.V<0||v.V>1)
                return false;
        }
        for(std::size_t i=0;i<section.Indices.size();i+=3)
        {
            const auto a=section.Indices[i],b=section.Indices[i+1],c=section.Indices[i+2];
            if(a>=section.Vertices.size()||b>=section.Vertices.size()||c>=section.Vertices.size()||
               a==b||b==c||a==c) return false;
            const auto& va=section.Vertices[a]; const auto& vb=section.Vertices[b];
            const auto& vc=section.Vertices[c];
            const auto face=Cross(vb.Position-va.Position,vc.Position-va.Position);
            if(!Finite(face)||Length(face)<=1e-8||
               Dot(face,va.Normal+vb.Normal+vc.Normal)<=0) return false;
        }
    }
    return vertices==mesh.Vertices&&triangles==mesh.Triangles;
}

inline Mesh Build(Quality quality=Quality::Standard)
{
    Mesh out;
    const int segments=RadialSegments(quality);
    if(segments==0) return out;
    auto& tire=out.Sections[static_cast<std::size_t>(Surface::Rubber)];
    auto& alloy=out.Sections[static_cast<std::size_t>(Surface::Alloy)];
    auto& rotor=out.Sections[static_cast<std::size_t>(Surface::Rotor)];
    Lathe(tire,TireProfile,segments,true);
    Lathe(alloy,RimProfile,segments,false);
    Lathe(alloy,HubProfile,segments,false);
    Lathe(rotor,RotorProfile,segments,false);
    // Five small raised lug fasteners around each hub. Tiny axial bores
    // are deliberate; no coplanar face overlaps or simulated bolts.
    for(double side:{-1.0,1.0})
    {
        const double z0=side>0?10.85:-11.75, z1=side>0?11.75:-10.85;
        const std::array<ProfilePoint,4> lug{{{0.18,z0},{0.68,z0},{0.68,z1},{0.18,z1}}};
        for(int i=0;i<5;++i)
        {
            const double angle=2.0*Pi*i/5.0;
            Spoke(alloy,angle,side);
            Lathe(alloy,lug,8,false,{3.65*std::cos(angle),3.65*std::sin(angle),0});
        }
    }
    for(const auto& s:out.Sections)
    {
        out.Vertices+=s.Vertices.size(); out.Triangles+=s.Indices.size()/3;
    }
    out.Valid=Validate(out);
    if(!out.Valid) return {};
    return out;
}
} // namespace latebrake::wheelmesh
