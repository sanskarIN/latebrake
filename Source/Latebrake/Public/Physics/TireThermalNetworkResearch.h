#pragma once
#include <array>
#include <cmath>
#include <algorithm>

namespace LateBrake::PhysicsResearch {
// Three lumped thermal nodes: tread, carcass, enclosed gas. SI units.
// Fixed-volume ideal gas pressure is a diagnostic, not a calibrated tire model.
struct ThermalNetworkParameters {
    std::array<double,3> capacity{3500,21000,1200};
    double treadCarcass=75, carcassGas=25, treadRoad=70, treadAir=20, carcassAir=10;
    double referenceAbsoluteKpa=310, referenceKelvin=293.15, ambientPressureKpa=101.325;
};
struct ThermalNetworkState {std::array<double,3> kelvin{293.15,293.15,293.15};};
struct ThermalNetworkInput {
    double seconds=0, roadKelvin=293.15, airKelvin=293.15, wetCoolingScale=1;
    double physicalSlipJ=0, brakeTransferJ=0, treadSlipFraction=.8;
    bool contact=false;
};
struct ThermalNetworkResult {
    bool valid=false;
    ThermalNetworkState next{};
    double treadToCarcassJ=0, carcassToGasJ=0, roadLossJ=0, airLossJ=0;
    double energyChangeJ=0, energyResidualJ=0, pressureAbsoluteKpa=0, pressureGaugeKpa=0;
};
namespace thermal_network_detail {
inline bool In(double v,double lo,double hi) noexcept {return std::isfinite(v)&&v>=lo&&v<=hi;}
inline bool Valid(const ThermalNetworkParameters& p,const ThermalNetworkState& s,
                  const ThermalNetworkInput& u) noexcept {
    for(double c:p.capacity)if(!In(c,1,1e6))return false;
    for(double t:s.kelvin)if(!In(t,150,1000))return false;
    for(double g:{p.treadCarcass,p.carcassGas,p.treadRoad,p.treadAir,p.carcassAir})
        if(!In(g,0,1e6))return false;
    return In(p.referenceAbsoluteKpa,1,2000)&&In(p.referenceKelvin,150,1000)&&
        In(p.ambientPressureKpa,1,200)&&In(u.seconds,1e-6,10)&&
        In(u.roadKelvin,150,1000)&&In(u.airKelvin,150,1000)&&In(u.wetCoolingScale,1,10)&&
        In(u.physicalSlipJ,0,1e7)&&In(u.brakeTransferJ,0,1e7)&&In(u.treadSlipFraction,0,1)&&
        (u.contact||u.physicalSlipJ==0);
}
} // namespace thermal_network_detail
// Backward Euler on a strictly diagonally dominant tridiagonal M-matrix.
// Internal heat transfers cancel; external fluxes are integrated at the same
// implicit endpoint used by the state equation. No numerical loss is heat.
inline ThermalNetworkResult AdvanceThermalNetwork(const ThermalNetworkParameters& p,
    const ThermalNetworkState& s,const ThermalNetworkInput& u) noexcept {
    using namespace thermal_network_detail;
    if(!Valid(p,s,u))return {};
    const double h=u.seconds, k=h*p.treadCarcass, l=h*p.carcassGas;
    const double r=u.contact?h*p.treadRoad*u.wetCoolingScale:0;
    const double a=h*p.treadAir,b=h*p.carcassAir;
    const auto& c=p.capacity;const auto& t=s.kelvin;
    // Solve temperature increments, avoiding cancellation at tiny timesteps.
    const double d0=c[0]+k+r+a,d1=c[1]+k+l+b,d2=c[2]+l;
    const double f0=k*(t[1]-t[0])+r*(u.roadKelvin-t[0])+a*(u.airKelvin-t[0])+u.treadSlipFraction*u.physicalSlipJ;
    const double f1=k*(t[0]-t[1])+l*(t[2]-t[1])+b*(u.airKelvin-t[1])+(1-u.treadSlipFraction)*u.physicalSlipJ+u.brakeTransferJ;
    const double f2=l*(t[1]-t[2]);
    const double q1=d1-k*k/d0, y1=f1+k*f0/d0;
    const double q2=d2-l*l/q1, y2=f2+l*y1/q1;
    if(!(q1>0&&q2>0))return {};
    const double z2=y2/q2,z1=(y1+l*z2)/q1,z0=(f0+k*z1)/d0;
    ThermalNetworkResult out{};out.next.kelvin={t[0]+z0,t[1]+z1,t[2]+z2};
    const auto& n=out.next.kelvin;
    for(double v:n)if(!In(v,150,1000))return {};
    out.treadToCarcassJ=k*(n[0]-n[1]);out.carcassToGasJ=l*(n[1]-n[2]);
    out.roadLossJ=r*(n[0]-u.roadKelvin);
    out.airLossJ=a*(n[0]-u.airKelvin)+b*(n[1]-u.airKelvin);
    for(std::size_t i=0;i<3;++i)out.energyChangeJ+=c[i]*(n[i]-t[i]);
    out.energyResidualJ=out.energyChangeJ-u.physicalSlipJ-u.brakeTransferJ+out.roadLossJ+out.airLossJ;
    const double scale=1+std::abs(out.energyChangeJ)+u.physicalSlipJ+u.brakeTransferJ+
        std::abs(out.roadLossJ)+std::abs(out.airLossJ);
    const double roundoff=1e-9*(1+c[0]+c[1]+c[2]);
    if(!std::isfinite(out.energyResidualJ)||std::abs(out.energyResidualJ)>1e-8*scale+roundoff)return {};
    out.pressureAbsoluteKpa=p.referenceAbsoluteKpa*n[2]/p.referenceKelvin;
    out.pressureGaugeKpa=out.pressureAbsoluteKpa-p.ambientPressureKpa;
    out.valid=true;return out;
}
} // namespace LateBrake::PhysicsResearch
