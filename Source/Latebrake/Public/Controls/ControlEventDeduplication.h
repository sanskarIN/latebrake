#pragma once

#include "Controls/ControlTypes.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
inline constexpr std::size_t EventDedupSlots = 128;

struct EventIdentity final
{
    DeviceId Device{};
    std::uint64_t Sequence = 0;
    PhysicalControl Control{};
    InputEdge Edge = InputEdge::None;
    double ClockSeconds = 0.0;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Device.Valid() && Sequence > 0 && Control.Valid() && Edge != InputEdge::None &&
               Finite(ClockSeconds) && ClockSeconds >= 0.0;
    }
};

class EventDeduplicator final
{
public:
    void Reset() noexcept { Entries_ = {}; Next_ = 0; Count_ = 0; Accepted_ = 0; Rejected_ = 0; }

    [[nodiscard]] bool Admit(const EventIdentity& event) noexcept
    {
        if (!event.Valid()) { ++Rejected_; return false; }
        for (std::size_t i = 0; i < Count_; ++i)
        {
            const auto& existing = Entries_[i];
            if (existing.Device == event.Device && existing.Sequence == event.Sequence)
            {
                ++Rejected_;
                return false;
            }
        }
        Entries_[Next_] = event;
        Next_ = (Next_ + 1) % EventDedupSlots;
        Count_ = std::min(Count_ + 1, EventDedupSlots);
        ++Accepted_;
        return true;
    }

    [[nodiscard]] bool Admit(const InputSample& sample) noexcept
    {
        return Admit({sample.Device, sample.Sequence, sample.Control, sample.Edge,
                      sample.ClockSeconds});
    }

    [[nodiscard]] std::uint64_t Accepted() const noexcept { return Accepted_; }
    [[nodiscard]] std::uint64_t Rejected() const noexcept { return Rejected_; }

private:
    std::array<EventIdentity, EventDedupSlots> Entries_{};
    std::size_t Next_ = 0;
    std::size_t Count_ = 0;
    std::uint64_t Accepted_ = 0;
    std::uint64_t Rejected_ = 0;
};

} // namespace latebrake::controls
