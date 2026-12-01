#pragma once

#include "Controls/ControlReadinessReview.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
enum class AdapterCapability : std::uint8_t
{
    DeviceEnumeration,
    InputSampling,
    FocusNotification,
    RumbleOutput,
    TouchInput,
    PersistentStorage,
    MonotonicClock,
    NativePackagingIdentity,
    Count
};

struct AdapterContract final
{
    std::array<bool, static_cast<std::size_t>(AdapterCapability::Count)> Capabilities{};
    std::uint32_t ApiVersion = 1;
    std::uint64_t AdapterBuildId = 0;
    bool RunsOnGameThread = false;
    bool UsesMonotonicClock = false;
    bool AppliesVehicleActuation = false;
    bool AwardsRaceProgress = false;
    bool Valid = false;
};

inline bool HasCapability(const AdapterContract& adapter,
                          AdapterCapability capability) noexcept
{
    const auto index = static_cast<std::size_t>(capability);
    return adapter.Valid && index < adapter.Capabilities.size() && adapter.Capabilities[index];
}

struct AdapterReview final
{
    std::size_t MissingRequired = 0;
    bool InputSourceComplete = false;
    bool FocusSafe = false;
    bool PersistenceAvailable = false;
    bool ClockQualified = false;
    bool RaceAuthoritySeparated = false;
    bool ReadyForPortableBridge = false;
    bool NativePackagingProven = false;
    bool Valid = false;
};

inline AdapterReview ReviewAdapterContract(const AdapterContract& adapter) noexcept
{
    AdapterReview review;
    if (!adapter.Valid || adapter.ApiVersion == 0 || adapter.AdapterBuildId == 0) return review;
    const auto required = {
        AdapterCapability::DeviceEnumeration,
        AdapterCapability::InputSampling,
        AdapterCapability::FocusNotification,
        AdapterCapability::PersistentStorage,
        AdapterCapability::MonotonicClock
    };
    for (const auto capability : required)
        if (!HasCapability(adapter, capability)) ++review.MissingRequired;
    review.InputSourceComplete = HasCapability(adapter, AdapterCapability::DeviceEnumeration) &&
                                 HasCapability(adapter, AdapterCapability::InputSampling);
    review.FocusSafe = HasCapability(adapter, AdapterCapability::FocusNotification);
    review.PersistenceAvailable = HasCapability(adapter, AdapterCapability::PersistentStorage);
    review.ClockQualified = HasCapability(adapter, AdapterCapability::MonotonicClock) &&
                            adapter.UsesMonotonicClock;
    review.RaceAuthoritySeparated = !adapter.AppliesVehicleActuation && !adapter.AwardsRaceProgress;
    review.ReadyForPortableBridge = review.MissingRequired == 0 && review.ClockQualified &&
                                    review.RaceAuthoritySeparated;
    review.NativePackagingProven = HasCapability(adapter, AdapterCapability::NativePackagingIdentity);
    review.Valid = true;
    return review;
}

inline ReadinessEvidence MergeAdapterEvidence(ReadinessEvidence evidence,
                                              const AdapterReview& adapter,
                                              bool nativeRuntimeTested,
                                              bool packagedBuildTested) noexcept
{
    if (!adapter.Valid) return evidence;
    evidence.RuntimeAdapterConnected = adapter.ReadyForPortableBridge;
    evidence.NativeRuntimeTested = adapter.ReadyForPortableBridge && nativeRuntimeTested;
    evidence.PackagedBuildTested = adapter.NativePackagingProven && packagedBuildTested;
    return evidence;
}

} // namespace latebrake::controls
