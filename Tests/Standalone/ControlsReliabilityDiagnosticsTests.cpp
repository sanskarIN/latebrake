#include "Controls/ControlAuditReceipt.h"
#include "Controls/ControlDiagnostics.h"
#include "Controls/ControlInputQualityModel.h"
#include "Controls/ControlTelemetrySummary.h"
#include <cstdlib>
#include <iostream>

using namespace latebrake::controls;
static void Check(bool ok,const char* why){if(!ok){std::cerr<<"ControlsReliabilityDiagnostics FAIL: "<<why<<'\n';std::exit(EXIT_FAILURE);}}

static InputSample MakeSample(DeviceId d,std::uint64_t seq,double clock,double value=1.0)
{
    return {d,GamepadButton(0),InputEdge::Pressed,value,clock,seq,true};
}

static void JournalLatencyReliability()
{
    const DeviceId pad{DeviceKind::Gamepad,501,1};
    InputJournal journal;
    LatencyAnalyzer latency;
    for(std::uint64_t i=0;i<64;++i)
    {
        const double t=0.02*static_cast<double>(i);
        JournalEntry e;
        e.Sample=MakeSample(pad,i+1,t);
        e.Action=ControlAction::MenuActivate;
        e.OutputValue=1.0;
        e.Reason=ArbitrationReason::FreshActivity;
        e.Accepted=true;
        Check(journal.Append(e),"journal accepts monotonic valid input");
        LatencySample l;
        l.Device=pad;l.Action=ControlAction::MenuActivate;l.Sequence=i+1;
        l.InputClockSeconds=t;l.DispatchClockSeconds=t+0.012;
        l.PresentedClockSeconds=t+0.024;l.HasPresentation=true;
        Check(latency.Observe(l),"latency analyzer accepts monotonic dispatch sample");
    }
    const auto js=journal.Summary();
    const auto lr=latency.Review();
    const auto reliability=ReviewReliability(js,lr);
    Check(js.Valid&&js.Accepted==64&&lr.Valid&&lr.Samples==64,"journal and latency reports retain evidence");
    Check(reliability.Valid&&reliability.EnoughEvidence&&reliability.SafeForDriving,
          "healthy low-latency stream is reliable for portable review");
    Check(ReliabilityScore(reliability)>0.8,"healthy stream receives high reliability score");

    const auto quality=BuildInputQuality(reliability,{},{});
    Check(quality.Valid,"input quality model consumes reliability evidence");
}

static void DeviceDiagnosticsAndTelemetry()
{
    auto profile=BuildDefaultPersistedProfile();
    DeviceSession devices;
    Check(devices.Configure({}),"device session configured");
    const DeviceId pad{DeviceKind::Gamepad,601,1};
    Check(devices.Connect(pad,0.0,true),"primary gamepad connected");
    auto sample=MakeSample(pad,1,0.1);
    Check(devices.Observe(sample,false),"device activity observed");
    const auto* activity=devices.Find(pad);
    Check(activity!=nullptr,"connected activity is discoverable");
    const auto health=ReviewDeviceHealth(*activity,nullptr,0.1);
    Check(health.Valid&&health.Connected&&health.Status==DeviceHealthStatus::Healthy,
          "healthy connected device has valid health report");

    const auto diagnostics=DiagnoseControls(profile,&devices,nullptr,nullptr);
    Check(diagnostics.Valid&&diagnostics.Blocking==0&&diagnostics.Errors==0,
          "default persisted profile has no blocking diagnostics");
    Check(diagnostics.Warnings>=1,"unvalidated gamepad calibration is truthfully a warning");

    InputJournal journal;
    ControlSessionTrace trace;
    LatencyAnalyzer latency;
    for(std::uint64_t i=0;i<32;++i)
    {
        const double t=0.05*static_cast<double>(i);
        JournalEntry e;
        e.Sample=MakeSample(pad,i+1,t);
        e.Action=ControlAction::Throttle;e.OutputValue=0.5;e.Accepted=true;
        Check(journal.Append(e),"telemetry journal sample appended");
        ControlTraceFrame frame;
        frame.ClockSeconds=t;frame.Steering=(i%2?0.2:-0.2);frame.Throttle=0.5;frame.Brake=0.0;
        frame.ActiveDevice=pad;frame.ProfileRevision=profile.ContentRevision;
        Check(trace.Append(frame),"trace frame appended");
        LatencySample l{pad,ControlAction::Throttle,i+1,t,t+0.010,0.0,false,false};
        Check(latency.Observe(l),"telemetry latency appended");
    }
    const auto summary=BuildTelemetrySummary(journal,trace,latency.Review(),profile.ContentRevision);
    Check(summary.Valid&&TelemetrySafeToPersist(summary),"aggregated control telemetry is bounded and persistence-safe");
    Check(!summary.ContainsRawPersonalText&&!summary.ContainsNetworkIdentity&&!summary.AltersRaceState,
          "telemetry carries no personal text, network identity or race authority");
}

static void ReadinessAndReceipts()
{
    auto profile=BuildDefaultPersistedProfile();
    ReadinessEvidence evidence;
    evidence.PortableCompilePassed=true;
    evidence.PortableTestsPassed=true;
    evidence.PersistenceRoundTripPassed=true;
    evidence.InputDeviceObserved=true;
    const auto ready=ReviewControlReadiness(profile,evidence,nullptr);
    Check(ready.Valid&&ready.PortableReady&&MayClaimPortableControlsReady(ready),
          "portable evidence can support portable-controls readiness");
    Check(!ready.RuntimeQualified&&!MayClaimNativeControlsQualified(ready),
          "portable evidence never impersonates native runtime qualification");
    const auto receiptA=BuildAuditReceipt(profile,ready);
    const auto receiptB=BuildAuditReceipt(profile,ready);
    Check(receiptA.Valid&&receiptA.ReceiptHash==receiptB.ReceiptHash,"audit receipt is deterministic");
    const auto text=AuditReceiptText(receiptA);
    Check(text.find("read_only=1")!=std::string::npos&&text.find("runtime_qualified=0")!=std::string::npos,
          "receipt truthfully records read-only evidence and no native qualification");
}

int main()
{
    JournalLatencyReliability();
    DeviceDiagnosticsAndTelemetry();
    ReadinessAndReceipts();
    std::cout<<"ControlsReliabilityDiagnostics OK\n";
}
