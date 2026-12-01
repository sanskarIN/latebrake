#pragma once

#include "Controls/ControlAccessibilityProfile.h"
#include "Controls/ControlGamepadProfile.h"
#include "Controls/ControlBindingProfile.h"
#include "Controls/ControlKeyboardProfile.h"
#include "Controls/ControlRumbleComfort.h"
#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace latebrake::controls
{
inline constexpr std::size_t MaximumSerializedProfileBytes = 65536;
inline constexpr std::size_t MaximumSerializedLines = 256;

struct PersistedControlProfile final
{
    ProfileIdentity Identity{};
    ControlBindingProfile Bindings{};
    GamepadAxisProfile GamepadAxes = DefaultGamepadAxes();
    AccessibilityOptions Accessibility{};
    KeyboardControlPolicy Keyboard{};
    RumbleComfortPolicy Rumble{};
    std::uint64_t ContentRevision = 1;
    bool Imported = false;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Identity.Valid() && Bindings.Audit().Valid && GamepadAxes.Valid() &&
               Accessibility.Valid() && Keyboard.Valid() && Rumble.Valid() &&
               ContentRevision > 0;
    }
};

enum class ProfileLoadFault : std::uint8_t
{
    None,
    Empty,
    TooLarge,
    TooManyLines,
    BadHeader,
    UnsupportedVersion,
    InvalidIdentity,
    InvalidNumber,
    InvalidBinding,
    DuplicateBinding,
    InvalidCalibration,
    InvalidAccessibility,
    InvalidKeyboard,
    InvalidRumble,
    MissingRequiredSection,
    UnknownCriticalKey,
    ChecksumMismatch
};

struct ProfileLoadResult final
{
    PersistedControlProfile Profile{};
    ProfileLoadFault Fault = ProfileLoadFault::None;
    std::size_t Line = 0;
    std::size_t IgnoredOptionalKeys = 0;
    bool Migrated = false;
    bool Valid = false;
};

inline std::uint64_t ProfileHash64(std::string_view text) noexcept
{
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text)
    {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ull;
    }
    return hash;
}

inline std::string EscapeProfileText(std::string_view value)
{
    std::string out;
    out.reserve(value.size());
    for (char c : value)
    {
        switch (c)
        {
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '=': out += "\\="; break;
        case '|': out += "\\|"; break;
        default:
            if (static_cast<unsigned char>(c) >= 32u) out.push_back(c);
            break;
        }
    }
    return out;
}

inline std::optional<std::string> UnescapeProfileText(std::string_view value)
{
    std::string out;
    out.reserve(value.size());
    bool escaped = false;
    for (char c : value)
    {
        if (escaped)
        {
            switch (c)
            {
            case '\\': out.push_back('\\'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case '=': out.push_back('='); break;
            case '|': out.push_back('|'); break;
            default: return std::nullopt;
            }
            escaped = false;
        }
        else if (c == '\\') escaped = true;
        else out.push_back(c);
    }
    if (escaped) return std::nullopt;
    return out;
}

inline std::string ToInteger(std::uint64_t value)
{
    return std::to_string(value);
}

inline std::string ToDouble(double value)
{
    if (!Finite(value)) return "nan";
    char buffer[64]{};
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value,
                                      std::chars_format::general, 17);
    return result.ec == std::errc{} ? std::string(buffer, result.ptr) : "nan";
}

inline std::optional<std::uint64_t> ParseUnsigned(std::string_view value) noexcept
{
    if (value.empty()) return std::nullopt;
    std::uint64_t output = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), output, 10);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) return std::nullopt;
    return output;
}

inline std::optional<std::int64_t> ParseSigned(std::string_view value) noexcept
{
    if (value.empty()) return std::nullopt;
    std::int64_t output = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), output, 10);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) return std::nullopt;
    return output;
}

