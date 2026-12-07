#include "Physics/ThermoMechanicalChassisResearch.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <limits>
using namespace LateBrake::PhysicsResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-8){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
static std::uint64_t rng=912;
static double U(){rng=rng*6364136223846793005ULL+1;return static_cast<double>(rng>>11)*0x1p-53;}
int main(){
    SharedChassisParameters chassis{};std::array<TireConditionParameters,4> p{};
    ThermoMechanicalState s{};SharedChassisInput u{};std::array<TireEnvironmentInput,4> env{};
    u.seconds=.005;s.chassis.vx=20;s.chassis.spinRadS.fill(90);
    for(auto& w:u.wheel)w={0,3500,1,40,true};
    auto a=AdvanceThermoMechanicalChassis(chassis,p,s,u,env);CHECK(a.valid&&a.mechanical.physicalDissipationJ>0);
    double sum=0;for(std::size_t i=0;i<4;++i){sum+=a.tireHeatJ[i]+a.directRoadHeatJ[i];CHECK(a.next.tires[i].wear>0);}
    CHECK(Near(sum,a.mechanical.physicalDissipationJ));CHECK(Near(a.combinedResidualJ,0,1e-6));
    auto hot=s;for(auto& t:hot.tires)t.thermal.kelvin.fill(355);
    auto b=AdvanceThermoMechanicalChassis(chassis,p,hot,u,env);CHECK(b.valid&&b.appliedFriction[0]>a.appliedFriction[0]);
    auto worn=hot;worn.tires[0].wear=1;b=AdvanceThermoMechanicalChassis(chassis,p,worn,u,env);CHECK(b.valid&&Near(b.appliedFriction[0],.75));
    auto noHeat=p;for(auto& x:noHeat)x.tireHeatFraction=0;
    b=AdvanceThermoMechanicalChassis(chassis,noHeat,s,u,env);CHECK(b.valid&&Near(b.directRoadTotalJ,b.mechanical.physicalDissipationJ));
    CHECK(b.tireEnergyChangeJ==0&&b.mechanical.numericalDissipationJ>0);
    auto bad=env;bad[3].roadKelvin=std::numeric_limits<double>::quiet_NaN();CHECK(!AdvanceThermoMechanicalChassis(chassis,p,s,u,bad).valid);
    auto air=u;air.wheel[0]={};auto braking=env;braking[0].brakeTransferJ=20;
    b=AdvanceThermoMechanicalChassis(chassis,p,s,air,braking);CHECK(b.valid&&b.tireHeatJ[0]==0&&b.next.tires[0].wear==0&&b.brakeHeatJ==20);
    double worst=0;
    for(int i=0;i<10000;++i){auto q=s;auto v=u;auto e=env;auto pp=p;
        q.chassis.vx=U()*50;q.chassis.vy=(U()-.5)*10;q.chassis.yawRadS=(U()-.5)*2;
        for(std::size_t j=0;j<4;++j){q.chassis.spinRadS[j]=U()*150;q.tires[j].thermal.kelvin.fill(280+U()*130);q.tires[j].wear=U();
            v.wheel[j].friction=U()*2;v.wheel[j].shaftTorqueNm=(U()-.5)*200;
            pp[j].tireHeatFraction=U();e[j].roadKelvin=280+U()*50;e[j].brakeTransferJ=U()*100;}
        const auto r=AdvanceThermoMechanicalChassis(chassis,pp,q,v,e);CHECK(r.valid);
        CHECK(std::abs(r.combinedResidualJ)<1e-5);double total=0;
        for(std::size_t j=0;j<4;++j){total+=r.tireHeatJ[j]+r.directRoadHeatJ[j];CHECK(r.next.tires[j].wear>=q.tires[j].wear);}
        CHECK(Near(total,r.mechanical.physicalDissipationJ));worst=std::max(worst,std::abs(r.combinedResidualJ));
    }
    double slip=0,wearExponent=0;auto state=s;
    for(int i=0;i<30000;++i){const auto r=AdvanceThermoMechanicalChassis(chassis,p,state,u,env);CHECK(r.valid);
        slip+=r.mechanical.wheel[0].physicalDissipationJ;wearExponent+=p[0].wearPerJoule*r.mechanical.wheel[0].physicalDissipationJ;state=r.next;}
    CHECK(slip>0&&Near(state.tires[0].wear,-std::expm1(-wearExponent),1e-10));
    std::printf("10000 randomized coupled cases; 30000 chassis ticks; max combined residual %.12g J\n",worst);
}
