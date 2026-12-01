#pragma once

#include "Controls/ControlAxisCalibration.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
enum class CalibrationWizardStage : std::uint8_t
{
    Idle,
    Rest,
    NegativeTravel,
    PositiveTravel,
    FullSweep,
    Reviewing,
    Completed,
    Failed,
    Cancelled
};

enum class CalibrationWizardFault : std::uint8_t
{
    None,
    InvalidClock,
    InvalidSample,
    InsufficientRest,
    MissingNegativeTravel,
    MissingPositiveTravel,
    InsufficientTravel,
    UnstableRest,
    Timeout,
    InvalidCalibration
};

struct CalibrationWizardPolicy final
{
    double RestSeconds = 1.0;
    double DirectionSeconds = 2.5;
    double FullSweepSeconds = 3.0;
    double TotalTimeoutSeconds = 30.0;
    std::size_t MinimumRestSamples = 8;
    std::size_t MinimumTravelSamples = 12;
    double RequiredTravel = 0.70;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(RestSeconds) && RestSeconds >= 0.25 && RestSeconds <= 5.0 &&
               Finite(DirectionSeconds) && DirectionSeconds >= 0.5 && DirectionSeconds <= 10.0 &&
               Finite(FullSweepSeconds) && FullSweepSeconds >= 0.5 && FullSweepSeconds <= 10.0 &&
               Finite(TotalTimeoutSeconds) && TotalTimeoutSeconds >= 5.0 && TotalTimeoutSeconds <= 120.0 &&
               MinimumRestSamples >= 3 && MinimumRestSamples <= 256 &&
               MinimumTravelSamples >= 4 && MinimumTravelSamples <= 256 &&
               Finite(RequiredTravel) && RequiredTravel >= 0.25 && RequiredTravel <= 1.5;
    }
};

struct CalibrationWizardProgress final
{
    CalibrationWizardStage Stage = CalibrationWizardStage::Idle;
    CalibrationWizardFault Fault = CalibrationWizardFault::None;
    double StageProgress = 0.0;
    double TotalElapsedSeconds = 0.0;
    std::size_t Samples = 0;
    CalibrationObservation Observation{};
    AxisCalibration Candidate{};
    CalibrationQuality Quality{};
    bool ReadyToAdvance = false;
    bool Valid = false;
};

class CalibrationWizard final
{
public:
    [[nodiscard]] bool Configure(CalibrationWizardPolicy policy) noexcept
    {
        if (!policy.Valid()) return false;
        Policy_ = policy;
        Reset();
        return true;
    }

    void Reset() noexcept
    {
        Recorder_.Reset();
        Stage_ = CalibrationWizardStage::Idle;
        Fault_ = CalibrationWizardFault::None;
        StartedAt_ = 0.0;
        StageStartedAt_ = 0.0;
        LastClock_ = 0.0;
        Centered_ = true;
        Inverted_ = false;
        Candidate_ = {};
        Quality_ = {};
    }

    [[nodiscard]] bool Begin(bool centered, bool inverted, double clockSeconds) noexcept
    {
        if (!Policy_.Valid() || !Finite(clockSeconds) || clockSeconds < 0.0) return false;
        Reset();
        Centered_ = centered;
        Inverted_ = inverted;
        StartedAt_ = clockSeconds;
        StageStartedAt_ = clockSeconds;
        LastClock_ = clockSeconds;
        Stage_ = CalibrationWizardStage::Rest;
        return true;
    }

    void Cancel() noexcept
    {
        if (Stage_ == CalibrationWizardStage::Completed) return;
        Stage_ = CalibrationWizardStage::Cancelled;
        Fault_ = CalibrationWizardFault::None;
        Candidate_ = {};
    }

    [[nodiscard]] bool Observe(double raw, double clockSeconds) noexcept
    {
        if (!Running()) return false;
        if (!Finite(clockSeconds) || clockSeconds < LastClock_)
        {
            Fail(CalibrationWizardFault::InvalidClock);
            return false;
        }
        LastClock_ = clockSeconds;
        if (clockSeconds - StartedAt_ > Policy_.TotalTimeoutSeconds)
        {
            Fail(CalibrationWizardFault::Timeout);
            return false;
        }
        const bool atRest = Stage_ == CalibrationWizardStage::Rest;
        if (!Recorder_.Observe(raw, clockSeconds, atRest))
        {
            Fail(CalibrationWizardFault::InvalidSample);
            return false;
        }
        return true;
    }

