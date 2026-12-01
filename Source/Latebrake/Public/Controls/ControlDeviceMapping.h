#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace latebrake::controls
{
inline constexpr std::size_t MaximumDeviceMappings=64;

struct DeviceControlMapping final
{
    DeviceKind Device=DeviceKind::Unknown;
    BindingKind PhysicalKind=BindingKind::None;
    std::uint16_t PhysicalCode=0;
    std::int8_t Direction=0;
    std::uint16_t CanonicalCode=0;
    bool Inverted=false;
    bool Enabled=true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Device!=DeviceKind::Unknown&&PhysicalKind!=BindingKind::None&&
               Direction>=-1&&Direction<=1&&CanonicalCode!=0;
    }
};

struct DeviceMappingTable final
{
    std::array<DeviceControlMapping,MaximumDeviceMappings> Entries{};
    std::size_t Count=0;
    std::uint64_t Revision=1;

    [[nodiscard]] bool Add(DeviceControlMapping mapping) noexcept
    {
        if(!mapping.Valid()||Count>=Entries.size())return false;
        for(std::size_t i=0;i<Count;++i)
            if(Entries[i].Device==mapping.Device&&Entries[i].PhysicalKind==mapping.PhysicalKind&&
               Entries[i].PhysicalCode==mapping.PhysicalCode&&Entries[i].Direction==mapping.Direction)return false;
        Entries[Count++]=mapping;++Revision;return true;
    }

    [[nodiscard]] const DeviceControlMapping* Find(const PhysicalControl& control) const noexcept
    {
        if(!control.Valid())return nullptr;
        for(std::size_t i=0;i<Count;++i)
        {
            const auto& e=Entries[i];
            if(e.Enabled&&e.Device==control.Device&&e.PhysicalKind==control.Kind&&
               e.PhysicalCode==control.Code&&e.Direction==control.Direction)return &e;
        }
        return nullptr;
    }
};

inline std::optional<PhysicalControl> CanonicalizeControl(const PhysicalControl& source,
                                                          const DeviceMappingTable& table) noexcept
{
    const auto* mapping=table.Find(source);if(!mapping)return source.Valid()?std::optional<PhysicalControl>{source}:std::nullopt;
    PhysicalControl result=source;result.Code=mapping->CanonicalCode;
    if(mapping->Inverted&&result.Direction!=0)result.Direction=static_cast<std::int8_t>(-result.Direction);
    return result.Valid()?std::optional<PhysicalControl>{result}:std::nullopt;
}

inline DeviceMappingTable StandardDeviceMappings()
{
    DeviceMappingTable table;
    for(std::uint16_t i=1;i<=16;++i)
    {
        (void)table.Add({DeviceKind::Gamepad,BindingKind::GamepadButton,i,0,i,false,true});
        (void)table.Add({DeviceKind::SteeringWheel,BindingKind::WheelButton,i,0,i,false,true});
    }
    for(std::uint16_t i=1;i<=8;++i)
    {
        (void)table.Add({DeviceKind::Gamepad,BindingKind::GamepadAxis,i,1,i,false,true});
        (void)table.Add({DeviceKind::Gamepad,BindingKind::GamepadAxis,i,-1,i,false,true});
        (void)table.Add({DeviceKind::SteeringWheel,BindingKind::WheelAxis,i,1,i,false,true});
        (void)table.Add({DeviceKind::SteeringWheel,BindingKind::WheelAxis,i,-1,i,false,true});
    }
    return table;
}

} // namespace latebrake::controls
