#include "Controls/ControlCalibrationWizard.h"
#include "Controls/ControlAccessibilityProfile.h"
#include "Controls/ControlGamepadProfile.h"
#include "Controls/ControlDeviceHealth.h"
#include "Controls/ControlNavigationRepeat.h"
#include "Controls/ControlTouchProfile.h"
#include "Controls/ControlWheelProfile.h"
#include <cstdlib>
#include <iostream>

using namespace latebrake::controls;
static void Check(bool ok,const char* m){if(!ok){std::cerr<<"ControlsCalibrationDevice FAIL: "<<m<<'\n';std::exit(EXIT_FAILURE);}}

static AxisCalibration CalibratedCentered()
{
    AxisCalibration c=DefaultCenteredStickCalibration();
    c.Validated=true;
    return c;
}
static void CurveAndPipeline()
{
    auto c=CalibratedCentered();
    auto curve=SteeringCurve(0.7,1.0);
    const auto audit=AuditCurve(curve);
    Check(audit.Valid&&audit.Monotonic&&audit.Bounded&&audit.Centered,"steering curve audited monotonic and bounded");
    Check(std::abs(EvaluateAxis(0.0,c,curve).Curved)<1e-9,"center stays neutral");
    Check(EvaluateAxis(1.0,c,curve).Curved>0.99,"full positive travel reaches full output");
    Check(EvaluateAxis(-1.0,c,curve).Curved<-0.99,"full negative travel reaches full output");
    Check(std::abs(EvaluateAxis(0.03,c,curve).Curved)<1e-9,"inner deadzone removes small stick noise");
}

static void CalibrationRecorderAndWizard()
{
    AxisCalibrationRecorder recorder;
    Check(recorder.Observe(0.01,0.1,true),"rest 1");
    Check(recorder.Observe(0.00,0.2,true),"rest 2");
    Check(recorder.Observe(-0.01,0.3,true),"rest 3");
    Check(recorder.Observe(-1.0,0.4,false),"negative travel");
    Check(recorder.Observe(1.0,0.5,false),"positive travel");
    const auto observation=recorder.Review();
    Check(observation.Valid&&observation.StableRest&&observation.SpansNegative&&observation.SpansPositive,"calibration observation covers rest and travel");
    const auto quality=ReviewCalibrationQuality(observation,true);
    Check(quality.Valid&&quality.Stable&&quality.FullTravelObserved,"quality review accepts complete centered sample");

    CalibrationWizard wizard;
    CalibrationWizardPolicy policy;
    policy.RestSeconds=0.25;
    policy.DirectionSeconds=0.5;
    policy.FullSweepSeconds=0.5;
    policy.MinimumRestSamples=4;
    policy.MinimumTravelSamples=8;
    Check(wizard.Configure(policy)&&wizard.Begin(true,false,0.0),"wizard begins");
    for(int i=0;i<5;++i)Check(wizard.Observe((i%2?1:-1)*0.005,0.05*(i+1)),"wizard rest samples");
    Check(wizard.Advance(0.30)&&wizard.Stage()==CalibrationWizardStage::NegativeTravel,"stable rest advances");
    Check(wizard.Observe(-0.5,0.35)&&wizard.Observe(-1.0,0.40),"negative samples");
    Check(wizard.Advance(0.45)&&wizard.Stage()==CalibrationWizardStage::PositiveTravel,"negative travel advances");
    Check(wizard.Observe(0.5,0.50)&&wizard.Observe(1.0,0.55),"positive samples");
    Check(wizard.Advance(0.60)&&wizard.Stage()==CalibrationWizardStage::FullSweep,"positive travel advances");
    for(int i=0;i<12;++i){double v=-1.0+2.0*i/11.0;Check(wizard.Observe(v,0.65+0.05*i),"sweep sample");}
    Check(wizard.Advance(1.25)&&wizard.Stage()==CalibrationWizardStage::Reviewing,"full sweep advances to review");
    Check(wizard.Advance(1.30)&&wizard.Completed()&&wizard.Candidate().Validated,"review produces validated calibration");
}

static void DeviceHotSwapAndHealth()
{
    DeviceSession session;
    Check(session.Configure({}),"device session config");
    DeviceId pad{DeviceKind::Gamepad,10,1},keyboard{DeviceKind::KeyboardMouse,20,1};
    Check(session.Connect(pad,0.0,true)&&session.Connect(keyboard,0.1,false),"connect two devices");
    InputSample p{pad,GamepadButton(0),InputEdge::Pressed,1.0,0.2,1,true};
    InputSample k{keyboard,Key(13),InputEdge::Pressed,1.0,0.3,1,true};
    Check(session.Observe(p,false)&&session.Active()==pad,"pad activity becomes active");
    Check(session.Observe(k,false)&&session.Active()==keyboard,"fresh keyboard activity hot-swaps active device");
    Check(session.SetPrimary(pad)&&session.Primary()==pad,"primary device can remain distinct from active");
    Check(session.Disconnect(keyboard,0.4)&&session.Active()==pad,"disconnect falls back to connected pad");
    const auto* activity=session.Find(pad);
    Check(activity&&ReviewDeviceHealth(*activity,nullptr,0.4).Valid,"device health report valid");
}

static void NavigationAndTouchOwnership()
{
    NavigationRepeater repeater;
    Check(repeater.Configure({}),"nav repeat config");
    Check(repeater.Observe(1.0,0.0).Pressed,"first nav axis threshold produces press");
    Check(!repeater.Observe(1.0,0.2).Repeated,"initial delay suppresses early repeat");
    Check(repeater.Observe(1.0,0.5).Repeated,"held nav repeats after delay");
    Check(repeater.Observe(0.0,0.6).Released,"return to neutral releases nav ownership");

    AccessibilityOptions options=PresetOptions(AccessibilityPreset::OneHanded);
    auto layout=DefaultTouchLayout(options);
    Check(layout.Valid(),"one-handed touch layout valid");
    TouchOwnershipTracker touch;
    Check(touch.Press(layout,1,{0.15,0.70},1.0),"finger owns steering region");
    Check(!touch.Press(layout,2,{0.15,0.70},1.1),"exclusive region rejects second finger");
    Check(touch.ActiveCount()==1,"one active touch owner");
    Check(touch.Release(1,1.2)&&touch.ActiveCount()==0,"release clears ownership");
}

static void GamepadAndWheelPipelines()
{
    auto pad=DefaultGamepadAxes();
    pad.Steering.Validated=pad.Throttle.Validated=pad.Brake.Validated=true;
    GamepadDriveInput input{0.5,0.8,0.4,1.0,true};
    auto out=EvaluateGamepadDrive(input,pad);
    Check(out.Valid&&out.Steering>0.0&&out.Throttle<0.8&&out.Brake>0.0,"gamepad brake dominance reduces simultaneous throttle");

    auto wheel=DefaultWheelProfile();
    wheel.Steering.Validated=wheel.Throttle.Validated=wheel.Brake.Validated=wheel.Clutch.Validated=true;
    auto w=EvaluateWheelDrive({0.5,0.8,0.2,0.1,true},wheel);
    Check(w.Valid&&w.SteeringAngleDegrees>0.0&&w.Throttle>0.0,"wheel profile evaluates calibrated pedals and steering angle");
}

int main(){CurveAndPipeline();CalibrationRecorderAndWizard();DeviceHotSwapAndHealth();NavigationAndTouchOwnership();GamepadAndWheelPipelines();std::cout<<"ControlsCalibrationDevice OK\n";}
