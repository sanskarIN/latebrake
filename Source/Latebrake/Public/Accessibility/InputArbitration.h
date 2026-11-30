#pragma once

#include "Accessibility/RuntimeResolver.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
struct DeviceActionCandidate final
{
    ActionValue value{};
    double activity = 0.0;

    bool Valid() const noexcept
    {
        return value.Valid() &&
               std::isfinite(activity) &&
               activity >= 0.0 &&
               activity <= 1.0;
    }
};

struct ArbitrationResult final
{
    ActionValue value{};
    std::size_t candidateIndex = 0;
    bool accepted = false;
    bool sourceChanged = false;
};

class ActionArbitrator final
{
public:
    ArbitrationResult Resolve(
        ControlAction action,
        const DeviceActionCandidate* candidates,
        std::size_t count,
        double nowSeconds) noexcept
    {
        ArbitrationResult result;
        if (!candidates ||
            count == 0 ||
            count > MaximumDevices ||
            !std::isfinite(nowSeconds) ||
            nowSeconds < 0.0)
        {
            return result;
        }

        std::size_t best = count;
        double bestScore = -1.0;
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto& candidate = candidates[i];
            if (!candidate.Valid() ||
                candidate.value.action != action ||
                candidate.value.timestampSeconds > nowSeconds)
            {
                continue;
            }
            const double age =
                nowSeconds - candidate.value.timestampSeconds;
            if (age > MaximumCandidateAgeSeconds)
            {
                continue;
            }
            const double recency =
                1.0 - std::clamp(age / MaximumCandidateAgeSeconds, 0.0, 1.0);
            const double score =
                candidate.activity * ActivityWeight +
                recency * RecencyWeight +
                (candidate.value.sourceDeviceToken == selectedToken_
                    ? CurrentSourceBias
                    : 0.0);
            if (score > bestScore)
            {
                best = i;
                bestScore = score;
            }
        }
        if (best == count)
        {
            return result;
        }

        const auto& candidate = candidates[best];
        const bool changed =
            selectedToken_ != 0 &&
            selectedToken_ != candidate.value.sourceDeviceToken;
        if (changed &&
            nowSeconds - lastSourceChangeSeconds_ < MinimumSourceHoldSeconds &&
            candidate.activity < StrongOverrideActivity)
        {
            // A weak contender during the hold window must not create a
            // one-frame neutral hole. Keep the still-fresh selected source.
            for (std::size_t i = 0; i < count; ++i)
            {
                const auto& current = candidates[i];
                if (!current.Valid() ||
                    current.value.action != action ||
                    current.value.sourceDeviceToken != selectedToken_ ||
                    current.value.timestampSeconds > nowSeconds ||
                    nowSeconds - current.value.timestampSeconds > MaximumCandidateAgeSeconds)
                {
                    continue;
                }
                result.value = current.value;
                result.candidateIndex = i;
                result.accepted = true;
                result.sourceChanged = false;
                return result;
            }
            return result;
        }

        selectedToken_ = candidate.value.sourceDeviceToken;
        if (changed || lastSourceChangeSeconds_ == 0.0)
        {
            lastSourceChangeSeconds_ = nowSeconds;
        }
        result.value = candidate.value;
        result.candidateIndex = best;
        result.accepted = true;
        result.sourceChanged = changed;
        return result;
    }

    void Reset() noexcept
    {
        selectedToken_ = 0;
        lastSourceChangeSeconds_ = 0.0;
    }

    std::uint64_t SelectedToken() const noexcept { return selectedToken_; }

private:
    static constexpr double MaximumCandidateAgeSeconds = 0.25;
    static constexpr double MinimumSourceHoldSeconds = 0.12;
    static constexpr double StrongOverrideActivity = 0.8;
    static constexpr double ActivityWeight = 0.7;
    static constexpr double RecencyWeight = 0.3;
    static constexpr double CurrentSourceBias = 0.08;

    std::uint64_t selectedToken_ = 0;
    double lastSourceChangeSeconds_ = 0.0;
};
} // namespace latebrake::accessibility
