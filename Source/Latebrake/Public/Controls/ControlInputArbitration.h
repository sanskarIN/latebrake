#pragma once

#include "Controls/ControlDeviceSession.h"
#include "Controls/ControlBindingProfile.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct ArbitrationPolicy final
{
    double AnalogOwnershipSeconds = 0.35;
    double DigitalOwnershipSeconds = 0.12;
    double OpposingAxisNeutralThreshold = 0.08;
    double SafetyBrakeThreshold = 0.10;
    bool BrakeAlwaysWins = true;
    bool MenuOwnerExclusive = true;
    bool BlockDrivingWhenMenuOpen = true;
    bool BlockAllWhenUnfocused = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(AnalogOwnershipSeconds) && AnalogOwnershipSeconds >= 0.0 &&
               AnalogOwnershipSeconds <= 3.0 && Finite(DigitalOwnershipSeconds) &&
               DigitalOwnershipSeconds >= 0.0 && DigitalOwnershipSeconds <= 3.0 &&
               Finite(OpposingAxisNeutralThreshold) && OpposingAxisNeutralThreshold >= 0.0 &&
               OpposingAxisNeutralThreshold <= 0.5 && Finite(SafetyBrakeThreshold) &&
               SafetyBrakeThreshold >= 0.0 && SafetyBrakeThreshold <= 1.0;
    }
};

struct ActionOwnership final
{
    DeviceId Device{};
    double AcquiredAtSeconds = 0.0;
    double LastSampleSeconds = 0.0;
    double LastValue = 0.0;
    InputEdge LastEdge = InputEdge::None;
    bool Held = false;
    bool Valid = false;
};

struct ArbitrationFrame final
{
    std::array<ActionSignal, static_cast<std::size_t>(ControlAction::Count)> Signals{};
    std::array<bool, static_cast<std::size_t>(ControlAction::Count)> Present{};
    std::size_t Accepted = 0;
    std::size_t Rejected = 0;
    bool Focused = true;
    bool MenuOpen = false;
    bool DrivingBlocked = false;
    bool Valid = false;

    [[nodiscard]] const ActionSignal* Get(ControlAction action) const noexcept
    {
        const auto index = static_cast<std::size_t>(action);
        return action > ControlAction::None && action < ControlAction::Count && Present[index] ?
            &Signals[index] : nullptr;
    }
};

class InputArbitrator final
{
public:
    [[nodiscard]] bool Configure(ArbitrationPolicy policy) noexcept
    {
        if (!policy.Valid()) return false;
        Policy_ = policy;
        Reset();
        return true;
    }

    void Reset() noexcept
    {
        Owners_ = {};
        LastClock_ = 0.0;
        Accepted_ = 0;
        Rejected_ = 0;
    }

    [[nodiscard]] ArbitrationFrame Resolve(
        const ControlBindingProfile& profile,
        const DeviceSession& devices,
        const InputSample* samples,
        std::size_t sampleCount,
        double nowSeconds,
        bool menuOpen,
        bool focused) noexcept
    {
        ArbitrationFrame frame;
        frame.Focused = focused;
        frame.MenuOpen = menuOpen;
        if (!Policy_.Valid() || !Finite(nowSeconds) || nowSeconds < LastClock_ ||
            (sampleCount > 0 && samples == nullptr))
            return frame;
        LastClock_ = nowSeconds;
        if (!focused && Policy_.BlockAllWhenUnfocused)
        {
            ReleaseAll();
            frame.DrivingBlocked = true;
            frame.Valid = true;
            return frame;
        }

        const DeviceId menuOwner = devices.MenuOwner();
        for (std::size_t i = 0; i < sampleCount; ++i)
        {
            const auto& sample = samples[i];
            if (!sample.Valid() || sample.ClockSeconds > nowSeconds + 1.0e-6)
            {
                ++frame.Rejected;
                ++Rejected_;
                continue;
            }
            for (std::size_t bindingIndex = 0; bindingIndex < profile.Size(); ++bindingIndex)
            {
                const auto* binding = profile.At(bindingIndex);
                if (!binding || !binding->Valid() || !binding->Enabled ||
                    binding->Control != sample.Control) continue;
                if (menuOpen && Policy_.MenuOwnerExclusive && menuOwner.Valid() &&
                    sample.Device != menuOwner && binding->Layer != BindingLayer::Global)
                {
                    ++frame.Rejected;
                    ++Rejected_;
                    continue;
                }
                if (menuOpen && Policy_.BlockDrivingWhenMenuOpen &&
                    binding->Layer == BindingLayer::Driving)
                {
                    ++frame.Rejected;
                    ++Rejected_;
                    continue;
                }
                auto signal = Admit(*binding, sample, devices, nowSeconds);
                if (!signal.Valid)
                {
                    ++frame.Rejected;
                    ++Rejected_;
                    continue;
                }
                const auto actionIndex = static_cast<std::size_t>(binding->Action);
                if (frame.Present[actionIndex])
                {
                    signal = Combine(frame.Signals[actionIndex], signal);
                }
                frame.Signals[actionIndex] = signal;
                frame.Present[actionIndex] = signal.Valid;
                ++frame.Accepted;
                ++Accepted_;
            }
        }
        frame.DrivingBlocked = menuOpen && Policy_.BlockDrivingWhenMenuOpen;
        frame.Valid = true;
        return frame;
    }

