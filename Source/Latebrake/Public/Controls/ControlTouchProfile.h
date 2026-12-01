#pragma once

#include "Controls/ControlSafeAreaReadability.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
inline constexpr std::size_t MaximumTouchRegions = 16;

struct TouchPoint final
{
    double X = 0.0;
    double Y = 0.0;
    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(X) && Finite(Y) && X >= 0.0 && X <= 1.0 && Y >= 0.0 && Y <= 1.0;
    }
};

struct TouchRegionDefinition final
{
    std::uint16_t RegionId = 0;
    ControlAction Action = ControlAction::None;
    NormalizedRect Bounds{};
    double ActivationInset = 0.0;
    bool AllowsSlideIn = false;
    bool AllowsSlideOut = true;
    bool ExclusiveFinger = true;
    bool Enabled = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return RegionId > 0 && Action != ControlAction::None && Action < ControlAction::Count &&
               Bounds.Valid() && Finite(ActivationInset) && ActivationInset >= 0.0 &&
               ActivationInset <= 0.2;
    }

    [[nodiscard]] bool Contains(TouchPoint point) const noexcept
    {
        if (!Valid() || !point.Valid()) return false;
        const double left = Bounds.Left + ActivationInset;
        const double right = Bounds.Right - ActivationInset;
        const double top = Bounds.Top + ActivationInset;
        const double bottom = Bounds.Bottom - ActivationInset;
        return left < right && top < bottom && point.X >= left && point.X <= right &&
               point.Y >= top && point.Y <= bottom;
    }
};

struct TouchLayoutProfile final
{
    std::array<TouchRegionDefinition, MaximumTouchRegions> Regions{};
    std::size_t Count = 0;
    double Opacity = 0.75;
    double Scale = 1.0;
    bool MirrorHorizontal = false;
    bool ShowLabels = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        if (Count == 0 || Count > MaximumTouchRegions || !Finite(Opacity) || Opacity < 0.1 || Opacity > 1.0 ||
            !Finite(Scale) || Scale < 0.75 || Scale > 2.0) return false;
        for (std::size_t i=0;i<Count;++i)
        {
            if (!Regions[i].Valid()) return false;
            for (std::size_t j=i+1;j<Count;++j)
                if (Regions[i].RegionId == Regions[j].RegionId) return false;
        }
        return true;
    }
};

struct TouchContact final
{
    std::int32_t Finger = -1;
    TouchPoint Start{};
    TouchPoint Current{};
    double ClockSeconds = 0.0;
    bool Down = false;
    bool Valid = false;
};

struct TouchOwnership final
{
    std::int32_t Finger = -1;
    std::uint16_t RegionId = 0;
    ControlAction Action = ControlAction::None;
    TouchPoint Start{};
    TouchPoint Current{};
    double PressedAtSeconds = 0.0;
    bool Active = false;
};

class TouchOwnershipTracker final
{
public:
    void Reset() noexcept { Owners_={}; LastClock_=0.0; }

    [[nodiscard]] bool Press(const TouchLayoutProfile& layout, std::int32_t finger,
                             TouchPoint point, double clockSeconds) noexcept
    {
        if (!layout.Valid() || finger < 0 || !point.Valid() || !Finite(clockSeconds) || clockSeconds < LastClock_)
            return false;
        LastClock_=clockSeconds;
        if (FindFinger(finger)) return false;
        const TouchRegionDefinition* chosen=nullptr;
        for(std::size_t i=0;i<layout.Count;++i)
        {
            const auto& region=layout.Regions[i];
            if(!region.Enabled || !region.Contains(point))continue;
            if(region.ExclusiveFinger && FindRegion(region.RegionId))continue;
            chosen=&region;break;
        }
        if(!chosen)return false;
        for(auto& owner:Owners_)
        {
            if(!owner.Active)
            {
                owner.Finger=finger;owner.RegionId=chosen->RegionId;owner.Action=chosen->Action;
                owner.Start=point;owner.Current=point;owner.PressedAtSeconds=clockSeconds;owner.Active=true;
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool Move(const TouchLayoutProfile& layout, std::int32_t finger,
                            TouchPoint point, double clockSeconds) noexcept
    {
        if(!layout.Valid()||!point.Valid()||!Finite(clockSeconds)||clockSeconds<LastClock_)return false;
        LastClock_=clockSeconds;
        auto* owner=FindFinger(finger);if(!owner)return false;
        owner->Current=point;
        const auto* region=FindDefinition(layout,owner->RegionId);if(!region){*owner={};return false;}
        if(!region->Contains(point)&&region->AllowsSlideOut){*owner={};return false;}
        return true;
    }

    [[nodiscard]] bool Release(std::int32_t finger,double clockSeconds) noexcept
    {
        if(!Finite(clockSeconds)||clockSeconds<LastClock_)return false;
        LastClock_=clockSeconds;
        auto* owner=FindFinger(finger);if(!owner)return false;
        *owner={};return true;
    }

    [[nodiscard]] const TouchOwnership* FindAction(ControlAction action) const noexcept
    {
        for(const auto& owner:Owners_)if(owner.Active&&owner.Action==action)return &owner;
        return nullptr;
    }

    [[nodiscard]] std::size_t ActiveCount() const noexcept
    {
        return static_cast<std::size_t>(std::count_if(Owners_.begin(),Owners_.end(),
            [](const TouchOwnership& o){return o.Active;}));
    }

private:
    TouchOwnership* FindFinger(std::int32_t finger) noexcept
    { for(auto& o:Owners_)if(o.Active&&o.Finger==finger)return &o; return nullptr; }
    const TouchOwnership* FindFinger(std::int32_t finger) const noexcept
    { for(const auto& o:Owners_)if(o.Active&&o.Finger==finger)return &o; return nullptr; }
    TouchOwnership* FindRegion(std::uint16_t id) noexcept
    { for(auto& o:Owners_)if(o.Active&&o.RegionId==id)return &o; return nullptr; }
    static const TouchRegionDefinition* FindDefinition(const TouchLayoutProfile& l,std::uint16_t id) noexcept
    { for(std::size_t i=0;i<l.Count;++i)if(l.Regions[i].RegionId==id)return &l.Regions[i];return nullptr; }

    std::array<TouchOwnership,MaximumTouchRegions> Owners_{};
    double LastClock_=0.0;
};

inline TouchLayoutProfile DefaultTouchLayout(const AccessibilityOptions& accessibility) noexcept
{
    TouchLayoutProfile p;
    p.Scale=std::clamp(accessibility.TouchTargetScale,1.0,2.0);
    const double extra=0.025*(p.Scale-1.0);
    auto add=[&](std::uint16_t id,ControlAction action,NormalizedRect rect) {
        if(p.Count<MaximumTouchRegions)p.Regions[p.Count++]={id,action,rect,0.0,false,true,true,true};
    };
    add(1,ControlAction::Steer,{0.02,0.62,0.34+extra,0.98});
    add(2,ControlAction::Throttle,{0.72-extra,0.63,0.98,0.98});
    add(3,ControlAction::Brake,{0.50-extra,0.70,0.70+extra,0.98});
    add(4,ControlAction::Pause,{0.88,0.03,0.98,0.15+extra});
    add(5,ControlAction::Recover,{0.70,0.03,0.86,0.15+extra});
    if(accessibility.OneHandedLayout)
    {
        p.Regions[0].Bounds={0.02,0.55,0.38+extra,0.98};
        p.Regions[1].Bounds={0.60-extra,0.58,0.98,0.78};
        p.Regions[2].Bounds={0.60-extra,0.79,0.98,0.98};
    }
    return p;
}

} // namespace latebrake::controls
