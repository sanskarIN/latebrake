#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::controls
{
inline constexpr std::size_t LatencySampleCapacity=256;

struct LatencySample final
{
    DeviceId Device{};
    ControlAction Action=ControlAction::None;
    std::uint64_t Sequence=0;
    double InputClockSeconds=0.0;
    double DispatchClockSeconds=0.0;
    double PresentedClockSeconds=0.0;
    bool HasPresentation=false;
    bool Valid=false;
};

struct LatencyReport final
{
    std::size_t Samples=0;
    double MeanDispatchMs=0.0;
    double P50DispatchMs=0.0;
    double P95DispatchMs=0.0;
    double MaximumDispatchMs=0.0;
    double MeanPresentationMs=0.0;
    double P95PresentationMs=0.0;
    std::size_t PresentedSamples=0;
    std::size_t SlowDispatchSamples=0;
    bool SourceClockMonotonic=false;
    bool Valid=false;
};

class LatencyAnalyzer final
{
public:
    void Reset() noexcept{Samples_={};Count_=0;Next_=0;LastInputClock_=-1.0;Rejected_=0;}
    [[nodiscard]] bool Observe(LatencySample s) noexcept
    {
        if(!s.Device.Valid()||s.Action==ControlAction::None||s.Action>=ControlAction::Count||s.Sequence==0||
           !Finite(s.InputClockSeconds)||!Finite(s.DispatchClockSeconds)||s.InputClockSeconds<0.0||
           s.DispatchClockSeconds<s.InputClockSeconds||
           (s.HasPresentation&&(!Finite(s.PresentedClockSeconds)||s.PresentedClockSeconds<s.DispatchClockSeconds))||
           (LastInputClock_>=0.0&&s.InputClockSeconds<LastInputClock_))
        {++Rejected_;return false;}
        LastInputClock_=s.InputClockSeconds;s.Valid=true;Samples_[Next_]=s;
        Next_=(Next_+1)%LatencySampleCapacity;Count_=std::min(Count_+1,LatencySampleCapacity);return true;
    }
    [[nodiscard]] std::uint64_t Rejected() const noexcept{return Rejected_;}
    [[nodiscard]] LatencyReport Review(double slowThresholdMs=50.0) const noexcept
    {
        LatencyReport r;if(Count_==0||!Finite(slowThresholdMs)||slowThresholdMs<=0.0)return r;
        std::array<double,LatencySampleCapacity> dispatch{},present{};
        std::size_t pcount=0;double dsum=0.0,psum=0.0;bool monotonic=true;double prior=-1.0;
        const std::size_t oldest=(Next_+LatencySampleCapacity-Count_)%LatencySampleCapacity;
        for(std::size_t i=0;i<Count_;++i)
        {
            const auto& s=Samples_[(oldest+i)%LatencySampleCapacity];if(!s.Valid)return {};
            if (prior >= 0.0 && s.InputClockSeconds < prior)
                monotonic = false;
            prior = s.InputClockSeconds;
            const double d = (s.DispatchClockSeconds - s.InputClockSeconds) * 1000.0;
            if (!Finite(d) || d < 0.0) return {};
            dispatch[i] = d;
            dsum += d;
            r.MaximumDispatchMs = std::max(r.MaximumDispatchMs, d);
            if (d > slowThresholdMs) ++r.SlowDispatchSamples;
            if (s.HasPresentation)
            {
                const double p = (s.PresentedClockSeconds - s.InputClockSeconds) * 1000.0;
                if (!Finite(p) || p < 0.0) return {};
                present[pcount++] = p;
                psum += p;
            }
        }
        std::sort(dispatch.begin(),dispatch.begin()+static_cast<std::ptrdiff_t>(Count_));
        std::sort(present.begin(),present.begin()+static_cast<std::ptrdiff_t>(pcount));
        auto percentile = [](const auto& values, std::size_t count, double q)
        {
            if (count == 0) return 0.0;
            const double pos = q * static_cast<double>(count - 1);
            const auto lo = static_cast<std::size_t>(std::floor(pos));
            const auto hi = std::min(count - 1, lo + 1);
            return std::lerp(values[lo], values[hi], pos - static_cast<double>(lo));
        };
        r.Samples=Count_;r.MeanDispatchMs=dsum/static_cast<double>(Count_);r.P50DispatchMs=percentile(dispatch,Count_,0.50);
        r.P95DispatchMs=percentile(dispatch,Count_,0.95);r.PresentedSamples=pcount;r.MeanPresentationMs=pcount?psum/static_cast<double>(pcount):0.0;
        r.P95PresentationMs=percentile(present,pcount,0.95);r.SourceClockMonotonic=monotonic;r.Valid=true;return r;
    }
private:
    std::array<LatencySample,LatencySampleCapacity> Samples_{};std::size_t Count_=0,Next_=0;double LastInputClock_=-1.0;std::uint64_t Rejected_=0;
};

} // namespace latebrake::controls
