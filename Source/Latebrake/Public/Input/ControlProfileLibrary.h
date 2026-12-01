#pragma once

#include "Input/ControlProfileValidation.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>

namespace latebrake
{
inline constexpr std::size_t MaximumControlProfiles = 8;

class ControlProfileLibrary final
{
public:
    ControlProfileLibrary() noexcept = default;
    ControlProfileLibrary(const ControlProfileLibrary&) = delete;
    ControlProfileLibrary& operator=(const ControlProfileLibrary&) = delete;
    ControlProfileLibrary(ControlProfileLibrary&&) noexcept = default;
    ControlProfileLibrary& operator=(ControlProfileLibrary&&) noexcept = default;

    void Reset() noexcept
    {
        Profiles.reset();
        CountValue = 0;
        ActiveId = 0;
        RevisionValue = 0;
    }

    std::size_t Size() const noexcept { return CountValue; }
    std::uint64_t Revision() const noexcept { return RevisionValue; }
    std::uint64_t ActiveProfileId() const noexcept { return ActiveId; }

    const ControlProfile* At(std::size_t index) const noexcept
    {
        return Profiles && index < CountValue
            ? &(*Profiles)[index] : nullptr;
    }

    const ControlProfile* Find(std::uint64_t profileId) const noexcept
    {
        if (!Profiles || profileId == 0)
        {
            return nullptr;
        }
        for (std::size_t i = 0; i < CountValue; ++i)
        {
            if ((*Profiles)[i].ProfileId == profileId)
            {
                return &(*Profiles)[i];
            }
        }
        return nullptr;
    }

    const ControlProfile* Active() const noexcept
    {
        return Find(ActiveId);
    }

    bool Insert(
        const ControlProfile& profile,
        ControlProfileValidationPolicy policy = {}) noexcept
    {
        if (CountValue >= MaximumControlProfiles ||
            Find(profile.ProfileId) != nullptr ||
            !ValidateControlProfile(profile, policy).Valid() ||
            !EnsureStorage())
        {
            return false;
        }
        (*Profiles)[CountValue++] = profile;
        if (ActiveId == 0)
        {
            ActiveId = profile.ProfileId;
        }
        Bump();
        return true;
    }

    bool Update(
        const ControlProfile& profile,
        std::uint64_t expectedRevision,
        ControlProfileValidationPolicy policy = {}) noexcept
    {
        if (!Profiles || profile.ProfileId == 0 ||
            !ValidateControlProfile(profile, policy).Valid())
        {
            return false;
        }
        for (std::size_t i = 0; i < CountValue; ++i)
        {
            auto& current = (*Profiles)[i];
            if (current.ProfileId == profile.ProfileId)
            {
                if (current.Revision != expectedRevision ||
                    profile.Revision <= current.Revision)
                {
                    return false;
                }
                current = profile;
                Bump();
                return true;
            }
        }
        return false;
    }

    bool Select(std::uint64_t profileId) noexcept
    {
        if (profileId == ActiveId)
        {
            return Find(profileId) != nullptr;
        }
        if (Find(profileId) == nullptr)
        {
            return false;
        }
        ActiveId = profileId;
        Bump();
        return true;
    }

    bool Erase(std::uint64_t profileId) noexcept
    {
        if (!Profiles || profileId == 0 || profileId == ActiveId)
        {
            return false;
        }
        for (std::size_t i = 0; i < CountValue; ++i)
        {
            if ((*Profiles)[i].ProfileId != profileId)
            {
                continue;
            }
            for (std::size_t j = i + 1; j < CountValue; ++j)
            {
                (*Profiles)[j - 1] = (*Profiles)[j];
            }
            (*Profiles)[--CountValue] = {};
            Bump();
            return true;
        }
        return false;
    }

private:
    using Storage = std::array<ControlProfile, MaximumControlProfiles>;

    bool EnsureStorage() noexcept
    {
        if (Profiles)
        {
            return true;
        }
        Profiles.reset(new (std::nothrow) Storage{});
        return static_cast<bool>(Profiles);
    }

    void Bump() noexcept
    {
        if (RevisionValue != std::numeric_limits<std::uint64_t>::max())
        {
            ++RevisionValue;
        }
    }

    std::unique_ptr<Storage> Profiles{};
    std::size_t CountValue = 0;
    std::uint64_t ActiveId = 0;
    std::uint64_t RevisionValue = 0;
};
} // namespace latebrake
