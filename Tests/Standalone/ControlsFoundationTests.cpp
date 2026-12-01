#include "Controls/ControlRebindingSession.h"
#include "Controls/ControlAxisCalibration.h"
#include "Controls/ControlInputArbitration.h"
#include <cstdlib>
#include <iostream>
using namespace latebrake::controls;
static void Check(bool ok,const char* m){if(!ok){std::cerr<<m<<'\n';std::exit(1);}}
int main(){
    auto keyboard=DefaultKeyboardProfile();
    auto gamepad=DefaultGamepadProfile();
    Check(keyboard.Audit().Valid,"keyboard audit");
    Check(gamepad.Audit().Valid,"gamepad audit");
    AxisCalibrationRecorder recorder;
    Check(recorder.Observe(0.01,0.1,true),"cal1");
    Check(recorder.Observe(0.00,0.2,true),"cal2");
    Check(recorder.Observe(-0.01,0.3,true),"cal3");
    Check(recorder.Observe(-1.0,0.4,false),"cal4");
    Check(recorder.Observe(1.0,0.5,false),"cal5");
    auto obs=recorder.Review();
    Check(obs.Valid,"obs");
    auto cal=BuildCalibration(obs,true);
    Check(cal.Valid(),"cal valid");
    auto curve=SteeringCurve(0.6);
    Check(EvaluateAxis(1.0,cal,curve).Curved>0.9,"axis");
    DeviceSession ds; Check(ds.Configure({}),"device configure");
    DeviceId pad{DeviceKind::Gamepad,1,1};
    Check(ds.Connect(pad,0.0,true),"connect");
    InputSample s{pad,GamepadButton(0),InputEdge::Pressed,1.0,0.1,1,true};
    Check(ds.Observe(s,false),"observe");
    InputArbitrator arb; Check(arb.Configure({}),"arb");
    auto frame=arb.Resolve(gamepad,ds,&s,1,0.1,false,true);
    Check(frame.Valid,"frame");
    std::cout<<"ControlsFoundation OK\n";
}
