#include "Controls/ControlSystem.h"
#include <cstdlib>
#include <iostream>

using namespace latebrake::controls;
static void Check(bool ok,const char* why){if(!ok){std::cerr<<"ControlsSystemIntegration FAIL: "<<why<<'\n';std::exit(EXIT_FAILURE);}}

static InputSample Axis(DeviceId d,std::uint16_t code,double value,double clock,std::uint64_t seq)
{
    return {d,GamepadAxis(code,1),InputEdge::Analog,value,clock,seq,true};
}

static void EndToEndSystem()
{
    ControlSystem system;
    auto profile=BuildDefaultPersistedProfile();
    Check(system.Configure(profile,{}),"system configures with default persisted profile");
    const DeviceId pad{DeviceKind::Gamepad,700,1};
    Check(system.ConnectDevice(pad,0.0,true),"primary gamepad connects");
    Check(system.SetContext(ControlContext::Driving,true,0.05),"driving context starts");

    Check(system.Process(Axis(pad,0,0.45,0.10,1),0.11).Applied==1,"steering sample routes");
    Check(system.Process(Axis(pad,5,0.80,0.12,2),0.13).Applied==1,"throttle sample routes");
    Check(system.Process(Axis(pad,4,0.30,0.14,3),0.15).Applied==1,"brake sample routes");

    // First frame after context change is required to prove a neutral-safe resume.
    auto frame=system.BuildDrivingFrame(0.16,true,3000.0,0.2,0.1);
    Check(frame.Valid&&frame.SafetyLimited&&!frame.DrivingAllowed,"non-neutral first frame is suppressed by resume safety");
    Check(!frame.IssuesEngineCommand&&!frame.AwardsRaceProgress,"portable system never commands engine or race progress");

    Check(system.Process(Axis(pad,0,0.0,0.17,4),0.18).Applied==1,"neutral steer routes");
    Check(system.Process(Axis(pad,5,0.0,0.19,5),0.20).Applied==1,"neutral throttle routes");
    Check(system.Process(Axis(pad,4,0.0,0.21,6),0.22).Applied==1,"neutral brake routes");
    frame=system.BuildDrivingFrame(0.23,true,3000.0,0.0,0.0);
    Check(frame.Valid,"neutral witness frame valid");

    Check(system.Process(Axis(pad,0,0.35,0.24,7),0.25).Applied==1,"post-neutral steer routes");
    Check(system.Process(Axis(pad,5,0.70,0.26,8),0.27).Applied==1,"post-neutral throttle routes");
    frame=system.BuildDrivingFrame(0.28,true,3500.0,0.1,0.05);
    Check(frame.Valid&&frame.DrivingAllowed&&frame.Steering>0.0&&frame.Throttle>0.0,
          "driving resumes after neutral witness");

    Check(system.SetFocus(false,0.30),"focus loss accepted");
    frame=system.BuildDrivingFrame(0.31,true,3000.0,0.0,0.0);
    Check(frame.Valid&&!frame.DrivingAllowed&&frame.Throttle==0.0&&frame.Steering==0.0,
          "focus loss clears and suppresses driving");
    Check(system.SetFocus(true,0.32),"focus restoration accepted");
    frame=system.BuildDrivingFrame(0.33,true,3000.0,0.0,0.0);
    Check(frame.Valid&&!frame.DrivingAllowed,"refocus still requires neutral witness");
    frame=system.BuildDrivingFrame(0.34,true,3000.0,0.0,0.0);
    Check(frame.Valid&&frame.DrivingAllowed,"neutral post-focus frame restores prior driving context");

    const auto snapshot=system.Snapshot(0.35);
    Check(snapshot.Valid&&snapshot.Focused&&snapshot.ActiveDevice==pad,"snapshot retains focused active device state");
    const auto telemetry=system.Telemetry();
    Check(telemetry.Valid&&TelemetrySafeToPersist(telemetry),"end-to-end telemetry review is valid and safe");

    ReadinessEvidence e;
    e.PortableCompilePassed=true;e.PortableTestsPassed=true;e.PersistenceRoundTripPassed=true;e.InputDeviceObserved=true;
    const auto readiness=system.Readiness(e);
    Check(readiness.Valid&&readiness.PortableReady&&!readiness.RuntimeQualified,
          "system may be portable-ready without claiming native runtime qualification");
    const auto audit=system.Audit(e);
    Check(audit.Valid&&audit.ReadOnlyEvidence&&!audit.RuntimeQualified,"system audit remains read-only");

    auto alternate=system.Profile();
    alternate.Identity.Name="Integration Alternate";
    ++alternate.Identity.Revision;
    ++alternate.ContentRevision;
    Check(system.ReplaceProfile(alternate,0.40),"valid profile replacement captures backup and clears driving");
    Check(system.Profile().Identity.Name=="Integration Alternate","profile replacement commits exact candidate");
}

int main(){EndToEndSystem();std::cout<<"ControlsSystemIntegration OK\n";}
