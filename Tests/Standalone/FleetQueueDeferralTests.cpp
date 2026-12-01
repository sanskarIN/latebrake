#include "AI/FleetQueueDeferral.h"

#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;
void Require(bool value,const char* message)
{
    if(!value){std::cerr<<message<<'\n';std::exit(EXIT_FAILURE);}
}
RivalFleetTrafficSample Queue()
{
    RivalFleetTrafficSample s;
    s.Self={true,1,101,{{-1000.0,-1800.0},0.0},0.0,0.0};
    s.BlockerCount=5;s.SessionQualified=true;
    s.Blockers[0]={true,0,100,{{-200.0,-1800.0},0.0},0.0,0.0};
    s.Blockers[1]={true,2,102,{{-2000.0,-2200.0},0.0},0.0,0.0};
    s.Blockers[2]={true,3,103,{{2800.0,0.0},90.0},0.0,0.0};
    s.Blockers[3]={true,4,104,{{0.0,1800.0},180.0},0.0,0.0};
    s.Blockers[4]={true,5,105,{{-2800.0,0.0},-90.0},0.0,0.0};
    return s;
}
void Evidence()
{
    const auto good=Queue();
    const auto evidence=InspectFleetQueue(good);
    Require(evidence.ValidRoster && evidence.HasQueue() &&
        evidence.BlockerSlot==0 && evidence.ForwardDistanceCm==800.0,
        "actual stationary aligned human ahead");
    auto s=good;s.Blockers[0].Pose.Position.X=-3000.0;
    Require(!InspectFleetQueue(s).HasQueue(),"rear car is not a queue");
    s=good;s.Blockers[0].Pose.Position.Y+=400.0;
    Require(!InspectFleetQueue(s).HasQueue(),"different lane not queue");
    s=good;s.Blockers[0].Pose.HeadingDegrees=180.0;
    Require(!InspectFleetQueue(s).HasQueue(),"oncoming car not queue");
    s=good;s.Blockers[0].Pose.Position.X=-650.0;
    Require(!InspectFleetQueue(s).HasQueue(),"overlapping car is a collision not queue");
    s=good;s.Blockers[0].VelocityX=251.0;
    Require(!InspectFleetQueue(s).HasQueue(),"quickly moving car not queue");
    s=good;s.Blockers[0].VelocityX=-11.0;
    Require(!InspectFleetQueue(s).HasQueue(),"reversing car not queue");
    s=good;s.Self.VelocityX=80.0;
    Require(!InspectFleetQueue(s).HasQueue(),"nonstationary self not deferred");
    s=good;s.BlockerCount=4;
    Require(!InspectFleetQueue(s).ValidRoster,"missing blocker invalidates evidence");
    s=good;s.Blockers[4].ActorToken=s.Blockers[0].ActorToken;
    Require(!InspectFleetQueue(s).ValidRoster,"duplicate token invalidates evidence");
    s=good;s.Blockers[4].Slot=s.Blockers[0].Slot;
    Require(!InspectFleetQueue(s).ValidRoster,"duplicate slot invalidates evidence");
    s=good;s.Blockers[4].VelocityX=std::numeric_limits<double>::quiet_NaN();
    Require(!InspectFleetQueue(s).ValidRoster,"unrelated malformed body invalidates evidence");
    s=good;s.Self.Pose.Position.Y=-800.0;
    Require(!InspectFleetQueue(s).HasQueue(),"off-road self not qualified");
    s=good;s.Blockers[1].Pose={{-100.0,-1800.0},0.0};
    Require(InspectFleetQueue(s).BlockerSlot==0,"nearest verified blocker wins");
    std::swap(s.Blockers[0],s.Blockers[1]);
    Require(InspectFleetQueue(s).BlockerSlot==0,"order-independent blocker selection");
}
struct QueueFixture final
{
    FleetQueueDeferral Policy;
    FleetQueueFrameStamp Stamp{1,1,101,1,0};
    FleetQueueReadout Observe(int ordinal,double dt,const RivalFleetTrafficSample& sample)
    {
        auto out=Policy.Observe(ordinal,dt,sample,Stamp);
        ++Stamp.Frame;++Stamp.EngineFrame;
        return out;
    }
    void Suspend(){Policy.Suspend();}
    void Reset(){Policy.Reset();}
    FleetQueueReadout Readout() const {return Policy.Readout();}
};

