#pragma once

#include "AI/RivalLeaderDecelerationEvidence.h"

namespace latebrake
{
struct RivalBrakeWaveForecast final
{
    bool Available = false;
    bool ExtraRisk = false;
    double HorizonSeconds = 0.0;
    double ConstantGapCm = 0.0;
    double ProjectedGapCm = 0.0;
    double GapReserveCm = 0.0;
    double ThrottleCeiling = 1.0;
};

RivalBrakeWaveForecast ForecastLeaderBrakeWave(const RivalLeaderDeceleration& evidence,
                                                double safeDeceleration) noexcept;

enum class LeaderBrakeWavePhase
{
    Legacy, Unavailable, Steady, Gathering, Lift, ClearDwell, Handback
};

struct RivalLeaderBrakeWaveDecision final
{
    PilotCommand Command{};
    LeaderBrakeWavePhase Phase = LeaderBrakeWavePhase::Unavailable;
    RivalBrakeWaveForecast Forecast{};
    double PositiveThrottleCeiling = 1.0;
};

// Supplements ordinary following only when a real decline in the same
// leader's forward pace adds material risk over constant-velocity following.
class RivalLeaderBrakeWave final
{
public:
    static constexpr double QuietClearSeconds = 0.16;
    static constexpr double LiftReleaseRatePerSecond = 1.50;

    void Reset() noexcept;
    RivalLeaderBrakeWaveDecision Apply(PilotCommand command,
                                      const RivalLeaderDecelerationSample& input) noexcept;

private:
    void ReleaseImmediately() noexcept;
    RivalLeaderDecelerationEvidence Evidence;
    bool HasLift = false;
    double Ceiling = 1.0;
    double CoherentClearSeconds = 0.0;
};
} // namespace latebrake
