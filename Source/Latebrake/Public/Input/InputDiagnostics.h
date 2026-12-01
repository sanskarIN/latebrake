#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake
{
enum class InputDiagnosticEvent : std::uint8_t
{
    AcceptedRawEvent,
    RejectedRawEvent,
    AcceptedIntent,
    RejectedIntent,
    DeviceSwitch,
    DeviceDisconnect,
    FocusLoss,
    FocusRestore,
    BindingConflict,
    CalibrationReject,
    ProfileDecodeReject,
    MenuRepeat,
    Count
};

inline constexpr std::size_t InputDiagnosticEventCount =
    static_cast<std::size_t>(InputDiagnosticEvent::Count);

struct InputDiagnosticSnapshot final
{
    std::array<std::uint64_t, InputDiagnosticEventCount> Counts{};
    std::uint64_t Revision = 0;

    std::uint64_t Count(InputDiagnosticEvent event) const noexcept
    {
        const auto index = static_cast<std::size_t>(event);
        return index < Counts.size() ? Counts[index] : 0;
    }
};

class InputDiagnostics final
{
public:
    void Reset() noexcept
    {
        State = {};
    }

    void Record(InputDiagnosticEvent event) noexcept
    {
        const auto index = static_cast<std::size_t>(event);
        if (index >= State.Counts.size())
        {
            return;
        }
        if (State.Counts[index] != std::numeric_limits<std::uint64_t>::max())
        {
            ++State.Counts[index];
        }
        if (State.Revision != std::numeric_limits<std::uint64_t>::max())
        {
            ++State.Revision;
        }
    }

    void RecordMany(
        InputDiagnosticEvent event, std::uint64_t amount) noexcept
    {
        const auto index = static_cast<std::size_t>(event);
        if (index >= State.Counts.size() || amount == 0)
        {
            return;
        }
        const auto remaining =
            std::numeric_limits<std::uint64_t>::max() - State.Counts[index];
        State.Counts[index] += amount > remaining ? remaining : amount;
        if (State.Revision != std::numeric_limits<std::uint64_t>::max())
        {
            ++State.Revision;
        }
    }

    InputDiagnosticSnapshot Read() const noexcept
    {
        return State;
    }

private:
    InputDiagnosticSnapshot State{};
};
} // namespace latebrake