    [[nodiscard]] std::uint64_t Accepted() const noexcept { return Accepted_; }
    [[nodiscard]] std::uint64_t Rejected() const noexcept { return Rejected_; }

    [[nodiscard]] const ActionOwnership* Owner(ControlAction action) const noexcept
    {
        if (action <= ControlAction::None || action >= ControlAction::Count) return nullptr;
        const auto& owner = Owners_[static_cast<std::size_t>(action)];
        return owner.Valid ? &owner : nullptr;
    }

private:
    [[nodiscard]] ActionSignal Admit(const ActionBinding& binding,
                                     const InputSample& sample,
                                     const DeviceSession& devices,
                                     double nowSeconds) noexcept
    {
        ActionSignal signal;
        signal.Action = binding.Action;
        signal.Device = sample.Device;
        signal.Edge = sample.Edge;
        signal.ClockSeconds = sample.ClockSeconds;
        signal.Value = binding.Control.IsAxis() ? ClampSigned(sample.Value) :
                       (sample.Edge == InputEdge::Released ? 0.0 : 1.0);
        signal.Consumed = binding.ConsumesInput;
        auto& owner = Owners_[static_cast<std::size_t>(binding.Action)];

        if (Policy_.BrakeAlwaysWins && binding.Action == ControlAction::Brake &&
            std::abs(signal.Value) >= Policy_.SafetyBrakeThreshold)
        {
            Acquire(owner, sample, signal.Value);
            signal.Reason = ArbitrationReason::SafetyOverride;
            signal.Valid = true;
            return signal;
        }

        if (!owner.Valid || owner.Device == sample.Device)
        {
            Acquire(owner, sample, signal.Value);
            signal.Reason = owner.Device == devices.Primary() ?
                ArbitrationReason::PrimaryDevice : ArbitrationReason::FreshActivity;
            signal.Valid = true;
            return signal;
        }

        const double lease = binding.Control.IsAxis() ? Policy_.AnalogOwnershipSeconds :
                                                        Policy_.DigitalOwnershipSeconds;
        const bool expired = nowSeconds >= owner.LastSampleSeconds &&
                             nowSeconds - owner.LastSampleSeconds > lease;
        const bool ownerFresh = devices.Fresh(owner.Device, nowSeconds);
        const bool newPrimary = sample.Device == devices.Primary();
        const bool oldHeld = owner.Held && std::abs(owner.LastValue) >
                             Policy_.OpposingAxisNeutralThreshold;
        if ((!ownerFresh || expired || newPrimary) && !oldHeld)
        {
            Acquire(owner, sample, signal.Value);
            signal.Reason = newPrimary ? ArbitrationReason::PrimaryDevice :
                                         ArbitrationReason::FreshActivity;
            signal.Valid = true;
            return signal;
        }
        signal.Reason = oldHeld ? ArbitrationReason::HeldAxis : ArbitrationReason::Ambiguous;
        return signal;
    }

    static void Acquire(ActionOwnership& owner,
                        const InputSample& sample,
                        double value) noexcept
    {
        const bool changedDevice = !owner.Valid || owner.Device != sample.Device;
        owner.Device = sample.Device;
        if (changedDevice) owner.AcquiredAtSeconds = sample.ClockSeconds;
        owner.LastSampleSeconds = sample.ClockSeconds;
        owner.LastValue = value;
        owner.LastEdge = sample.Edge;
        owner.Held = sample.Edge != InputEdge::Released && std::abs(value) > ControlEpsilon;
        owner.Valid = true;
        if (!owner.Held && sample.Edge == InputEdge::Released) owner.Valid = false;
    }

    [[nodiscard]] static ActionSignal Combine(ActionSignal first,
                                              const ActionSignal& second) noexcept
    {
        if (!first.Valid) return second;
        if (!second.Valid) return first;
        if (first.Action != second.Action) return first;
        if (first.Action == ControlAction::Brake || first.Action == ControlAction::Throttle)
        {
            if (std::abs(second.Value) > std::abs(first.Value)) first = second;
            return first;
        }
        if (first.Action == ControlAction::Steer)
        {
            if (first.Device == second.Device)
                first.Value = ClampSigned(first.Value + second.Value);
            else if (std::abs(second.Value) > std::abs(first.Value))
                first = second;
            return first;
        }
        if (second.Edge == InputEdge::Pressed || second.Edge == InputEdge::Repeat)
            return second;
        return first;
    }

    void ReleaseAll() noexcept
    {
        Owners_ = {};
    }

    ArbitrationPolicy Policy_{};
    std::array<ActionOwnership, static_cast<std::size_t>(ControlAction::Count)> Owners_{};
    double LastClock_ = 0.0;
    std::uint64_t Accepted_ = 0;
    std::uint64_t Rejected_ = 0;
};

} // namespace latebrake::controls
