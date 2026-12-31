#pragma once

#include "Track/CircuitLayout.h"

namespace latebrake
{
struct FleetIncomingStraight;
enum class BendLine { Center, Inside, Outside };
enum class BendAimStatus
{
    LegacyMode, InvalidObservation, OutsideSupportedGeometry, NoClearCandidate,
    Stabilizing, Guidance
};

struct BendLineSample final
{
    int NextGate = -1;
    CircuitPose Rival{};
    CircuitPoint Player{};
    CircuitPoint RivalVelocity{};
    CircuitPoint PlayerVelocity{};
    double FrameSeconds = 0.0;
    bool Simulation = false;
    bool PhysicsReady = false;
    bool PlayerReady = false;
};

struct BendLineAim final
{
    CircuitPoint Target{};
    BendLine Line = BendLine::Center;
    BendAimStatus Status = BendAimStatus::InvalidObservation;
    unsigned UsableCandidates = 0;
    bool GivesGuidance() const noexcept { return Status == BendAimStatus::Guidance; }
};

// Geometry and measured world-motion projection only. This is not a
// collision guarantee, passing command, race classification or pace boost.
class RivalBendLineStrategy final
{
public:
    static constexpr double PreferenceHoldSeconds = 0.24;
    static constexpr double MaxSideStepCm = 160.0;
    static constexpr double NearGateBiasCm = 110.0;
    static constexpr double OpenBiasCm = 250.0;

    void Reset() noexcept;
    BendLineAim Update(const BendLineSample& s) noexcept;

private:
    static double Dot(CircuitPoint a, CircuitPoint b) noexcept;
    static bool ValidVelocity(CircuitPoint v) noexcept;
    static bool ProjectedConflict(const BendLineSample& s,
        const FleetIncomingStraight& route, double along, double side,
        double span, double sideDelta, double horizon) noexcept;
    static bool ClipWindow(double origin, double change, double bound,
                           double& start, double& end) noexcept;
    void LoseGuidance() noexcept;
    void ClearPending() noexcept;

    int Gate = -1;
    BendLine Active = BendLine::Center;
    BendLine Pending = BendLine::Center;
    bool HasActive = false;
    bool HasPending = false;
    double PendingSeconds = 0.0;
};
} // namespace latebrake
