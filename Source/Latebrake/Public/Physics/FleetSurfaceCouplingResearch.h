#pragma once
#include "Physics/FixedTickFleetResearch.h"
#include "Track/RubberEvolutionResearch.h"
#include <array>
#include <cstddef>

namespace LateBrake::PhysicsResearch {
// Explicit virtual road-cell assignments from the caller. No road geometry
// inference, actual pavement sensing or native actuator authority.
struct SurfaceCellInput {
    double areaM2=1, baseFriction=1, rainMmPerHour=0, wetness=0;
};
template<std::size_t Cells> struct SurfaceWheelRoute {
    static constexpr std::size_t NoContact=Cells;
    std::array<std::size_t,4> cell{Cells,Cells,Cells,Cells};
};
template<std::size_t Cars,std::size_t Cells> struct FleetSurfaceState {
    static_assert(Cars>0&&Cars<=64&&Cells>0&&Cells<=256);
    std::array<FleetVehicle,Cars> vehicles{};
    TrackResearch::RubberGrid<Cells> track{};
};
template<std::size_t Cars,std::size_t Cells> struct FleetSurfaceResult {
    bool valid=false;
    FleetSurfaceState<Cars,Cells> next{};
    std::array<SharedChassisResult,Cars> contacts{};
    std::array<double,Cells> physicalEnergyJ{}, numericalEnergyJ{}, appliedFriction{};
    double totalPhysicalJ=0, totalNumericalJ=0;
};
inline bool ValidSurfaceCellInput(const SurfaceCellInput& c) noexcept {
    using shared_contact_detail::In;
    return In(c.areaM2,.1,1e6)&&In(c.baseFriction,0,4)&&
        In(c.rainMmPerHour,0,300)&&In(c.wetness,0,1);
}
inline double SurfaceGripAtStart(const TrackResearch::RubberParameters& p,
    const TrackResearch::RubberState& s,const SurfaceCellInput& c) noexcept {
    return std::clamp(c.baseFriction*(1+s.rubber*((1-c.wetness)*p.dryRubberGain-
        c.wetness*p.wetRubberLoss))*(1-p.dustGripLoss*s.dust),0.0,4.0);
}
// All cars read the same start-of-step surface. Only physical dissipation
// contributes to the next surface state; numerical damping is diagnostic.
// A rejected vehicle or cell discards the whole candidate step.
template<std::size_t Cars,std::size_t Cells> FleetSurfaceResult<Cars,Cells> AdvanceFleetSurface(
    const FleetSurfaceState<Cars,Cells>& state,const TrackResearch::RubberParameters& rubber,
    const std::array<SharedChassisParameters,Cars>& parameters,
    const std::array<SharedChassisInput,Cars>& inputs,
    const std::array<SurfaceWheelRoute<Cells>,Cars>& route,
    const std::array<SurfaceCellInput,Cells>& surface,double seconds) noexcept {
    using shared_contact_detail::In;
    if(!In(seconds,1e-6,.05)||!TrackResearch::ValidRubberParameters(rubber)||
        state.track.active==0||state.track.active>Cells)return {};
    FleetSurfaceResult<Cars,Cells> out{};
    out.next=state;
    for(std::size_t i=0;i<state.track.active;++i){
        if(!ValidSurfaceCellInput(surface[i])||!TrackResearch::ValidRubberState(state.track.cells[i]))return {};
        out.appliedFriction[i]=SurfaceGripAtStart(rubber,state.track.cells[i],surface[i]);
    }
    for(std::size_t i=0;i<Cars;++i){
        auto u=inputs[i];u.seconds=seconds;
        for(std::size_t j=0;j<4;++j){const auto c=route[i].cell[j];
            if(u.wheel[j].contact){
                if(c>=state.track.active)return {};
                u.wheel[j].friction=out.appliedFriction[c];
            }else if(c!=SurfaceWheelRoute<Cells>::NoContact)return {};
        }
        auto step=AdvanceFleetVehicle(parameters[i],state.vehicles[i],u);
        if(!step.valid)return {};
        out.next.vehicles[i]=step.next;out.contacts[i]=step.contact;
        for(std::size_t j=0;j<4;++j){const auto c=route[i].cell[j];
            if(c==SurfaceWheelRoute<Cells>::NoContact)continue;
            out.physicalEnergyJ[c]+=step.contact.wheel[j].physicalDissipationJ;
            out.numericalEnergyJ[c]+=step.contact.wheel[j].numericalDissipationJ;
        }
    }
    std::array<TrackResearch::RubberForcing,Cells> forcing{};
    for(std::size_t i=0;i<state.track.active;++i){
        const auto& c=surface[i];
        forcing[i]={out.physicalEnergyJ[i]/(c.areaM2*seconds),c.rainMmPerHour,c.wetness};
        out.totalPhysicalJ+=out.physicalEnergyJ[i];out.totalNumericalJ+=out.numericalEnergyJ[i];
    }
    const auto update=TrackResearch::AdvanceRubberGrid(rubber,state.track,forcing,seconds);
    if(!update.valid)return {};
    out.next.track=update.next;out.valid=true;return out;
}
} // namespace LateBrake::PhysicsResearch
