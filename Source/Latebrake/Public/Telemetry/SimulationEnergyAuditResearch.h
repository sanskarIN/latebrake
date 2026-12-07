#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace LateBrake::TelemetryResearch {
// Per-vehicle or fleet mechanical energy ledger, SI joules. All fields are
// caller-supplied simulation evidence; no native engine measurements implied.
struct EnergyTick {
    std::uint64_t tick=0;
    double beforeJ=0,afterJ=0,externalWorkJ=0;
    double physicalLossJ=0,numericalLossJ=0,collisionLossJ=0;
};
struct EnergyAuditTolerance {
    double absoluteJ=1e-6,relative=1e-9;
};
namespace energy_audit_detail {
inline bool In(double x,double lo,double hi) noexcept {return std::isfinite(x)&&x>=lo&&x<=hi;}
struct Sum {
    double value=0,correction=0;
    void Add(double x) noexcept {
        const double t=value+x;
        correction+=std::abs(value)>=std::abs(x)?(value-t)+x:(x-t)+value;
        value=t;
    }
    double Total() const noexcept {return value+correction;}
};
} // namespace energy_audit_detail
struct EnergyAudit {
    bool initialized=false;
    std::uint64_t firstTick=0,lastTick=0,accepted=0;
    double initialJ=0,finalJ=0,maximumResidualJ=0;
    energy_audit_detail::Sum work{},physical{},numerical{},collision{},residual{};
};
enum class EnergyAuditStatus {Accepted, InvalidInput, InvalidHistory, TickDiscontinuity, EnergyDiscontinuity, BalanceFailure};
struct EnergyAuditUpdate {EnergyAuditStatus status=EnergyAuditStatus::InvalidInput;EnergyAudit next{};double tickResidualJ=0;};
inline double EnergyAuditBalance(const EnergyAudit& a) noexcept {
    return a.finalJ-a.initialJ-a.work.Total()+a.physical.Total()+a.numerical.Total()+a.collision.Total();
}
// Rejected records do not mutate the supplied history. The history must
// represent consecutive committed ticks, not attempted or rolled-back work.
inline EnergyAuditUpdate AppendEnergyTick(const EnergyAudit& a,const EnergyTick& t,
    const EnergyAuditTolerance& tolerance={}) noexcept {
    using energy_audit_detail::In;
    EnergyAuditUpdate out{};out.next=a;
    if(!In(tolerance.absoluteJ,0,1)||!In(tolerance.relative,0,1e-3)||
        !In(t.beforeJ,0,1e12)||!In(t.afterJ,0,1e12)||!In(t.externalWorkJ,-1e12,1e12)||
        !In(t.physicalLossJ,0,1e12)||!In(t.numericalLossJ,0,1e12)||!In(t.collisionLossJ,0,1e12))return out;
    const auto limit=[&](double scale) noexcept {return tolerance.absoluteJ+tolerance.relative*scale;};
    if(a.initialized){
        if(a.accepted==0||a.lastTick<a.firstTick||a.lastTick-a.firstTick!=a.accepted-1||
            !In(a.initialJ,0,1e12)||!In(a.finalJ,0,1e12)||!std::isfinite(EnergyAuditBalance(a))||
            !std::isfinite(a.residual.Total())||!In(a.maximumResidualJ,0,1e12)||
            a.physical.Total()<0||a.numerical.Total()<0||a.collision.Total()<0){out.status=EnergyAuditStatus::InvalidHistory;return out;}
        if(a.lastTick==std::numeric_limits<std::uint64_t>::max()||a.accepted==std::numeric_limits<std::uint64_t>::max()||t.tick!=a.lastTick+1){out.status=EnergyAuditStatus::TickDiscontinuity;return out;}
        if(std::abs(t.beforeJ-a.finalJ)>limit(std::max(t.beforeJ,a.finalJ))){out.status=EnergyAuditStatus::EnergyDiscontinuity;return out;}
    }else if(a.accepted!=0){out.status=EnergyAuditStatus::InvalidHistory;return out;}
    out.tickResidualJ=t.afterJ-t.beforeJ-t.externalWorkJ+t.physicalLossJ+t.numericalLossJ+t.collisionLossJ;
    const double scale=t.beforeJ+t.afterJ+std::abs(t.externalWorkJ)+t.physicalLossJ+t.numericalLossJ+t.collisionLossJ;
    if(std::abs(out.tickResidualJ)>limit(scale)){out.status=EnergyAuditStatus::BalanceFailure;return out;}
    auto next=a.initialized?a:EnergyAudit{};
    if(!next.initialized){next.initialized=true;next.initialJ=t.beforeJ;next.firstTick=t.tick;}
    next.finalJ=t.afterJ;next.lastTick=t.tick;++next.accepted;
    next.work.Add(t.externalWorkJ);next.physical.Add(t.physicalLossJ);next.numerical.Add(t.numericalLossJ);next.collision.Add(t.collisionLossJ);
    // Include accepted continuity roundoff in the cumulative residual.
    next.residual.Add(out.tickResidualJ+(a.initialized?t.beforeJ-a.finalJ:0));
    next.maximumResidualJ=std::max(next.maximumResidualJ,std::abs(out.tickResidualJ));
    if(!std::isfinite(EnergyAuditBalance(next))||!std::isfinite(next.residual.Total())){out.status=EnergyAuditStatus::InvalidHistory;return out;}
    out.next=next;out.status=EnergyAuditStatus::Accepted;return out;
}
} // namespace LateBrake::TelemetryResearch
