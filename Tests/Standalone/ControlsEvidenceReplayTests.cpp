#include "Controls/ControlEvidenceReplay.h"
#include <cstdlib>
#include <iostream>

using namespace latebrake::controls;
static void Check(bool ok,const char* why){if(!ok){std::cerr<<"ControlsEvidenceReplay FAIL: "<<why<<'\n';std::exit(EXIT_FAILURE);}}

static JournalEntry Entry(DeviceId device,PhysicalControl control,ControlAction action,
                          InputEdge edge,double value,double clock,std::uint64_t sequence)
{
    JournalEntry e;
    e.Sample={device,control,edge,value,clock,sequence,true};
    e.Action=action;e.OutputValue=value;e.Reason=ArbitrationReason::FreshActivity;
    e.Accepted=true;e.Consumed=true;
    return e;
}

static ControlEvidenceArchive BuildDrivingArchive()
{
    const DeviceId pad{DeviceKind::Gamepad,930,1};
    InputJournal journal;
    Check(journal.Append(Entry(pad,GamepadAxis(0,1),ControlAction::Steer,InputEdge::Analog,0.4,0.10,1)),"steer press evidence");
    Check(journal.Append(Entry(pad,GamepadAxis(5,1),ControlAction::Throttle,InputEdge::Analog,0.7,0.20,2)),"throttle evidence");
    Check(journal.Append(Entry(pad,GamepadAxis(4,1),ControlAction::Brake,InputEdge::Analog,0.2,0.30,3)),"brake evidence");
    Check(journal.Append(Entry(pad,GamepadAxis(0,1),ControlAction::Steer,InputEdge::Analog,0.0,0.40,4)),"steer neutral evidence");
    auto profile=BuildDefaultPersistedProfile();
    ControlEvidenceArchive archive;
    Check(archive.Capture(journal,profile),"driving evidence archive builds");
    return archive;
}

static void DeterministicDrivingReplay()
{
    const auto archive=BuildDrivingArchive();
    EvidenceReplayPolicy policy;
    policy.Context=ControlContext::Driving;policy.RaceGreen=true;policy.Focused=true;
    ControlEvidenceStateReplayer first;
    ControlEvidenceStateReplayer second;
    Check(first.Configure(policy)&&second.Configure(policy),"two deterministic replayers configure");
    const auto a=first.Replay(archive);
    const auto b=second.Replay(archive);
    Check(a.Valid&&b.Valid&&EquivalentReplay(a,b),"same verified archive replays deterministically");
    Check(a.AppliedRecords==4&&a.ContextRejected==0&&a.ReplayHash!=0,
          "all driving records apply in driving context");
    const auto& throttle=a.Actions[static_cast<std::size_t>(ControlAction::Throttle)];
    const auto& steer=a.Actions[static_cast<std::size_t>(ControlAction::Steer)];
    Check(throttle.Valid&&throttle.FinalValue>0.69,"replay preserves throttle state");
    Check(steer.Valid&&std::abs(steer.FinalValue)<ControlEpsilon,"replay preserves final steering neutral");
    Check(!a.IssuesEngineCommand&&!a.AwardsRaceProgress&&a.ReadOnly,
          "state replay is observer-only and cannot alter race authority");
}

static void ContextRejectsDrivingEvidence()
{
    const auto archive=BuildDrivingArchive();
    EvidenceReplayPolicy policy;
    policy.Context=ControlContext::PauseMenu;policy.RaceGreen=false;policy.Focused=true;
    ControlEvidenceStateReplayer replay;
    Check(replay.Configure(policy),"pause-context replayer configures");
    const auto review=replay.Replay(archive);
    Check(review.Valid&&review.AppliedRecords==0&&review.ContextRejected==4,
          "pause context rejects every driving-layer evidence record");
    for(ControlAction action:{ControlAction::Steer,ControlAction::Throttle,ControlAction::Brake})
        Check(std::abs(replay.States().Value(action))<ControlEpsilon,
              "context-rejected evidence cannot mutate driving action state");
}

static void AcceptedEvidencePolicy()
{
    const DeviceId pad{DeviceKind::Gamepad,931,1};
    InputJournal journal;
    auto accepted=Entry(pad,GamepadButton(9),ControlAction::Pause,InputEdge::Pressed,1.0,1.0,1);
    auto rejected=Entry(pad,GamepadButton(9),ControlAction::Pause,InputEdge::Released,0.0,1.1,2);
    rejected.Accepted=false;
    Check(journal.Append(accepted)&&journal.Append(rejected),"mixed acceptance journal builds");
    ControlEvidenceArchive archive;
    Check(archive.Capture(journal,BuildDefaultPersistedProfile()),"mixed evidence archive builds");
    EvidenceReplayPolicy policy;
    policy.Context=ControlContext::Driving;policy.RequireAcceptedEvidence=true;
    ControlEvidenceStateReplayer replay;
    Check(replay.Configure(policy),"accepted-only replay configures");
    const auto review=replay.Replay(archive);
    Check(review.Valid&&review.AcceptedSourceRecords==1&&review.RejectedSourceRecords==1,
          "source acceptance counts remain explicit");
    Check(review.AppliedRecords==1&&review.EvidenceRejected==1,
          "accepted-only policy skips rejected source evidence without inventing state");
}

int main()
{
    DeterministicDrivingReplay();
    ContextRejectsDrivingEvidence();
    AcceptedEvidencePolicy();
    std::cout<<"ControlsEvidenceReplay OK\n";
}
