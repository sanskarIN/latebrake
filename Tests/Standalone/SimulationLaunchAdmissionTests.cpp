#include "Vehicles/SimulationLaunchAdmission.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace latebrake;

namespace
{
void Check(bool ok, const char* message)
{
    if (ok) return;
    std::cerr << message << '\n';
    std::exit(EXIT_FAILURE);
}

SimulationLaunchSample Scene()
{
    SimulationLaunchSample s;
    s.Contact.PhysicsReady = true;
    s.Contact.DeltaSeconds = .03;
    s.Contact.Probes.fill({true, 65., 1.});
    s.Contact.Probes[1] = {};
    s.PlacementEpoch = 7;
    s.LiveRaceAuthorized = true;
    s.WantsUnblockedDrive = true;
    return s;
}

void DwellWithoutInventedTravel()
{
    SimulationLaunchAdmission admission;
    auto s = Scene();
    for (int i=0;i<4;++i)
    {
        const auto q=admission.Advance(s);
        Check(q.Phase==SimulationLaunchPhase::Settling && !q.AllowsPropulsion &&
            std::abs(q.CoherentSeconds-i*.03)<1.e-9, "seed and completing interval cannot issue drive");
    }
    s.WantsUnblockedDrive=false;
    const auto idle=admission.Advance(s);
    Check(idle.Phase==SimulationLaunchPhase::ReadyParked && !idle.AllowsPropulsion && idle.LaunchPermit==0,
        "settled no-demand readiness never fabricates a submission");
    s.WantsUnblockedDrive=true;
    const auto first=admission.Advance(s);
    const auto second=admission.Advance(s);
    Check(first.LaunchPermit>0 && second.LaunchPermit>first.LaunchPermit &&
        !admission.RecordMotorSubmission(first.LaunchPermit,1000.), "prior frame permit cannot launch");
    Check(!admission.RecordMotorSubmission(second.LaunchPermit,0.) &&
          !admission.RecordMotorSubmission(second.LaunchPermit,1000.),
          "zero dispatch consumes no launch and cannot be rewritten");
    const auto third=admission.Advance(s);
    Check(!admission.RecordMotorSubmission(third.LaunchPermit,std::numeric_limits<double>::infinity()),
          "untrusted nonfinite dispatch does not launch");
    const auto fourth=admission.Advance(s);
    Check(admission.RecordMotorSubmission(fourth.LaunchPermit,-1000.) &&
          !admission.RecordMotorSubmission(fourth.LaunchPermit,-1000.),
          "current negative actual motor force latches exactly one receipt");
    admission.Suspend();
    s.Contact.Probes.fill({});
    Check(admission.Advance(s).Phase==SimulationLaunchPhase::Launched,
          "ordinary stops and missing support after a true launch remain with the actual drivetrain");
    s=Scene();
    ++s.PlacementEpoch;
    Check(!admission.Advance(s).AllowsPropulsion,
          "true new placement cannot inherit launch evidence");
}

void LostEligibilityCannotRearmContinuity()
{
    SimulationLaunchAdmission admission;
    auto s=Scene();
    admission.Advance(s);
    admission.Advance(s);
    s.Contact.Probes[0]={};
    s.Contact.Probes[1]={true,65.,1.};
    const auto switched=admission.Advance(s);
    Check(switched.Phase==SimulationLaunchPhase::Settling && switched.CoherentSeconds==0.,
          "current support is sufficient but lacks same certified front probe");
    s.Contact.Probes[2]={};
    const auto missingRear=admission.Advance(s);
    Check(missingRear.Phase==SimulationLaunchPhase::AwaitingSupport &&
          !missingRear.AllowsPropulsion, "one rear cannot admit placement-specific launch");
    s=Scene();
    s.LiveRaceAuthorized=false;
    Check(admission.Advance(s).Phase==SimulationLaunchPhase::Unavailable,
          "unavailable race remains ineligible even with all admitted contacts");
    s.LiveRaceAuthorized=true;
    s.YawRadiansPerSecond=.95;
    Check(admission.Advance(s).Phase==SimulationLaunchPhase::AwaitingSupport,
          "post-placement yaw before stability earns no launch");
    s.YawRadiansPerSecond=0.;
    s.ForwardCmPerSecond=250.;
    for (int i=0;i<4;++i) admission.Advance(s);
    const auto rolling=admission.Advance(s);
    Check(rolling.Phase==SimulationLaunchPhase::ReadyRolling && rolling.AllowsPropulsion,
          "coherent admissible rolling placement has a distinct measured classification");
    admission.Reset();
    Check(!admission.RecordMotorSubmission(rolling.LaunchPermit,1100.) &&
          !admission.Advance(s).AllowsPropulsion,
          "explicit race reset invalidates a prior permit even if placement id is reused");
}
}

int main()
{
    DwellWithoutInventedTravel();
    LostEligibilityCannotRearmContinuity();
}
