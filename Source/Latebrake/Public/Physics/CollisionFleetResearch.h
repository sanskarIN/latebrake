#pragma once
#include "Physics/ContinuousDiskCollisionResearch.h"
#include "Physics/FixedTickFleetResearch.h"

namespace LateBrake::PhysicsResearch {
// Strang-style contact/drift/contact composition. Circular bodies interact
// only in the drift; tire and external impulses use the two half steps.
// Collision impulses act at the centre line and do not directly change yaw.
template<std::size_t N> struct CollisionFleetTick {
    bool valid=false;
    std::array<FleetVehicle,N> next{};
    unsigned events=0;
    double externalWorkJ=0,tirePhysicalJ=0,tireNumericalJ=0,collisionLossJ=0,energyResidualJ=0;
};
namespace collision_fleet_detail {
inline void Account(const SharedChassisResult& r,double& work,double& physical,double& numeric) noexcept {
    work+=r.externalWorkJ;physical+=r.physicalDissipationJ;numeric+=r.numericalDissipationJ;
}
} // namespace collision_fleet_detail
template<std::size_t N> CollisionFleetTick<N> AdvanceCollisionFleetTick(
    const std::array<FleetVehicle,N>& initial,const std::array<SharedChassisParameters,N>& parameters,
    const std::array<SharedChassisInput,N>& inputs,const std::array<double,N>& radii,
    const DiskCollisionParameters& collision,double seconds) noexcept {
    static_assert(N>0&&N<=64);
    if(!disk_detail::In(seconds,2e-6,.05))return {};
    CollisionFleetTick<N> out{};out.next=initial;
    std::array<DiskBody,N> disks{};double start=0,end=0;
    for(std::size_t i=0;i<N;++i){
        auto u=inputs[i];u.seconds=seconds*.5;
        const auto& s=initial[i];const auto& p=parameters[i];
        if(!ValidFleetPose(s.pose))return {};
        const auto a=AdvanceSharedChassis(p,s.chassis,u);
        if(!a.valid)return {};
        start+=a.startEnergyJ;out.next[i].chassis=a.next;
        collision_fleet_detail::Account(a,out.externalWorkJ,out.tirePhysicalJ,out.tireNumericalJ);
        const double c=std::cos(s.pose.headingRad),n=std::sin(s.pose.headingRad);
        disks[i]={s.pose.xM,s.pose.yM,c*a.next.vx-n*a.next.vy,n*a.next.vx+c*a.next.vy,p.massKg,radii[i]};
    }
    const auto drift=AdvanceDiskDrift(disks,collision,seconds);
    if(!drift.valid)return {};
    out.events=drift.events;out.collisionLossJ=drift.dissipatedJ;
    for(std::size_t i=0;i<N;++i){
        auto& s=out.next[i];const auto& b=drift.next[i];
        s.pose={b.xM,b.yM,std::remainder(s.pose.headingRad+seconds*s.chassis.yawRadS,2*std::numbers::pi)};
        if(!ValidFleetPose(s.pose))return {};
        const double c=std::cos(s.pose.headingRad),n=std::sin(s.pose.headingRad);
        s.chassis.vx=c*b.vxMps+n*b.vyMps;s.chassis.vy=-n*b.vxMps+c*b.vyMps;
        auto u=inputs[i];u.seconds=seconds*.5;
        const auto a=AdvanceSharedChassis(parameters[i],s.chassis,u);
        if(!a.valid)return {};
        s.chassis=a.next;end+=a.endEnergyJ;
        collision_fleet_detail::Account(a,out.externalWorkJ,out.tirePhysicalJ,out.tireNumericalJ);
    }
    out.energyResidualJ=end-start-out.externalWorkJ+out.tirePhysicalJ+out.tireNumericalJ+out.collisionLossJ;
    if(!std::isfinite(out.energyResidualJ)||std::abs(out.energyResidualJ)>1e-9*(1+start+end+std::abs(out.externalWorkJ)))return {};
    out.valid=true;return out;
}
template<std::size_t N> struct CollisionFleetUpdate {
    bool valid=false,blocked=false;
    FixedTickFleetState<N> next{};
    std::uint32_t completedTicks=0;
    std::uint64_t events=0;
    double externalWorkJ=0,tirePhysicalJ=0,tireNumericalJ=0,collisionLossJ=0;
};
// Inputs remain constant over offered ticks. A rejected collision step leaves
// the full tick's time debt and prior completed fleet state intact.
template<std::size_t N> CollisionFleetUpdate<N> AdvanceCollisionFleet(
    const FixedTickParameters& clock,const FixedTickFleetState<N>& initial,
    const std::array<SharedChassisParameters,N>& parameters,const std::array<SharedChassisInput,N>& inputs,
    const std::array<double,N>& radii,const DiskCollisionParameters& collision,std::uint64_t elapsedNs) noexcept {
    const auto plan=PlanFixedTicks(clock,initial.clock,elapsedNs);
    if(!plan.valid||clock.tickNs<2000||clock.tickNs>50'000'000)return {};
    const double seconds=static_cast<double>(clock.tickNs)*1e-9;
    if(!disk_detail::In(collision.restitution,0,1)||collision.maximumEvents==0||collision.maximumEvents>4096)return {};
    for(std::size_t i=0;i<N;++i){auto u=inputs[i];u.seconds=seconds*.5;
        if(!ValidSharedChassis(parameters[i],u)||!ValidFleetPose(initial.vehicles[i].pose)||
           !shared_contact_detail::StateValid(initial.vehicles[i].chassis)||!disk_detail::In(radii[i],.1,10))return {};
    }
    CollisionFleetUpdate<N> out{};out.next=initial;
    for(std::uint32_t i=0;i<plan.offeredTicks;++i){
        const auto a=AdvanceCollisionFleetTick(out.next.vehicles,parameters,inputs,radii,collision,seconds);
        if(!a.valid){out.blocked=true;break;}
        out.next.vehicles=a.next;++out.completedTicks;out.events+=a.events;
        out.externalWorkJ+=a.externalWorkJ;out.tirePhysicalJ+=a.tirePhysicalJ;
        out.tireNumericalJ+=a.tireNumericalJ;out.collisionLossJ+=a.collisionLossJ;
    }
    const auto done=CompleteFixedTicks(clock,initial.clock,elapsedNs,out.completedTicks);
    if(!done.valid)return {};
    out.next.clock=done.next;out.valid=true;return out;
}
} // namespace LateBrake::PhysicsResearch
