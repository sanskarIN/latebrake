#pragma once

#include "Accessibility/ControlTypes.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace latebrake::accessibility
{
struct DeviceObservation final
{
    std::uint64_t deviceToken = 0;
    InputDeviceKind kind = InputDeviceKind::Unknown;
    double timestampSeconds = 0.0;
    double activity = 0.0;
    bool connected = false;

    bool Valid() const noexcept
    {
        return deviceToken != 0 &&
               kind != InputDeviceKind::Unknown &&
               std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0 &&
               std::isfinite(activity) &&
               activity >= 0.0 &&
               activity <= 1.0;
    }
};

struct DeviceSlot final
{
    std::uint64_t token = 0;
    InputDeviceKind kind = InputDeviceKind::Unknown;
    double lastActivitySeconds = 0.0;
    double activity = 0.0;
    bool connected = false;
    std::uint64_t sequence = 0;

    bool Active() const noexcept
    {
        return token != 0 && connected && kind != InputDeviceKind::Unknown;
    }
};

struct DeviceSelection final
{
    std::uint64_t token = 0;
    InputDeviceKind kind = InputDeviceKind::Unknown;
    DeviceTransitionReason reason = DeviceTransitionReason::None;
    bool changed = false;
    bool valid = false;
};

class InputDeviceTracker final
{
public:
    void Reset() noexcept
    {
        slots_ = {};
        selectedToken_ = 0;
        selectedKind_ = InputDeviceKind::Unknown;
        sequence_ = 0;
        focus_ = true;
    }

    void SetFocus(bool focus) noexcept
    {
        if (focus_ == focus)
        {
            return;
        }
        focus_ = focus;
        if (!focus)
        {
            selectedToken_ = 0;
            selectedKind_ = InputDeviceKind::Unknown;
        }
    }

    bool HasFocus() const noexcept { return focus_; }

    DeviceSelection Observe(const DeviceObservation& observation) noexcept
    {
        DeviceSelection result;
        if (!observation.Valid())
        {
            return result;
        }
        auto index = FindToken(observation.deviceToken);
        if (!index)
        {
            index = FindFree();
        }
        if (!index)
        {
            index = OldestSlot();
        }
        if (!index)
        {
            return result;
        }

        auto& slot = slots_[*index];
        const bool sameToken = slot.token == observation.deviceToken;
        if (sameToken && observation.timestampSeconds < slot.lastActivitySeconds)
        {
            return result;
        }
        slot.token = observation.deviceToken;
        slot.kind = observation.kind;
        slot.lastActivitySeconds = observation.timestampSeconds;
        slot.activity = observation.activity;
        slot.connected = observation.connected;
        slot.sequence = ++sequence_;

        if (!focus_)
        {
            return result;
        }

        if (!observation.connected)
        {
            if (selectedToken_ == observation.deviceToken)
            {
                const auto fallback = MostRecentConnected(observation.deviceToken);
                const auto previous = selectedToken_;
                if (fallback)
                {
                    selectedToken_ = slots_[*fallback].token;
                    selectedKind_ = slots_[*fallback].kind;
                }
                else
                {
                    selectedToken_ = 0;
                    selectedKind_ = InputDeviceKind::Unknown;
                }
                result.token = selectedToken_;
                result.kind = selectedKind_;
                result.reason = DeviceTransitionReason::DeviceDisconnected;
                result.changed = previous != selectedToken_;
                result.valid = selectedToken_ != 0;
            }
            return result;
        }

        if (selectedToken_ == 0)
        {
            selectedToken_ = observation.deviceToken;
            selectedKind_ = observation.kind;
            result = {
                selectedToken_,
                selectedKind_,
                DeviceTransitionReason::FirstInput,
                true,
                true,
            };
            return result;
        }

        if (selectedToken_ == observation.deviceToken)
        {
            result = {
                selectedToken_,
                selectedKind_,
                DeviceTransitionReason::None,
                false,
                true,
            };
            return result;
        }

        const auto selected = FindToken(selectedToken_);
        const bool selectedMissing =
            !selected ||
            !slots_[*selected].connected;
        const bool stronger =
            selectedMissing ||
            (observation.activity >= ActivitySwitchThreshold &&
             observation.timestampSeconds >=
                slots_[*selected].lastActivitySeconds + MinimumSwitchIntervalSeconds);

        if (stronger)
        {
            selectedToken_ = observation.deviceToken;
            selectedKind_ = observation.kind;
            result = {
                selectedToken_,
                selectedKind_,
                DeviceTransitionReason::MoreRecentInput,
                true,
                true,
            };
            return result;
        }

        result = {
            selectedToken_,
            selectedKind_,
            DeviceTransitionReason::None,
            false,
            true,
        };
        return result;
    }

    DeviceSelection Prefer(std::uint64_t token) noexcept
    {
        DeviceSelection result;
        if (!focus_)
        {
            return result;
        }
        const auto index = FindToken(token);
        if (!index || !slots_[*index].connected)
        {
            return result;
        }
        const bool changed = selectedToken_ != token;
        selectedToken_ = token;
        selectedKind_ = slots_[*index].kind;
        result = {
            selectedToken_,
            selectedKind_,
            DeviceTransitionReason::ExplicitPreference,
            changed,
            true,
        };
        return result;
    }

    std::uint64_t SelectedToken() const noexcept { return selectedToken_; }
    InputDeviceKind SelectedKind() const noexcept { return selectedKind_; }

    const DeviceSlot* Slot(std::size_t index) const noexcept
    {
        return index < MaximumDevices ? &slots_[index] : nullptr;
    }

    std::size_t ConnectedCount() const noexcept
    {
        std::size_t count = 0;
        for (const auto& slot : slots_)
        {
            count += slot.Active() ? 1u : 0u;
        }
        return count;
    }

private:
    static constexpr double ActivitySwitchThreshold = 0.15;
    static constexpr double MinimumSwitchIntervalSeconds = 0.08;

    std::optional<std::size_t> FindToken(std::uint64_t token) const noexcept
    {
        for (std::size_t i = 0; i < slots_.size(); ++i)
        {
            if (slots_[i].token == token)
            {
                return i;
            }
        }
        return std::nullopt;
    }

    std::optional<std::size_t> FindFree() const noexcept
    {
        for (std::size_t i = 0; i < slots_.size(); ++i)
        {
            if (slots_[i].token == 0)
            {
                return i;
            }
        }
        return std::nullopt;
    }

    std::optional<std::size_t> OldestSlot() const noexcept
    {
        std::optional<std::size_t> result;
        std::uint64_t oldest = UINT64_MAX;
        for (std::size_t i = 0; i < slots_.size(); ++i)
        {
            if (!slots_[i].connected && slots_[i].sequence < oldest)
            {
                result = i;
                oldest = slots_[i].sequence;
            }
        }
        return result;
    }

    std::optional<std::size_t> MostRecentConnected(
        std::uint64_t excluding) const noexcept
    {
        std::optional<std::size_t> result;
        std::uint64_t newest = 0;
        for (std::size_t i = 0; i < slots_.size(); ++i)
        {
            const auto& slot = slots_[i];
            if (slot.token != excluding &&
                slot.Active() &&
                slot.sequence >= newest)
            {
                result = i;
                newest = slot.sequence;
            }
        }
        return result;
    }

    std::array<DeviceSlot, MaximumDevices> slots_{};
    std::uint64_t selectedToken_ = 0;
    InputDeviceKind selectedKind_ = InputDeviceKind::Unknown;
    std::uint64_t sequence_ = 0;
    bool focus_ = true;
};
} // namespace latebrake::accessibility
