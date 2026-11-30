#pragma once

#include "Controls/ControlActionState.h"
#include "Controls/ControlFocusSafety.h"
#include "Controls/ControlDeviceSession.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct ControlStateSnapshot final
{
    std::array<double, static_cast<std::size_t>(ControlAction::Count)> Values{};
    std::array<bool, static_cast<std::size_t>(ControlAction::Count)> Held{};
    DeviceId ActiveDevice{};
    DeviceId PrimaryDevice{};
    std::uint64_t ActionRevision = 0;
    std::uint64_t DeviceRevision = 0;
    std::uint64_t FocusEpoch = 0;
    double ClockSeconds = 0.0;
    bool Focused = true;
    bool MenuOpen = false;
    bool DrivingAllowed = true;
    bool Valid = false;
};

inline ControlStateSnapshot CaptureControlState(const ActionStateTable& actions,
                                                const DeviceSession& devices,
                                                const FocusSafetyState& focus,
                                                double clockSeconds) noexcept
{
    ControlStateSnapshot snapshot;
    if (!Finite(clockSeconds) || clockSeconds < 0.0 || !focus.Valid) return snapshot;
    for (std::uint8_t raw = 1; raw < static_cast<std::uint8_t>(ControlAction::Count); ++raw)
    {
        const auto action = static_cast<ControlAction>(raw);
        const auto* state = actions.Get(action);
        if (!state || !state->Valid) return {};
        snapshot.Values[raw] = state->Value;
        snapshot.Held[raw] = state->Held;
    }
    snapshot.ActiveDevice = devices.Active();
    snapshot.PrimaryDevice = devices.Primary();
    snapshot.ActionRevision = actions.Revision();
    snapshot.DeviceRevision = devices.Revision();
    snapshot.FocusEpoch = focus.Epoch;
    snapshot.ClockSeconds = clockSeconds;
    snapshot.Focused = focus.Focused;
    snapshot.MenuOpen = focus.MenuOpen;
    snapshot.DrivingAllowed = focus.DrivingAllowed;
    snapshot.Valid = true;
    return snapshot;
}

inline bool SameControlState(const ControlStateSnapshot& a,
                             const ControlStateSnapshot& b,
                             double tolerance = 1.0e-6) noexcept
{
    if (!a.Valid || !b.Valid || a.Focused != b.Focused || a.MenuOpen != b.MenuOpen ||
        a.DrivingAllowed != b.DrivingAllowed || a.ActiveDevice != b.ActiveDevice ||
        a.PrimaryDevice != b.PrimaryDevice) return false;
    for (std::size_t i = 1; i < a.Values.size(); ++i)
        if (!Approx(a.Values[i], b.Values[i], tolerance) || a.Held[i] != b.Held[i]) return false;
    return true;
}

} // namespace latebrake::controls
