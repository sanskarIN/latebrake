#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake
{
inline constexpr std::size_t MaximumAccessibleFocusItems = 64;

struct AccessibleFocusItem final
{
    std::uint64_t Id = 0;
    bool Enabled = true;
    bool Visible = true;
    bool Destructive = false;

    bool Focusable() const noexcept
    {
        return Id != 0 && Enabled && Visible;
    }
};

struct AccessibilityFocusReadout final
{
    std::uint64_t FocusedId = 0;
    std::size_t FocusedIndex = 0;
    std::size_t FocusableCount = 0;
    bool HasFocus = false;
};

class AccessibilityFocusNavigator final
{
public:
    void Reset() noexcept
    {
        Items = {};
        Count = 0;
        Focused = 0;
        HasFocused = false;
    }

    bool SetItems(
        const AccessibleFocusItem* items,
        std::size_t count) noexcept
    {
        if ((items == nullptr && count != 0) ||
            count > Items.size())
        {
            return false;
        }
        std::array<AccessibleFocusItem, MaximumAccessibleFocusItems> next{};
        for (std::size_t i = 0; i < count; ++i)
        {
            if (items[i].Id == 0)
            {
                return false;
            }
            for (std::size_t j = 0; j < i; ++j)
            {
                if (next[j].Id == items[i].Id)
                {
                    return false;
                }
            }
            next[i] = items[i];
        }

        const auto previousId = HasFocused ? Items[Focused].Id : 0;
        Items = next;
        Count = count;
        HasFocused = false;
        Focused = 0;

        if (previousId != 0)
        {
            for (std::size_t i = 0; i < Count; ++i)
            {
                if (Items[i].Id == previousId && Items[i].Focusable())
                {
                    Focused = i;
                    HasFocused = true;
                    return true;
                }
            }
        }
        return FocusFirst();
    }

    bool FocusFirst() noexcept
    {
        for (std::size_t i = 0; i < Count; ++i)
        {
            if (Items[i].Focusable())
            {
                Focused = i;
                HasFocused = true;
                return true;
            }
        }
        HasFocused = false;
        return false;
    }

    bool FocusId(std::uint64_t id) noexcept
    {
        if (id == 0)
        {
            return false;
        }
        for (std::size_t i = 0; i < Count; ++i)
        {
            if (Items[i].Id == id && Items[i].Focusable())
            {
                Focused = i;
                HasFocused = true;
                return true;
            }
        }
        return false;
    }

    bool Next(bool wrap = true) noexcept
    {
        return Step(1, wrap);
    }

    bool Previous(bool wrap = true) noexcept
    {
        return Step(-1, wrap);
    }

    AccessibilityFocusReadout Readout() const noexcept
    {
        AccessibilityFocusReadout out;
        out.HasFocus = HasFocused;
        if (HasFocused && Focused < Count)
        {
            out.FocusedId = Items[Focused].Id;
            out.FocusedIndex = Focused;
        }
        for (std::size_t i = 0; i < Count; ++i)
        {
            if (Items[i].Focusable())
            {
                ++out.FocusableCount;
            }
        }
        return out;
    }

private:
    bool Step(int direction, bool wrap) noexcept
    {
        if (!HasFocused || Count == 0 || (direction != 1 && direction != -1))
        {
            return false;
        }

        std::size_t index = Focused;
        for (std::size_t attempts = 0; attempts < Count; ++attempts)
        {
            if (direction > 0)
            {
                if (index + 1 >= Count)
                {
                    if (!wrap)
                    {
                        return false;
                    }
                    index = 0;
                }
                else
                {
                    ++index;
                }
            }
            else
            {
                if (index == 0)
                {
                    if (!wrap)
                    {
                        return false;
                    }
                    index = Count - 1;
                }
                else
                {
                    --index;
                }
            }

            if (Items[index].Focusable())
            {
                Focused = index;
                return true;
            }
        }
        return false;
    }

    std::array<AccessibleFocusItem, MaximumAccessibleFocusItems> Items{};
    std::size_t Count = 0;
    std::size_t Focused = 0;
    bool HasFocused = false;
};
} // namespace latebrake
