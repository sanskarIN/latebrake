#include "Controls/ControlEventDeduplication.h"
#include "Controls/ControlInputJournal.h"
#include "Controls/ControlLatencyAnalysis.h"
#include "Controls/ControlProfilePersistence.h"
#include "Controls/ControlSessionTrace.h"
#include <cstdlib>
#include <iostream>

using namespace latebrake::controls;
static void Check(bool ok,const char* why){if(!ok){std::cerr<<"ControlsLongRun FAIL: "<<why<<'\n';std::exit(EXIT_FAILURE);}}

static InputSample Sample(DeviceId d,std::uint64_t sequence,double clock)
{
    return {d,GamepadButton(0),InputEdge::Pressed,1.0,clock,sequence,true};
}

static void DedupWrap()
{
    EventDeduplicator d;
    const DeviceId pad{DeviceKind::Gamepad,801,1};
    for(std::uint64_t i=1;i<=600;++i)
        Check(d.Admit(Sample(pad,i,0.001*static_cast<double>(i))),"unique long-run event admitted");
    Check(d.Accepted()==600&&d.Rejected()==0,"dedup accepts every unique sequence through ring wrap");
    // Sequence 1 aged out of the bounded 128-event identity window.
    Check(d.Admit(Sample(pad,1,1.0)),"aged-out identity can be admitted again after bounded dedup horizon");
}

static void JournalTraceLatencyWrap()
{
    const DeviceId pad{DeviceKind::Gamepad,802,1};
    InputJournal journal;
    ControlSessionTrace trace;
    LatencyAnalyzer latency;
    for(std::uint64_t i=0;i<2600;++i)
    {
        const double t=0.01*static_cast<double>(i);
        JournalEntry e;
        e.Sample=Sample(pad,i+1,t);e.Action=ControlAction::Throttle;e.OutputValue=0.4;e.Accepted=true;
        Check(journal.Append(e),"long-run journal append");
        ControlTraceFrame f;
        f.ClockSeconds=t;f.Steering=(i%2?0.25:-0.25);f.Throttle=0.4;f.Brake=(i%50==0?0.2:0.0);
        f.ActiveDevice=pad;f.ProfileRevision=1;
        Check(trace.Append(f),"long-run trace append");
        LatencySample l;
        l.Device=pad;l.Action=ControlAction::Throttle;l.Sequence=i+1;
        l.InputClockSeconds=t;l.DispatchClockSeconds=t+0.008;
        Check(latency.Observe(l),"long-run latency append");
    }
    const auto js=journal.Summary();
    const auto tr=trace.Review();
    const auto lr=latency.Review();
    Check(journal.Size()==InputJournalCapacity&&journal.Total()==2600&&js.Wrapped,
          "journal preserves bounded newest 1024 frames after wrap");
    Check(trace.Size()==ControlTraceCapacity&&trace.Total()==2600&&tr.Valid&&tr.ClockContinuous,
          "trace preserves bounded newest 2048 frames with continuous clock");
    Check(lr.Valid&&lr.Samples==LatencySampleCapacity&&lr.SourceClockMonotonic&&lr.P95DispatchMs<9.0,
          "latency ring retains bounded newest 256 low-latency samples");
}

static void DeterministicPersistenceLoad()
{
    auto profile=BuildDefaultPersistedProfile();
    const auto canonical=SerializeProfile(profile);
    Check(!canonical.empty(),"default profile serializes");
    for(int i=0;i<200;++i)
    {
        const auto parsed=ParseProfile(canonical);
        Check(parsed.Valid&&SerializeProfile(parsed.Profile)==canonical,
              "repeated parse/serialize remains deterministic and lossless");
    }
    std::string damaged=canonical;
    const auto pos=damaged.find("Default Gamepad");
    Check(pos!=std::string::npos,"profile contains expected name");
    damaged[pos]='X';
    const auto rejected=ParseProfile(damaged);
    Check(!rejected.Valid&&rejected.Fault==ProfileLoadFault::ChecksumMismatch,
          "persistent checksum rejects long-lived profile tampering");
}

int main(){DedupWrap();JournalTraceLatencyWrap();DeterministicPersistenceLoad();std::cout<<"ControlsLongRun OK\n";}
