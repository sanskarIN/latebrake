#pragma once

#include "Accessibility/PresentationAudit.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
struct PresentationEvidence final
{
    std::uint64_t sequence = 0;
    std::uint64_t previousDigest = 0;
    std::uint64_t digest = 0;
    PresentationAuditKind kind = PresentationAuditKind::InvalidFrame;
    double timestampSeconds = 0.0;
    std::uint64_t subject = 0;
    std::uint32_t detail = 0;

    bool Valid() const noexcept
    {
        return sequence > 0 &&
               digest != 0 &&
               std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0;
    }
};

inline std::uint64_t EvidenceMixByte(
    std::uint64_t hash,
    std::uint8_t value) noexcept
{
    hash ^= value;
    hash *= 1099511628211ull;
    return hash;
}

template <typename Integer>
inline std::uint64_t EvidenceMixInteger(
    std::uint64_t hash,
    Integer value) noexcept
{
    using Unsigned = std::make_unsigned_t<Integer>;
    auto bits = static_cast<Unsigned>(value);
    for (std::size_t i = 0; i < sizeof(Unsigned); ++i)
    {
        hash = EvidenceMixByte(
            hash,
            static_cast<std::uint8_t>(
                (bits >> (8u * i)) & static_cast<Unsigned>(0xffu)));
    }
    return hash;
}

inline std::uint64_t BuildPresentationEvidenceDigest(
    std::uint64_t sequence,
    std::uint64_t previousDigest,
    const PresentationAuditEvent& event) noexcept
{
    if (sequence == 0 || !event.Valid())
    {
        return 0;
    }
    std::uint64_t hash = 1469598103934665603ull;
    hash = EvidenceMixInteger(hash, sequence);
    hash = EvidenceMixInteger(hash, previousDigest);
    hash = EvidenceMixInteger(
        hash, static_cast<std::uint8_t>(event.kind));
    hash = EvidenceMixInteger(
        hash, std::bit_cast<std::uint64_t>(event.timestampSeconds));
    hash = EvidenceMixInteger(hash, event.subject);
    hash = EvidenceMixInteger(hash, event.detail);
    return hash == 0 ? 1 : hash;
}

class PresentationEvidenceChain final
{
public:
    static constexpr std::size_t Capacity = 128;

    void Reset() noexcept
    {
        values_ = {};
        count_ = 0;
        start_ = 0;
        nextSequence_ = 1;
        tailDigest_ = 0;
    }

    bool Append(const PresentationAuditEvent& event) noexcept
    {
        if (!event.Valid() ||
            nextSequence_ == 0)
        {
            return false;
        }
        PresentationEvidence value;
        value.sequence = nextSequence_;
        value.previousDigest = tailDigest_;
        value.kind = event.kind;
        value.timestampSeconds = event.timestampSeconds;
        value.subject = event.subject;
        value.detail = event.detail;
        value.digest = BuildPresentationEvidenceDigest(
            value.sequence, value.previousDigest, event);
        if (!value.Valid())
        {
            return false;
        }

        if (count_ < Capacity)
        {
            values_[(start_ + count_) % Capacity] = value;
            ++count_;
        }
        else
        {
            values_[start_] = value;
            start_ = (start_ + 1) % Capacity;
        }
        tailDigest_ = value.digest;
        ++nextSequence_;
        return true;
    }

    const PresentationEvidence* At(std::size_t index) const noexcept
    {
        return index < count_
            ? &values_[(start_ + index) % Capacity]
            : nullptr;
    }

    bool ValidateRetainedChain() const noexcept
    {
        if (count_ == 0)
        {
            return true;
        }
        for (std::size_t i = 0; i < count_; ++i)
        {
            const auto* value = At(i);
            if (!value || !value->Valid())
            {
                return false;
            }
            PresentationAuditEvent event{
                value->kind,
                value->timestampSeconds,
                value->subject,
                value->detail};
            if (BuildPresentationEvidenceDigest(
                    value->sequence,
                    value->previousDigest,
                    event) != value->digest)
            {
                return false;
            }
            if (i > 0)
            {
                const auto* previous = At(i - 1);
                if (!previous ||
                    value->sequence != previous->sequence + 1 ||
                    value->previousDigest != previous->digest)
                {
                    return false;
                }
            }
        }
        return true;
    }

    std::size_t Size() const noexcept { return count_; }
    std::uint64_t TailDigest() const noexcept { return tailDigest_; }

private:
    std::array<PresentationEvidence, Capacity> values_{};
    std::size_t start_ = 0;
    std::size_t count_ = 0;
    std::uint64_t nextSequence_ = 1;
    std::uint64_t tailDigest_ = 0;
};
} // namespace latebrake::accessibility
