#pragma once

#include "Track/CircuitLayout.h"

#include <array>
#include <cstdint>

namespace latebrake
{
struct RivalSectorPaceEpoch final
{
    std::uint64_t Session = 0;
    std::uint64_t Placement = 0;
    bool operator==(const RivalSectorPaceEpoch&) const noexcept = default;
};

struct RivalVerifiedSectorBoundary final
{
    int ClosedGate = -1;
    int VerifiedSuccessor = -1;
    std::uint64_t Frame = 0;
    double LiveClock = 0.0;
    RivalSectorPaceEpoch Epoch{};
    bool Simulation = false;
};

struct RivalSectorPaceFrame final
{
    int NextGate = -1;
    std::uint64_t Frame = 0;
    RivalSectorPaceEpoch Epoch{};
    double LiveClock = 0.0;
    double FrameSeconds = 0.0;
    CircuitPose Actual{};
    CircuitPoint Velocity{};
    double SafeDeceleration = 0.0;
    bool Simulation = false;
    bool QualifiedRoadContact = false;
    bool Busy = false;
};

inline constexpr std::array<double, 5> RivalSectorLandmarks{0.20, 0.37, 0.54, 0.71, 0.85};

struct RivalSectorMotion final
{
    bool Available = false;
    bool Interior = false;
    double Phase = 0.0;
    double LengthCm = 0.0;
    double ForwardCmS = 0.0;
};

struct RivalSectorPaceProfile final
{
    bool Ready = false;
    int Sector = -1;
    unsigned CleanVisits = 0;
    double MeanSectorSeconds = 0.0;
    std::array<double, RivalSectorLandmarks.size()> PaceCmS{};
};

RivalSectorMotion ReadRivalSectorMotion(const RivalSectorPaceFrame& frame) noexcept;

class RivalSectorPaceHistory final
{
public:
    void Reset() noexcept;
    void OnVerifiedBoundary(const RivalVerifiedSectorBoundary& boundary) noexcept;
    RivalSectorMotion Observe(const RivalSectorPaceFrame& frame) noexcept;
    RivalSectorPaceProfile Profile(int sector) const noexcept;
    void ExcludeAssistedVisit() noexcept;
    bool EligibleCurrentVisit(int sector) const noexcept;

private:
    struct LapSector final
    {
        std::array<double, RivalSectorLandmarks.size()> Pace{};
        double Seconds = 0.0;
        unsigned Ordinal = 0;
    };
    struct SectorHistory final
    {
        LapSector Previous{};
        LapSector Latest{};
        unsigned Visits = 0;
    };
    struct PendingSector final
    {
        int Sector = -1;
        std::uint64_t BoundaryFrame = 0;
        std::uint64_t LastFrame = 0;
        double BoundaryClock = 0.0;
        double LastClock = 0.0;
        double LastPhase = 0.0;
        double HighPhase = 0.0;
        double LastForward = 0.0;
        unsigned Landmarks = 0;
        bool MotionBaseline = false;
        bool HasMeasuredProgress = false;
        bool Tainted = false;
        bool Assisted = false;
        CircuitPoint LastPose{};
        CircuitPoint LastVelocity{};
        std::array<double, RivalSectorLandmarks.size()> Pace{};
    };

    void MatchEpoch(RivalSectorPaceEpoch epoch) noexcept;
    void CloseSector(const RivalVerifiedSectorBoundary& boundary) noexcept;
    RivalSectorPaceEpoch CurrentEpoch{};
    bool HasEpoch = false;
    PendingSector Pending{};
    std::array<SectorHistory, CircuitGateCount> History{};
};
} // namespace latebrake
