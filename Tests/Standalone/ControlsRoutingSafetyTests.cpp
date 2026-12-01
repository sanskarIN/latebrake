#include "Controls/ControlActionRouter.h"
#include "Controls/ControlAssistPolicy.h"
#include "Controls/ControlEventDeduplication.h"
#include "Controls/ControlFocusSafety.h"
#include "Controls/ControlInputRecovery.h"
#include "Controls/ControlSafetyPolicy.h"
#include <cstdlib>
#include <iostream>

using namespace latebrake::controls;
static void Check(bool ok,const char* why){if(!ok){std::cerr<<"ControlsRoutingSafety FAIL: "<<why<<'\n';std::exit(EXIT_FAILURE);}}

static InputSample Sample(DeviceId device,PhysicalControl control,InputEdge edge,double value,double clock,std::uint64_t seq)
{
    return {device,control,edge,value,clock,seq,true};
}

static void ContextRoutingAndDedup()
{
    const auto profile=DefaultGamepadProfile();
    const DeviceId pad{DeviceKind::Gamepad,77,1};
    ActionRouter router;
    router.SetMappingTable(StandardDeviceMappings());
    const auto steer=Sample(pad,GamepadAxis(0,1),InputEdge::Analog,0.6,1.0,1);
    auto driving=BuildContextPolicy(ControlContext::Driving,true,true);
    auto routed=router.Route(profile,steer,driving);
    Check(routed.Valid&&routed.Count==1&&routed.Outputs[0].Signal.Action==ControlAction::Steer,
          "driving context routes steering axis");
    Check(routed.Outputs[0].Signal.Value>0.59,"steering signal preserves signed value before calibration");

    const auto menu=BuildContextPolicy(ControlContext::PauseMenu,false,true);
    routed=router.Route(profile,steer,menu);
    Check(routed.Valid&&routed.Count==0&&routed.ContextRejected==1,
          "pause menu rejects driving-layer steering");

    EventDeduplicator dedup;
    Check(dedup.Admit(steer),"first physical event admitted");
    Check(!dedup.Admit(steer)&&dedup.Rejected()==1,"same device sequence rejected as duplicate");
    auto next=steer;next.Sequence=2;next.ClockSeconds=1.01;
    Check(dedup.Admit(next)&&dedup.Accepted()==2,"next sequence remains admissible");
}

static void ActionStateAndFocusRecovery()
{
    ActionStateTable states;
    Check(states.Configure({}),"action state configured");
    const DeviceId pad{DeviceKind::Gamepad,90,1};
    const auto driving=BuildContextPolicy(ControlContext::Driving,true,true);
    ActionSignal gas{ControlAction::Throttle,pad,InputEdge::Analog,0.8,1.0,ArbitrationReason::FreshActivity,false,true};
    Check(states.Apply(gas,driving)&&states.Value(ControlAction::Throttle)>0.79,
          "throttle action becomes held");
    states.Advance(1.5);
    const auto* gasState=states.Get(ControlAction::Throttle);
    Check(gasState&&gasState->Held&&gasState->HeldSeconds>0.49,"held duration advances monotonically");

    FocusSafetyGuard focus;
    focus.Reset();
    Check(focus.ObserveFocus(false,2.0)&&!focus.State().DrivingAllowed,
          "focus loss immediately denies driving");
    Check(focus.ObserveFocus(true,2.1)&&focus.State().ResumeRequiresNeutral,
          "focus restoration requires neutral witness");
    Check(focus.ObserveNeutral(0.0,0.0,0.0,2.2)&&focus.State().DrivingAllowed,
          "neutral witness re-enables driving");

    InputRecoveryGuard recovery;
    Check(recovery.Configure({}),"recovery guard configured");
    recovery.ObserveActivity(ControlAction::Throttle,3.0);
    const auto lost=recovery.Review(states,3.1,false,true);
    Check(lost.Valid&&lost.Reason==RecoveryReason::FocusLost&&lost.ClearDriving&&lost.RequireNeutral,
          "focus loss produces bounded driving clear and neutral requirement");
}

static void AssistAndSafetyInvariants()
{
    auto accessibility=PresetOptions(AccessibilityPreset::LowDexterity);
    DriverControlIntent intent;
    intent.Steering=0.45;intent.Throttle=0.8;intent.Brake=0.15;
    intent.SpeedCmS=4000.0;intent.YawRateRadS=3.0;intent.LateralSlip=0.8;
    intent.Grounded=true;intent.RaceGreen=true;intent.Valid=true;
    const auto assisted=ApplyAccessibilityAssist(intent,accessibility);
    Check(assisted.Valid&&assisted.AssistanceActive,"high-slip intent activates bounded accessibility assist");
    Check(assisted.Throttle<=intent.Throttle+ControlEpsilon&&assisted.Brake+ControlEpsilon>=intent.Brake,
          "assist never increases throttle or reduces human brake");

    ControlSafetyInput safety;
    safety.Steering=assisted.Steering;safety.Throttle=assisted.Throttle;safety.Brake=assisted.Brake;
    safety.Grounded=true;safety.Focused=true;safety.ContextAllowsDriving=true;safety.Valid=true;
    const auto safe=ApplyControlSafety(safety,{});
    const auto invariants=ReviewSafetyInvariants(safety,safe);
    Check(safe.Valid&&invariants.Valid,"safety output satisfies bounded-control invariants");

    safety.ContextAllowsDriving=false;
    const auto blocked=ApplyControlSafety(safety,{});
    Check(blocked.Valid&&blocked.ContextSuppressed&&blocked.Steering==0.0&&blocked.Throttle==0.0&&blocked.Brake==0.0,
          "non-driving context cannot leak steering or pedals");

    safety.ContextAllowsDriving=true;safety.NeutralWitnessRequired=true;safety.Steering=0.5;
    const auto neutral=ApplyControlSafety(safety,{});
    Check(neutral.Valid&&neutral.NeutralSuppressed&&neutral.Steering==0.0,
          "non-neutral resumed input is suppressed until neutral witness");
}

int main()
{
    ContextRoutingAndDedup();
    ActionStateAndFocusRecovery();
    AssistAndSafetyInvariants();
    std::cout<<"ControlsRoutingSafety OK\n";
}
