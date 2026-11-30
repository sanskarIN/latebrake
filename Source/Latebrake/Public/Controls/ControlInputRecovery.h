#pragma once

#include "Controls/ControlActionState.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct RecoveryPolicy final
{
    double MaximumHeldDigitalSeconds = 30.0;
    double MaximumHeldAnalogSeconds = 120.0;
    double MaximumSilenceWhileHeldSeconds = 2.0;
    double NeutralThreshold = 0.03;
    bool ClearOnFocusLoss = true;
    bool ClearOnDeviceDisconnect = true;
    bool RequireNeutralAfterClear = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(MaximumHeldDigitalSeconds) && MaximumHeldDigitalSeconds > 0.0 &&
               MaximumHeldDigitalSeconds <= 600.0 && Finite(MaximumHeldAnalogSeconds) &&
               MaximumHeldAnalogSeconds > 0.0 && MaximumHeldAnalogSeconds <= 3600.0 &&
               Finite(MaximumSilenceWhileHeldSeconds) && MaximumSilenceWhileHeldSeconds > 0.0 &&
               MaximumSilenceWhileHeldSeconds <= 30.0 && Finite(NeutralThreshold) &&
               NeutralThreshold >= 0.0 && NeutralThreshold <= 0.25;
    }
};

enum class RecoveryReason : std::uint8_t
{
    None,
    FocusLost,
    DeviceDisconnected,
    HeldTooLong,
    SilentHeldInput,
    InvalidClock
};

struct RecoveryDecision final
{
    RecoveryReason Reason = RecoveryReason::None;
    bool ClearDriving = false;
    bool ClearMenu = false;
    bool ReleaseTouch = false;
    bool RequireNeutral = false;
    bool Valid = false;
};

class InputRecoveryGuard final
{
public:
    [[nodiscard]] bool Configure(RecoveryPolicy policy) noexcept
    {
        if (!policy.Valid()) return false;
        Policy_ = policy;
        Reset();
        return true;
    }

    void Reset() noexcept
    {
        LastActivity_ = {};
        LastClock_ = 0.0;
        NeutralRequired_ = false;
    }

    void ObserveActivity(ControlAction action, double clockSeconds) noexcept
    {
        if (action <= ControlAction::None || action >= ControlAction::Count ||
            !Finite(clockSeconds) || clockSeconds < LastClock_) return;
        LastClock_ = clockSeconds;
        LastActivity_[static_cast<std::size_t>(action)] = clockSeconds;
    }

    [[nodiscard]] RecoveryDecision Review(const ActionStateTable& states,
                                          double clockSeconds,
                                          bool focused,
                                          bool activeDeviceConnected) noexcept
    {
        RecoveryDecision decision;
        if (!Policy_.Valid() || !Finite(clockSeconds) || clockSeconds < LastClock_)
        {
            decision.Reason = RecoveryReason::InvalidClock;
            return decision;
        }
        LastClock_ = clockSeconds;
        if (!focused && Policy_.ClearOnFocusLoss)
            return MakeDecision(RecoveryReason::FocusLost, true);
        if (!activeDeviceConnected && Policy_.ClearOnDeviceDisconnect)
            return MakeDecision(RecoveryReason::DeviceDisconnected, true);
        for (std::uint8_t raw = 1; raw < static_cast<std::uint8_t>(ControlAction::Count); ++raw)
        {
            const auto action = static_cast<ControlAction>(raw);
            const auto* state = states.Get(action);
            if (!state || !state->Valid || !state->Held) continue;
            const double heldLimit = ActionIsAnalog(action) ? Policy_.MaximumHeldAnalogSeconds :
                                                             Policy_.MaximumHeldDigitalSeconds;
            if (state->HeldSeconds > heldLimit)
                return MakeDecision(RecoveryReason::HeldTooLong,
                                    DefaultLayer(action) == BindingLayer::Driving);
            const double lastActivity = LastActivity_[raw];
            if (lastActivity > 0.0 && clockSeconds - lastActivity > Policy_.MaximumSilenceWhileHeldSeconds)
                return MakeDecision(RecoveryReason::SilentHeldInput,
                                    DefaultLayer(action) == BindingLayer::Driving);
        }
        decision.Valid = true;
        return decision;
    }

    void ClearNeutralRequirement() noexcept { NeutralRequired_ = false; }
    [[nodiscard]] bool NeutralRequired() const noexcept { return NeutralRequired_; }

private:
    [[nodiscard]] RecoveryDecision MakeDecision(RecoveryReason reason,
                                                bool driving) noexcept
    {
        RecoveryDecision decision;
        decision.Reason = reason;
        decision.ClearDriving = driving || reason == RecoveryReason::FocusLost ||
                                reason == RecoveryReason::DeviceDisconnected;
        decision.ClearMenu = !driving || reason == RecoveryReason::FocusLost;
        decision.ReleaseTouch = true;
        decision.RequireNeutral = Policy_.RequireNeutralAfterClear && decision.ClearDriving;
        decision.Valid = true;
        NeutralRequired_ = decision.RequireNeutral;
        return decision;
    }

    RecoveryPolicy Policy_{};
    std::array<double, static_cast<std::size_t>(ControlAction::Count)> LastActivity_{};
    double LastClock_ = 0.0;
    bool NeutralRequired_ = false;
};

} // namespace latebrake::controls