inline std::optional<double> ParseDouble(std::string_view value) noexcept
{
    if (value.empty()) return std::nullopt;
    double output = 0.0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), output,
                                        std::chars_format::general);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || !Finite(output))
        return std::nullopt;
    return output;
}

inline std::optional<bool> ParseBool(std::string_view value) noexcept
{
    if (value == "1" || value == "true") return true;
    if (value == "0" || value == "false") return false;
    return std::nullopt;
}

inline std::string SerializeAxis(std::string_view prefix, const AxisCalibration& axis,
                                 const CurveParameters& curve)
{
    std::ostringstream out;
    out << prefix << ".raw_min=" << ToDouble(axis.Raw.Minimum) << '\n';
    out << prefix << ".raw_center=" << ToDouble(axis.Raw.Center) << '\n';
    out << prefix << ".raw_max=" << ToDouble(axis.Raw.Maximum) << '\n';
    out << prefix << ".inner_deadzone=" << ToDouble(axis.InnerDeadzone) << '\n';
    out << prefix << ".outer_deadzone=" << ToDouble(axis.OuterDeadzone) << '\n';
    out << prefix << ".invert=" << (axis.Inverted ? 1 : 0) << '\n';
    out << prefix << ".centered=" << (axis.Centered ? 1 : 0) << '\n';
    out << prefix << ".validated=" << (axis.Validated ? 1 : 0) << '\n';
    out << prefix << ".curve_kind=" << static_cast<unsigned>(curve.Kind) << '\n';
    out << prefix << ".curve_expo=" << ToDouble(curve.Expo) << '\n';
    out << prefix << ".curve_gain=" << ToDouble(curve.Gain) << '\n';
    out << prefix << ".curve_a=" << ToDouble(curve.CubicA) << '\n';
    out << prefix << ".curve_b=" << ToDouble(curve.CubicB) << '\n';
    out << prefix << ".curve_c=" << ToDouble(curve.CubicC) << '\n';
    out << prefix << ".curve_d=" << ToDouble(curve.CubicD) << '\n';
    return out.str();
}

