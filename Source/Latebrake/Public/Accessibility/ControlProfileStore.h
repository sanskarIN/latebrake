#pragma once

#include "Accessibility/ControlProfile.h"
#include "Accessibility/ProfileValidation.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace latebrake::accessibility
{
class ControlProfileStore final
{
public:
    static constexpr std::size_t Capacity = 8;

    bool Reset(const ControlProfile& initial)
    {
        if (!CanActivateProfile(initial))
        {
            return false;
        }
        profiles_ = {};
        profiles_[0] = initial;
        count_ = 1;
        active_ = 0;
        return true;
    }

    std::size_t Size() const noexcept { return count_; }
    std::size_t ActiveIndex() const noexcept { return active_; }

    const ControlProfile* At(std::size_t index) const noexcept
    {
        return index < count_ ? &profiles_[index] : nullptr;
    }

    const ControlProfile* Active() const noexcept
    {
        return At(active_);
    }

    bool Select(std::size_t index) noexcept
    {
        if (index >= count_)
        {
            return false;
        }
        active_ = index;
        return true;
    }

    std::optional<std::size_t> FindName(std::string_view name) const noexcept
    {
        for (std::size_t i = 0; i < count_; ++i)
        {
            if (profiles_[i].name == name)
            {
                return i;
            }
        }
        return std::nullopt;
    }

    bool Add(const ControlProfile& profile)
    {
        if (count_ >= profiles_.size() ||
            !CanActivateProfile(profile) ||
            FindName(profile.name))
        {
            return false;
        }
        profiles_[count_++] = profile;
        return true;
    }

    bool Replace(std::size_t index, const ControlProfile& profile)
    {
        if (index >= count_ || !CanActivateProfile(profile))
        {
            return false;
        }
        if (const auto duplicate = FindName(profile.name);
            duplicate && *duplicate != index)
        {
            return false;
        }
        profiles_[index] = profile;
        return true;
    }

    bool Remove(std::size_t index) noexcept
    {
        if (index >= count_ || count_ <= 1)
        {
            return false;
        }
        for (std::size_t i = index + 1; i < count_; ++i)
        {
            profiles_[i - 1] = profiles_[i];
        }
        --count_;
        profiles_[count_] = {};
        if (active_ == index)
        {
            active_ = 0;
        }
        else if (active_ > index)
        {
            --active_;
        }
        return true;
    }

private:
    std::array<ControlProfile, Capacity> profiles_{};
    std::size_t count_ = 0;
    std::size_t active_ = 0;
};
} // namespace latebrake::accessibility
