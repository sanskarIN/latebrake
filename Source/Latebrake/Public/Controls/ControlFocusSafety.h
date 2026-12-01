#pragma once

#include "Controls/ControlTypes.h"
#include <array>
#include <cstdint>

namespace latebrake::controls
{
struct FocusSafetyState final
{
    bool Focused=true;
    bool MenuOpen=false;
    bool DrivingAllowed=true;
    bool InputsCleared=false;
    bool ResumeRequiresNeutral=true;
    std::uint64_t Epoch=1;
    double ChangedAtSeconds=0.0;
    bool Valid=true;
};

class FocusSafetyGuard final
{
public:
    void Reset() noexcept{State_={};LastClock_=0.0;NeutralWitnessed_=true;}
    [[nodiscard]] bool ObserveFocus(bool focused,double clockSeconds) noexcept
    {
        if (!Finite(clockSeconds) || clockSeconds < LastClock_) return false;
        LastClock_ = clockSeconds;
        if (focused == State_.Focused) return true;
        State_.Focused = focused;
        State_.ChangedAtSeconds = clockSeconds;
        ++State_.Epoch;
        if(!focused){State_.DrivingAllowed=false;State_.InputsCleared=true;State_.ResumeRequiresNeutral=true;NeutralWitnessed_=false;}
        else{State_.DrivingAllowed=!State_.ResumeRequiresNeutral;State_.InputsCleared=true;}
        return true;
    }
    [[nodiscard]] bool ObserveMenu(bool open,double clockSeconds) noexcept
    {
        if (!Finite(clockSeconds) || clockSeconds < LastClock_) return false;
        LastClock_ = clockSeconds;
        if (open == State_.MenuOpen) return true;
        State_.MenuOpen = open;
        State_.ChangedAtSeconds = clockSeconds;
        ++State_.Epoch;
        if(open){State_.DrivingAllowed=false;State_.InputsCleared=true;State_.ResumeRequiresNeutral=true;NeutralWitnessed_=false;}
        else State_.DrivingAllowed=State_.Focused&&!State_.ResumeRequiresNeutral;
        return true;
    }
    [[nodiscard]] bool ObserveNeutral(double steer,double throttle,double brake,double clockSeconds) noexcept
    {
        if (!Finite(steer) || !Finite(throttle) || !Finite(brake) ||
            !Finite(clockSeconds) || clockSeconds < LastClock_)
            return false;
        LastClock_ = clockSeconds;
        if(std::abs(steer)<=0.05&&std::abs(throttle)<=0.05&&std::abs(brake)<=0.05)
        {
            NeutralWitnessed_=true;
            if(State_.Focused&&!State_.MenuOpen){State_.ResumeRequiresNeutral=false;State_.DrivingAllowed=true;State_.InputsCleared=false;}
        }
        return true;
    }
    [[nodiscard]] const FocusSafetyState& State() const noexcept{return State_;}
    [[nodiscard]] bool NeutralWitnessed() const noexcept{return NeutralWitnessed_;}
private:
    FocusSafetyState State_{};double LastClock_=0.0;bool NeutralWitnessed_=true;
};

} // namespace latebrake::controls
