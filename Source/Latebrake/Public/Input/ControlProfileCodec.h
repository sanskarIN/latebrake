#pragma once

#include "Input/ControlProfileValidation.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace latebrake
{
inline constexpr std::array<std::uint8_t, 8> ControlProfileMagic{{
    'L', 'B', 'C', 'T', 'R', 'L', '0', '1'}};
inline constexpr std::uint32_t ControlProfileArchiveVersion = 1;
inline constexpr std::size_t MaximumControlProfileArchiveBytes = 32 * 1024;

enum class ControlProfileArchiveFailure : std::uint8_t
{
    None,
    InvalidProfile,
    TooLarge,
    WrongMagic,
    UnsupportedArchiveVersion,
    Truncated,
    InvalidChecksum,
    InvalidField,
    InvalidBinding,
    ValidationFailed
};

struct ControlProfileArchiveReceipt final
{
    bool Valid = false;
    ControlProfileArchiveFailure Failure =
        ControlProfileArchiveFailure::InvalidProfile;
    std::size_t Bytes = 0;
    std::uint32_t Checksum = 0;
    std::uint64_t ProfileId = 0;
    std::uint64_t Revision = 0;
    bool Imported = false;
};

struct EncodedControlProfile final
{
    ControlProfileArchiveReceipt Receipt{};
    std::vector<std::uint8_t> Bytes{};
};

namespace control_profile_codec_detail
{
inline std::uint32_t Fnv1a32(std::span<const std::uint8_t> bytes) noexcept
{
    std::uint32_t hash = 2166136261u;
    for (const auto byte : bytes)
    {
        hash ^= byte;
        hash *= 16777619u;
    }
    return hash;
}

class Writer final
{
public:
    Writer() : Data(MaximumControlProfileArchiveBytes) {}

    bool Byte(std::uint8_t value)
    {
        if (Position >= Data.size())
        {
            return false;
        }
        Data[Position++] = value;
        return true;
    }

    bool U16(std::uint16_t value)
    {
        return Byte(static_cast<std::uint8_t>(value & 0xffu)) &&
               Byte(static_cast<std::uint8_t>((value >> 8u) & 0xffu));
    }

    bool U32(std::uint32_t value)
    {
        for (unsigned shift = 0; shift < 32; shift += 8)
        {
            if (!Byte(static_cast<std::uint8_t>((value >> shift) & 0xffu)))
            {
                return false;
            }
        }
        return true;
    }

    bool U64(std::uint64_t value)
    {
        for (unsigned shift = 0; shift < 64; shift += 8)
        {
            if (!Byte(static_cast<std::uint8_t>((value >> shift) & 0xffu)))
            {
                return false;
            }
        }
        return true;
    }

    bool F64(double value)
    {
        return U64(std::bit_cast<std::uint64_t>(value));
    }

    bool Text(std::string_view value)
    {
        if (value.size() > 0xffffu || !U16(
                static_cast<std::uint16_t>(value.size())))
        {
            return false;
        }
        for (const unsigned char ch : value)
        {
            if (!Byte(static_cast<std::uint8_t>(ch)))
            {
                return false;
            }
        }
        return true;
    }

    std::span<const std::uint8_t> Read() const noexcept
    {
        return {Data.data(), Position};
    }

    std::vector<std::uint8_t> Take() noexcept
    {
        Data.resize(Position);
        return std::move(Data);
    }

private:
    std::vector<std::uint8_t> Data{};
    std::size_t Position = 0;
};

class Reader final
{
public:
    explicit Reader(std::span<const std::uint8_t> bytes) noexcept
        : Bytes(bytes)
    {
    }

    bool Byte(std::uint8_t& value) noexcept
    {
        if (Position >= Bytes.size())
        {
            return false;
        }
        value = Bytes[Position++];
        return true;
    }

    bool U16(std::uint16_t& value) noexcept
    {
        std::uint8_t a = 0;
        std::uint8_t b = 0;
        if (!Byte(a) || !Byte(b))
        {
            return false;
        }
        value = static_cast<std::uint16_t>(
            static_cast<std::uint16_t>(a) |
            (static_cast<std::uint16_t>(b) << 8u));
        return true;
    }

    bool U32(std::uint32_t& value) noexcept
    {
        value = 0;
        for (unsigned shift = 0; shift < 32; shift += 8)
        {
            std::uint8_t byte = 0;
            if (!Byte(byte))
            {
                return false;
            }
            value |= static_cast<std::uint32_t>(byte) << shift;
        }
        return true;
    }

    bool U64(std::uint64_t& value) noexcept
    {
        value = 0;
        for (unsigned shift = 0; shift < 64; shift += 8)
        {
            std::uint8_t byte = 0;
            if (!Byte(byte))
            {
                return false;
            }
            value |= static_cast<std::uint64_t>(byte) << shift;
        }
        return true;
    }

    bool F64(double& value) noexcept
    {
        std::uint64_t bits = 0;
        if (!U64(bits))
        {
            return false;
        }
        value = std::bit_cast<double>(bits);
        return true;
    }

    bool Text(std::array<char, ControlProfileNameBytes>& value) noexcept
    {
        std::uint16_t length = 0;
        if (!U16(length) || length == 0 || length >= value.size() ||
            Position + length > Bytes.size())
        {
            return false;
        }
        value.fill('\0');
        for (std::uint16_t i = 0; i < length; ++i)
        {
            value[static_cast<std::size_t>(i)] =
                static_cast<char>(Bytes[Position++]);
        }
        return true;
    }

    std::size_t Offset() const noexcept { return Position; }

private:
    std::span<const std::uint8_t> Bytes{};
    std::size_t Position = 0;
};

inline std::uint8_t EncodePolarity(BindingPolarity polarity) noexcept
{
    switch (polarity)
    {
        case BindingPolarity::Negative: return 0;
        case BindingPolarity::Full: return 1;
        case BindingPolarity::Positive: return 2;
        default: return 255;
    }
}

inline bool DecodePolarity(
    std::uint8_t encoded, BindingPolarity& polarity) noexcept
{
    switch (encoded)
    {
        case 0: polarity = BindingPolarity::Negative; return true;
        case 1: polarity = BindingPolarity::Full; return true;
        case 2: polarity = BindingPolarity::Positive; return true;
        default: return false;
    }
}

inline bool WriteAxis(Writer& writer, const AxisCalibration& value)
{
    return writer.F64(value.Center) &&
           writer.F64(value.InnerDeadzone) &&
           writer.F64(value.OuterDeadzone) &&
           writer.F64(value.Exponent) &&
           writer.F64(value.Gain) &&
           writer.Byte(value.Invert ? 1u : 0u);
}

inline bool ReadAxis(Reader& reader, AxisCalibration& value) noexcept
{
    std::uint8_t invert = 0;
    return reader.F64(value.Center) &&
           reader.F64(value.InnerDeadzone) &&
           reader.F64(value.OuterDeadzone) &&
           reader.F64(value.Exponent) &&
           reader.F64(value.Gain) &&
           reader.Byte(invert) &&
           invert <= 1u &&
           (value.Invert = invert != 0u, true);
}

inline bool WriteTrigger(Writer& writer, const TriggerCalibration& value)
{
    return writer.F64(value.Rest) &&
           writer.F64(value.Full) &&
           writer.F64(value.Deadzone) &&
           writer.F64(value.Exponent) &&
           writer.Byte(value.Invert ? 1u : 0u);
}

inline bool ReadTrigger(
    Reader& reader, TriggerCalibration& value) noexcept
{
    std::uint8_t invert = 0;
    return reader.F64(value.Rest) &&
           reader.F64(value.Full) &&
           reader.F64(value.Deadzone) &&
           reader.F64(value.Exponent) &&
           reader.Byte(invert) &&
           invert <= 1u &&
           (value.Invert = invert != 0u, true);
}

inline bool WriteAccessibility(
    Writer& writer, const AccessibilityPreferences& value)
{
    std::uint8_t flags = 0;
    flags |= value.HighContrast ? 1u << 0u : 0u;
    flags |= value.LargeFocusIndicator ? 1u << 1u : 0u;
    flags |= value.PersistentTelemetryLabels ? 1u << 2u : 0u;
    flags |= value.HoldInsteadOfRapidTap ? 1u << 3u : 0u;
    flags |= value.ConfirmDestructiveActions ? 1u << 4u : 0u;
    return writer.U32(value.SchemaVersion) &&
           writer.F64(value.HudScale) &&
           writer.F64(value.TextScale) &&
           writer.F64(value.CameraMotionScale) &&
           writer.F64(value.VibrationScale) &&
           writer.F64(value.MenuHoldSeconds) &&
           writer.Byte(static_cast<std::uint8_t>(value.ColorVision)) &&
           writer.Byte(static_cast<std::uint8_t>(value.Motion)) &&
           writer.Byte(flags);
}

inline bool ReadAccessibility(
    Reader& reader, AccessibilityPreferences& value) noexcept
{
    std::uint8_t color = 0;
    std::uint8_t motion = 0;
    std::uint8_t flags = 0;
    if (!reader.U32(value.SchemaVersion) ||
        !reader.F64(value.HudScale) ||
        !reader.F64(value.TextScale) ||
        !reader.F64(value.CameraMotionScale) ||
        !reader.F64(value.VibrationScale) ||
        !reader.F64(value.MenuHoldSeconds) ||
        !reader.Byte(color) ||
        !reader.Byte(motion) ||
        !reader.Byte(flags))
    {
        return false;
    }
    value.ColorVision = static_cast<ColorVisionMode>(color);
    value.Motion = static_cast<MotionPreference>(motion);
    value.HighContrast = (flags & (1u << 0u)) != 0;
    value.LargeFocusIndicator = (flags & (1u << 1u)) != 0;
    value.PersistentTelemetryLabels = (flags & (1u << 2u)) != 0;
    value.HoldInsteadOfRapidTap = (flags & (1u << 3u)) != 0;
    value.ConfirmDestructiveActions = (flags & (1u << 4u)) != 0;
    return value.Valid();
}
} // namespace control_profile_codec_detail

inline EncodedControlProfile EncodeControlProfile(
    const ControlProfile& profile) noexcept
{
    using namespace control_profile_codec_detail;
    EncodedControlProfile result;
    if (!ValidateControlProfile(profile).Valid())
    {
        result.Receipt.Failure =
            ControlProfileArchiveFailure::InvalidProfile;
        return result;
    }

    Writer writer;
    for (const auto byte : ControlProfileMagic)
    {
        if (!writer.Byte(byte))
        {
            result.Receipt.Failure = ControlProfileArchiveFailure::TooLarge;
            return result;
        }
    }

    std::uint8_t flags = 0;
    flags |= profile.AutomaticDeviceSwitch ? 1u << 0u : 0u;
    flags |= profile.RequireNeutralBeforeDeviceHandoff ? 1u << 1u : 0u;
    flags |= profile.AllowPlatformKeyRepeat ? 1u << 2u : 0u;

    if (!writer.U32(ControlProfileArchiveVersion) ||
        !writer.U32(profile.SchemaVersion) ||
        !writer.U64(profile.ProfileId) ||
        !writer.U64(profile.Revision) ||
        !writer.Text(profile.Name()) ||
        !writer.Byte(static_cast<std::uint8_t>(profile.PreferredDevice)) ||
        !writer.Byte(flags) ||
        !writer.U16(static_cast<std::uint16_t>(profile.Bindings.Size())))
    {
        result.Receipt.Failure = ControlProfileArchiveFailure::TooLarge;
        return result;
    }

    for (std::size_t i = 0; i < profile.Bindings.Size(); ++i)
    {
        const auto* binding = profile.Bindings.At(i);
        if (binding == nullptr || !binding->Valid() ||
            !writer.Byte(static_cast<std::uint8_t>(binding->Action)) ||
            !writer.Byte(static_cast<std::uint8_t>(binding->Control.Device)) ||
            !writer.Byte(static_cast<std::uint8_t>(binding->Control.Signal)) ||
            !writer.U16(binding->Control.Code) ||
            !writer.Byte(binding->Control.ModifierMask) ||
            !writer.Byte(static_cast<std::uint8_t>(binding->Behavior)) ||
            !writer.Byte(EncodePolarity(binding->Polarity)) ||
            !writer.F64(binding->Scale) ||
            !writer.Byte(binding->Enabled ? 1u : 0u))
        {
            result.Receipt.Failure =
                ControlProfileArchiveFailure::InvalidBinding;
            return result;
        }
    }

    if (!WriteAxis(writer, profile.Steering) ||
        !WriteTrigger(writer, profile.Throttle) ||
        !WriteTrigger(writer, profile.Brake) ||
        !WriteAccessibility(writer, profile.Accessibility))
    {
        result.Receipt.Failure = ControlProfileArchiveFailure::TooLarge;
        return result;
    }

    const auto checksum = Fnv1a32(writer.Read());
    if (!writer.U32(checksum))
    {
        result.Receipt.Failure = ControlProfileArchiveFailure::TooLarge;
        return result;
    }

    result.Bytes = writer.Take();
    result.Receipt = {
        true,
        ControlProfileArchiveFailure::None,
        result.Bytes.size(),
        checksum,
        profile.ProfileId,
        profile.Revision,
        false};
    return result;
}

inline ControlProfileArchiveReceipt DecodeControlProfile(
    std::span<const std::uint8_t> bytes,
    ControlProfile& output) noexcept
{
    using namespace control_profile_codec_detail;
    ControlProfileArchiveReceipt receipt;
    output = {};
    if (bytes.size() < 40 || bytes.size() > MaximumControlProfileArchiveBytes)
    {
        receipt.Failure = ControlProfileArchiveFailure::Truncated;
        return receipt;
    }

    const auto payload = bytes.first(bytes.size() - 4);
    Reader checksumReader(bytes.last(4));
    std::uint32_t storedChecksum = 0;
    if (!checksumReader.U32(storedChecksum) ||
        Fnv1a32(payload) != storedChecksum)
    {
        receipt.Failure = ControlProfileArchiveFailure::InvalidChecksum;
        return receipt;
    }

    Reader reader(payload);
    for (const auto expected : ControlProfileMagic)
    {
        std::uint8_t actual = 0;
        if (!reader.Byte(actual) || actual != expected)
        {
            receipt.Failure = ControlProfileArchiveFailure::WrongMagic;
            return receipt;
        }
    }

    std::uint32_t archiveVersion = 0;
    std::uint8_t preferred = 0;
    std::uint8_t flags = 0;
    std::uint16_t bindingCount = 0;
    if (!reader.U32(archiveVersion))
    {
        receipt.Failure = ControlProfileArchiveFailure::Truncated;
        return receipt;
    }
    if (archiveVersion != ControlProfileArchiveVersion)
    {
        receipt.Failure =
            ControlProfileArchiveFailure::UnsupportedArchiveVersion;
        return receipt;
    }

    if (!reader.U32(output.SchemaVersion) ||
        !reader.U64(output.ProfileId) ||
        !reader.U64(output.Revision) ||
        !reader.Text(output.NameBytes) ||
        !reader.Byte(preferred) ||
        !reader.Byte(flags) ||
        !reader.U16(bindingCount) ||
        bindingCount > MaximumControlBindings)
    {
        receipt.Failure = ControlProfileArchiveFailure::InvalidField;
        return receipt;
    }

    output.PreferredDevice = static_cast<InputDeviceKind>(preferred);
    output.AutomaticDeviceSwitch = (flags & (1u << 0u)) != 0;
    output.RequireNeutralBeforeDeviceHandoff = (flags & (1u << 1u)) != 0;
    output.AllowPlatformKeyRepeat = (flags & (1u << 2u)) != 0;

    for (std::uint16_t i = 0; i < bindingCount; ++i)
    {
        ControlBinding binding;
        std::uint8_t action = 0;
        std::uint8_t device = 0;
        std::uint8_t signal = 0;
        std::uint8_t behavior = 0;
        std::uint8_t polarity = 0;
        std::uint8_t enabled = 0;
        if (!reader.Byte(action) ||
            !reader.Byte(device) ||
            !reader.Byte(signal) ||
            !reader.U16(binding.Control.Code) ||
            !reader.Byte(binding.Control.ModifierMask) ||
            !reader.Byte(behavior) ||
            !reader.Byte(polarity) ||
            !reader.F64(binding.Scale) ||
            !reader.Byte(enabled) ||
            enabled > 1u)
        {
            receipt.Failure = ControlProfileArchiveFailure::Truncated;
            output = {};
            return receipt;
        }

        binding.Action = static_cast<InputAction>(action);
        binding.Control.Device = static_cast<InputDeviceKind>(device);
        binding.Control.Signal = static_cast<InputSignalKind>(signal);
        binding.Behavior = static_cast<BindingBehavior>(behavior);
        binding.Enabled = enabled != 0u;
        if (!DecodePolarity(polarity, binding.Polarity) ||
            !binding.Valid() ||
            !output.Bindings.Insert(binding))
        {
            receipt.Failure = ControlProfileArchiveFailure::InvalidBinding;
            output = {};
            return receipt;
        }
    }

    if (!ReadAxis(reader, output.Steering) ||
        !ReadTrigger(reader, output.Throttle) ||
        !ReadTrigger(reader, output.Brake) ||
        !ReadAccessibility(reader, output.Accessibility) ||
        reader.Offset() != payload.size())
    {
        receipt.Failure = ControlProfileArchiveFailure::InvalidField;
        output = {};
        return receipt;
    }

    output.Imported = true;
    if (!ValidateControlProfile(output).Valid())
    {
        receipt.Failure = ControlProfileArchiveFailure::ValidationFailed;
        output = {};
        return receipt;
    }

    receipt = {
        true,
        ControlProfileArchiveFailure::None,
        bytes.size(),
        storedChecksum,
        output.ProfileId,
        output.Revision,
        true};
    return receipt;
}
} // namespace latebrake
