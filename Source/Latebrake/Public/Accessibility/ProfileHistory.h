#pragma once

#include "Accessibility/ControlProfile.h"
#include "Accessibility/ProfileValidation.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
class ProfileHistory final
{
public:
    static constexpr std::size_t Capacity = 16;

    bool Reset(const ControlProfile& profile)
    {
        if (!CanActivateProfile(profile))
        {
            return false;
        }
        current_ = profile;
        undo_ = {};
        redo_ = {};
        undoCount_ = 0;
        redoCount_ = 0;
        initialized_ = true;
        return true;
    }

    bool Initialized() const noexcept { return initialized_; }

    const ControlProfile* Current() const noexcept
    {
        return initialized_ ? &current_ : nullptr;
    }

    bool Commit(const ControlProfile& next)
    {
        if (!initialized_ ||
            !CanActivateProfile(next) ||
            next.revision <= current_.revision)
        {
            return false;
        }
        Push(undo_, undoCount_, current_);
        current_ = next;
        redo_ = {};
        redoCount_ = 0;
        return true;
    }

    bool CanUndo() const noexcept
    {
        return initialized_ && undoCount_ > 0;
    }

    bool CanRedo() const noexcept
    {
        return initialized_ && redoCount_ > 0;
    }

    bool Undo()
    {
        if (!CanUndo())
        {
            return false;
        }
        const auto candidate = undo_[undoCount_ - 1];
        if (!CanActivateProfile(candidate))
        {
            return false;
        }
        Push(redo_, redoCount_, current_);
        --undoCount_;
        current_ = candidate;
        return true;
    }

    bool Redo()
    {
        if (!CanRedo())
        {
            return false;
        }
        const auto candidate = redo_[redoCount_ - 1];
        if (!CanActivateProfile(candidate))
        {
            return false;
        }
        Push(undo_, undoCount_, current_);
        --redoCount_;
        current_ = candidate;
        return true;
    }

    std::size_t UndoDepth() const noexcept { return undoCount_; }
    std::size_t RedoDepth() const noexcept { return redoCount_; }

private:
    static void Push(
        std::array<ControlProfile, Capacity>& values,
        std::size_t& count,
        const ControlProfile& value)
    {
        if (count < Capacity)
        {
            values[count++] = value;
            return;
        }
        for (std::size_t i = 1; i < Capacity; ++i)
        {
            values[i - 1] = values[i];
        }
        values[Capacity - 1] = value;
    }

    ControlProfile current_{};
    std::array<ControlProfile, Capacity> undo_{};
    std::array<ControlProfile, Capacity> redo_{};
    std::size_t undoCount_ = 0;
    std::size_t redoCount_ = 0;
    bool initialized_ = false;
};
} // namespace latebrake::accessibility