void FiniteBudget()
{
    QueueFixture queue;
    auto s=Queue();
    for(int i=0;i<120;++i)
    {
        const auto r=queue.Observe(0,0.1,s);
        Require(r.DeferStallRecovery && r.Status==FleetQueueStatus::Waiting,
            "exact finite queue grace");
    }
    auto r=queue.Observe(0,0.1,s);
    Require(!r.DeferStallRecovery && r.Status==FleetQueueStatus::BudgetExhausted,
        "queue budget exhausted after 12 seconds");
    queue.Suspend();
    Require(queue.Observe(0,0.1,s).Status==FleetQueueStatus::BudgetExhausted,
        "pause cannot refill current route");
    Require(queue.Observe(1,0.1,s).DeferStallRecovery,"new actual gate permits new allowance");
    const auto used=queue.Readout().DeferredSeconds;
    Require(queue.Observe(0,0.1,s).Status==FleetQueueStatus::InvalidRoute,
        "backwards route cannot refill allowance");
    Require(queue.Observe(1,0.11,s).DeferredSeconds==used,"hitch does not spend allowance");
    auto missing=s;missing.SessionQualified=false;
    Require(!queue.Observe(1,0.1,missing).DeferStallRecovery &&
        queue.Readout().DeferredSeconds==used,"missing traffic revokes permission without refill");
    queue.Reset();
    Require(queue.Observe(0,0.1,s).DeferredSeconds==0.1,"explicit new attempt resets");
}
void FrameAndRosterAuthority()
{
    QueueFixture f;
    const auto s=Queue();
    Require(f.Observe(0,0.1,s).DeferStallRecovery,"valid first frame");
    const auto baseline=f.Readout().DeferredSeconds;
    auto duplicate=f.Stamp;--duplicate.Frame;--duplicate.EngineFrame;
    Require(f.Policy.Observe(0,0.1,s,duplicate).Status==FleetQueueStatus::InvalidFrame &&
        f.Readout().DeferredSeconds==baseline,"duplicate cannot spend budget");
    auto wrong=f.Stamp;++wrong.Attempt;
    Require(f.Policy.Observe(1,0.1,s,wrong).Status==FleetQueueStatus::InvalidFrame &&
        f.Readout().GateOrdinal==0,"foreign attempt cannot refill");
    auto roster=s;roster.Blockers[4].ActorToken=999;
    Require(!f.Observe(1,0.1,roster).DeferStallRecovery &&
        f.Readout().GateOrdinal==0,"replacement actor cannot refill");
    auto missing=s;missing.BlockerCount=4;
    Require(!f.Observe(1,0.1,missing).DeferStallRecovery &&
        f.Readout().GateOrdinal==0,"missing body cannot refill");
    Require(!f.Observe(1,0.11,s).DeferStallRecovery &&
        f.Readout().GateOrdinal==0,"hitch cannot refill");
    ++f.Stamp.SessionEpoch;f.Stamp.TeleportRevision=5;
    Require(f.Observe(0,0.1,s).DeferStallRecovery &&
        f.Readout().DeferredSeconds>baseline,"recovery retains remaining allowance");
    auto stale=f.Stamp;--stale.SessionEpoch;
    Require(f.Policy.Observe(1,0.1,s,stale).Status==FleetQueueStatus::InvalidFrame,
        "session rollback rejected");
    stale=f.Stamp;--stale.TeleportRevision;
    Require(f.Policy.Observe(1,0.1,s,stale).Status==FleetQueueStatus::InvalidFrame,
        "teleport rollback rejected");
    Require(f.Observe(1,0.1,s).DeferStallRecovery &&
        f.Readout().DeferredSeconds==0.1,"fresh exact next segment refills");
    auto next=f.Stamp;
    auto invalid=s;invalid.BlockerCount=3;
    Require(!f.Policy.Observe(1,0.1,invalid,next).DeferStallRecovery,
        "invalid frame consumed");
    Require(f.Policy.Observe(1,0.1,s,next).Status==FleetQueueStatus::InvalidFrame,
        "same frame cannot be replayed");
    f.Reset();++f.Stamp.Attempt;f.Stamp.Frame=1;f.Stamp.EngineFrame=1;
    f.Stamp.SessionEpoch=0;f.Stamp.TeleportRevision=0;
    Require(f.Observe(0,0.1,s).DeferStallRecovery,"explicit attempt reset");
}

void RouteComposition()
{
    QueueFixture queue;
    RivalRouteProgress route;
    const auto sample=Queue();
    // The queue is read-only evidence. On current main, the original
    // four-argument physical gate observer is STILL the authority and has
    // no traffic-deferral flag. Merely building a portable queue policy
    // must never secretly alter that official route state.
    for(int i=0;i<80;++i)
    {
        const auto hold=queue.Observe(0,0.1,sample);
        Require(hold.DeferStallRecovery,
            "queue observer independently detects bounded waiting");
        const auto observed=route.ObserveVerifiedGate(
            2500.0,0.0,0.1,false);
        Require(observed.NeedsRecovery==(i==79) &&
            !observed.Advanced,
            "stock route still requires real physical progress or recovery");
    }
    Require(route.ReportRecoveryResult(false),
        "real pending source recovery result closes the route transaction");
    // Future native integration may explicitly opt into a queue allowance,
    // but a source-only test cannot create that missing runtime API.
    const auto gate=route.ObserveVerifiedGate(0.0,1000.0,0.05,true);
    Require(gate.Advanced && route.GetNextWaypoint()==1,
        "verified forward gate crossing remains authoritative");
    Require(queue.Observe(1,0.05,sample).DeferStallRecovery,
        "new route segment independently changes observer budget");
    route.Reset();
    for(int i=0;i<80;++i)
    {
        const auto observed=route.ObserveVerifiedGate(
            2500.0,0.0,0.1,false);
        Require(observed.NeedsRecovery==(i==79),
            "baseline route still measures eight seconds of stall");
    }
    Require(route.ReportRecoveryResult(false),
        "baseline recovery result accepted independently of queue");
    route.Reset();
    for(int i=0;i<80;++i)
    {
        const auto observed=route.ObserveVerifiedGate(
            2500.0,1000.0,0.1,false);
        Require(observed.NeedsRecovery==(i==79),
            "moving without waypoint approach still requires recovery");
    }
}

}
int main()
{
    Evidence();FiniteBudget();FrameAndRosterAuthority();RouteComposition();
    std::cout<<"Fleet queue evidence and bounded recovery deferral passed\n";
}
