#include "Vehicles/TreadedWheelMesh.h"
#include "Vehicles/FourCornerVisualMotion.h"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <random>
#include <tuple>

namespace wm=latebrake::wheelmesh;
namespace
{
void Check(bool condition,const char* message)
{
    if(!condition){std::cerr<<"TreadedWheelMesh: "<<message<<'\n';std::exit(EXIT_FAILURE);}
}
bool Near(double a,double b,double tolerance=1e-8)
{
    return std::abs(a-b)<=tolerance;
}
bool EqualVertex(const wm::Vertex& a,const wm::Vertex& b)
{
    return wm::Length(a.Position-b.Position)==0&&wm::Length(a.Normal-b.Normal)==0&&
        wm::Length(a.Tangent-b.Tangent)==0&&a.U==b.U&&a.V==b.V;
}
using Key=std::tuple<long long,long long,long long>;
Key Weld(wm::Vec p)
{
    return {std::llround(p.X*1000000),std::llround(p.Y*1000000),std::llround(p.Z*1000000)};
}
void CheckClosed(const wm::Section& surface)
{
    std::map<std::pair<Key,Key>,std::pair<int,int>> edges;
    std::map<Key,int> vertices;
    double signedVolume=0;
    for(const auto& v:surface.Vertices)vertices.try_emplace(Weld(v.Position),0);
    for(std::size_t i=0;i<surface.Indices.size();i+=3)
    {
        const auto a=surface.Vertices[surface.Indices[i]].Position;
        const auto b=surface.Vertices[surface.Indices[i+1]].Position;
        const auto c=surface.Vertices[surface.Indices[i+2]].Position;
        signedVolume+=wm::Dot(a,wm::Cross(b,c))/6.0;
        for(std::size_t j=0;j<3;++j)
        {
            auto x=Weld(surface.Vertices[surface.Indices[i+j]].Position);
            auto y=Weld(surface.Vertices[surface.Indices[i+(j+1)%3]].Position);
            Check(x!=y,"no collapsed edges after welding UV seams");
            const int direction=x<y?1:-1;
            if(direction<0)std::swap(x,y);
            auto& e=edges[{x,y}];++e.first;e.second+=direction;
        }
    }
    for(const auto& e:edges)
        Check(e.second.first==2&&e.second.second==0,"closed consistently wound rubber surface");
    const auto euler=static_cast<long long>(vertices.size())-
        static_cast<long long>(edges.size())+static_cast<long long>(surface.Indices.size()/3);
    Check(euler==0,"closed tyre has toroidal Euler characteristic");
    Check(signedVolume>0&&signedVolume<wm::Pi*wm::RadiusCm*wm::RadiusCm*2*wm::HalfWidthCm,
          "outward wound hollow rubber volume is positive and bounded");
}
void CheckQuality(wm::Quality q)
{
    const auto baseline=wm::Build(q);
    const auto mesh=wm::BuildTreaded(q);
    const auto production=wm::BuildProductionWheel(q);
    const int pitches=wm::TreadPitchCount(q);
    const int segments=pitches*wm::TreadSamplesPerPitch;
    const auto stride=static_cast<std::size_t>(segments+1);
    Check(mesh.Valid&&wm::Validate(mesh)&&production.Valid,"valid runtime geometry");
    Check(mesh.Triangles==production.Triangles&&mesh.Vertices==production.Vertices,
          "production builder selects tread geometry");
    Check(mesh.Vertices<=wm::MaxVertices&&mesh.Triangles<=wm::MaxTriangles,"combined geometry budget");
    for(std::size_t k=1;k<wm::SectionCount;++k)
    {
        const auto& before=baseline.Sections[k];const auto& after=mesh.Sections[k];
        Check(before.Indices==after.Indices&&before.Vertices.size()==after.Vertices.size(),"metal topology unchanged");
        for(std::size_t i=0;i<before.Vertices.size();++i)
            Check(EqualVertex(before.Vertices[i],after.Vertices[i]),"metal vertices unchanged");
    }
    const auto& s=mesh.Sections[0];
    Check(s.Vertices.size()==(wm::TreadRingCount+1)*stride,"exact rubber vertex count");
    Check(s.Indices.size()==wm::TreadRingCount*static_cast<std::size_t>(segments)*6,"exact rubber index count");
    CheckClosed(s);
    double maxR=0,minZ=0,maxZ=0;
    for(std::size_t ring=0;ring<=wm::TreadRingCount;++ring)
    {
        const auto& a=s.Vertices[ring*stride];const auto& b=s.Vertices[(ring+1)*stride-1];
        Check(wm::Length(a.Position-b.Position)==0&&wm::Length(a.Normal-b.Normal)==0&&
              wm::Length(a.Tangent-b.Tangent)==0&&a.U==0&&b.U==1&&a.V==b.V,"circumferential seam exact");
    }
    for(std::size_t i=0;i<stride;++i)
    {
        const auto& a=s.Vertices[i];const auto& b=s.Vertices[wm::TreadRingCount*stride+i];
        Check(wm::Length(a.Position-b.Position)==0&&wm::Length(a.Normal-b.Normal)==0&&
              wm::Length(a.Tangent-b.Tangent)==0&&a.V==0&&b.V==1&&a.U==b.U,"cross-section seam exact");
    }
    for(std::size_t ring=0;ring<wm::TreadRingCount;++ring)
    {
        const auto profile=wm::TreadProfileRing(ring);
        double lo=100,hi=0;
        for(std::size_t i=0;i<stride;++i)
        {
            const auto& v=s.Vertices[ring*stride+i];
            const auto& reflected=s.Vertices[(wm::TreadRingCount-1-ring)*stride+i];
            const double radius=std::hypot(v.Position.X,v.Position.Y);
            maxR=std::max(maxR,radius);minZ=std::min(minZ,v.Position.Z);maxZ=std::max(maxZ,v.Position.Z);
            lo=std::min(lo,radius);hi=std::max(hi,radius);
            Check(Near(v.Position.X,reflected.Position.X)&&Near(v.Position.Y,reflected.Position.Y)&&
                Near(v.Position.Z,-reflected.Position.Z),"both sidewalls mirror in spindle coordinates");
            Check(Near(v.Normal.X,reflected.Normal.X)&&Near(v.Normal.Y,reflected.Normal.Y)&&
                Near(v.Normal.Z,-reflected.Normal.Z),"mirrored normals");
            if(i+1<stride)Check(v.U<s.Vertices[ring*stride+i+1].U,"monotonic angular UVs");
        }
        Check(Near(hi,profile.Radius)&&Near(hi-lo,profile.GrooveDepth),"real recessed groove depth and preserved block height");
    }
    Check(Near(maxR,wm::RadiusCm)&&Near(minZ,-wm::HalfWidthCm)&&Near(maxZ,wm::HalfWidthCm),"original wheel envelope preserved");
    // Both circumferential grooves are recessed relative to the adjacent ribs.
    Check(wm::TreadProfileRing(11).Radius<wm::TreadProfileRing(10).Radius&&
          wm::TreadProfileRing(12).Radius<wm::TreadProfileRing(13).Radius,"two continuous crown channels");
    const auto again=wm::BuildTreadSurface(q);
    Check(s.Indices==again.Indices&&s.Vertices.size()==again.Vertices.size(),"repeatable topology");
    for(std::size_t i=0;i<s.Vertices.size();++i)
        Check(EqualVertex(s.Vertices[i],again.Vertices[i]),"repeatable generated attributes");
    // Verify actual angular repetition at every ring and pitch boundary.
    for(std::size_t ring=0;ring<wm::TreadRingCount;++ring)
        for(int p=0;p<pitches;++p)
            for(int j=0;j<wm::TreadSamplesPerPitch;++j)
            {
                const auto a=wm::TreadPosition(ring,j,pitches);
                const auto b=wm::TreadPosition(ring,p*wm::TreadSamplesPerPitch+j,pitches);
                Check(Near(std::hypot(a.X,a.Y),std::hypot(b.X,b.Y))&&a.Z==b.Z,"pitch repetition");
            }
    auto bad=mesh;
    bad.Sections[0].Indices[0]=std::numeric_limits<std::uint32_t>::max();
    Check(!wm::Validate(bad),"corrupt tread index rejected");
    bad=mesh;bad.Sections[0].Vertices[0].Normal={};
    Check(!wm::Validate(bad),"corrupt tread normal rejected");
    bad=mesh;bad.Sections[0].Vertices[0].Position.Z=100;
    Check(!wm::Validate(bad),"invalid sidewall extent rejected");
    std::cout<<pitches<<" pitches: "<<mesh.Vertices<<" vertices, "<<mesh.Triangles<<" triangles\n";
}

// The geometry's spin axis and radius must agree with Phase 01A. Exercise
// actual generated tread vertices under the measured wheel poses, without
// attempting to replace the native engine quaternion/rendering test.
void CheckAnimationCompatibility()
{
    static_assert(wm::RadiusCm==latebrake::VisualWheelRadiusCm);
    const auto mesh=wm::BuildTreaded(wm::Quality::Detail);
    const auto& vertices=mesh.Sections[0].Vertices;
    latebrake::FourCornerVisualMotion motion;
    std::mt19937 rng(12026);
    std::uniform_real_distribution<double> speed(-10000,10000),steer(-1,1),dt(0.001,0.1);
    for(int i=0;i<50000;++i)
    {
        latebrake::FourCornerVisualSample sample{dt(rng),steer(rng),{}};
        for(auto& v:sample.Velocities)v={speed(rng),speed(rng)*0.4};
        Check(motion.Advance(sample),"valid animation frame");
        const auto& v=vertices[static_cast<std::size_t>(rng())%vertices.size()].Position;
        for(const auto& pose:motion.Current())
        {
            const double angle=pose.RollDegrees*wm::Pi/180;
            const wm::Vec rotated{v.X*std::cos(angle)-v.Y*std::sin(angle),
                v.X*std::sin(angle)+v.Y*std::cos(angle),v.Z};
            Check(Near(wm::Length(rotated),wm::Length(v))&&
                std::hypot(rotated.X,rotated.Y)<=wm::RadiusCm+1e-8,"rigid roll preserves wheel envelope");
        }
        if(i%101==0)motion.Suspend();
        if(i%199==0)motion.Reset();
    }
}
}
int main()
{
    for(auto q:{wm::Quality::Compact,wm::Quality::Standard,wm::Quality::Detail})CheckQuality(q);
    for(auto q:{static_cast<wm::Quality>(-1),static_cast<wm::Quality>(3),static_cast<wm::Quality>(999)})
        Check(!wm::BuildProductionWheel(q).Valid&&wm::BuildTreadSurface(q).Vertices.empty(),"invalid quality fails closed");
    for(int n:{-1,0,21,std::numeric_limits<int>::max()})
        Check(wm::Length(wm::TreadPosition(0,0,n))==0&&wm::Length(wm::TreadVertex(0,0,n).Normal)==0,"invalid pitch bounds");
    Check(wm::Length(wm::TreadPosition(wm::TreadRingCount,0,8))==0&&
          wm::Length(wm::TreadPosition(0,-1,8))==0&&wm::Length(wm::TreadPosition(0,48,8))==0,"invalid ring/sample bounds");
    CheckAnimationCompatibility();
    std::cout<<"Tread topology, exact seams, material preservation and 50000 pose frames passed\n";
}