inline std::string SerializeProfileWithoutChecksum(const PersistedControlProfile& profile)
{
    if (!profile.Valid()) return {};
    std::ostringstream out;
    out << "LATEBRAKE_CONTROL_PROFILE\n";
    out << "version=" << profile.Identity.Version << '\n';
    out << "revision=" << profile.Identity.Revision << '\n';
    out << "content_revision=" << profile.ContentRevision << '\n';
    out << "name=" << EscapeProfileText(profile.Identity.Name) << '\n';
    out << "imported=" << (profile.Imported ? 1 : 0) << '\n';
    out << "binding_count=" << profile.Bindings.Size() << '\n';
    for (std::size_t i = 0; i < profile.Bindings.Size(); ++i)
    {
        const auto* b = profile.Bindings.At(i);
        if (!b || !b->Valid()) return {};
        out << "binding=" << static_cast<unsigned>(b->Action) << '|'
            << static_cast<unsigned>(b->Control.Kind) << '|'
            << b->Control.Code << '|'
            << static_cast<int>(b->Control.Direction) << '|'
            << static_cast<unsigned>(b->Control.Device) << '|'
            << static_cast<unsigned>(b->Layer) << '|'
            << static_cast<unsigned>(b->Axis) << '|'
            << (b->Primary ? 1 : 0) << '|'
            << (b->Enabled ? 1 : 0) << '|'
            << (b->ConsumesInput ? 1 : 0) << '\n';
    }
    out << SerializeAxis("gamepad.steer", profile.GamepadAxes.Steering, profile.GamepadAxes.SteeringCurve);
    out << SerializeAxis("gamepad.throttle", profile.GamepadAxes.Throttle, profile.GamepadAxes.ThrottleCurve);
    out << SerializeAxis("gamepad.brake", profile.GamepadAxes.Brake, profile.GamepadAxes.BrakeCurve);
    const auto& a = profile.Accessibility;
    out << "access.hud_scale=" << ToDouble(a.HudScale) << '\n';
    out << "access.ui_scale=" << ToDouble(a.UiScale) << '\n';
    out << "access.camera_shake=" << ToDouble(a.CameraShakeScale) << '\n';
    out << "access.fov_motion=" << ToDouble(a.CameraFovMotionScale) << '\n';
    out << "access.rumble=" << ToDouble(a.RumbleScale) << '\n';
    out << "access.steer_assist=" << ToDouble(a.SteeringAssist) << '\n';
    out << "access.throttle_assist=" << ToDouble(a.ThrottleAssist) << '\n';
    out << "access.brake_assist=" << ToDouble(a.BrakeAssist) << '\n';
    out << "access.touch_scale=" << ToDouble(a.TouchTargetScale) << '\n';
    out << "access.contrast=" << ToDouble(a.TextContrastBoost) << '\n';
    out << "access.hold_toggle=" << (a.HoldToToggle ? 1 : 0) << '\n';
    out << "access.sticky_nav=" << (a.StickyMenuNavigation ? 1 : 0) << '\n';
    out << "access.reduce_flashing=" << (a.ReduceFlashing ? 1 : 0) << '\n';
    out << "access.high_contrast=" << (a.HighContrastUi ? 1 : 0) << '\n';
    out << "access.large_telemetry=" << (a.LargeTelemetryText ? 1 : 0) << '\n';
    out << "access.one_handed=" << (a.OneHandedLayout ? 1 : 0) << '\n';
    const auto& k = profile.Keyboard;
    out << "keyboard.steer_ramp=" << ToDouble(k.SteeringRampSeconds) << '\n';
    out << "keyboard.steer_release=" << ToDouble(k.SteeringReleaseSeconds) << '\n';
    out << "keyboard.pedal_ramp=" << ToDouble(k.PedalRampSeconds) << '\n';
    out << "keyboard.pedal_release=" << ToDouble(k.PedalReleaseSeconds) << '\n';
    out << "keyboard.opposing_cancel=" << (k.OpposingSteerCancels ? 1 : 0) << '\n';
    out << "keyboard.brake_override=" << (k.BrakeOverridesThrottle ? 1 : 0) << '\n';
    out << "keyboard.drive_repeat=" << (k.AllowKeyRepeatForDriving ? 1 : 0) << '\n';
    const auto& r = profile.Rumble;
    out << "rumble.master=" << ToDouble(r.MasterScale) << '\n';
    out << "rumble.impact=" << ToDouble(r.ImpactScale) << '\n';
    out << "rumble.surface=" << ToDouble(r.SurfaceScale) << '\n';
    out << "rumble.engine=" << ToDouble(r.EngineScale) << '\n';
    out << "rumble.max_continuous=" << ToDouble(r.MaximumContinuousSeconds) << '\n';
    out << "rumble.cooldown=" << ToDouble(r.CooldownSeconds) << '\n';
    out << "rumble.minimum=" << ToDouble(r.MinimumPulse) << '\n';
    out << "rumble.reduce_rapid=" << (r.ReduceRapidPulses ? 1 : 0) << '\n';
    return out.str();
}

inline std::string SerializeProfile(const PersistedControlProfile& profile)
{
    auto body = SerializeProfileWithoutChecksum(profile);
    if (body.empty()) return {};
    const std::uint64_t hash = ProfileHash64(body);
    body += "checksum=" + ToInteger(hash) + "\n";
    if (body.size() > MaximumSerializedProfileBytes) return {};
    return body;
}

struct AxisParseState final
{
    AxisCalibration Axis{};
    CurveParameters Curve{};
    std::uint32_t Seen = 0;
};

