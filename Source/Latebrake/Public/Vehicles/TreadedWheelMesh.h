#pragma once

#include "Vehicles/DetailedWheelMesh.h"

namespace latebrake::wheelmesh
{
// Recessed geometry, not a texture painted onto the original cylinder.
// The entire rubber surface is one closed periodic grid with two UV seams.
// The outer dimensions and the existing mechanical wheel pivot are unchanged.
struct TreadRing final
{
    double Radius;
    double Axial;
    double GrooveDepth;
    int GroovePhase;
};

// From the inner bead to the center rib. The opposite half is reflected.
// The raised sidewall bands are bounded by the original 25 cm tyre width.
// Three wide tread lanes are separated by two circumferential grooves.
inline constexpr std::array<TreadRing,15> TreadHalf{{
    {20.1,-10.0,0,0},
    {20.8,-11.8,0,0},
    {21.7,-12.15,0,0},
    {22.1,-12.35,0,0},
    {22.5,-12.15,0,0},
    {23.0,-12.5,0,0},
    {24.0,-12.35,0,0},
    {25.7,-12.1,0,0},
    {27.7,-10.4,0.18,0},
    {28.7,-7.0,0.56,1},
    {28.95,-6.0,0.60,2},
    {28.35,-5.6,0.12,2},
    {28.35,-4.7,0.12,2},
    {29.0,-4.3,0.52,1},
    {29.0,-1.5,0.42,0}
}};
inline constexpr std::size_t TreadRingCount=TreadHalf.size()*2;
inline constexpr int TreadSamplesPerPitch=6;

inline int TreadPitchCount(Quality quality) noexcept
{
    switch(quality)
    {
    case Quality::Compact:return 8;
    case Quality::Standard:return 14;
    case Quality::Detail:return 20;
    default:return 0;
    }
}

inline constexpr TreadRing TreadProfileRing(std::size_t ring) noexcept
{
    if(ring>=TreadRingCount) return {};
    if(ring<TreadHalf.size())return TreadHalf[ring];
    auto mirrored=TreadHalf[TreadRingCount-1-ring];
    mirrored.Axial=-mirrored.Axial;
    return mirrored;
}

// Nonuniform angular samples resolve a narrow trapezoidal groove without
// wasting triangles on the long flat tread blocks. Keep the seam exact.
inline constexpr std::array<double,TreadSamplesPerPitch> TreadPitchOffsets{{
    0.0,0.11,0.24,0.35,0.60,0.83
}};
inline constexpr std::array<double,TreadSamplesPerPitch> TreadGrooveShape{{
    0.0,1.0,1.0,0.0,0.0,0.0
}};

inline Vec TreadPosition(std::size_t ring,int sample,int pitches) noexcept
{
    if(ring>=TreadRingCount||pitches<=0||pitches>20||sample<0||
       sample>=pitches*TreadSamplesPerPitch)return {};
    const auto p=TreadProfileRing(ring);
    const int pitch=sample/TreadSamplesPerPitch;
    const int sub=sample%TreadSamplesPerPitch;
    const double angle=2.0*Pi*(pitch+TreadPitchOffsets[static_cast<std::size_t>(sub)])/pitches;
    const int phase=(sub+p.GroovePhase)%TreadSamplesPerPitch;
    const double r=p.Radius-p.GrooveDepth*TreadGrooveShape[static_cast<std::size_t>(phase)];
    return {r*std::cos(angle),r*std::sin(angle),p.Axial};
}

// Periodic neighbor differences follow both the axial crown profile and the
// displaced circumferential tread. They give smooth, seam-consistent normals
// and an actual circumferential tangent (including the recessed groove slope).
inline Vertex TreadVertex(std::size_t ring,int sample,int pitches) noexcept
{
    if(pitches<=0||pitches>20||ring>TreadRingCount||sample<0||
       sample>pitches*TreadSamplesPerPitch)return {};
    const int segments=pitches*TreadSamplesPerPitch;
    const auto r=ring%TreadRingCount;
    const int s=sample%segments;
    const auto pos=TreadPosition(r,s,pitches);
    const auto along=TreadPosition(r,(s+1)%segments,pitches)-
                     TreadPosition(r,(s+segments-1)%segments,pitches);
    const auto across=TreadPosition((r+1)%TreadRingCount,s,pitches)-
                      TreadPosition((r+TreadRingCount-1)%TreadRingCount,s,pitches);
    const auto tangent=Unit(along);
    const auto normal=Unit(Cross(along,across));
    const auto sub=static_cast<std::size_t>(s%TreadSamplesPerPitch);
    const double u=sample==segments?1.0:
        (s/TreadSamplesPerPitch+TreadPitchOffsets[sub])/pitches;
    return {pos,normal,tangent,u,static_cast<double>(ring)/TreadRingCount};
}

inline Section BuildTreadSurface(Quality quality)
{
    Section out;
    const int pitches=TreadPitchCount(quality);
    if(pitches==0)return out;
    const int segments=pitches*TreadSamplesPerPitch;
    const auto stride=static_cast<std::uint32_t>(segments+1);
    out.Vertices.reserve((TreadRingCount+1)*stride);
    out.Indices.reserve(TreadRingCount*static_cast<std::size_t>(segments)*6);
    for(std::size_t ring=0;ring<=TreadRingCount;++ring)
        for(int i=0;i<=segments;++i)
            out.Vertices.push_back(TreadVertex(ring,i,pitches));
    for(std::size_t ring=0;ring<TreadRingCount;++ring)
        for(int i=0;i<segments;++i)
        {
            const auto a=static_cast<std::uint32_t>(ring)*stride+static_cast<std::uint32_t>(i);
            const auto b=a+stride;
            out.Indices.insert(out.Indices.end(),{a,a+1,b,a+1,b+1,b});
        }
    return out;
}

inline Mesh BuildTreaded(Quality quality=Quality::Standard)
{
    auto out=Build(quality);
    if(!out.Valid)return {};
    auto& tire=out.Sections[static_cast<std::size_t>(Surface::Rubber)];
    tire=BuildTreadSurface(quality);
    out.Vertices=0;out.Triangles=0;
    for(const auto& section:out.Sections)
    {
        out.Vertices+=section.Vertices.size();
        out.Triangles+=section.Indices.size()/3;
    }
    out.Valid=Validate(out);
    if(!out.Valid)return {};
    return out;
}

// Maintain the last known good detailed mesh if the new tread fails its
// numerical or topology budget checks. Invalid quality still fails closed.
inline Mesh BuildProductionWheel(Quality quality)
{
    auto mesh=BuildTreaded(quality);
    if(mesh.Valid)return mesh;
    return Build(quality);
}

// The rubber grid alone is bounded at compile time; Validate enforces
// the combined budget with both unchanged metal sections at runtime.
static_assert((TreadRingCount+1)*(20*TreadSamplesPerPitch+1)<MaxVertices);
static_assert(TreadRingCount*20*TreadSamplesPerPitch*2<MaxTriangles);
} // namespace latebrake::wheelmesh
