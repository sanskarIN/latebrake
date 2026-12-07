#pragma once
#include "Physics/FixedTickBudgetResearch.h"
#include "Physics/SharedChassisContactResearch.h"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace LateBrake::PhysicsResearch {
// Offline independent-vehicle simulation; no inter-car collision solver.
// State velocities use the instantaneous body frame, pose uses world metres.
struct FleetPose {
    double xM=0, yM=0, headingRad=0;
};
struct FleetVehicle {
    SharedChassisState chassis{};
    FleetPose pose{};
};
struct FleetVehicleStep {
    bool valid=false;
    FleetVehicle next{};
    SharedChassisResult contact{};
};
inline bool ValidFleetPose(const FleetPose& p) noexcept {
    using shared_contact_detail::In;
    return In(p.xM,-1e8,1e8)&&In(p.yM,-1e8,1e8)&&
        In(p.headingRad,-std::numbers::pi,std::numbers::pi);
}
// Contact impulses use the initial fixed body basis. Trapezoidal world
// translation and midpoint yaw advance pose; rotate final velocity into the
// new body basis without changing translational kinetic energy.
inline FleetVehicleStep AdvanceFleetVehicle(const SharedChassisParameters& p,
    const FleetVehicle& s,const SharedChassisInput& u) noexcept {
    if(!ValidFleetPose(s.pose))return {};
    FleetVehicleStep out{};
    out.contact=AdvanceSharedChassis(p,s.chassis,u);
    if(!out.contact.valid)return {};
    auto& next=out.next;
    next.chassis=out.contact.next;
    const double angle=s.pose.headingRad;
    const double delta=0.5*u.seconds*(s.chassis.yawRadS+next.chassis.yawRadS);
    const double c=std::cos(angle),n=std::sin(angle);
    const double dx=0.5*u.seconds*(s.chassis.vx+next.chassis.vx);
    const double dy=0.5*u.seconds*(s.chassis.vy+next.chassis.vy);
    next.pose={s.pose.xM+c*dx-n*dy,s.pose.yM+n*dx+c*dy,
        std::remainder(angle+delta,2*std::numbers::pi)};
    const double dc=std::cos(delta),dn=std::sin(delta);
    const double vx=next.chassis.vx,vy=next.chassis.vy;
    next.chassis.vx=dc*vx+dn*vy;
    next.chassis.vy=-dn*vx+dc*vy;
    if(!ValidFleetPose(next.pose)||!shared_contact_detail::StateValid(next.chassis))return {};
    out.valid=true;
    return out;
}
template<std::size_t N> struct FixedTickFleetState {
    static_assert(N>0&&N<=64);
    FixedTickState clock{};
    std::array<FleetVehicle,N> vehicles{};
};
template<std::size_t N> struct FixedTickFleetResult {
    bool valid=false;
    bool blocked=false;
    std::size_t blockedVehicle=N;
    std::uint32_t completedTicks=0;
    FixedTickCompletion clock{};
    FixedTickFleetState<N> next{};
    std::array<double,N> physicalDissipationJ{}, numericalDissipationJ{}, externalWorkJ{};
};
// Control inputs are held constant for the admitted ticks. Their seconds
// field is ignored: the integer clock alone defines the physics step size.
// Each fleet tick commits all vehicles or none. If a later tick fails, prior
// successful ticks are retained and unfinished elapsed time remains debt.
template<std::size_t N> FixedTickFleetResult<N> AdvanceFixedTickFleet(
    const FixedTickParameters& timing,const FixedTickFleetState<N>& state,
    const std::array<SharedChassisParameters,N>& parameters,
    const std::array<SharedChassisInput,N>& inputs,std::uint64_t elapsedNs) noexcept {
    const auto plan=PlanFixedTicks(timing,state.clock,elapsedNs);
    if(!plan.valid||timing.tickNs>50'000'000)return {};
    const double seconds=static_cast<double>(timing.tickNs)*1e-9;
    auto commands=inputs;
    for(std::size_t i=0;i<N;++i){
        commands[i].seconds=seconds;
        if(!ValidSharedChassis(parameters[i],commands[i])||
            !ValidFleetPose(state.vehicles[i].pose)||
            !shared_contact_detail::StateValid(state.vehicles[i].chassis))return {};
    }
    FixedTickFleetResult<N> out{};
    out.next=state;
    for(std::uint32_t tick=0;tick<plan.offeredTicks;++tick){
        std::array<FleetVehicleStep,N> candidate{};
        for(std::size_t i=0;i<N;++i){
            candidate[i]=AdvanceFleetVehicle(parameters[i],out.next.vehicles[i],commands[i]);
            if(!candidate[i].valid){out.blocked=true;out.blockedVehicle=i;break;}
        }
        if(out.blocked)break;
        for(std::size_t i=0;i<N;++i){
            out.next.vehicles[i]=candidate[i].next;
            out.physicalDissipationJ[i]+=candidate[i].contact.physicalDissipationJ;
            out.numericalDissipationJ[i]+=candidate[i].contact.numericalDissipationJ;
            out.externalWorkJ[i]+=candidate[i].contact.externalWorkJ;
        }
        ++out.completedTicks;
    }
    out.clock=CompleteFixedTicks(timing,state.clock,elapsedNs,out.completedTicks);
    if(!out.clock.valid)return {};
    out.next.clock=out.clock.next;
    out.valid=true;
    return out;
}
} // namespace LateBrake::PhysicsResearch
