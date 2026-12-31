#pragma once

#include "Racing/RacePitService.h"
#include "Vehicles/ChassisGroundContactTraction.h"

#include <cstdint>

namespace latebrake
{
enum class SimulationPitPhase
{
    Unavailable,
    AwaitingPark,
    ParkedHold,
    AwaitingPhysicalExit,
    ExitConfirmed
};

struct SimulationPitAdmission final
{
    bool Valid = false;
    SimulationPitPhase Phase = SimulationPitPhase::Unavailable;
    bool ParkedInterval = false;
    bool RearmAllowed = false;
    bool VisitAllowed = true;
    double SupportedExitSeconds = 0.0;
    double ExitDisplacementCm = 0.0;
};

// Adds measured location continuity to the existing local race's pit timer.
// Does not award a stop: RacePitService owns the continuous 2.5s hold,
// service count, HUD progress, and once-per-visit transition.
class SimulationPitService final
{
public:
    SimulationPitAdmission Advance(const PitServiceObservation& sample,
        const ChassisGroundContactSample& contact,
        std::uint64_t teleportRevision, bool armed) noexcept;
    void Reset() noexcept; // exact new race, not pause/recovery/mode change
    void Suspend() noexcept;
    void ServiceCommitted() noexcept;

private:
    enum class Region { None, Park, Exit };
    struct MeasuredPoint final
    {
        double X = 0.0;
        double Y = 0.0;
        double Speed = 0.0;
    };

    void Begin(Region region, const MeasuredPoint& point,
        std::uint64_t teleportRevision) noexcept;
    bool ExitRequired = false;
    Region LastRegion = Region::None;
    std::uint64_t LastRevision = 0;
    MeasuredPoint Previous{};
    MeasuredPoint Anchor{};
    double ExitSeconds = 0.0;
};
} // namespace latebrake
