#pragma once

#include "Accessibility/ControlProfile.h"
#include "Accessibility/ProfileComparison.h"
#include "Accessibility/ProfileValidation.h"

#include <cmath>

namespace latebrake::accessibility
{
struct SettingsPreviewState final
{
    bool active = false;
    bool expired = false;
    double expiresAtSeconds = 0.0;
    ProfileComparison changes{};
};

class SettingsPreviewSession final
{
public:
    bool Begin(
        const ControlProfile& current,
        const ControlProfile& proposed,
        double nowSeconds,
        double previewSeconds = 15.0)
    {
        Reset();
        if (!CanActivateProfile(current) ||
            !CanActivateProfile(proposed) ||
            !std::isfinite(nowSeconds) ||
            nowSeconds < 0.0 ||
            !std::isfinite(previewSeconds) ||
            previewSeconds < 5.0 ||
            previewSeconds > 60.0)
        {
            return false;
        }
        original_ = current;
        preview_ = proposed;
        changes_ = CompareProfiles(current, proposed);
        if (changes_.Equal())
        {
            return false;
        }
        active_ = true;
        expiresAtSeconds_ = nowSeconds + previewSeconds;
        return true;
    }

    SettingsPreviewState Tick(double nowSeconds) noexcept
    {
        if (!active_)
        {
            return {};
        }
        if (!std::isfinite(nowSeconds) || nowSeconds < 0.0)
        {
            return {true, false, expiresAtSeconds_, changes_};
        }
        if (nowSeconds >= expiresAtSeconds_)
        {
            active_ = false;
            expired_ = true;
            return {false, true, expiresAtSeconds_, changes_};
        }
        return {true, false, expiresAtSeconds_, changes_};
    }

    bool Confirm(double nowSeconds, ControlProfile& output)
    {
        if (!active_ ||
            !std::isfinite(nowSeconds) ||
            nowSeconds < 0.0 ||
            nowSeconds >= expiresAtSeconds_ ||
            !CanActivateProfile(preview_))
        {
            return false;
        }
        output = preview_;
        active_ = false;
        expired_ = false;
        return true;
    }

    bool Revert(ControlProfile& output) noexcept
    {
        if (!active_ && !expired_)
        {
            return false;
        }
        output = original_;
        active_ = false;
        expired_ = false;
        return true;
    }

    const ControlProfile* Preview() const noexcept
    {
        return active_ ? &preview_ : nullptr;
    }

    void Reset() noexcept
    {
        original_ = {};
        preview_ = {};
        changes_ = {};
        active_ = false;
        expired_ = false;
        expiresAtSeconds_ = 0.0;
    }

private:
    ControlProfile original_{};
    ControlProfile preview_{};
    ProfileComparison changes_{};
    bool active_ = false;
    bool expired_ = false;
    double expiresAtSeconds_ = 0.0;
};
} // namespace latebrake::accessibility
