#include "Controls/ControlDeviceFailover.h"
#include "Controls/ControlSessionEvidence.h"
#include <cstdlib>
#include <iostream>

using namespace latebrake::controls;
static void Check(bool ok,const char* why){if(!ok){std::cerr<<"ControlsEvidenceFailover FAIL: "<<why<<'\n';std::exit(EXIT_FAILURE);}}

static InputSample Sample(DeviceId device,PhysicalControl control,InputEdge edge,
                          double value,double clock,std::uint64_t sequence)
{
    return {device,control,edge,value,clock,sequence,true};
}

static void EvidenceArchiveAndCursor()
{
    auto profile=BuildDefaultPersistedProfile();
    const DeviceId pad{DeviceKind::Gamepad,900,1};
    InputJournal journal;
    for(std::uint64_t i=0;i<40;++i)
    {
        JournalEntry entry;
        entry.Sample=Sample(pad,GamepadAxis(5,1),InputEdge::Analog,
                            0.25+0.01*static_cast<double>(i%10),
                            0.02*static_cast<double>(i),i+1);
        entry.Action=ControlAction::Throttle;
        entry.OutputValue=entry.Sample.Value;
        entry.Reason=ArbitrationReason::FreshActivity;
        entry.Accepted=true;
        entry.Consumed=false;
        Check(journal.Append(entry),"journal evidence source accepts monotonic sample");
    }
    ControlEvidenceArchive archive;
    Check(archive.Capture(journal,profile),"evidence archive captures bounded journal");
    Check(archive.Size()==40&&archive.Verify()&&EvidenceSafeToPersist(archive),
          "archive verifies deterministic hash chain and privacy boundary");
    const auto review=ReviewControlEvidence(archive);
    Check(review.Valid&&review.Records==40&&review.Accepted==40&&review.Analog==40,
          "evidence review reports accepted analog samples");
    Check(review.HashChainValid&&review.ReadOnly&&!archive.Header().ContainsPersonalText,
          "review is read-only and carries no raw personal text");

    ControlEvidenceCursor cursor;
    Check(cursor.Attach(archive),"cursor attaches only to verified evidence");
    Check(cursor.SeekSequence(pad,20)&&cursor.Current()->Sequence==20,
          "cursor seeks exact device sequence");
    Check(cursor.SeekClock(0.50)&&cursor.Current()->InputClockSeconds>=0.50,
          "cursor seeks first evidence record at or after requested clock");
    const auto replay=cursor.Replay();
    Check(replay.Valid&&!replay.IssuesEngineCommand&&!replay.AwardsRaceProgress,
          "evidence replay cannot issue engine commands or award race progress");
    Check(cursor.Next()&&cursor.Previous(),"cursor traverses verified archive in both directions");
}

static void EvidenceRejectsInvalidOrdering()
{
    auto profile=BuildDefaultPersistedProfile();
    const DeviceId pad{DeviceKind::Gamepad,901,1};
    InputJournal journal;
    JournalEntry first;
    first.Sample=Sample(pad,GamepadButton(0),InputEdge::Pressed,1.0,1.0,10);
    first.Action=ControlAction::MenuActivate;first.OutputValue=1.0;first.Accepted=true;
    Check(journal.Append(first),"first event appended");
    JournalEntry second=first;
    second.Sample.ClockSeconds=1.1;
    second.Sample.Sequence=11;
    Check(journal.Append(second),"second monotonic event appended");
    ControlEvidenceArchive archive;
    Check(archive.Capture(journal,profile)&&archive.Verify(),"monotonic two-record archive verifies");
    Check(!archive.FindSequence({},10).has_value(),"invalid device cannot locate evidence sequence");
    Check(!archive.FindAtOrAfterClock(-1.0).has_value(),"negative evidence clock rejected");
}

static PersistedControlProfile CombinedKeyboardGamepadProfile()
{
    auto profile=BuildDefaultPersistedProfile();
    auto bindings=profile.Bindings;
    const auto keyboard=DefaultKeyboardProfile();
    for(std::size_t i=0;i<keyboard.Size();++i)
    {
        const auto* binding=keyboard.At(i);
        if(binding&&!bindings.Add(*binding))
        {
            // Same logical action is expected; only exact physical duplicates are disallowed.
        }
    }
    (void)bindings.SetIdentity(profile.Identity);
    profile.Bindings=bindings;
    ++profile.ContentRevision;
    return profile;
}

static void FailoverPlanCoverage()
{
    auto profile=CombinedKeyboardGamepadProfile();
    Check(profile.Valid(),"combined keyboard/gamepad profile remains valid");
    DeviceSession devices;
    Check(devices.Configure({}),"device session configures for failover review");
    const DeviceId pad{DeviceKind::Gamepad,910,1};
    const DeviceId keyboard{DeviceKind::KeyboardMouse,911,1};
    Check(devices.Connect(pad,0.0,true)&&devices.Connect(keyboard,0.01,false),
          "primary pad and fallback keyboard connect");
    auto padSample=Sample(pad,GamepadButton(0),InputEdge::Pressed,1.0,0.10,1);
    auto keySample=Sample(keyboard,Key(13),InputEdge::Pressed,1.0,0.11,1);
    Check(devices.Observe(padSample,false)&&devices.Observe(keySample,false),
          "both connected devices have live activity evidence");

    auto plan=BuildControlFailoverPlan(profile,devices,0.11);
    Check(plan.Valid&&plan.CanContinueDriving&&plan.CanRecoverMenus,
          "failover plan finds driving and menu recovery candidates");
    Check(FailoverPlanPreservesAuthority(plan)&&!plan.ChangesBindings&&!plan.IssuesEngineCommand,
          "failover plan is advisory and cannot mutate bindings or engine state");
    const auto* padCandidate=FindFailoverCandidate(plan,pad);
    const auto* keyCandidate=FindFailoverCandidate(plan,keyboard);
    Check(padCandidate&&padCandidate->Coverage.CompleteDrivingSet&&padCandidate->Coverage.CompleteMenuSet,
          "gamepad candidate covers driving and menus");
    Check(keyCandidate&&keyCandidate->Coverage.CompleteDrivingSet&&keyCandidate->Coverage.CompleteMenuSet,
          "keyboard candidate covers driving and menus");

    Check(devices.Disconnect(pad,0.20),"primary pad can disconnect");
    plan=BuildControlFailoverPlan(profile,devices,0.20);
    Check(plan.Valid&&plan.DrivingFallback==keyboard&&plan.MenuFallback==keyboard,
          "connected keyboard becomes explicit driving/menu fallback after pad loss");
    Check(plan.RequiresNeutralWitness,"device failover requires neutral witness before resumed driving");
}

int main()
{
    EvidenceArchiveAndCursor();
    EvidenceRejectsInvalidOrdering();
    FailoverPlanCoverage();
    std::cout<<"ControlsEvidenceFailover OK\n";
}
