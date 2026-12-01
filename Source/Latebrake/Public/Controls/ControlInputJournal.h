#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
inline constexpr std::size_t InputJournalCapacity=1024;

struct JournalEntry final
{
    InputSample Sample{};
    ControlAction Action=ControlAction::None;
    double OutputValue=0.0;
    ArbitrationReason Reason=ArbitrationReason::None;
    bool Accepted=false;
    bool Consumed=false;
    bool Valid=false;
};

struct JournalSummary final
{
    std::uint64_t TotalObserved=0;
    std::uint64_t Accepted=0;
    std::uint64_t Rejected=0;
    std::uint64_t Consumed=0;
    std::uint64_t DeviceSwitches=0;
    double FirstClockSeconds=0.0;
    double LastClockSeconds=0.0;
    double DurationSeconds=0.0;
    DeviceId MostRecentDevice{};
    bool Wrapped=false;
    bool Valid=false;
};

class InputJournal final
{
public:
    void Reset() noexcept
    {
        Entries_={};Count_=0;Next_=0;Total_=0;Accepted_=0;Rejected_=0;Consumed_=0;
        Switches_=0;LastDevice_={};FirstClock_=-1.0;LastClock_=-1.0;
    }

    [[nodiscard]] bool Append(JournalEntry entry) noexcept
    {
        if(!entry.Sample.Valid()||!Finite(entry.OutputValue)||
           entry.Action>=ControlAction::Count)return false;
        if(LastClock_>=0.0&&entry.Sample.ClockSeconds<LastClock_)return false;
        if(FirstClock_<0.0)FirstClock_=entry.Sample.ClockSeconds;
        LastClock_=entry.Sample.ClockSeconds;
        if(LastDevice_.Valid()&&LastDevice_!=entry.Sample.Device)++Switches_;
        LastDevice_=entry.Sample.Device;
        entry.Valid=true;
        Entries_[Next_]=entry;Next_=(Next_+1)%InputJournalCapacity;
        Count_=std::min(Count_+1,InputJournalCapacity);++Total_;
        if(entry.Accepted)++Accepted_;else ++Rejected_;
        if(entry.Consumed)++Consumed_;
        return true;
    }

    [[nodiscard]] std::size_t Size() const noexcept{return Count_;}
    [[nodiscard]] std::uint64_t Total() const noexcept{return Total_;}
    [[nodiscard]] const JournalEntry* OldestFirst(std::size_t index) const noexcept
    {
        if(index>=Count_)return nullptr;
        const std::size_t oldest=(Next_+InputJournalCapacity-Count_)%InputJournalCapacity;
        return &Entries_[(oldest+index)%InputJournalCapacity];
    }
    [[nodiscard]] JournalSummary Summary() const noexcept
    {
        JournalSummary s;
        s.TotalObserved=Total_;s.Accepted=Accepted_;s.Rejected=Rejected_;s.Consumed=Consumed_;
        s.DeviceSwitches=Switches_;s.MostRecentDevice=LastDevice_;s.Wrapped=Total_>InputJournalCapacity;
        if(Total_==0)return s;
        s.FirstClockSeconds=FirstClock_;s.LastClockSeconds=LastClock_;s.DurationSeconds=LastClock_-FirstClock_;
        s.Valid=Finite(s.DurationSeconds)&&s.DurationSeconds>=0.0&&Accepted_+Rejected_==Total_;
        return s;
    }

private:
    std::array<JournalEntry,InputJournalCapacity> Entries_{};
    std::size_t Count_=0,Next_=0;
    std::uint64_t Total_=0,Accepted_=0,Rejected_=0,Consumed_=0,Switches_=0;
    DeviceId LastDevice_{};
    double FirstClock_=-1.0,LastClock_=-1.0;
};

} // namespace latebrake::controls
