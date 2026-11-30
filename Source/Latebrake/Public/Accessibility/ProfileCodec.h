#pragma once

#include "Accessibility/ControlProfile.h"
#include "Accessibility/ProfileValidation.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace latebrake::accessibility
{
constexpr std::uint32_t ProfileSnapshotMagic = 0x4C424350u; // LBCP

struct ProfileSnapshotHeader final
{
    std::uint32_t magic = ProfileSnapshotMagic;
    std::uint32_t schema = CurrentControlProfileVersion;
    std::uint64_t revision = 0;
    std::uint32_t bindingCount = 0;
    std::uint32_t calibrationCount = 0;
    std::uint64_t checksum = 0;
};

struct BindingSnapshot final
{
    std::uint16_t action = 0;
    std::uint8_t context = 0;
    std::uint8_t device = 0;
    std::uint8_t kind = 0;
    std::uint8_t inverted = 0;
    std::uint16_t code = 0;
    std::uint16_t subcode = 0;
    double scale = 1.0;
};

struct CalibrationSnapshot final
{
    std::uint8_t device = 0;
    std::uint8_t flags = 0;
    std::array<double, 24> values{};
};

struct PreferenceSnapshot final
{
    std::array<double, 4> haptics{};
    std::array<double, 2> readability{};
    std::array<double, 3> motion{};
    std::array<double, 3> assists{};
    std::uint8_t hapticsEnabled = 0;
    std::uint8_t textScale = 0;
    std::uint8_t highContrast = 0;
    std::uint8_t reduceFlashing = 0;
    std::uint8_t colorIndependent = 0;
    std::uint8_t motionPreset = 0;
    std::uint8_t horizonLock = 0;
    std::uint8_t steeringAssist = 0;
    std::uint8_t throttleAssist = 0;
    std::uint8_t brakingAssist = 0;
    std::uint8_t preferredDevice = 0;
};

struct ProfileSnapshot final
{
    ProfileSnapshotHeader header{};
    std::array<char, MaximumProfileNameBytes + 1> name{};
    std::array<BindingSnapshot, MaximumBindings> bindings{};
    std::array<CalibrationSnapshot, 4> calibrations{};
    PreferenceSnapshot preferences{};
};

inline std::uint64_t HashBytes(
    const void* data,
    std::size_t bytes,
    std::uint64_t seed = 1469598103934665603ull) noexcept
{
    const auto* raw = static_cast<const unsigned char*>(data);
    std::uint64_t hash = seed;
    for (std::size_t i = 0; i < bytes; ++i)
    {
        hash ^= static_cast<std::uint64_t>(raw[i]);
        hash *= 1099511628211ull;
    }
    return hash;
}

inline void StoreAxis(
    std::array<double, 24>& values,
    std::size_t offset,
    const AxisCalibration& axis) noexcept
{
    values[offset + 0] = axis.physicalMinimum;
    values[offset + 1] = axis.physicalCenter;
    values[offset + 2] = axis.physicalMaximum;
    values[offset + 3] = axis.innerDeadzone;
    values[offset + 4] = axis.outerDeadzone;
    values[offset + 5] = axis.sensitivity;
    values[offset + 6] = axis.exponent;
    values[offset + 7] = axis.inverted ? 1.0 : 0.0;
}

inline AxisCalibration LoadAxis(
    const std::array<double, 24>& values,
    std::size_t offset) noexcept
{
    AxisCalibration axis;
    axis.physicalMinimum = values[offset + 0];
    axis.physicalCenter = values[offset + 1];
    axis.physicalMaximum = values[offset + 2];
    axis.innerDeadzone = values[offset + 3];
    axis.outerDeadzone = values[offset + 4];
    axis.sensitivity = values[offset + 5];
    axis.exponent = values[offset + 6];
    axis.inverted = values[offset + 7] >= 0.5;
    return axis;
}

inline std::uint64_t HashU64Canonical(
    std::uint64_t value,
    std::uint64_t seed) noexcept
{
    std::array<unsigned char, 8> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i)
    {
        bytes[i] = static_cast<unsigned char>((value >> (i * 8u)) & 0xffu);
    }
    return HashBytes(bytes.data(), bytes.size(), seed);
}

inline std::uint64_t HashDoubleCanonical(
    double value,
    std::uint64_t seed) noexcept
{
    return HashU64Canonical(std::bit_cast<std::uint64_t>(value), seed);
}

