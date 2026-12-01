#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace latebrake::controls
{
struct DeviceActivity final
{
    DeviceId Id{};
    DeviceConnectionState State = DeviceConnectionState::Unknown;
    double ConnectedAtSeconds = 0.0;
    double LastActivitySeconds = 0.0;
    double LastAnalogMagnitude = 0.0;
    std::uint64_t LastSequence = 0;
    std::uint64_t AcceptedSamples = 0;
    std::uint64_t RejectedSamples = 0;
    bool HasHeldDigitalInput = false;
    bool HasHeldAnalogInput = false;
    bool MenuOwner = false;
    bool Valid = false;
};

struct DeviceSessionPolicy final
{
    double ActivityFreshnessSeconds = 2.0;
    double AnalogActivityThreshold = 0.12;
    double HeldAxisThreshold = 0.18;
    double DisconnectGraceSeconds = 0.25;
    bool PreferPrimaryDevice = true;
    bool AllowHotSwapWhileDriving = true;
    bool LockMenuOwnerUntilRelease = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(ActivityFreshnessSeconds) && ActivityFreshnessSeconds > 0.0 &&
               ActivityFreshnessSeconds <= 30.0 && Finite(AnalogActivityThreshold) &&
               AnalogActivityThreshold >= 0.01 && AnalogActivityThreshold <= 0.8 &&
               Finite(HeldAxisThreshold) && HeldAxisThreshold >= AnalogActivityThreshold &&
               HeldAxisThreshold <= 0.95 && Finite(DisconnectGraceSeconds) &&
               DisconnectGraceSeconds >= 0.0 && DisconnectGraceSeconds <= 5.0;
    }
};

class DeviceSession final
{
public:
    [[nodiscard]] bool Configure(DeviceSessionPolicy policy) noexcept
    {
        if (!policy.Valid()) return false;
        Policy_ = policy;
        Reset();
        return true;
    }

    void Reset() noexcept
    {
        Devices_ = {};
        Count_ = 0;
        Primary_ = {};
        Active_ = {};
        LastClock_ = 0.0;
        Revision_ = 1;
    }

    [[nodiscard]] std::size_t Size() const noexcept { return Count_; }
    [[nodiscard]] std::uint64_t Revision() const noexcept { return Revision_; }
    [[nodiscard]] DeviceId Primary() const noexcept { return Primary_; }
    [[nodiscard]] DeviceId Active() const noexcept { return Active_; }

    [[nodiscard]] const DeviceActivity* At(std::size_t index) const noexcept
    {
        return index < Count_ ? &Devices_[index] : nullptr;
    }

    [[nodiscard]] const DeviceActivity* Find(DeviceId id) const noexcept
    {
        for (std::size_t i = 0; i < Count_; ++i)
            if (Devices_[i].Id == id) return &Devices_[i];
        return nullptr;
    }

    [[nodiscard]] DeviceActivity* Find(DeviceId id) noexcept
    {
        for (std::size_t i = 0; i < Count_; ++i)
            if (Devices_[i].Id == id) return &Devices_[i];
        return nullptr;
    }

    [[nodiscard]] bool Connect(DeviceId id, double clockSeconds, bool makePrimary = false) noexcept
    {
        if (!id.Valid() || !Finite(clockSeconds) || clockSeconds < LastClock_) return false;
        LastClock_ = clockSeconds;
        if (auto* existing = Find(id))
        {
            existing->State = DeviceConnectionState::Connected;
            existing->ConnectedAtSeconds = clockSeconds;
            existing->LastActivitySeconds = clockSeconds;
            existing->Valid = true;
        }
        else
        {
            if (Count_ >= MaximumDevices) return false;
            auto& device = Devices_[Count_++];
            device.Id = id;
            device.State = DeviceConnectionState::Connected;
            device.ConnectedAtSeconds = clockSeconds;
            device.LastActivitySeconds = clockSeconds;
            device.Valid = true;
        }
        if (makePrimary || !Primary_.Valid()) Primary_ = id;
        if (!Active_.Valid()) Active_ = id;
        ++Revision_;
        return true;
    }

    [[nodiscard]] bool Disconnect(DeviceId id, double clockSeconds) noexcept
    {
        if (!Finite(clockSeconds) || clockSeconds < LastClock_) return false;
        auto* device = Find(id);
        if (!device || device->State == DeviceConnectionState::Disconnected) return false;
        LastClock_ = clockSeconds;
        device->State = DeviceConnectionState::Disconnected;
        device->HasHeldAnalogInput = false;
        device->HasHeldDigitalInput = false;
        device->MenuOwner = false;
        if (Active_ == id) Active_ = ChooseFallback(id, clockSeconds);
        if (Primary_ == id) Primary_ = ChooseFallback(id, clockSeconds);
        ++Revision_;
        return true;
    }

    [[nodiscard]] bool Suspend(DeviceId id, double clockSeconds) noexcept
    {
        if (!Finite(clockSeconds) || clockSeconds < LastClock_) return false;
        auto* device = Find(id);
        if (!device || device->State != DeviceConnectionState::Connected) return false;
        LastClock_ = clockSeconds;
        device->State = DeviceConnectionState::Suspended;
        device->HasHeldAnalogInput = false;
        device->HasHeldDigitalInput = false;
        device->MenuOwner = false;
        if (Active_ == id) Active_ = ChooseFallback(id, clockSeconds);
        ++Revision_;
        return true;
    }

