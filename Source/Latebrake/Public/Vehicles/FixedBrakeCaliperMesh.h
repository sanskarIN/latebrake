#pragma once

#include "Vehicles/DetailedWheelMesh.h"

namespace latebrake::wheelmesh
{
// Decorative, stationary brake caliper. Coordinates are in the unrolled
// wheel spindle frame (+Z along the axle). The rotor already lives in the
// spinning wheel mesh; this separate solid follows steering, never roll.
inline constexpr double CaliperInnerRadius = 14.0;
inline constexpr double CaliperThroatRadius = 17.30;
inline constexpr double CaliperOuterRadius = 17.60;
inline constexpr double CaliperThroatHalfWidth = 3.35;
inline constexpr double CaliperHalfWidth = 6.4;
inline constexpr double CaliperHalfSweep = 28.0 * Pi / 180.0;
inline constexpr double CaliperCenterAngle = Pi; // toward rear of vehicle
inline constexpr double RotorClearanceRadius = 17.10;
inline constexpr double RotorClearanceHalfWidth = 3.20;
inline constexpr double RimMinimumRadius = 17.9;
inline constexpr double RimMinimumChordRadius = 17.9 * 0.9914448613738104; // cos(pi/24)
inline constexpr double MaxCaliperRadius = 17.65;
inline constexpr double MaxCaliperHalfWidth = 6.5;

// The single U-shaped cross section straddles the brake disc. Counter-
// clockwise in radial/axial space; the recessed throat never intersects
// the spinning rotor. The shape fits within the rotating alloy envelope.
inline constexpr std::array<ProfilePoint,8> CaliperProfile{{
    {CaliperInnerRadius,-CaliperHalfWidth},
    {CaliperOuterRadius,-CaliperHalfWidth},
    {CaliperOuterRadius,CaliperHalfWidth},
    {CaliperInnerRadius,CaliperHalfWidth},
    {CaliperInnerRadius,CaliperThroatHalfWidth},
    {CaliperThroatRadius,CaliperThroatHalfWidth},
    {CaliperThroatRadius,-CaliperThroatHalfWidth},
    {CaliperInnerRadius,-CaliperThroatHalfWidth}
}};
inline constexpr std::array<std::array<std::size_t,3>,6> CaliperCapTriangles{{
    {{0,1,6}},{{0,6,7}},{{1,2,5}},{{1,5,6}},{{2,3,4}},{{2,4,5}}
}};
static_assert(CaliperThroatHalfWidth > RotorProfile[2].Z);
static_assert(CaliperThroatRadius > RotorProfile[2].R);
static_assert(MaxCaliperRadius < RimMinimumChordRadius);

inline int CaliperSegments(Quality quality) noexcept
{
    switch(quality)
    {
    case Quality::Compact: return 4;
    case Quality::Standard: return 8;
    case Quality::Detail: return 12;
    default: return 0;
    }
}

struct FixedBrakeCaliperMesh final
{
    Section Geometry;
    bool Valid=false;
};

inline Vec CaliperPoint(std::size_t profile,double angle) noexcept
{
    if(profile>=CaliperProfile.size()||!std::isfinite(angle))return {};
    const auto p=CaliperProfile[profile];
    return {p.R*std::cos(angle),p.R*std::sin(angle),p.Z};
}

// The projected distance to a segment is the conservative minimum radial
// clearance of that segment. All generated caliper triangles are well away
// from the spindle axis, but validation must also reject malformed meshes.
inline double CaliperSegmentRadiusSquared(Vec a,Vec b) noexcept
{
    const double dx=b.X-a.X,dy=b.Y-a.Y;
    const double length=dx*dx+dy*dy;
    const double t=length>1e-20?
        std::clamp(-(a.X*dx+a.Y*dy)/length,0.0,1.0):0.0;
    const double x=a.X+t*dx,y=a.Y+t*dy;
    return x*x+y*y;
}
inline double CaliperCrossXY(Vec a,Vec b) noexcept
{
    return a.X*b.Y-a.Y*b.X;
}
inline double CaliperTriangleRadiusSquared(Vec a,Vec b,Vec c) noexcept
{
    // A nondegenerate projected triangle containing the origin has zero
    // radial clearance. Degenerate projections are handled by the edges.
    const double area=CaliperCrossXY(b-a,c-a);
    const double x=CaliperCrossXY(a,b),y=CaliperCrossXY(b,c),z=CaliperCrossXY(c,a);
    if(std::abs(area)>1e-12 && ((x>=0&&y>=0&&z>=0)||(x<=0&&y<=0&&z<=0)))
        return 0.0;
    return std::min({CaliperSegmentRadiusSquared(a,b),
        CaliperSegmentRadiusSquared(b,c),CaliperSegmentRadiusSquared(c,a)});
}

// Validate complete triangles, not only vertices. A long chord can cut
// through a cylinder even if both endpoints appear to clear its radius.
// The conservative axial/radial test also protects the clearance margin.
inline bool CaliperTriangleClearsRotor(Vec a,Vec b,Vec c) noexcept
{
    if(!Finite(a)||!Finite(b)||!Finite(c))return false;
    const double lo=std::min({a.Z,b.Z,c.Z}),hi=std::max({a.Z,b.Z,c.Z});
    if(lo>RotorClearanceHalfWidth||hi<-RotorClearanceHalfWidth)return true;
    return CaliperTriangleRadiusSquared(a,b,c)>=RotorClearanceRadius*RotorClearanceRadius;
}

inline bool ValidateFixedBrakeCaliper(const Section& section,Quality quality) noexcept
{
    const int segments=CaliperSegments(quality);
    if(segments==0)return false;
    const auto count=static_cast<std::size_t>(segments);
    // Eight quads per angular interval, and six triangles per end cap.
    if(section.Vertices.size()!=32*count+36 ||
        section.Indices.size()!=48*count+36)return false;
    const double minimumRadius=CaliperInnerRadius*std::cos(CaliperHalfSweep/segments);
    const auto sideIndexCount=48*count;
    // Verify the canonical local index pattern so a duplicated but otherwise
    // well-oriented triangle cannot silently replace another surface face.
    for(std::size_t i=0;i<sideIndexCount;i+=6)
    {
        const auto base=static_cast<std::uint32_t>(i/6*4);
        const std::array<std::uint32_t,6> expected{{base,base+1,base+2,base,base+2,base+3}};
        for(std::size_t j=0;j<expected.size();++j)
            if(section.Indices[i+j]!=expected[j])return false;
    }
    for(std::size_t i=sideIndexCount;i<section.Indices.size();++i)
        if(section.Indices[i]!=32*count+i-sideIndexCount)return false;
    for(const auto& v:section.Vertices)
    {
        if(!Finite(v.Position)||!Finite(v.Normal)||!Finite(v.Tangent)||
            std::hypot(v.Position.X,v.Position.Y)>MaxCaliperRadius||
            std::abs(v.Position.Z)>MaxCaliperHalfWidth||
            std::abs(Length(v.Normal)-1)>1e-8||std::abs(Length(v.Tangent)-1)>1e-8||
            std::abs(Dot(v.Normal,v.Tangent))>1e-8||
            !std::isfinite(v.U)||!std::isfinite(v.V)||v.U<0||v.U>1||v.V<0||v.V>1)
            return false;
        // A caliper cannot migrate to another quadrant of the wheel.
        if(v.Position.X>=0 || std::abs(std::atan2(v.Position.Y,-v.Position.X))>
            CaliperHalfSweep+1e-8)return false;
    }
    for(std::size_t i=0;i<section.Indices.size();i+=3)
    {
        const auto a=section.Indices[i],b=section.Indices[i+1],c=section.Indices[i+2];
        if(a>=section.Vertices.size()||b>=section.Vertices.size()||c>=section.Vertices.size()||
            a==b||b==c||a==c)return false;
        const auto& va=section.Vertices[a];const auto& vb=section.Vertices[b];
        const auto& vc=section.Vertices[c];
        const auto face=Cross(vb.Position-va.Position,vc.Position-va.Position);
        if(!Finite(face)||Length(face)<=1e-8||
            Dot(face,va.Normal+vb.Normal+vc.Normal)<=0 ||
            CaliperTriangleRadiusSquared(va.Position,vb.Position,vc.Position)<
                minimumRadius*minimumRadius-1e-8 ||
            !CaliperTriangleClearsRotor(va.Position,vb.Position,vc.Position))return false;
    }
    return true;
}

inline void AppendCaliperQuad(Section& out,const std::array<Vec,4>& p)
{
    const auto normal=Unit(Cross(p[1]-p[0],p[2]-p[0]));
    const auto tangent=Unit(p[1]-p[0]);
    const auto base=static_cast<std::uint32_t>(out.Vertices.size());
    for(std::size_t i=0;i<p.size();++i)
        out.Vertices.push_back({p[i],normal,tangent,
            (i==1||i==2)?1.0:0.0,i>=2?1.0:0.0});
    out.Indices.insert(out.Indices.end(),{base,base+1,base+2,base,base+2,base+3});
}
inline void AppendCaliperCap(Section& out,double angle,bool end)
{
    for(auto tri:CaliperCapTriangles)
    {
        if(end)std::swap(tri[1],tri[2]);
        const auto a=CaliperPoint(tri[0],angle),b=CaliperPoint(tri[1],angle),
            c=CaliperPoint(tri[2],angle);
        const auto normal=Unit(Cross(b-a,c-a)),tangent=Unit(b-a);
        const auto base=static_cast<std::uint32_t>(out.Vertices.size());
        for(const auto p:{a,b,c})
            out.Vertices.push_back({p,normal,tangent,
                std::clamp((std::hypot(p.X,p.Y)-CaliperInnerRadius)/
                    (CaliperOuterRadius-CaliperInnerRadius),0.0,1.0),
                (p.Z+CaliperHalfWidth)/(2*CaliperHalfWidth)});
        out.Indices.insert(out.Indices.end(),{base,base+1,base+2});
    }
}

inline FixedBrakeCaliperMesh BuildFixedBrakeCaliper(Quality quality=Quality::Standard)
{
    FixedBrakeCaliperMesh out;
    const int segments=CaliperSegments(quality);
    if(segments==0)return out;
    const double begin=CaliperCenterAngle-CaliperHalfSweep;
    const double end=CaliperCenterAngle+CaliperHalfSweep;
    const auto angle=[&](int i){return begin+(end-begin)*i/segments;};
    out.Geometry.Vertices.reserve(32*static_cast<std::size_t>(segments)+36);
    out.Geometry.Indices.reserve(48*static_cast<std::size_t>(segments)+36);
    for(int i=0;i<segments;++i)
        for(std::size_t edge=0;edge<CaliperProfile.size();++edge)
        {
            const auto next=(edge+1)%CaliperProfile.size();
            AppendCaliperQuad(out.Geometry,{{CaliperPoint(edge,angle(i)),
                CaliperPoint(edge,angle(i+1)),CaliperPoint(next,angle(i+1)),
                CaliperPoint(next,angle(i))}});
        }
    AppendCaliperCap(out.Geometry,angle(0),false);
    AppendCaliperCap(out.Geometry,angle(segments),true);
    out.Valid=ValidateFixedBrakeCaliper(out.Geometry,quality);
    if(!out.Valid)return {};
    return out;
}
} // namespace latebrake::wheelmesh