inline std::uint64_t ComputeSnapshotChecksum(const ProfileSnapshot& snapshot) noexcept
{
    std::uint64_t hash = 1469598103934665603ull;
    hash = HashU64Canonical(snapshot.header.magic, hash);
    hash = HashU64Canonical(snapshot.header.schema, hash);
    hash = HashU64Canonical(snapshot.header.revision, hash);
    hash = HashU64Canonical(snapshot.header.bindingCount, hash);
    hash = HashU64Canonical(snapshot.header.calibrationCount, hash);
    hash = HashBytes(snapshot.name.data(), snapshot.name.size(), hash);

    for (const auto& binding : snapshot.bindings)
    {
        hash = HashU64Canonical(binding.action, hash);
        hash = HashU64Canonical(binding.context, hash);
        hash = HashU64Canonical(binding.device, hash);
        hash = HashU64Canonical(binding.kind, hash);
        hash = HashU64Canonical(binding.inverted, hash);
        hash = HashU64Canonical(binding.code, hash);
        hash = HashU64Canonical(binding.subcode, hash);
        hash = HashDoubleCanonical(binding.scale, hash);
    }
    for (const auto& calibration : snapshot.calibrations)
    {
        hash = HashU64Canonical(calibration.device, hash);
        hash = HashU64Canonical(calibration.flags, hash);
        for (const double value : calibration.values)
        {
            hash = HashDoubleCanonical(value, hash);
        }
    }
    const auto& preferences = snapshot.preferences;
    for (const double value : preferences.haptics)
    {
        hash = HashDoubleCanonical(value, hash);
    }
    for (const double value : preferences.readability)
    {
        hash = HashDoubleCanonical(value, hash);
    }
    for (const double value : preferences.motion)
    {
        hash = HashDoubleCanonical(value, hash);
    }
    for (const double value : preferences.assists)
    {
        hash = HashDoubleCanonical(value, hash);
    }
    hash = HashU64Canonical(preferences.hapticsEnabled, hash);
    hash = HashU64Canonical(preferences.textScale, hash);
    hash = HashU64Canonical(preferences.highContrast, hash);
    hash = HashU64Canonical(preferences.reduceFlashing, hash);
    hash = HashU64Canonical(preferences.colorIndependent, hash);
    hash = HashU64Canonical(preferences.motionPreset, hash);
    hash = HashU64Canonical(preferences.horizonLock, hash);
    hash = HashU64Canonical(preferences.steeringAssist, hash);
    hash = HashU64Canonical(preferences.throttleAssist, hash);
    hash = HashU64Canonical(preferences.brakingAssist, hash);
    hash = HashU64Canonical(preferences.preferredDevice, hash);
    return hash;
}

inline ProfileSnapshot EncodeProfileSnapshot(const ControlProfile& profile)
{
    ProfileSnapshot snapshot;
    if (!CanActivateProfile(profile))
    {
        return {};
    }
    snapshot.header.magic = ProfileSnapshotMagic;
    snapshot.header.schema = profile.version;
    snapshot.header.revision = profile.revision;
    snapshot.header.bindingCount =
        static_cast<std::uint32_t>(profile.bindings.Size());
    snapshot.header.calibrationCount =
        static_cast<std::uint32_t>(profile.calibrationCount);

    const std::size_t nameBytes =
        std::min(profile.name.size(), MaximumProfileNameBytes);
    std::memcpy(snapshot.name.data(), profile.name.data(), nameBytes);
    snapshot.name[nameBytes] = '\0';

    for (std::size_t i = 0; i < profile.bindings.Size(); ++i)
    {
        const auto* binding = profile.bindings.At(i);
        if (!binding)
        {
            continue;
        }
        auto& stored = snapshot.bindings[i];
        stored.action = static_cast<std::uint16_t>(binding->action);
        stored.context = static_cast<std::uint8_t>(binding->context);
        stored.device = static_cast<std::uint8_t>(binding->signal.device);
        stored.kind = static_cast<std::uint8_t>(binding->signal.kind);
        stored.inverted = binding->inverted ? 1u : 0u;
        stored.code = binding->signal.code;
        stored.subcode = binding->signal.subcode;
        stored.scale = binding->scale;
    }

    for (std::size_t i = 0; i < profile.calibrationCount; ++i)
    {
        const auto& source = profile.calibrations[i];
        auto& stored = snapshot.calibrations[i];
        stored.device = static_cast<std::uint8_t>(source.device);
        stored.flags =
            static_cast<std::uint8_t>(
                (source.hasSteering ? 1u : 0u) |
                (source.hasThrottle ? 2u : 0u) |
                (source.hasBrake ? 4u : 0u));
        StoreAxis(stored.values, 0, source.steering);
        StoreAxis(stored.values, 8, source.throttle);
        StoreAxis(stored.values, 16, source.brake);
    }

    auto& pref = snapshot.preferences;
    pref.haptics = {
        profile.haptics.masterStrength,
        profile.haptics.engineStrength,
        profile.haptics.impactStrength,
        profile.haptics.roadStrength,
    };
    pref.readability = {
        profile.readability.hudOpacity,
        profile.readability.contrast,
    };
    pref.motion = {
        profile.motion.cameraShakeScale,
        profile.motion.speedFovScale,
        profile.motion.lookAheadScale,
    };
    pref.assists = {
        profile.assists.steeringStrength,
        profile.assists.throttleSmoothing,
        profile.assists.brakeSupport,
    };
    pref.hapticsEnabled = profile.haptics.enabled ? 1u : 0u;
    pref.textScale = static_cast<std::uint8_t>(profile.readability.textScale);
    pref.highContrast = profile.readability.highContrastMarkers ? 1u : 0u;
    pref.reduceFlashing = profile.readability.reduceFlashing ? 1u : 0u;
    pref.colorIndependent = profile.readability.colorIndependentSignals ? 1u : 0u;
    pref.motionPreset = static_cast<std::uint8_t>(profile.motion.preset);
    pref.horizonLock = profile.motion.horizonLock ? 1u : 0u;
    pref.steeringAssist = static_cast<std::uint8_t>(profile.assists.steering);
    pref.throttleAssist = static_cast<std::uint8_t>(profile.assists.throttle);
    pref.brakingAssist = static_cast<std::uint8_t>(profile.assists.braking);
    pref.preferredDevice = static_cast<std::uint8_t>(profile.preferredDevice);

    snapshot.header.checksum = ComputeSnapshotChecksum(snapshot);
    return snapshot;
}