    [[nodiscard]] bool Resume(DeviceId id, double clockSeconds) noexcept
    {
        if (!Finite(clockSeconds) || clockSeconds < LastClock_) return false;
        auto* device = Find(id);
        if (!device || device->State != DeviceConnectionState::Suspended) return false;
        LastClock_ = clockSeconds;
        device->State = DeviceConnectionState::Connected;
        device->LastActivitySeconds = clockSeconds;
        ++Revision_;
        return true;
    }

    [[nodiscard]] bool Observe(const InputSample& sample, bool menuOpen) noexcept
    {
        if (!sample.Valid() || !Policy_.Valid()) return false;
        if (sample.ClockSeconds < LastClock_) return Reject(sample.Device);
        auto* device = Find(sample.Device);
        if (!device || device->State != DeviceConnectionState::Connected)
            return Reject(sample.Device);
        LastClock_ = sample.ClockSeconds;
        if (sample.Sequence <= device->LastSequence) return Reject(sample.Device);
        device->LastSequence = sample.Sequence;
        if (!sample.ApplicationFocused)
        {
            device->HasHeldAnalogInput = false;
            device->HasHeldDigitalInput = false;
            ++device->RejectedSamples;
            return false;
        }
        const double magnitude = std::abs(sample.Value);
        const bool analog = sample.Control.IsAxis() || sample.Edge == InputEdge::Analog;
        const bool active = analog ? magnitude >= Policy_.AnalogActivityThreshold :
                                    sample.Edge == InputEdge::Pressed || sample.Edge == InputEdge::Repeat;
        device->HasHeldAnalogInput = analog && magnitude >= Policy_.HeldAxisThreshold;
        if (!analog && sample.Edge == InputEdge::Pressed) device->HasHeldDigitalInput = true;
        if (!analog && sample.Edge == InputEdge::Released) device->HasHeldDigitalInput = false;
        device->LastAnalogMagnitude = analog ? magnitude : 0.0;
        if (active) device->LastActivitySeconds = sample.ClockSeconds;
        if (menuOpen && Policy_.LockMenuOwnerUntilRelease)
        {
            if (active && !AnyMenuOwner()) device->MenuOwner = true;
            if (sample.Edge == InputEdge::Released && !device->HasHeldDigitalInput &&
                !device->HasHeldAnalogInput) device->MenuOwner = false;
        }
        if (active) Active_ = sample.Device;
        ++device->AcceptedSamples;
        return true;
    }

    [[nodiscard]] bool SetPrimary(DeviceId id) noexcept
    {
        const auto* device = Find(id);
        if (!device || device->State != DeviceConnectionState::Connected) return false;
        Primary_ = id;
        ++Revision_;
        return true;
    }

    [[nodiscard]] bool Fresh(DeviceId id, double nowSeconds) const noexcept
    {
        const auto* device = Find(id);
        return device && device->State == DeviceConnectionState::Connected &&
               Finite(nowSeconds) && nowSeconds >= device->LastActivitySeconds &&
               nowSeconds - device->LastActivitySeconds <= Policy_.ActivityFreshnessSeconds;
    }

    [[nodiscard]] bool AnyMenuOwner() const noexcept
    {
        for (std::size_t i = 0; i < Count_; ++i)
            if (Devices_[i].MenuOwner && Devices_[i].State == DeviceConnectionState::Connected)
                return true;
        return false;
    }

    [[nodiscard]] DeviceId MenuOwner() const noexcept
    {
        for (std::size_t i = 0; i < Count_; ++i)
            if (Devices_[i].MenuOwner && Devices_[i].State == DeviceConnectionState::Connected)
                return Devices_[i].Id;
        return {};
    }

    [[nodiscard]] const DeviceSessionPolicy& Policy() const noexcept { return Policy_; }

private:
    bool Reject(DeviceId id) noexcept
    {
        if (auto* device = Find(id)) ++device->RejectedSamples;
        return false;
    }

    [[nodiscard]] DeviceId ChooseFallback(DeviceId excluded, double nowSeconds) const noexcept
    {
        DeviceId best{};
        double bestClock = -1.0;
        for (std::size_t i = 0; i < Count_; ++i)
        {
            const auto& d = Devices_[i];
            if (!d.Valid || d.Id == excluded || d.State != DeviceConnectionState::Connected) continue;
            if (d.LastActivitySeconds > nowSeconds) continue;
            if (d.LastActivitySeconds > bestClock)
            {
                bestClock = d.LastActivitySeconds;
                best = d.Id;
            }
        }
        return best;
    }

    DeviceSessionPolicy Policy_{};
    std::array<DeviceActivity, MaximumDevices> Devices_{};
    std::size_t Count_ = 0;
    DeviceId Primary_{};
    DeviceId Active_{};
    double LastClock_ = 0.0;
    std::uint64_t Revision_ = 1;
};

} // namespace latebrake::controls
