#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
enum class FocusDirection : std::uint8_t
{
    Up,
    Down,
    Left,
    Right,
};

struct FocusNode final
{
    std::uint16_t id = 0;
    std::uint16_t up = 0;
    std::uint16_t down = 0;
    std::uint16_t left = 0;
    std::uint16_t right = 0;
    bool enabled = true;
    bool visible = true;

    bool Valid() const noexcept
    {
        return id != 0;
    }
};

struct FocusValidation final
{
    bool valid = false;
    bool duplicateId = false;
    bool missingTarget = false;
    bool noEnabledNode = false;
    std::uint16_t problemNode = 0;
};

class MenuFocusGraph final
{
public:
    static constexpr std::size_t Capacity = 48;

    bool Add(FocusNode node) noexcept
    {
        if (!node.Valid() || count_ >= Capacity || Find(node.id))
        {
            return false;
        }
        nodes_[count_++] = node;
        return true;
    }

    bool SetEnabled(std::uint16_t id, bool enabled) noexcept
    {
        auto* node = FindMutable(id);
        if (!node)
        {
            return false;
        }
        node->enabled = enabled;
        return true;
    }

    bool SetVisible(std::uint16_t id, bool visible) noexcept
    {
        auto* node = FindMutable(id);
        if (!node)
        {
            return false;
        }
        node->visible = visible;
        return true;
    }

    const FocusNode* Find(std::uint16_t id) const noexcept
    {
        for (std::size_t i = 0; i < count_; ++i)
        {
            if (nodes_[i].id == id)
            {
                return &nodes_[i];
            }
        }
        return nullptr;
    }

    std::uint16_t FirstAvailable() const noexcept
    {
        for (std::size_t i = 0; i < count_; ++i)
        {
            if (Available(nodes_[i]))
            {
                return nodes_[i].id;
            }
        }
        return 0;
    }

    std::uint16_t Move(
        std::uint16_t current,
        FocusDirection direction) const noexcept
    {
        const auto* node = Find(current);
        if (!node || !Available(*node))
        {
            return FirstAvailable();
        }
        std::uint16_t next = 0;
        switch (direction)
        {
            case FocusDirection::Up: next = node->up; break;
            case FocusDirection::Down: next = node->down; break;
            case FocusDirection::Left: next = node->left; break;
            case FocusDirection::Right: next = node->right; break;
        }
        if (next == 0)
        {
            return current;
        }
        const auto* direct = Find(next);
        if (direct && Available(*direct))
        {
            return direct->id;
        }

        // Skip disabled/hidden nodes but bound the traversal so malformed
        // cycles cannot hang menu input.
        std::uint16_t cursor = next;
        for (std::size_t step = 0; step < count_; ++step)
        {
            const auto* candidate = Find(cursor);
            if (!candidate)
            {
                return current;
            }
            if (Available(*candidate))
            {
                return candidate->id;
            }
            switch (direction)
            {
                case FocusDirection::Up: cursor = candidate->up; break;
                case FocusDirection::Down: cursor = candidate->down; break;
                case FocusDirection::Left: cursor = candidate->left; break;
                case FocusDirection::Right: cursor = candidate->right; break;
            }
            if (cursor == 0 || cursor == current)
            {
                break;
            }
        }
        return current;
    }

    FocusValidation Validate() const noexcept
    {
        FocusValidation result;
        if (count_ == 0)
        {
            result.noEnabledNode = true;
            return result;
        }
        bool anyAvailable = false;
        for (std::size_t i = 0; i < count_; ++i)
        {
            const auto& node = nodes_[i];
            if (!node.Valid())
            {
                result.problemNode = node.id;
                return result;
            }
            if (Available(node))
            {
                anyAvailable = true;
            }
            for (std::size_t j = i + 1; j < count_; ++j)
            {
                if (nodes_[j].id == node.id)
                {
                    result.duplicateId = true;
                    result.problemNode = node.id;
                    return result;
                }
            }
            for (auto target : {node.up, node.down, node.left, node.right})
            {
                if (target != 0 && !Find(target))
                {
                    result.missingTarget = true;
                    result.problemNode = node.id;
                    return result;
                }
            }
        }
        if (!anyAvailable)
        {
            result.noEnabledNode = true;
            return result;
        }
        result.valid = true;
        return result;
    }

    std::size_t Size() const noexcept { return count_; }

private:
    static bool Available(const FocusNode& node) noexcept
    {
        return node.enabled && node.visible;
    }

    FocusNode* FindMutable(std::uint16_t id) noexcept
    {
        for (std::size_t i = 0; i < count_; ++i)
        {
            if (nodes_[i].id == id)
            {
                return &nodes_[i];
            }
        }
        return nullptr;
    }

    std::array<FocusNode, Capacity> nodes_{};
    std::size_t count_ = 0;
};

class FocusMemory final
{
public:
    static constexpr std::size_t Capacity = 16;

    bool Remember(std::uint16_t page, std::uint16_t node) noexcept
    {
        if (page == 0 || node == 0)
        {
            return false;
        }
        for (std::size_t i = 0; i < count_; ++i)
        {
            if (entries_[i].page == page)
            {
                entries_[i].node = node;
                return true;
            }
        }
        if (count_ < Capacity)
        {
            entries_[count_++] = {page, node};
            return true;
        }
        for (std::size_t i = 1; i < Capacity; ++i)
        {
            entries_[i - 1] = entries_[i];
        }
        entries_[Capacity - 1] = {page, node};
        return true;
    }

    std::uint16_t Restore(
        std::uint16_t page,
        const MenuFocusGraph& graph) const noexcept
    {
        for (std::size_t i = count_; i > 0; --i)
        {
            const auto& entry = entries_[i - 1];
            if (entry.page == page)
            {
                const auto* node = graph.Find(entry.node);
                if (node && node->enabled && node->visible)
                {
                    return node->id;
                }
                break;
            }
        }
        return graph.FirstAvailable();
    }

private:
    struct Entry final
    {
        std::uint16_t page = 0;
        std::uint16_t node = 0;
    };
    std::array<Entry, Capacity> entries_{};
    std::size_t count_ = 0;
};
} // namespace latebrake::accessibility
