#include "Vehicles/FixedBrakeCaliperMesh.h"
#include "Vehicles/TreadedWheelMesh.h"
#include "Vehicles/FourCornerVisualMotion.h"
#include <cstdlib>
#include <iostream>
#include <map>
#include <limits>
#include <random>
#include <tuple>

namespace wm=latebrake::wheelmesh;
namespace
{
void Check(bool value,const char* reason)
{
    if(!value){std::cerr<<"FixedBrakeCaliper: "<<reason<<'\n';std::exit(EXIT_FAILURE);}
}
using Point=std::tuple<long long,long long,long long>;
Point Weld(wm::Vec p)
{
    return {std::llround(p.X*1000000),std::llround(p.Y*1000000),std::llround(p.Z*1000000)};
}
void CheckTopology(const wm::Section& section)
{
    std::map<std::pair<Point,Point>,std::pair<int,int>> edges;
    std::map<Point,int> vertices;
    double volume=0;
    for(std::size_t i=0;i<section.Indices.size();i+=3)
    {
        const auto a=section.Vertices[section.Indices[i]].Position;
        const auto b=section.Vertices[section.Indices[i+1]].Position;
        const auto c=section.Vertices[section.Indices[i+2]].Position;
        volume+=wm::Dot(a,wm::Cross(b,c))/6.0;
        const std::array<Point,3> points{{Weld(a),Weld(b),Weld(c)}};
        for(std::size_t j=0;j<3;++j)
        {
            auto p=points[j],q=points[(j+1)%3];
            ++vertices[p];
            Check(p!=q,"no degenerate welded edge");
            const int sign=p<q?1:-1;
            if(sign<0)std::swap(p,q);
            auto& edge=edges[{p,q}];++edge.first;edge.second+=sign;
        }
    }
    for(const auto& edge:edges)
        Check(edge.second.first==2&&edge.second.second==0,"closed consistently oriented manifold");
    const auto euler=static_cast<long long>(vertices.size())-
        static_cast<long long>(edges.size())+static_cast<long long>(section.Indices.size()/3);
    Check(euler==2,"one closed genus-zero solid");
    Check(volume>100&&volume<1000,"positive bounded volume");
}
wm::Vec Rotate(wm::Vec p,double angle)
{
    return {p.X*std::cos(angle)-p.Y*std::sin(angle),
        p.X*std::sin(angle)+p.Y*std::cos(angle),p.Z};
}
void CheckWheelEnvelope(wm::Quality q,const wm::Section& caliper)
{
    const auto wheel=wm::BuildProductionWheel(q);
    Check(wheel.Valid,"previous wheel mesh valid");
    const auto& rotor=wheel.Sections[static_cast<std::size_t>(wm::Surface::Rotor)];
    for(const auto& v:rotor.Vertices)
        Check(std::hypot(v.Position.X,v.Position.Y)<=wm::RotorProfile[2].R+1e-8&&
            std::abs(v.Position.Z)<=wm::RotorProfile[2].Z+1e-8,"rotor envelope matches existing source");
    // For all wheel phases the tire/rim/hub/spoke surfaces can be excluded
    // by invariant radial and axial envelopes. Test full triangle radii,
    // not just their vertices. A rotating triangle's minimum/maximum
    // radial bounds are unchanged by phase rotation.
    for(const auto kind:{wm::Surface::Rubber,wm::Surface::Alloy})
    {
        const auto& section=wheel.Sections[static_cast<std::size_t>(kind)];
        for(std::size_t i=0;i<section.Indices.size();i+=3)
        {
            const auto a=section.Vertices[section.Indices[i]].Position;
            const auto b=section.Vertices[section.Indices[i+1]].Position;
            const auto c=section.Vertices[section.Indices[i+2]].Position;
            const double lo=std::min({a.Z,b.Z,c.Z}),hi=std::max({a.Z,b.Z,c.Z});
            const double maxR=std::max({std::hypot(a.X,a.Y),std::hypot(b.X,b.Y),std::hypot(c.X,c.Y)});
            const double minR2=wm::CaliperTriangleRadiusSquared(a,b,c);
            // A triangle outside the caliper axial envelope, inside its
            // radial inner envelope or outside its outer envelope is safe.
            // Rim and hub triangles that span the axial envelope are thus
            // covered, not simply skipped by checking the vertex heights.
            const double innerChord=wm::CaliperInnerRadius*std::cos(wm::CaliperHalfSweep/wm::CaliperSegments(q));
            Check(lo>wm::MaxCaliperHalfWidth||hi<-wm::MaxCaliperHalfWidth||
                maxR<innerChord||minR2>wm::MaxCaliperRadius*wm::MaxCaliperRadius,
                "all rotating alloy/rubber triangles clear fixed caliper");
        }
    }
    for(std::size_t i=0;i<caliper.Indices.size();i+=3)
    {
        const auto a=caliper.Vertices[caliper.Indices[i]].Position;
        const auto b=caliper.Vertices[caliper.Indices[i+1]].Position;
        const auto c=caliper.Vertices[caliper.Indices[i+2]].Position;
        Check(wm::CaliperTriangleClearsRotor(a,b,c),"all caliper triangles clear full swept rotor cylinder");
    }
}
void CheckInvalid(wm::Quality q,const wm::Section& good)
{
    auto bad=good;bad.Indices[0]=std::numeric_limits<std::uint32_t>::max();
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"invalid index");
    bad=good;bad.Indices[0]=bad.Indices[1];
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"duplicate index");
    bad=good;std::copy_n(bad.Indices.begin()+3,3,bad.Indices.begin());
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"duplicated triangle rejected");
    bad=good;bad.Vertices[0].Normal={};
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"invalid normal");
    bad=good;bad.Vertices[0].Tangent=bad.Vertices[0].Normal;
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"nonorthogonal tangent");
    bad=good;bad.Vertices[0].Position.X=std::numeric_limits<double>::quiet_NaN();
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"invalid position");
    bad=good;bad.Vertices[0].Position.Z=7;
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"spoke clearance violation");
    bad=good;bad.Vertices[0].Position.X=-18;
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"rim clearance violation");
    bad=good;bad.Vertices[0].Position={-14,0,0};
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"rotor clearance violation");
    bad=good;bad.Vertices[0].U=-1;
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"invalid UV");
    bad=good;bad.Vertices.pop_back();
    Check(!wm::ValidateFixedBrakeCaliper(bad,q),"incomplete mesh");
}
}
int main()
{
    std::size_t previous=0;
    for(const auto q:{wm::Quality::Compact,wm::Quality::Standard,wm::Quality::Detail})
    {
        const auto mesh=wm::BuildFixedBrakeCaliper(q);
        Check(mesh.Valid&&wm::ValidateFixedBrakeCaliper(mesh.Geometry,q),"valid all quality levels");
        Check(mesh.Geometry.Indices.size()/3>previous,"bounded increasing detail");
        previous=mesh.Geometry.Indices.size()/3;
        CheckTopology(mesh.Geometry);
        CheckWheelEnvelope(q,mesh.Geometry);
        CheckInvalid(q,mesh.Geometry);
        const auto second=wm::BuildFixedBrakeCaliper(q);
        Check(second.Geometry.Indices==mesh.Geometry.Indices,"deterministic topology");
        for(std::size_t i=0;i<mesh.Geometry.Vertices.size();++i)
            Check(wm::Length(mesh.Geometry.Vertices[i].Position-second.Geometry.Vertices[i].Position)==0,
                "deterministic positions");
        std::cout<<mesh.Geometry.Vertices.size()<<" vertices, "<<previous<<" triangles\n";
    }
    Check(!wm::BuildFixedBrakeCaliper(static_cast<wm::Quality>(99)).Valid,"invalid quality fails closed");
    // Endpoints outside the rotor are not sufficient: a long chord can
    // pass through its center. Validate the full projected triangle.
    Check(!wm::CaliperTriangleClearsRotor({18,0,0},{-18,0,0},{0,18,0}),"reject through-rotor chord");
    Check(wm::CaliperTriangleClearsRotor({18,0,4},{-18,0,4},{0,18,4}),"axial separation valid");
    Check(wm::CaliperTriangleRadiusSquared({1,0,0},{-1,0,0},{2,0,1})==0,"degenerate projection handled");
    Check(wm::CaliperTriangleRadiusSquared({2,0,0},{2,1,0},{2,2,0})==4,"nonzero degenerate projection");
    std::mt19937_64 rng(0x4c4252414b45ull);
    std::uniform_real_distribution<double> angle(-wm::Pi,wm::Pi),speed(-4000,4000),steer(-1,1);
    latebrake::FourCornerVisualMotion motion;
    const auto caliper=wm::BuildFixedBrakeCaliper();
    const auto point=caliper.Geometry.Vertices[0].Position;
    // Rotation around the spindle never changes clearance. The caliper
    // receives steering only, while the rotor receives independent roll.
    for(int i=0;i<50000;++i)
    {
        const double phase=angle(rng);
        const auto p=Rotate(point,phase);
        Check(std::abs(std::hypot(p.X,p.Y)-std::hypot(point.X,point.Y))<1e-10,
            "spindle rotation preserves clearance envelope");
        latebrake::FourCornerVisualSample sample{1.0/60,steer(rng),{}};
        for(auto& v:sample.Velocities)v={speed(rng),speed(rng)};
        Check(motion.Advance(sample),"previous motion model accepts valid animation frame");
        for(std::size_t corner=0;corner<4;++corner)
        {
            const auto pose=motion.Current()[corner];
            Check(std::isfinite(pose.RollDegrees)&&std::abs(pose.RollDegrees)<=180&&
                std::abs(pose.SteerDegrees)<=30,"wheel articulation bounded");
            if(corner>=2)Check(pose.SteerDegrees==0,"rear caliper steering neutral");
        }
        if(i%101==0)
        {
            const auto before=motion.Current();motion.Suspend();
            for(std::size_t corner=0;corner<4;++corner)
                Check(motion.Current()[corner].RollDegrees==before[corner].RollDegrees&&
                    motion.Current()[corner].SteerDegrees==0,"pause preserves roll, neutralizes caliper steering");
        }
    }
    std::cout<<"FixedBrakeCaliper: 50000 animation frames passed\n";
}
