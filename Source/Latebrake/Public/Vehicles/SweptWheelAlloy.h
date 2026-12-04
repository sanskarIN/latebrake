#pragma once

#include "Vehicles/DetailedWheelMesh.h"
#include "Vehicles/FixedBrakeCaliperMesh.h"

namespace latebrake::wheelmesh
{
// An opaque, rotationally symmetric approximation of the average spoke
// coverage. This is NOT optical motion blur or a translucent material.
// Leave radial gaps so the stationary caliper and rotor remain legible.
// The annuli occupy the same axial slab as the existing alloy spokes.
inline constexpr std::array<ProfilePoint,4> SweepInnerProfile{{
    {7.8,7.5},{10.4,7.5},{10.4,9.6},{7.8,9.6}}};
inline constexpr std::array<ProfilePoint,4> SweepOuterProfile{{
    {12.7,7.5},{16.6,7.5},{16.6,9.6},{12.7,9.6}}};
inline constexpr std::size_t SharpAlloySection=static_cast<std::size_t>(Surface::Alloy);
inline constexpr std::size_t SweptMetalSection=SectionCount;
inline constexpr std::size_t SweptBandSection=SectionCount+1;
inline constexpr std::size_t SweepMaxVertices=3800;
inline constexpr std::size_t SweepMaxTriangles=3600;
static_assert(SweepInnerProfile[0].Z>MaxCaliperHalfWidth);
static_assert(SweepOuterProfile[0].Z>MaxCaliperHalfWidth);
static_assert(SweepOuterProfile[1].R<RimMinimumChordRadius);

struct SweptWheelAlloy final
{
    Section Metal; // original rim and hub, without discrete spokes/lugs
    Section Bands; // darker averaged spoke coverage
    bool Valid=false;
};

inline int SweepRadialSegments(Quality quality) noexcept
{
    switch(quality)
    {
    // A symmetric motion-average should cost less geometry than the
    // discrete 5-spoke/lug original at every detail level. Unlike the
    // original rim, these four annuli need only 16-22 radial intervals.
    case Quality::Compact:return 16;
    case Quality::Standard:return 20;
    case Quality::Detail:return 22;
    default:return 0;
    }
}

inline bool ValidateSweepSection(const Section& section,bool bands) noexcept
{
    if(section.Vertices.empty() || section.Vertices.size()>SweepMaxVertices ||
       section.Indices.empty() || section.Indices.size()%3 ||
       section.Indices.size()/3>SweepMaxTriangles) return false;
    for(const auto& v:section.Vertices)
    {
        if(!Finite(v.Position)||!Finite(v.Normal)||!Finite(v.Tangent)||
           std::hypot(v.Position.X,v.Position.Y)>21.0+1e-8||
           std::abs(v.Position.Z)>11.4+1e-8||
           std::abs(Length(v.Normal)-1)>1e-8||
           std::abs(Length(v.Tangent)-1)>1e-8||
           std::abs(Dot(v.Normal,v.Tangent))>1e-8||
           !std::isfinite(v.U)||!std::isfinite(v.V)||v.U<0||v.U>1||v.V<0||v.V>1)
            return false;
        if(bands && (std::abs(v.Position.Z)<7.5-1e-8 ||
                     std::abs(v.Position.Z)>9.6+1e-8)) return false;
    }
    for(std::size_t i=0;i<section.Indices.size();i+=3)
    {
        const auto a=section.Indices[i],b=section.Indices[i+1],c=section.Indices[i+2];
        if(a>=section.Vertices.size()||b>=section.Vertices.size()||c>=section.Vertices.size()||
           a==b||b==c||a==c) return false;
        const auto& va=section.Vertices[a];const auto& vb=section.Vertices[b];
        const auto& vc=section.Vertices[c];
        const auto face=Cross(vb.Position-va.Position,vc.Position-va.Position);
        if(!Finite(face)||Length(face)<=1e-8||Dot(face,va.Normal+vb.Normal+vc.Normal)<=0)
            return false;
        const auto p=va.Position,q=vb.Position,r=vc.Position;
        const double zlo=std::min({p.Z,q.Z,r.Z}),zhi=std::max({p.Z,q.Z,r.Z});
        const double radialHi=std::max({std::hypot(p.X,p.Y),std::hypot(q.X,q.Y),std::hypot(r.X,r.Y)});
        const double radialLo2=CaliperTriangleRadiusSquared(p,q,r);
        // Across every possible spinning phase, the complete triangle
        // must be axially separate or radially inside/outside the caliper.
        const double innerChord=CaliperInnerRadius*std::cos(CaliperHalfSweep/4.0);
        if(!(zlo>MaxCaliperHalfWidth||zhi<-MaxCaliperHalfWidth||
             radialHi<innerChord||radialLo2>MaxCaliperRadius*MaxCaliperRadius)) return false;
        if(bands && !(zlo>=7.5-1e-8||zhi<=-7.5+1e-8)) return false;
    }
    return true;
}

inline SweptWheelAlloy BuildSweptWheelAlloy(Quality quality)
{
    SweptWheelAlloy result;
    const int segments=SweepRadialSegments(quality);
    if(!segments)return result;
    // Keep the original sharp rim/hub tessellation untouched; simplify
    // only the rotationally symmetric spoke-coverage annuli. No per-tick
    // mesh work and no GPU material changes occur at speed transitions.
    Lathe(result.Metal,RimProfile,RadialSegments(quality),false);
    Lathe(result.Metal,HubProfile,RadialSegments(quality),false);
    for(const auto& positive:{SweepInnerProfile,SweepOuterProfile})
    {
        Lathe(result.Bands,positive,segments,false);
        auto negative=positive;
        for(auto& point:negative)point.Z=-point.Z;
        std::reverse(negative.begin(),negative.end());
        Lathe(result.Bands,negative,segments,false);
    }
    result.Valid=ValidateSweepSection(result.Metal,false)&&ValidateSweepSection(result.Bands,true)&&
        result.Metal.Vertices.size()+result.Bands.Vertices.size()<=SweepMaxVertices&&
        (result.Metal.Indices.size()+result.Bands.Indices.size())/3<=SweepMaxTriangles;
    if(!result.Valid)return {};
    return result;
}
} // namespace latebrake::wheelmesh