inline bool SnapshotEnvelopeValid(const ProfileSnapshot& snapshot) noexcept
{
    return snapshot.header.magic == ProfileSnapshotMagic &&
           snapshot.header.schema > 0 &&
           snapshot.header.schema <= CurrentControlProfileVersion &&
           snapshot.header.bindingCount <= MaximumBindings &&
           snapshot.header.calibrationCount <= 4 &&
           snapshot.header.checksum != 0 &&
           snapshot.header.checksum == ComputeSnapshotChecksum(snapshot);
}

inline bool DecodeProfileSnapshot(
    const ProfileSnapshot& snapshot,
    ControlProfile& output)
{
    output = {};
    if (!SnapshotEnvelopeValid(snapshot))
    {
        return false;
    }

    ControlProfile profile;
    profile.version = snapshot.header.schema;
    profile.revision = snapshot.header.revision;
    std::size_t nameLength = 0;
    while (nameLength < snapshot.name.size() &&
           snapshot.name[nameLength] != '\0')
    {
        ++nameLength;
    }
    if (nameLength == snapshot.name.size())
    {
        return false;
    }
    profile.name.assign(snapshot.name.data(), nameLength);
    profile.bindings.Clear();

    for (std::size_t i = 0; i < snapshot.header.bindingCount; ++i)
    {
        const auto& stored = snapshot.bindings[i];
        ControlBinding binding;
        binding.action = static_cast<ControlAction>(stored.action);
        binding.context = static_cast<BindingContext>(stored.context);
        binding.signal.device = static_cast<InputDeviceKind>(stored.device);
        binding.signal.kind = static_cast<InputSignalKind>(stored.kind);
        binding.signal.code = stored.code;
        binding.signal.subcode = stored.subcode;
        binding.inverted = stored.inverted != 0;
        binding.scale = stored.scale;
        if (!profile.bindings.Add(binding))
        {
            return false;
        }
    }

    profile.calibrationCount = 0;
    for (std::size_t i = 0; i < snapshot.header.calibrationCount; ++i)
    {
        const auto& stored = snapshot.calibrations[i];
        DeviceCalibration calibration;
        calibration.device = static_cast<InputDeviceKind>(stored.device);
        calibration.hasSteering = (stored.flags & 1u) != 0;
        calibration.hasThrottle = (stored.flags & 2u) != 0;
        calibration.hasBrake = (stored.flags & 4u) != 0;
        calibration.steering = LoadAxis(stored.values, 0);
        calibration.throttle = LoadAxis(stored.values, 8);
        calibration.brake = LoadAxis(stored.values, 16);
        if (!calibration.Valid())
        {
            return false;
        }
        profile.calibrations[profile.calibrationCount++] = calibration;
    }

    const auto& pref = snapshot.preferences;
    profile.haptics.masterStrength = pref.haptics[0];
    profile.haptics.engineStrength = pref.haptics[1];
    profile.haptics.impactStrength = pref.haptics[2];
    profile.haptics.roadStrength = pref.haptics[3];
    profile.haptics.enabled = pref.hapticsEnabled != 0;
    profile.readability.hudOpacity = pref.readability[0];
    profile.readability.contrast = pref.readability[1];
    profile.readability.textScale = static_cast<TextScalePreset>(pref.textScale);
    profile.readability.highContrastMarkers = pref.highContrast != 0;
    profile.readability.reduceFlashing = pref.reduceFlashing != 0;
    profile.readability.colorIndependentSignals = pref.colorIndependent != 0;
    profile.motion.cameraShakeScale = pref.motion[0];
    profile.motion.speedFovScale = pref.motion[1];
    profile.motion.lookAheadScale = pref.motion[2];
    profile.motion.preset = static_cast<MotionComfortPreset>(pref.motionPreset);
    profile.motion.horizonLock = pref.horizonLock != 0;
    profile.assists.steeringStrength = pref.assists[0];
    profile.assists.throttleSmoothing = pref.assists[1];
    profile.assists.brakeSupport = pref.assists[2];
    profile.assists.steering = static_cast<AssistMode>(pref.steeringAssist);
    profile.assists.throttle = static_cast<AssistMode>(pref.throttleAssist);
    profile.assists.braking = static_cast<AssistMode>(pref.brakingAssist);
    profile.preferredDevice = static_cast<InputDeviceKind>(pref.preferredDevice);

    if (!CanActivateProfile(profile))
    {
        return false;
    }
    output = profile;
    return true;
}
} // namespace latebrake::accessibility
