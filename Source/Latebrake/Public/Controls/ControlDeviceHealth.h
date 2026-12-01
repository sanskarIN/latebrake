#pragma once

#include "Controls/ControlDeviceSession.h"
#include "Controls/ControlLatencyAnalysis.h"
#include <algorithm>
#include <array>
#include <cstddef>

namespace latebrake::controls
{
enum class DeviceHealthStatus : std::uint8_t{Unknown,Healthy,Degraded,Unreliable,Disconnected};

struct DeviceHealthReport final
{
    DeviceId Device{};
    DeviceHealthStatus Status=DeviceHealthStatus::Unknown;
    double AcceptanceRatio=0.0;
    double ActivityAgeSeconds=0.0;
    double LatencyP95Ms=0.0;
    std::uint64_t AcceptedSamples=0;
    std::uint64_t RejectedSamples=0;
    bool HeldInput=false;
    bool Connected=false;
    bool Valid=false;
};

inline DeviceHealthReport ReviewDeviceHealth(const DeviceActivity& activity,
                                             const LatencyReport* latency,
                                             double nowSeconds) noexcept
{
    DeviceHealthReport r;r.Device=activity.Id;
    if(!activity.Valid||!activity.Id.Valid()||!Finite(nowSeconds)||nowSeconds<activity.LastActivitySeconds)return r;
    r.AcceptedSamples=activity.AcceptedSamples;r.RejectedSamples=activity.RejectedSamples;
    const auto total=r.AcceptedSamples+r.RejectedSamples;r.AcceptanceRatio=total?static_cast<double>(r.AcceptedSamples)/static_cast<double>(total):1.0;
    r.ActivityAgeSeconds=nowSeconds-activity.LastActivitySeconds;r.HeldInput=activity.HasHeldAnalogInput||activity.HasHeldDigitalInput;
    r.Connected=activity.State==DeviceConnectionState::Connected;
    if(latency&&latency->Valid)r.LatencyP95Ms=latency->P95DispatchMs;
    if(activity.State==DeviceConnectionState::Disconnected)r.Status=DeviceHealthStatus::Disconnected;
    else if(activity.State!=DeviceConnectionState::Connected)r.Status=DeviceHealthStatus::Degraded;
    else if(r.AcceptanceRatio<0.75||r.LatencyP95Ms>120.0)r.Status=DeviceHealthStatus::Unreliable;
    else if(r.AcceptanceRatio<0.95||r.LatencyP95Ms>60.0)r.Status=DeviceHealthStatus::Degraded;
    else r.Status=DeviceHealthStatus::Healthy;
    r.Valid=Finite(r.AcceptanceRatio)&&Finite(r.ActivityAgeSeconds)&&Finite(r.LatencyP95Ms);return r;
}

struct FleetDeviceHealth final
{
    std::array<DeviceHealthReport,MaximumDevices> Devices{};
    std::size_t Count=0,Healthy=0,Degraded=0,Unreliable=0,Disconnected=0;
    bool HasPrimaryHealthy=false;
    bool HasAnyConnected=false;
    bool Valid=false;
};

inline FleetDeviceHealth ReviewDeviceFleet(const DeviceSession& session,double nowSeconds) noexcept
{
    FleetDeviceHealth f;if(!Finite(nowSeconds))return f;
    for(std::size_t i=0;i<session.Size();++i)
    {
        const auto* a=session.At(i);if(!a)return {};
        const auto report=ReviewDeviceHealth(*a,nullptr,nowSeconds);if(!report.Valid)return {};
        f.Devices[f.Count++]=report;f.HasAnyConnected|=report.Connected;
        if(report.Device==session.Primary()&&report.Status==DeviceHealthStatus::Healthy)f.HasPrimaryHealthy=true;
        switch(report.Status){case DeviceHealthStatus::Healthy:++f.Healthy;break;case DeviceHealthStatus::Degraded:++f.Degraded;break;
        case DeviceHealthStatus::Unreliable:++f.Unreliable;break;case DeviceHealthStatus::Disconnected:++f.Disconnected;break;case DeviceHealthStatus::Unknown:break;}
    }
    f.Valid=true;return f;
}

} // namespace latebrake::controls
