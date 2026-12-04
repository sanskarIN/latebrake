#include "Vehicles/FourCornerVisualMotion.h"
#include "Vehicles/SweptWheelAlloy.h"
#include "Vehicles/TreadedWheelMesh.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <random>
#include <tuple>

namespace wm=latebrake::wheelmesh;
using namespace latebrake;
namespace
{
void Check(bool ok,const char* message)
{
    if(!ok){std::cerr<<"WheelSpeedPresentation: "<<message<<'\n';std::exit(EXIT_FAILURE);}
}
using Point=std::tuple<long long,long long,long long>;
Point Weld(wm::Vec p){return {std::llround(p.X*1e6),std::llround(p.Y*1e6),std::llround(p.Z*1e6)};}
void CheckClosed(const wm::Section& s)
{
    std::map<std::pair<Point,Point>,std::pair<int,int>> edges;
    for(std::size_t i=0;i<s.Indices.size();i+=3)
    {
        std::array<Point,3> p{};
        for(std::size_t k=0;k<3;++k)p[k]=Weld(s.Vertices[s.Indices[i+k]].Position);
        for(std::size_t k=0;k<3;++k)
        {
            auto a=p[k],b=p[(k+1)%3];
            Check(a!=b,"nondegenerate welded edge");
            const int sign=a<b?1:-1;
            if(sign<0)std::swap(a,b);
            auto& e=edges[{a,b}];++e.first;e.second+=sign;
        }
    }
    for(const auto& e:edges)Check(e.second.first==2&&e.second.second==0,"closed oriented surface");
}
void CheckGeometry(wm::Quality q)
{
    auto swept=wm::BuildSweptWheelAlloy(q);
    auto sharp=wm::BuildProductionWheel(q);
    Check(sharp.Valid&&swept.Valid,"all quality levels build");
    Check(wm::ValidateSweepSection(swept.Metal,false)&&wm::ValidateSweepSection(swept.Bands,true),"validated sections");
    CheckClosed(swept.Metal);CheckClosed(swept.Bands);
    const auto& original=sharp.Sections[wm::SharpAlloySection];
    Check(original.Vertices.size()>swept.Metal.Vertices.size(),"swept version removes discrete spokes and lugs");
    for(std::size_t i=0;i<swept.Metal.Vertices.size();++i)
    {
        const auto& a=swept.Metal.Vertices[i];const auto& b=original.Vertices[i];
        Check(wm::Length(a.Position-b.Position)==0&&wm::Length(a.Normal-b.Normal)==0&&
            wm::Length(a.Tangent-b.Tangent)==0&&a.U==b.U&&a.V==b.V,"identical original rim and hub");
    }
    for(std::size_t i=0;i<swept.Metal.Indices.size();++i)
        Check(swept.Metal.Indices[i]==original.Indices[i],"identical rim and hub indices");
    const auto oldCount=original.Indices.size()/3;
    const auto newCount=(swept.Metal.Indices.size()+swept.Bands.Indices.size())/3;
    // Prior swept bands actually used MORE source alloy triangles at
    // standard/detail quality than sharp spokes. Bound both vertex and
    // triangle cost so an aliasing visual proxy stays geometry-cheaper.
    Check(swept.Metal.Vertices.size() + swept.Bands.Vertices.size() <
          original.Vertices.size(), "swept alloy uses fewer vertices than sharp alloy");
    Check(newCount < oldCount, "swept alloy uses fewer triangles than sharp alloy");
    Check(wm::SweepRadialSegments(q) >= 16 && wm::SweepRadialSegments(q) <= 23,
          "coverage tessellation stays inside the audited budget");
    auto bad=swept.Bands;
    bad.Indices[0]=std::numeric_limits<std::uint32_t>::max();
    Check(!wm::ValidateSweepSection(bad,true),"reject invalid index");
    bad=swept.Bands;bad.Indices[0]=bad.Indices[1];
    Check(!wm::ValidateSweepSection(bad,true),"reject degenerate index");
    bad=swept.Bands;bad.Vertices[0].Position.Z=0;
    Check(!wm::ValidateSweepSection(bad,true),"reject disc/caliper overlap");
    bad=swept.Bands;bad.Vertices[0].Normal={};
    Check(!wm::ValidateSweepSection(bad,true),"reject invalid normal");
    bad=swept.Bands;bad.Vertices[0].U=std::numeric_limits<double>::quiet_NaN();
    Check(!wm::ValidateSweepSection(bad,true),"reject nonfinite UV");
    std::cout<<"alloy triangles sharp="<<oldCount<<" swept="<<newCount<<'\n';
}
}
int main()
{
    for(auto q:{wm::Quality::Compact,wm::Quality::Standard,wm::Quality::Detail})CheckGeometry(q);
    Check(!wm::BuildSweptWheelAlloy(static_cast<wm::Quality>(99)).Valid,"invalid quality");
    // Thresholds use physical speed and seconds, not render frame count.
    for(int fps:{24,30,60,90,120,144,240})
    {
        const double dt=1.0/fps;
        for(double sign:{-1.0,1.0})
        {
            WheelSweepPresentation s{};
            double elapsed=0;
            while(!s.Swept&&elapsed<1){s=AdvanceWheelSweep(s,sign*1800,dt);elapsed+=dt;}
            Check(s.Swept&&elapsed+1e-10>=WheelSweepEnterSeconds&&
                elapsed<=WheelSweepEnterSeconds+dt+1e-10,"frame-rate independent entry dwell");
            for(int i=0;i<fps*3;++i)s=AdvanceWheelSweep(s,sign*1250,dt);
            Check(s.Swept&&s.PendingSeconds==0,"hysteresis holds inside dead band");
            elapsed=0;
            while(s.Swept&&elapsed<1){s=AdvanceWheelSweep(s,sign*900,dt);elapsed+=dt;}
            Check(!s.Swept&&elapsed+1e-10>=WheelSweepExitSeconds&&
                elapsed<=WheelSweepExitSeconds+dt+1e-10,"frame-rate independent exit dwell");
        }
    }
    auto s=AdvanceWheelSweep({},1700,0.10);
    Check(!s.Swept&&s.PendingSeconds>0,"short burst not enough");
    s=AdvanceWheelSweep(s,1499,0.01);
    Check(!s.Swept&&s.PendingSeconds==0,"interruption clears dwell");
    s=AdvanceWheelSweep(s,1700,0.03);
    Check(!s.Swept,"no accumulation across interruptions");
    s=AdvanceWheelSweep({true,0},0,0.01);
    Check(!s.Swept,"stopped wheel returns sharp immediately");
    const auto nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
    for(double bad:{nan,inf,-inf,20001.0,-20001.0})
        Check(!AdvanceWheelSweep({true,0},bad,0.01).Swept,"bad speed resets");
    for(double bad:{nan,inf,-inf,0.0,-0.01,0.251})
        Check(!AdvanceWheelSweep({true,0},1700,bad).Swept,"bad frame resets");
    for(double bad:{nan,inf,-0.01,0.18})
        Check(!AdvanceWheelSweep({true,bad},1700,0.01).Swept,"bad prior resets");
    FourCornerVisualMotion motion;
    FourCornerVisualSample sample{1.0/60,0.0,{}};
    sample.Velocities={{{1800,0},{-1800,0},{0,1800},{800,0}}};
    for(int i=0;i<20;++i)Check(motion.Advance(sample),"valid per-corner frame");
    Check(motion.Current()[0].Sweep.Swept&&motion.Current()[1].Sweep.Swept&&
        !motion.Current()[2].Sweep.Swept&&!motion.Current()[3].Sweep.Swept,
        "forward/reverse independent; lateral rear slide not fake blur");
    const auto before=motion.Current();motion.Suspend();
    for(std::size_t i=0;i<4;++i)Check(!motion.Current()[i].Sweep.Swept&&
        motion.Current()[i].RollDegrees==before[i].RollDegrees&&
        motion.Current()[i].SuspensionOffsetCm==before[i].SuspensionOffsetCm,"pause resets presentation only");
    // Random independent measured velocities and cadence; no visual state
    // may affect any other wheel or the authoritative roll integration.
    std::mt19937_64 rng(0x4c425357454550ULL);
    std::uniform_real_distribution<double> speed(-6000,6000),dt(1.0/240,1.0/24),steer(-1,1);
    std::array<WheelSweepPresentation,4> expected{};
    motion.Reset();
    for(int n=0;n<100000;++n)
    {
        sample={dt(rng),steer(rng),{}};
        for(auto& v:sample.Velocities)v={speed(rng),speed(rng)};
        const auto prior=motion.Current();
        Check(motion.Advance(sample),"random frame accepted");
        const auto targets=VisualAckermannTargets(sample.SteeringInput);
        for(std::size_t i=0;i<4;++i)
        {
            const auto& pose=motion.Current()[i];
            const double halfAlpha=-std::expm1(-FourCornerVisualMotion::SteeringResponsePerSecond*sample.DeltaSeconds*0.5);
            const double heading=(prior[i].SteerDegrees+halfAlpha*(targets[i]-prior[i].SteerDegrees))*VisualWheelPi/180;
            const double rolling=sample.Velocities[i].Forward*std::cos(heading)+sample.Velocities[i].Right*std::sin(heading);
            expected[i]=AdvanceWheelSweep(expected[i],rolling,sample.DeltaSeconds);
            const double roll=std::remainder(prior[i].RollDegrees+rolling*sample.DeltaSeconds/(VisualWheelRadiusCm*(VisualWheelPi/180)),360.0);
            Check(std::abs(std::remainder(pose.RollDegrees-roll,360.0))<1e-9,"roll remains independent of presentation");
            Check(pose.Sweep.Swept==expected[i].Swept&&std::abs(pose.Sweep.PendingSeconds-expected[i].PendingSeconds)<1e-12,"independent presentation state");
        }
        if(n%97==0){motion.Suspend();expected={};}
        if(n%431==0){motion.Reset();expected={};}
    }
    std::cout<<"Wheel sweep geometry, 14 cadence/direction cases, 100000 four-corner frames passed\n";
}
