#pragma once

#include "Input/AxisCalibration.h"
#include "Input/ControlBinding.h"
#include "UI/AccessibilityPreferences.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

namespace latebrake
{
inline constexpr std::uint32_t ControlProfileSchemaVersion = 1;
inline constexpr std::size_t ControlProfileNameBytes = 48;

inline bool ValidControlProfileName(std::string_view text) noexcept
{
    if (text.empty() || text.size() >= ControlProfileNameBytes ||
        text.front() == ' ' || text.back() == ' ')
    {
        return false;
    }
    for (const unsigned char ch : text)
    {
        if (ch < 0x20 || ch > 0x7e || ch == '<' || ch == '>' ||
            ch == '\\' || ch == '/' || ch == ':')
        {
            return false;
        }
    }
    return true;
}

template <std::size_t N>
inline std::string_view FixedTextView(const std::array<char, N>& text) noexcept
{
    std::size_t length = 0;
    while (length < N && text[length] != '\0')
    {
        ++length;
    }
    return {text.data(), length};
}

template <std::size_t N>
inline bool CopyFixedText(
    std::array<char, N>& destination, std::string_view source) noexcept
{
    if (source.empty() || source.size() >= N)
    {
        return false;
    }
    destination.fill('\0');
    std::copy(source.begin(), source.end(), destination.begin());
    return true;
}

struct ControlProfile final
{
    std::uint32_t SchemaVersion = ControlProfileSchemaVersion;
    std::uint64_t ProfileId = 0;
    std::uint64_t Revision = 0;
    std::array<char, ControlProfileNameBytes> NameBytes{};
    BindingSet Bindings{};
    AxisCalibration Steering{};
    TriggerCalibration Throttle{};
    TriggerCalibration Brake{};
    AccessibilityPreferences Accessibility{};
    InputDeviceKind PreferredDevice = InputDeviceKind::KeyboardMouse;
    bool AutomaticDeviceSwitch = true;
    bool RequireNeutralBeforeDeviceHandoff = true;
    bool AllowPlatformKeyRepeat = false;
    bool Imported = false;

    std::string_view Name() const noexcept
    {
        return FixedTextView(NameBytes);
    }

    bool SetName(std::string_view name) noexcept
    {
        if (!ValidControlProfileName(name))
        {
            return false;
        }
        return CopyFixedText(NameBytes, name);
    }

    void BumpRevision() noexcept
    {
        if (Revision != std::numeric_limits<std::uint64_t>::max())
        {
            ++Revision;
        }
    }
};

inline ControlProfile MakeEmptyControlProfile(
    std::uint64_t profileId, std::string_view name) noexcept
{
    ControlProfile profile;
    if (profileId == 0 || !profile.SetName(name))
    {
        return {};
    }
    profile.ProfileId = profileId;
    profile.Revision = 1;
    return profile;
}

inline bool SameControlProfileIdentity(
    const ControlProfile& a, const ControlProfile& b) noexcept
{
    return a.ProfileId != 0 && a.ProfileId == b.ProfileId;
}

inline bool ControlProfileIdentityValid(const ControlProfile& profile) noexcept
{
    return profile.SchemaVersion == ControlProfileSchemaVersion &&
           profile.ProfileId != 0 &&
           profile.Revision != 0 &&
           ValidControlProfileName(profile.Name());
}

inline ControlProfile CloneAsNewProfile(
    const ControlProfile& source, std::uint64_t newId,
    std::string_view newName) noexcept
{
    if (newId == 0 || !ControlProfileIdentityValid(source))
    {
        return {};
    }
    ControlProfile copy = source;
    copy.ProfileId = newId;
    copy.Revision = 1;
    copy.Imported = false;
    if (!copy.SetName(newName))
    {
        return {};
    }
    return copy;
}
} // namespace latebrake
