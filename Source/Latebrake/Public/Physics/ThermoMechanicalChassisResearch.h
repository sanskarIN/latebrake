#pragma once
#include "Physics/SharedChassisContactResearch.h"
#include "Physics/TireThermalNetworkResearch.h"
#include <array>
#include <cmath>
#include <algorithm>

namespace LateBrake::PhysicsResearch {
// Experimental virtual grip/wear curves. Not a measured compound calibration.
struct TireConditionParameters {
    ThermalNetworkParameters thermal{};
    double tireHeatFraction=.7, treadHeatFraction=.8;
    double optimumKelvin=355, temperatureWidthKelvin=60, minimumTemperatureGrip=.65;
    double minimumWornGrip=.75, wearPerJoule=2e-8;
};
struct TireConditionState {ThermalNetworkState thermal{};double wear=0;};
struct TireEnvironmentInput {double roadKelvin=293.15, airKelvin=293.15, wetCoolingScale=1, brakeTransferJ=0;};
struct ThermoMechanicalState {
    SharedChassisState chassis{};
    std::array<TireConditionState,4> tires{};
};
struct ThermoMechanicalResult {
    bool valid=false;
    ThermoMechanicalState next{};
    SharedChassisResult mechanical{};
    std::array<ThermalNetworkResult,4> thermal{};
    std::array<double,4> appliedFriction{}, tireHeatJ{}, directRoadHeatJ{};
    double tireEnergyChangeJ=0, directRoadTotalJ=0, environmentLossJ=0, brakeHeatJ=0, combinedResidualJ=0;
};
inline bool ValidTireCondition(const TireConditionParameters& p,const TireConditionState& s) noexcept {
    using thermal_network_detail::In;
    return In(p.tireHeatFraction,0,1)&&In(p.treadHeatFraction,0,1)&&
        In(p.optimumKelvin,150,1000)&&In(p.temperatureWidthKelvin,1,500)&&
        In(p.minimumTemperatureGrip,0,1)&&In(p.minimumWornGrip,0,1)&&
        In(p.wearPerJoule,0,1)&&In(s.wear,0,1)&&In(s.thermal.kelvin[0],150,1000);
}
inline double TireConditionGrip(const TireConditionParameters& p,const TireConditionState& s) noexcept {
    const double z=(s.thermal.kelvin[0]-p.optimumKelvin)/p.temperatureWidthKelvin;
    return (p.minimumTemperatureGrip+(1-p.minimumTemperatureGrip)*std::exp(-z*z))*
        (1-(1-p.minimumWornGrip)*s.wear);
}
// One explicit feedback step: starting condition scales grip, the shared
// chassis produces slip energy, then a conservative partition transfers it
// to tire and road. Solver damping never contributes to heat or wear.
// Brake transfer is an independent external thermal input, not shaft work.
inline ThermoMechanicalResult AdvanceThermoMechanicalChassis(const SharedChassisParameters& chassis,
    const std::array<TireConditionParameters,4>& tire,const ThermoMechanicalState& state,
    const SharedChassisInput& input,const std::array<TireEnvironmentInput,4>& environment) noexcept {
    if(!ValidSharedChassis(chassis,input))return {};
    ThermoMechanicalResult out{};out.next=state;auto u=input;
    for(std::size_t i=0;i<4;++i){
        if(!ValidTireCondition(tire[i],state.tires[i]))return {};
        u.wheel[i].friction*=TireConditionGrip(tire[i],state.tires[i]);
        out.appliedFriction[i]=u.wheel[i].friction;
    }
    out.mechanical=AdvanceSharedChassis(chassis,state.chassis,u);
    if(!out.mechanical.valid)return {};
    out.next.chassis=out.mechanical.next;
    for(std::size_t i=0;i<4;++i){
        const auto& p=tire[i];const auto& s=state.tires[i];const auto& e=environment[i];
        const double slip=out.mechanical.wheel[i].physicalDissipationJ;
        out.tireHeatJ[i]=slip*p.tireHeatFraction;
        out.directRoadHeatJ[i]=slip-out.tireHeatJ[i];
        const ThermalNetworkInput f{u.seconds,e.roadKelvin,e.airKelvin,e.wetCoolingScale,
            out.tireHeatJ[i],e.brakeTransferJ,p.treadHeatFraction,u.wheel[i].contact};
        const auto t=AdvanceThermalNetwork(p.thermal,s.thermal,f);
        if(!t.valid)return {};
        out.thermal[i]=t;out.next.tires[i].thermal=t.next;
        out.next.tires[i].wear=std::clamp(s.wear+(1-s.wear)*(-std::expm1(-p.wearPerJoule*slip)),0.0,1.0);
        out.tireEnergyChangeJ+=t.energyChangeJ;out.directRoadTotalJ+=out.directRoadHeatJ[i];
        out.environmentLossJ+=t.roadLossJ+t.airLossJ;out.brakeHeatJ+=e.brakeTransferJ;
    }
    const auto& m=out.mechanical;
    out.combinedResidualJ=m.endEnergyJ-m.startEnergyJ-m.externalWorkJ+m.numericalDissipationJ+
        out.tireEnergyChangeJ+out.directRoadTotalJ+out.environmentLossJ-out.brakeHeatJ;
    const double scale=1+m.startEnergyJ+m.endEnergyJ+std::abs(m.externalWorkJ)+
        std::abs(out.environmentLossJ)+out.brakeHeatJ;
    if(!std::isfinite(out.combinedResidualJ)||std::abs(out.combinedResidualJ)>1e-8*scale+1e-5)return {};
    out.valid=true;return out;
}
} // namespace LateBrake::PhysicsResearch
