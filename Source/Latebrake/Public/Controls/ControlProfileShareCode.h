#pragma once

#include "Controls/ControlProfilePersistence.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace latebrake::controls
{
inline constexpr std::size_t ProfileShareCodeBytes = 24;

struct ProfileShareCode final
{
    std::array<char, ProfileShareCodeBytes> Text{};
    std::uint64_t Fingerprint = 0;
    std::uint32_t Version = 0;
    DeviceKind DominantDevice = DeviceKind::Unknown;
    AccessibilityPreset Accessibility = AccessibilityPreset::Custom;
    bool ContainsBindings = false;
    bool ContainsPersonalData = false;
    bool AuthorizesImport = false;
    bool Valid = false;
};

inline constexpr char ShareAlphabet[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

inline char EncodeShareDigit(std::uint8_t value) noexcept
{
    return value < 32 ? ShareAlphabet[value] : '?';
}

inline std::optional<std::uint8_t> DecodeShareDigit(char c) noexcept
{
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    for (std::uint8_t i = 0; i < 32; ++i)
        if (ShareAlphabet[i] == c) return i;
    return std::nullopt;
}

inline DeviceKind DominantDevice(const ControlBindingProfile& profile) noexcept
{
    std::array<std::size_t, 6> counts{};
    for (std::size_t i = 0; i < profile.Size(); ++i)
    {
        const auto* b = profile.At(i);
        if (!b || !b->Valid() || !b->Enabled) continue;
        const auto index = static_cast<std::size_t>(b->Control.Device);
        if (index < counts.size()) ++counts[index];
    }
    std::size_t best = 0;
    for (std::size_t i = 1; i < counts.size(); ++i)
        if (counts[i] > counts[best]) best = i;
    return counts[best] == 0 ? DeviceKind::Unknown : static_cast<DeviceKind>(best);
}

inline std::uint16_t ProfileShareChecksum(std::uint64_t fingerprint,
                                          std::uint32_t version,
                                          DeviceKind device,
                                          AccessibilityPreset preset) noexcept
{
    std::uint64_t x = fingerprint ^ (static_cast<std::uint64_t>(version) << 17) ^
                      (static_cast<std::uint64_t>(device) << 7) ^
                      static_cast<std::uint64_t>(preset);
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 29;
    return static_cast<std::uint16_t>((x ^ (x >> 16)) & 0x3ffu);
}

inline ProfileShareCode BuildProfileShareCode(const PersistedControlProfile& profile)
{
    ProfileShareCode code;
    if (!profile.Valid()) return code;
    const auto serialized = SerializeProfileWithoutChecksum(profile);
    if (serialized.empty()) return code;
    code.Fingerprint = ProfileHash64(serialized);
    code.Version = profile.Identity.Version;
    code.DominantDevice = DominantDevice(profile.Bindings);
    code.Accessibility = DetectPreset(profile.Accessibility);
    const std::uint16_t checksum = ProfileShareChecksum(code.Fingerprint, code.Version,
        code.DominantDevice, code.Accessibility);

    // LB3-XXXXXXXXXXXXX-DD-PP-CC\0 (Crockford-style alphabet, ambiguous letters omitted).
    code.Text.fill('\0');
    std::size_t p = 0;
    code.Text[p++]='L'; code.Text[p++]='B';
    code.Text[p++]=EncodeShareDigit(static_cast<std::uint8_t>(code.Version & 31u));
    code.Text[p++]='-';
    std::uint64_t value = code.Fingerprint;
    std::array<char,13> digits{};
    for (std::size_t i=0;i<digits.size();++i)
    {
        digits[digits.size()-1-i]=EncodeShareDigit(static_cast<std::uint8_t>(value & 31u));
        value >>= 5;
    }
    for(char c:digits) code.Text[p++]=c;
    code.Text[p++]='-';
    code.Text[p++]=EncodeShareDigit(static_cast<std::uint8_t>(code.DominantDevice));
    code.Text[p++]=EncodeShareDigit(static_cast<std::uint8_t>(code.Accessibility));
    code.Text[p++]='-';
    code.Text[p++]=EncodeShareDigit(static_cast<std::uint8_t>((checksum>>5)&31u));
    code.Text[p++]=EncodeShareDigit(static_cast<std::uint8_t>(checksum&31u));
    code.ContainsBindings=false;
    code.ContainsPersonalData=false;
    code.AuthorizesImport=false;
    code.Valid=p<code.Text.size();
    return code;
}

inline ProfileShareCode DecodeProfileShareCode(std::string_view text) noexcept
{
    ProfileShareCode code;
    if (text.size()!=23 || text[0]!='L' || text[1]!='B' || text[3]!='-' ||
        text[17]!='-' || text[20]!='-') return code;
    const auto version=DecodeShareDigit(text[2]);
    if(!version || *version==0 || *version>CurrentControlProfileVersion)return code;
    std::uint64_t fingerprint=0;
    for(std::size_t i=4;i<17;++i)
    {
        const auto digit=DecodeShareDigit(text[i]);if(!digit)return code;
        fingerprint=(fingerprint<<5)|*digit;
    }
    const auto device=DecodeShareDigit(text[18]);
    const auto preset=DecodeShareDigit(text[19]);
    const auto checkHi=DecodeShareDigit(text[21]);
    const auto checkLo=DecodeShareDigit(text[22]);
    if(!device||!preset||!checkHi||!checkLo||
       *device>static_cast<std::uint8_t>(DeviceKind::AccessibilityController)||
       *preset>static_cast<std::uint8_t>(AccessibilityPreset::ReducedRumble))return code;
    const auto dev=static_cast<DeviceKind>(*device);
    const auto acc=static_cast<AccessibilityPreset>(*preset);
    const std::uint16_t expected=ProfileShareChecksum(fingerprint,*version,dev,acc);
    const std::uint16_t supplied=static_cast<std::uint16_t>((*checkHi<<5)|*checkLo);
    if(expected!=supplied)return code;
    code.Fingerprint=fingerprint;code.Version=*version;code.DominantDevice=dev;code.Accessibility=acc;
    code.Text.fill('\0');
    std::copy(text.begin(),text.end(),code.Text.begin());
    code.ContainsBindings=false;code.ContainsPersonalData=false;code.AuthorizesImport=false;code.Valid=true;
    return code;
}

inline bool SameProfileFingerprint(const ProfileShareCode& a,const ProfileShareCode& b) noexcept
{
    return a.Valid&&b.Valid&&a.Version==b.Version&&a.Fingerprint==b.Fingerprint;
}

} // namespace latebrake::controls
