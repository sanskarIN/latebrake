#pragma once

#include "Input/ControlProfileValidation.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>

namespace latebrake
{
inline constexpr std::size_t ControlProfileHistoryDepth = 12;

class ControlProfileHistory final
{
public:
    ControlProfileHistory() noexcept = default;
    ControlProfileHistory(const ControlProfileHistory&) = delete;
    ControlProfileHistory& operator=(const ControlProfileHistory&) = delete;
    ControlProfileHistory(ControlProfileHistory&&) noexcept = default;
    ControlProfileHistory& operator=(ControlProfileHistory&&) noexcept = default;

    void Reset() noexcept
    {
        Current = {};
        UndoStore.reset();
        RedoStore.reset();
        UndoCountValue = 0;
        RedoCountValue = 0;
        Bound = false;
    }

    bool Bind(
        const ControlProfile& profile,
        ControlProfileValidationPolicy policy = {}) noexcept
    {
        if (!ValidateControlProfile(profile, policy).Valid())
        {
            return false;
        }
        Reset();
        Current = profile;
        Bound = true;
        return true;
    }

    const ControlProfile* Read() const noexcept
    {
        return Bound ? &Current : nullptr;
    }

    std::size_t UndoCount() const noexcept { return UndoCountValue; }
    std::size_t RedoCount() const noexcept { return RedoCountValue; }

    bool Commit(
        const ControlProfile& profile,
        ControlProfileValidationPolicy policy = {}) noexcept
    {
        if (!Bound || !SameControlProfileIdentity(Current, profile) ||
            profile.Revision <= Current.Revision ||
            !ValidateControlProfile(profile, policy).Valid())
        {
            return false;
        }
        if (!Push(UndoStore, UndoCountValue, Current))
        {
            return false;
        }
        Current = profile;
        RedoStore.reset();
        RedoCountValue = 0;
        return true;
    }

    bool Undo(
        ControlProfileValidationPolicy policy = {}) noexcept
    {
        if (!Bound || UndoCountValue == 0 || !UndoStore)
        {
            return false;
        }
        const auto candidate = (*UndoStore)[UndoCountValue - 1];
        if (!ValidateControlProfile(candidate, policy).Valid())
        {
            return false;
        }
        if (!Push(RedoStore, RedoCountValue, Current))
        {
            return false;
        }
        --UndoCountValue;
        Current = candidate;
        return true;
    }

    bool Redo(
        ControlProfileValidationPolicy policy = {}) noexcept
    {
        if (!Bound || RedoCountValue == 0 || !RedoStore)
        {
            return false;
        }
        const auto candidate = (*RedoStore)[RedoCountValue - 1];
        if (!ValidateControlProfile(candidate, policy).Valid())
        {
            return false;
        }
        if (!Push(UndoStore, UndoCountValue, Current))
        {
            return false;
        }
        --RedoCountValue;
        Current = candidate;
        return true;
    }

private:
    using Store = std::array<ControlProfile, ControlProfileHistoryDepth>;

    static bool Push(
        std::unique_ptr<Store>& store,
        std::size_t& count,
        const ControlProfile& profile) noexcept
    {
        if (!store)
        {
            store.reset(new (std::nothrow) Store{});
            if (!store)
            {
                return false;
            }
        }
        if (count < ControlProfileHistoryDepth)
        {
            (*store)[count++] = profile;
            return true;
        }

        for (std::size_t i = 1; i < ControlProfileHistoryDepth; ++i)
        {
            (*store)[i - 1] = (*store)[i];
        }
        (*store)[ControlProfileHistoryDepth - 1] = profile;
        return true;
    }

    ControlProfile Current{};
    std::unique_ptr<Store> UndoStore{};
    std::unique_ptr<Store> RedoStore{};
    std::size_t UndoCountValue = 0;
    std::size_t RedoCountValue = 0;
    bool Bound = false;
};
} // namespace latebrake