    [[nodiscard]] bool Advance(double clockSeconds) noexcept
    {
        if (!Running() || !Finite(clockSeconds) || clockSeconds < LastClock_) return false;
        LastClock_ = clockSeconds;
        const auto observation = Recorder_.Review();
        switch (Stage_)
        {
        case CalibrationWizardStage::Rest:
            if (observation.RestSamples < Policy_.MinimumRestSamples)
            {
                Fault_ = CalibrationWizardFault::InsufficientRest;
                return false;
            }
            if (!observation.StableRest)
            {
                Fault_ = CalibrationWizardFault::UnstableRest;
                return false;
            }
            Stage_ = Centered_ ? CalibrationWizardStage::NegativeTravel :
                                CalibrationWizardStage::PositiveTravel;
            break;
        case CalibrationWizardStage::NegativeTravel:
            if (!observation.SpansNegative)
            {
                Fault_ = CalibrationWizardFault::MissingNegativeTravel;
                return false;
            }
            Stage_ = CalibrationWizardStage::PositiveTravel;
            break;
        case CalibrationWizardStage::PositiveTravel:
            if (!observation.SpansPositive && Centered_)
            {
                Fault_ = CalibrationWizardFault::MissingPositiveTravel;
                return false;
            }
            if (observation.Travel < Policy_.RequiredTravel)
            {
                Fault_ = CalibrationWizardFault::InsufficientTravel;
                return false;
            }
            Stage_ = CalibrationWizardStage::FullSweep;
            break;
        case CalibrationWizardStage::FullSweep:
            if (observation.Samples < Policy_.MinimumTravelSamples ||
                observation.Travel < Policy_.RequiredTravel)
            {
                Fault_ = CalibrationWizardFault::InsufficientTravel;
                return false;
            }
            Stage_ = CalibrationWizardStage::Reviewing;
            break;
        case CalibrationWizardStage::Reviewing:
        {
            Candidate_ = BuildCalibration(observation, Centered_, Inverted_);
            Quality_ = ReviewCalibrationQuality(observation, Centered_);
            if (!Candidate_.Valid() || !Quality_.Valid || !Quality_.Stable || !Quality_.FullTravelObserved)
            {
                Fail(CalibrationWizardFault::InvalidCalibration);
                return false;
            }
            Candidate_.Validated = true;
            Stage_ = CalibrationWizardStage::Completed;
            break;
        }
        default:
            return false;
        }
        StageStartedAt_ = clockSeconds;
        Fault_ = CalibrationWizardFault::None;
        return true;
    }

    [[nodiscard]] CalibrationWizardProgress Progress(double clockSeconds) const noexcept
    {
        CalibrationWizardProgress result;
        result.Stage = Stage_;
        result.Fault = Fault_;
        result.Candidate = Candidate_;
        result.Quality = Quality_;
        result.Samples = Recorder_.Size();
        result.Observation = Recorder_.Review();
        if (!Finite(clockSeconds) || clockSeconds < StartedAt_) return result;
        result.TotalElapsedSeconds = clockSeconds - StartedAt_;
        double duration = 1.0;
        switch (Stage_)
        {
        case CalibrationWizardStage::Rest: duration = Policy_.RestSeconds; break;
        case CalibrationWizardStage::NegativeTravel:
        case CalibrationWizardStage::PositiveTravel: duration = Policy_.DirectionSeconds; break;
        case CalibrationWizardStage::FullSweep: duration = Policy_.FullSweepSeconds; break;
        default: duration = 1.0; break;
        }
        result.StageProgress = std::clamp((clockSeconds - StageStartedAt_) /
                                          std::max(duration, ControlEpsilon), 0.0, 1.0);
        result.ReadyToAdvance = ReadyToAdvance(result.Observation, clockSeconds);
        result.Valid = true;
        return result;
    }

    [[nodiscard]] CalibrationWizardStage Stage() const noexcept { return Stage_; }
    [[nodiscard]] CalibrationWizardFault Fault() const noexcept { return Fault_; }
    [[nodiscard]] const AxisCalibration& Candidate() const noexcept { return Candidate_; }
    [[nodiscard]] bool Completed() const noexcept { return Stage_ == CalibrationWizardStage::Completed; }

private:
    [[nodiscard]] bool Running() const noexcept
    {
        return Stage_ != CalibrationWizardStage::Idle &&
               Stage_ != CalibrationWizardStage::Completed &&
               Stage_ != CalibrationWizardStage::Failed &&
               Stage_ != CalibrationWizardStage::Cancelled;
    }

    [[nodiscard]] bool ReadyToAdvance(const CalibrationObservation& observation,
                                      double clockSeconds) const noexcept
    {
        const double elapsed = clockSeconds - StageStartedAt_;
        switch (Stage_)
        {
        case CalibrationWizardStage::Rest:
            return elapsed >= Policy_.RestSeconds &&
                   observation.RestSamples >= Policy_.MinimumRestSamples && observation.StableRest;
        case CalibrationWizardStage::NegativeTravel:
            return elapsed >= 0.25 && observation.SpansNegative;
        case CalibrationWizardStage::PositiveTravel:
            return elapsed >= 0.25 && ((!Centered_ && observation.Travel >= Policy_.RequiredTravel) ||
                   (Centered_ && observation.SpansPositive));
        case CalibrationWizardStage::FullSweep:
            return elapsed >= Policy_.FullSweepSeconds && observation.Travel >= Policy_.RequiredTravel;
        case CalibrationWizardStage::Reviewing:
            return observation.Valid;
        default:
            return false;
        }
    }

    void Fail(CalibrationWizardFault fault) noexcept
    {
        Fault_ = fault;
        Stage_ = CalibrationWizardStage::Failed;
        Candidate_ = {};
        Quality_ = {};
    }

    CalibrationWizardPolicy Policy_{};
    AxisCalibrationRecorder Recorder_{};
    CalibrationWizardStage Stage_ = CalibrationWizardStage::Idle;
    CalibrationWizardFault Fault_ = CalibrationWizardFault::None;
    double StartedAt_ = 0.0;
    double StageStartedAt_ = 0.0;
    double LastClock_ = 0.0;
    bool Centered_ = true;
    bool Inverted_ = false;
    AxisCalibration Candidate_{};
    CalibrationQuality Quality_{};
};

} // namespace latebrake::controls
