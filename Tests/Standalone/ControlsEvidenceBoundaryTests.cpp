#include "Controls/ControlDeviceFailover.h"
#include "Controls/ControlEvidenceReplay.h"
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace latebrake::controls;
static void Check(bool ok,const char* why){if(!ok){std::cerr<<"ControlsEvidenceBoundary FAIL: "<<why<<'\n';std::exit(EXIT_FAILURE);}}

static void InvalidEvidenceInputsFailClosed()
{
    ControlEvidenceArchive empty;
    Check(!empty.Verify()&&!EvidenceSafeToPersist(empty),"empty archive never verifies or persists");
    ControlEvidenceCursor cursor;
    Check(!cursor.Attach(empty)&&!cursor.Attached(),"cursor refuses unverified archive");
    Check(!cursor.SeekClock(0.0)&&!cursor.SeekSequence({},1),"detached cursor cannot seek");
    Check(!cursor.Replay().Valid,"detached cursor cannot synthesize replay frame");

    EvidenceReplayPolicy invalid;
    invalid.Context=ControlContext::Unfocused;
    ControlEvidenceStateReplayer replay;
    Check(!replay.Configure(invalid),"unfocused replay policy is rejected at configuration");
}

static void ArchiveBoundsAndHashContracts()
{
    const DeviceId pad{DeviceKind::Gamepad,940,1};
    ControlEvidenceRecord bad;
    bad.Sequence=1;bad.Device=pad;bad.Control=GamepadButton(0);bad.Action=ControlAction::MenuActivate;
    bad.Edge=InputEdge::Pressed;bad.InputClockSeconds=0.0;bad.OutputValue=1.0;
    Check(HashEvidenceRecord(bad,0)!=0,"complete evidence fields produce deterministic record hash");
    bad.InputClockSeconds=std::numeric_limits<double>::quiet_NaN();
    Check(HashEvidenceRecord(bad,0)==0,"nonfinite evidence clock fails hash admission");

    InputJournal journal;
    JournalEntry entry;
    entry.Sample={pad,GamepadButton(0),InputEdge::Pressed,1.0,1.0,1,true};
    entry.Action=ControlAction::MenuActivate;entry.OutputValue=1.0;entry.Accepted=true;
    Check(journal.Append(entry),"single valid journal entry records");
    ControlEvidenceArchive archive;
    Check(archive.Capture(journal,BuildDefaultPersistedProfile()),"single-entry evidence archive is valid");
    Check(!archive.FindAtOrAfterClock(2.0).has_value(),"seek beyond newest evidence returns no record");
    Check(!archive.FindSequence(pad,999).has_value(),"unknown sequence returns no record");
}

static void FailoverPolicyAndCoverageBoundaries()
{
    auto profile=BuildDefaultPersistedProfile();
    const auto unknown=ReviewDeviceActionCoverage(profile.Bindings,DeviceKind::Unknown);
    Check(!unknown.Valid,"unknown device kind cannot claim action coverage");

    DeviceSession devices;
    Check(devices.Configure({}),"device session configures");
    const DeviceId pad{DeviceKind::Gamepad,941,1};
    Check(devices.Connect(pad,0.0,true),"gamepad connects");
    const auto plan=BuildControlFailoverPlan(profile,devices,0.0);
    Check(plan.Valid&&plan.CanContinueDriving&&plan.CanRecoverMenus,"default gamepad is complete failover candidate");
    Check(FailoverPlanPreservesAuthority(plan),"valid failover plan remains advisory");

    FailoverPolicy invalid;
    invalid.HealthyScore=0.0;
    Check(!invalid.Valid(),"zero healthy score is rejected");
    Check(!BuildControlFailoverPlan(profile,devices,0.0,invalid).Valid,"invalid policy cannot produce a plan");
    Check(!BuildControlFailoverPlan(profile,devices,-1.0).Valid,"negative review clock fails closed");
    Check(FindFailoverCandidate(plan,{})==nullptr,"invalid device lookup cannot return a candidate");
}

static void StopOnContextRejectionIsAtomicFailure()
{
    const DeviceId pad{DeviceKind::Gamepad,942,1};
    InputJournal journal;
    JournalEntry entry;
    entry.Sample={pad,GamepadAxis(0,1),InputEdge::Analog,0.5,0.1,1,true};
    entry.Action=ControlAction::Steer;entry.OutputValue=0.5;entry.Accepted=true;
    Check(journal.Append(entry),"driving evidence source builds");
    ControlEvidenceArchive archive;
    Check(archive.Capture(journal,BuildDefaultPersistedProfile()),"driving evidence archive captures");

    EvidenceReplayPolicy policy;
    policy.Context=ControlContext::PauseMenu;
    policy.RaceGreen=false;
    policy.StopOnContextRejection=true;
    ControlEvidenceStateReplayer replay;
    Check(replay.Configure(policy),"strict context replay configures");
    const auto review=replay.Replay(archive);
    Check(!review.Valid,"strict context rejection aborts instead of returning partial replay state");
    Check(std::abs(replay.States().Value(ControlAction::Steer))<ControlEpsilon,
          "aborted replay cannot leak rejected steering state");
}

int main()
{
    InvalidEvidenceInputsFailClosed();
    ArchiveBoundsAndHashContracts();
    FailoverPolicyAndCoverageBoundaries();
    StopOnContextRejectionIsAtomicFailure();
    std::cout<<"ControlsEvidenceBoundary OK\n";
}
