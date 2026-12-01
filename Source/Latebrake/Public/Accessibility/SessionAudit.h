#pragma once

#include "Accessibility/ControlTypes.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
enum class AuditEventKind : std::uint8_t
{
    None,
    ProfileActivated,
    ProfileRejected,
    BindingChanged,
    DeviceSelected,
    DeviceDisconnected,
    FocusLost,
    FocusGained,
    AssistanceApplied,
    AssistanceRejected,
    CalibrationUpdated,
    SettingsChanged,
};

struct AuditEvent final
{
    AuditEventKind kind = AuditEventKind::None;
    double timestampSeconds = 0.0;
    std::uint64_t profileRevision = 0;
    std::uint64_t deviceToken = 0;
    InputDeviceKind device = InputDeviceKind::Unknown;
    ControlAction action = ControlAction::None;
    std::uint32_t detail = 0;

    bool Valid() const noexcept
    {
        return kind != AuditEventKind::None &&
               std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0;
    }
};

struct AuditSummary final
{
    std::size_t totalEvents = 0;
    std::size_t profileActivations = 0;
    std::size_t rejectedProfiles = 0;
    std::size_t deviceTransitions = 0;
    std::size_t focusLosses = 0;
    std::size_t assistedFrames = 0;
    std::size_t rejectedAssistance = 0;
    double firstTimestampSeconds = 0.0;
    double lastTimestampSeconds = 0.0;
};

class ControlSessionAudit final
{
public:
    void Reset() noexcept
    {
        events_ = {};
        count_ = 0;
        cursor_ = 0;
        sequence_ = 0;
        lastTimestamp_ = 0.0;
        hasTimestamp_ = false;
    }

    bool Record(AuditEvent event) noexcept
    {
        if (!event.Valid() ||
            (hasTimestamp_ && event.timestampSeconds < lastTimestamp_))
        {
            return false;
        }
        events_[cursor_] = event;
        cursor_ = (cursor_ + 1) % events_.size();
        if (count_ < events_.size())
        {
            ++count_;
        }
        ++sequence_;
        lastTimestamp_ = event.timestampSeconds;
        hasTimestamp_ = true;
        return true;
    }

    std::size_t Size() const noexcept { return count_; }
    std::uint64_t Sequence() const noexcept { return sequence_; }

    const AuditEvent* AtOldest(std::size_t index) const noexcept
    {
        if (index >= count_)
        {
            return nullptr;
        }
        const std::size_t start =
            count_ == events_.size() ? cursor_ : 0;
        const std::size_t actual = (start + index) % events_.size();
        return &events_[actual];
    }

    AuditSummary Summary() const noexcept
    {
        AuditSummary result;
        result.totalEvents = count_;
        if (count_ == 0)
        {
            return result;
        }
        if (const auto* first = AtOldest(0))
        {
            result.firstTimestampSeconds = first->timestampSeconds;
        }
        if (const auto* last = AtOldest(count_ - 1))
        {
            result.lastTimestampSeconds = last->timestampSeconds;
        }
        for (std::size_t i = 0; i < count_; ++i)
        {
            const auto* event = AtOldest(i);
            if (!event)
            {
                continue;
            }
            switch (event->kind)
            {
                case AuditEventKind::ProfileActivated:
                    ++result.profileActivations;
                    break;
                case AuditEventKind::ProfileRejected:
                    ++result.rejectedProfiles;
                    break;
                case AuditEventKind::DeviceSelected:
                case AuditEventKind::DeviceDisconnected:
                    ++result.deviceTransitions;
                    break;
                case AuditEventKind::FocusLost:
                    ++result.focusLosses;
                    break;
                case AuditEventKind::AssistanceApplied:
                    ++result.assistedFrames;
                    break;
                case AuditEventKind::AssistanceRejected:
                    ++result.rejectedAssistance;
                    break;
                default:
                    break;
            }
        }
        return result;
    }

private:
    std::array<AuditEvent, MaximumAuditEvents> events_{};
    std::size_t count_ = 0;
    std::size_t cursor_ = 0;
    std::uint64_t sequence_ = 0;
    double lastTimestamp_ = 0.0;
    bool hasTimestamp_ = false;
};
} // namespace latebrake::accessibility