inline std::vector<std::string_view> SplitProfileLines(std::string_view text)
{
    std::vector<std::string_view> lines;
    std::size_t start = 0;
    while (start <= text.size())
    {
        const std::size_t end = text.find('\n', start);
        const std::size_t finish = end == std::string_view::npos ? text.size() : end;
        if (finish > start) lines.push_back(text.substr(start, finish - start));
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return lines;
}

inline std::optional<ActionBinding> ParseBindingLine(std::string_view value) noexcept
{
    std::array<std::string_view, 10> fields{};
    std::size_t count = 0, start = 0;
    while (count < fields.size())
    {
        const auto end = value.find('|', start);
        fields[count++] = value.substr(start, end == std::string_view::npos ?
            value.size() - start : end - start);
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    if (count != fields.size()) return std::nullopt;
    const auto action = ParseUnsigned(fields[0]);
    const auto kind = ParseUnsigned(fields[1]);
    const auto code = ParseUnsigned(fields[2]);
    const auto direction = ParseSigned(fields[3]);
    const auto device = ParseUnsigned(fields[4]);
    const auto layer = ParseUnsigned(fields[5]);
    const auto axis = ParseUnsigned(fields[6]);
    const auto primary = ParseBool(fields[7]);
    const auto enabled = ParseBool(fields[8]);
    const auto consumes = ParseBool(fields[9]);
    if (!action || !kind || !code || !direction || !device || !layer || !axis ||
        !primary || !enabled || !consumes || *action >= static_cast<unsigned>(ControlAction::Count) ||
        *kind > static_cast<unsigned>(BindingKind::TouchRegion) || *code > 65535u ||
        *direction < -1 || *direction > 1 || *device > static_cast<unsigned>(DeviceKind::AccessibilityController) ||
        *layer > static_cast<unsigned>(BindingLayer::Global) || *axis > static_cast<unsigned>(AxisSemantic::WheelPedal))
        return std::nullopt;
    ActionBinding binding;
    binding.Action = static_cast<ControlAction>(*action);
    binding.Control = {static_cast<BindingKind>(*kind), static_cast<std::uint16_t>(*code),
        static_cast<std::int8_t>(*direction), static_cast<DeviceKind>(*device)};
    binding.Layer = static_cast<BindingLayer>(*layer);
    binding.Axis = static_cast<AxisSemantic>(*axis);
    binding.Primary = *primary;
    binding.Enabled = *enabled;
    binding.ConsumesInput = *consumes;
    return binding.Valid() ? std::optional<ActionBinding>{binding} : std::nullopt;
}

inline bool AssignAxisField(AxisParseState& state, std::string_view suffix,
                            std::string_view value) noexcept
{
    const auto d = ParseDouble(value);
    const auto b = ParseBool(value);
    const auto u = ParseUnsigned(value);
    if (suffix == "raw_min" && d) { state.Axis.Raw.Minimum=*d; state.Seen|=1u<<0; return true; }
    if (suffix == "raw_center" && d) { state.Axis.Raw.Center=*d; state.Seen|=1u<<1; return true; }
    if (suffix == "raw_max" && d) { state.Axis.Raw.Maximum=*d; state.Seen|=1u<<2; return true; }
    if (suffix == "inner_deadzone" && d) { state.Axis.InnerDeadzone=*d; state.Seen|=1u<<3; return true; }
    if (suffix == "outer_deadzone" && d) { state.Axis.OuterDeadzone=*d; state.Seen|=1u<<4; return true; }
    if (suffix == "invert" && b) { state.Axis.Inverted=*b; state.Seen|=1u<<5; return true; }
    if (suffix == "centered" && b) { state.Axis.Centered=*b; state.Seen|=1u<<6; return true; }
    if (suffix == "validated" && b) { state.Axis.Validated=*b; state.Seen|=1u<<7; return true; }
    if (suffix == "curve_kind" && u && *u <= static_cast<unsigned>(CurveKind::CustomCubic))
        { state.Curve.Kind=static_cast<CurveKind>(*u);state.Seen|=1u<<8;return true; }
    if (suffix == "curve_expo" && d) { state.Curve.Expo=*d; state.Seen|=1u<<9; return true; }
    if (suffix == "curve_gain" && d) { state.Curve.Gain=*d; state.Seen|=1u<<10; return true; }
    if (suffix == "curve_a" && d) { state.Curve.CubicA=*d; state.Seen|=1u<<11; return true; }
    if (suffix == "curve_b" && d) { state.Curve.CubicB=*d; state.Seen|=1u<<12; return true; }
    if (suffix == "curve_c" && d) { state.Curve.CubicC=*d; state.Seen|=1u<<13; return true; }
    if (suffix == "curve_d" && d) { state.Curve.CubicD=*d; state.Seen|=1u<<14; return true; }
    return false;
}

inline ProfileLoadResult ParseProfile(std::string_view text)
{
    ProfileLoadResult result;
    if (text.empty()) { result.Fault=ProfileLoadFault::Empty; return result; }
    if (text.size() > MaximumSerializedProfileBytes) { result.Fault=ProfileLoadFault::TooLarge; return result; }
    const auto lines = SplitProfileLines(text);
    if (lines.empty() || lines.size() > MaximumSerializedLines)
    { result.Fault=ProfileLoadFault::TooManyLines; return result; }
    if (lines.front() != "LATEBRAKE_CONTROL_PROFILE")
    { result.Fault=ProfileLoadFault::BadHeader; result.Line=1; return result; }

    PersistedControlProfile profile;
    profile.Bindings.Clear();
    AxisParseState steer, throttle, brake;
    bool seenVersion=false,seenRevision=false,seenContentRevision=false,seenName=false,
         seenBindingCount=false,seenChecksum=false;
    std::size_t expectedBindings=0,parsedBindings=0;
    std::uint64_t expectedChecksum=0;
    std::size_t checksumLine=0;

    auto fail=[&](ProfileLoadFault fault,std::size_t line){result.Fault=fault;result.Line=line;};
    for(std::size_t i=1;i<lines.size();++i)
    {
        const auto line=lines[i];
        const auto split=line.find('=');
        if(split==std::string_view::npos){fail(ProfileLoadFault::UnknownCriticalKey,i+1);return result;}
        const auto key=line.substr(0,split), value=line.substr(split+1);
        if(key=="checksum")
        {
            const auto parsed=ParseUnsigned(value);if(!parsed){fail(ProfileLoadFault::InvalidNumber,i+1);return result;}
            expectedChecksum=*parsed;seenChecksum=true;checksumLine=i;continue;
        }
        if(seenChecksum){fail(ProfileLoadFault::ChecksumMismatch,i+1);return result;}
        if(key=="version")
        {
            const auto parsed=ParseUnsigned(value);if(!parsed||*parsed==0||*parsed>CurrentControlProfileVersion)
            {fail(ProfileLoadFault::UnsupportedVersion,i+1);return result;}
            profile.Identity.Version=static_cast<std::uint32_t>(*parsed);seenVersion=true;continue;
        }
        if(key=="revision")
        {
            const auto parsed=ParseUnsigned(value);if(!parsed||*parsed==0){fail(ProfileLoadFault::InvalidIdentity,i+1);return result;}
            profile.Identity.Revision=*parsed;seenRevision=true;continue;
        }
        if(key=="content_revision")
        {
            const auto parsed=ParseUnsigned(value);if(!parsed||*parsed==0){fail(ProfileLoadFault::InvalidNumber,i+1);return result;}
            profile.ContentRevision=*parsed;seenContentRevision=true;continue;
        }
        if(key=="name")
        {
            const auto decoded=UnescapeProfileText(value);if(!decoded||decoded->empty()||decoded->size()>MaximumProfileNameBytes)
            {fail(ProfileLoadFault::InvalidIdentity,i+1);return result;}
            profile.Identity.Name=*decoded;seenName=true;continue;
        }
        if(key=="imported")
        {
            const auto parsed=ParseBool(value);if(!parsed){fail(ProfileLoadFault::InvalidNumber,i+1);return result;}
            profile.Imported=*parsed;continue;
        }
        if(key=="binding_count")
        {
            const auto parsed=ParseUnsigned(value);if(!parsed||*parsed>MaximumBindings){fail(ProfileLoadFault::InvalidNumber,i+1);return result;}
            expectedBindings=static_cast<std::size_t>(*parsed);seenBindingCount=true;continue;
        }
        if(key=="binding")
        {
            const auto binding=ParseBindingLine(value);if(!binding){fail(ProfileLoadFault::InvalidBinding,i+1);return result;}
            if(!profile.Bindings.Add(*binding)){fail(ProfileLoadFault::DuplicateBinding,i+1);return result;}
            ++parsedBindings;continue;
        }
        if(key.starts_with("gamepad.steer."))
        { if(!AssignAxisField(steer,key.substr(14),value)){fail(ProfileLoadFault::InvalidCalibration,i+1);return result;} continue; }
        if(key.starts_with("gamepad.throttle."))
        { if(!AssignAxisField(throttle,key.substr(17),value)){fail(ProfileLoadFault::InvalidCalibration,i+1);return result;} continue; }
        if(key.starts_with("gamepad.brake."))
        { if(!AssignAxisField(brake,key.substr(14),value)){fail(ProfileLoadFault::InvalidCalibration,i+1);return result;} continue; }

        auto assignD=[&](double& dst){const auto p=ParseDouble(value);if(!p)return false;dst=*p;return true;};
        auto assignB=[&](bool& dst){const auto p=ParseBool(value);if(!p)return false;dst=*p;return true;};
        bool handled=true,ok=true;
        if(key=="access.hud_scale")ok=assignD(profile.Accessibility.HudScale);
        else if(key=="access.ui_scale")ok=assignD(profile.Accessibility.UiScale);
        else if(key=="access.camera_shake")ok=assignD(profile.Accessibility.CameraShakeScale);
        else if(key=="access.fov_motion")ok=assignD(profile.Accessibility.CameraFovMotionScale);
        else if(key=="access.rumble")ok=assignD(profile.Accessibility.RumbleScale);
        else if(key=="access.steer_assist")ok=assignD(profile.Accessibility.SteeringAssist);
        else if(key=="access.throttle_assist")ok=assignD(profile.Accessibility.ThrottleAssist);
        else if(key=="access.brake_assist")ok=assignD(profile.Accessibility.BrakeAssist);
        else if(key=="access.touch_scale")ok=assignD(profile.Accessibility.TouchTargetScale);
        else if(key=="access.contrast")ok=assignD(profile.Accessibility.TextContrastBoost);
        else if(key=="access.hold_toggle")ok=assignB(profile.Accessibility.HoldToToggle);
        else if(key=="access.sticky_nav")ok=assignB(profile.Accessibility.StickyMenuNavigation);
        else if(key=="access.reduce_flashing")ok=assignB(profile.Accessibility.ReduceFlashing);
        else if(key=="access.high_contrast")ok=assignB(profile.Accessibility.HighContrastUi);
        else if(key=="access.large_telemetry")ok=assignB(profile.Accessibility.LargeTelemetryText);
        else if(key=="access.one_handed")ok=assignB(profile.Accessibility.OneHandedLayout);
        else if(key=="keyboard.steer_ramp")ok=assignD(profile.Keyboard.SteeringRampSeconds);
        else if(key=="keyboard.steer_release")ok=assignD(profile.Keyboard.SteeringReleaseSeconds);
        else if(key=="keyboard.pedal_ramp")ok=assignD(profile.Keyboard.PedalRampSeconds);
        else if(key=="keyboard.pedal_release")ok=assignD(profile.Keyboard.PedalReleaseSeconds);
        else if(key=="keyboard.opposing_cancel")ok=assignB(profile.Keyboard.OpposingSteerCancels);
        else if(key=="keyboard.brake_override")ok=assignB(profile.Keyboard.BrakeOverridesThrottle);
        else if(key=="keyboard.drive_repeat")ok=assignB(profile.Keyboard.AllowKeyRepeatForDriving);
        else if(key=="rumble.master")ok=assignD(profile.Rumble.MasterScale);
        else if(key=="rumble.impact")ok=assignD(profile.Rumble.ImpactScale);
        else if(key=="rumble.surface")ok=assignD(profile.Rumble.SurfaceScale);
        else if(key=="rumble.engine")ok=assignD(profile.Rumble.EngineScale);
        else if(key=="rumble.max_continuous")ok=assignD(profile.Rumble.MaximumContinuousSeconds);
        else if(key=="rumble.cooldown")ok=assignD(profile.Rumble.CooldownSeconds);
        else if(key=="rumble.minimum")ok=assignD(profile.Rumble.MinimumPulse);
        else if(key=="rumble.reduce_rapid")ok=assignB(profile.Rumble.ReduceRapidPulses);
        else handled=false;
        if(handled&&!ok){fail(ProfileLoadFault::InvalidNumber,i+1);return result;}
        if(!handled)
        {
            if(key.starts_with("x-")){++result.IgnoredOptionalKeys;continue;}
            fail(ProfileLoadFault::UnknownCriticalKey,i+1);return result;
        }
    }
    if(!seenVersion||!seenRevision||!seenContentRevision||!seenName||!seenBindingCount||!seenChecksum||
       parsedBindings!=expectedBindings)
    {fail(ProfileLoadFault::MissingRequiredSection,0);return result;}
    if(checksumLine==0){fail(ProfileLoadFault::ChecksumMismatch,0);return result;}
    std::string body;
    for(std::size_t i=0;i<checksumLine;++i){body.append(lines[i]);body.push_back('\n');}
    if(ProfileHash64(body)!=expectedChecksum){fail(ProfileLoadFault::ChecksumMismatch,checksumLine+1);return result;}

    profile.GamepadAxes.Steering=steer.Axis;profile.GamepadAxes.SteeringCurve=steer.Curve;
    profile.GamepadAxes.Throttle=throttle.Axis;profile.GamepadAxes.ThrottleCurve=throttle.Curve;
    profile.GamepadAxes.Brake=brake.Axis;profile.GamepadAxes.BrakeCurve=brake.Curve;
    if(steer.Seen!=(1u<<15)-1u||throttle.Seen!=(1u<<15)-1u||brake.Seen!=(1u<<15)-1u||!profile.GamepadAxes.Valid())
    {fail(ProfileLoadFault::InvalidCalibration,0);return result;}
    if(!profile.Accessibility.Valid()){fail(ProfileLoadFault::InvalidAccessibility,0);return result;}
    if(!profile.Keyboard.Valid()){fail(ProfileLoadFault::InvalidKeyboard,0);return result;}
    if(!profile.Rumble.Valid()){fail(ProfileLoadFault::InvalidRumble,0);return result;}
    if(!profile.Identity.Valid()){fail(ProfileLoadFault::InvalidIdentity,0);return result;}
    if(!profile.Valid()){fail(ProfileLoadFault::MissingRequiredSection,0);return result;}
    result.Profile=std::move(profile);result.Valid=true;return result;
}

inline PersistedControlProfile BuildDefaultPersistedProfile()
{
    PersistedControlProfile profile;
    profile.Identity.Name="Default Gamepad";
    profile.Bindings=DefaultGamepadProfile();
    ProfileIdentity bindingIdentity=profile.Identity;
    (void)profile.Bindings.SetIdentity(bindingIdentity);
    profile.GamepadAxes=DefaultGamepadAxes();
    profile.Accessibility=PresetOptions(AccessibilityPreset::Default);
    return profile;
}

} // namespace latebrake::controls
