#pragma once

#include "Controls/ControlInputJournal.h"
#include "Controls/ControlProfileShareCode.h"
#include "Controls/ControlSessionTrace.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace latebrake::controls
{
inline constexpr std::size_t ControlEvidenceCapacity = 1024;
inline constexpr std::uint32_t ControlEvidenceSchemaVersion = 1;

struct ControlEvidenceRecord final
{
    std::uint64_t Sequence = 0;
    DeviceId Device{};
    PhysicalControl Control{};
    ControlAction Action = ControlAction::None;
    InputEdge Edge = InputEdge::None;
    ArbitrationReason Reason = ArbitrationReason::None;
    double InputClockSeconds = 0.0;
    double OutputValue = 0.0;
    bool Accepted = false;
    bool Consumed = false;
    bool IssuesEngineCommand = false;
    bool AwardsRaceProgress = false;
    std::uint64_t RecordHash = 0;
    bool Valid = false;

    [[nodiscard]] bool SafeObserverRecord() const noexcept
    {
        return Valid && !IssuesEngineCommand && !AwardsRaceProgress;
    }
};

struct ControlEvidenceHeader final
{
    std::uint32_t SchemaVersion = ControlEvidenceSchemaVersion;
    std::uint64_t ProfileFingerprint = 0;
    std::uint64_t ProfileRevision = 0;
    std::uint64_t ContentRevision = 0;
    std::uint64_t FirstSequence = 0;
    std::uint64_t LastSequence = 0;
    double FirstClockSeconds = 0.0;
    double LastClockSeconds = 0.0;
    std::size_t RecordCount = 0;
    std::uint64_t ArchiveHash = 0;
    bool ContainsPersonalText = false;
    bool ContainsNetworkIdentity = false;
    bool ReadOnlyEvidence = true;
    bool Valid = false;
};

struct ControlEvidenceReview final
{
    std::size_t Records = 0;
    std::size_t Accepted = 0;
    std::size_t Rejected = 0;
    std::size_t Consumed = 0;
    std::size_t Analog = 0;
    std::size_t Digital = 0;
    std::size_t DrivingActions = 0;
    std::size_t MenuActions = 0;
    std::size_t GlobalActions = 0;
    std::uint64_t DeviceSwitches = 0;
    std::uint64_t SequenceGaps = 0;
    double DurationSeconds = 0.0;
    double MeanAbsoluteOutput = 0.0;
    double MaximumAbsoluteOutput = 0.0;
    bool ClockMonotonic = false;
    bool SequenceMonotonic = false;
    bool HashChainValid = false;
    bool ReadOnly = false;
    bool Valid = false;
};

struct ControlEvidenceReplayFrame final
{
    std::size_t RecordIndex = 0;
    std::uint64_t Sequence = 0;
    ControlAction Action = ControlAction::None;
    DeviceId Device{};
    double OutputValue = 0.0;
    double SourceClockSeconds = 0.0;
    bool Accepted = false;
    bool Consumed = false;
    bool IssuesEngineCommand = false;
    bool AwardsRaceProgress = false;
    bool Valid = false;
};

inline std::uint64_t MixControlEvidence(std::uint64_t hash,
                                        std::uint64_t value) noexcept
{
    hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2);
    hash ^= hash >> 30;
    hash *= 0xbf58476d1ce4e5b9ull;
    hash ^= hash >> 27;
    hash *= 0x94d049bb133111ebull;
    hash ^= hash >> 31;
    return hash;
}

inline std::uint64_t EvidenceDoubleBits(double value) noexcept
{
    if (!Finite(value)) return 0;
    union Bits
    {
        double DoubleValue;
        std::uint64_t IntegerValue;
    } bits{value};
    return bits.IntegerValue;
}

inline std::uint64_t HashEvidenceRecord(const ControlEvidenceRecord& record,
                                        std::uint64_t previousHash) noexcept
{
    if (!record.Device.Valid() || !record.Control.Valid() ||
        record.Action <= ControlAction::None || record.Action >= ControlAction::Count ||
        record.Edge == InputEdge::None || record.Sequence == 0 ||
        !Finite(record.InputClockSeconds) || record.InputClockSeconds < 0.0 ||
        !Finite(record.OutputValue))
        return 0;
    std::uint64_t hash = previousHash == 0 ? 0x4c425f434f4e5452ull : previousHash;
    hash = MixControlEvidence(hash, record.Sequence);
    hash = MixControlEvidence(hash, static_cast<std::uint64_t>(record.Device.Kind));
    hash = MixControlEvidence(hash, record.Device.StableId);
    hash = MixControlEvidence(hash, record.Device.Generation);
    hash = MixControlEvidence(hash, static_cast<std::uint64_t>(record.Control.Kind));
    hash = MixControlEvidence(hash, record.Control.Code);
    hash = MixControlEvidence(hash, static_cast<std::uint64_t>(
        static_cast<std::int64_t>(record.Control.Direction) + 2));
    hash = MixControlEvidence(hash, static_cast<std::uint64_t>(record.Control.Device));
    hash = MixControlEvidence(hash, static_cast<std::uint64_t>(record.Action));
    hash = MixControlEvidence(hash, static_cast<std::uint64_t>(record.Edge));
    hash = MixControlEvidence(hash, static_cast<std::uint64_t>(record.Reason));
    hash = MixControlEvidence(hash, EvidenceDoubleBits(record.InputClockSeconds));
    hash = MixControlEvidence(hash, EvidenceDoubleBits(record.OutputValue));
    hash = MixControlEvidence(hash, record.Accepted ? 1u : 0u);
    hash = MixControlEvidence(hash, record.Consumed ? 1u : 0u);
    hash = MixControlEvidence(hash, record.IssuesEngineCommand ? 1u : 0u);
    hash = MixControlEvidence(hash, record.AwardsRaceProgress ? 1u : 0u);
    return hash;
}

inline ControlEvidenceRecord BuildEvidenceRecord(const JournalEntry& entry,
                                                  std::uint64_t previousHash) noexcept
{
    ControlEvidenceRecord record;
    if (!entry.Valid || !entry.Sample.Valid() ||
        entry.Action <= ControlAction::None || entry.Action >= ControlAction::Count ||
        !Finite(entry.OutputValue))
        return record;
    record.Sequence = entry.Sample.Sequence;
    record.Device = entry.Sample.Device;
    record.Control = entry.Sample.Control;
    record.Action = entry.Action;
    record.Edge = entry.Sample.Edge;
    record.Reason = entry.Reason;
    record.InputClockSeconds = entry.Sample.ClockSeconds;
    record.OutputValue = entry.OutputValue;
    record.Accepted = entry.Accepted;
    record.Consumed = entry.Consumed;
    record.IssuesEngineCommand = false;
    record.AwardsRaceProgress = false;
    record.RecordHash = HashEvidenceRecord(record, previousHash);
    record.Valid = record.RecordHash != 0;
    return record;
}

class ControlEvidenceArchive final
{
public:
    void Reset() noexcept
    {
        Records_ = {};
        Count_ = 0;
        Header_ = {};
        Rejected_ = 0;
    }

    [[nodiscard]] bool Capture(const InputJournal& journal,
                               const PersistedControlProfile& profile) noexcept
    {
        Reset();
        if (!profile.Valid() || journal.Size() == 0 ||
            journal.Size() > ControlEvidenceCapacity)
            return false;
        const auto share = BuildProfileShareCode(profile);
        if (!share.Valid) return false;
        std::uint64_t chain = 0;
        for (std::size_t i = 0; i < journal.Size(); ++i)
        {
            const auto* entry = journal.OldestFirst(i);
            if (!entry || !entry->Valid)
            {
                ++Rejected_;
                Reset();
                return false;
            }
            auto record = BuildEvidenceRecord(*entry, chain);
            if (!record.Valid || !record.SafeObserverRecord())
            {
                ++Rejected_;
                Reset();
                return false;
            }
            if (Count_ > 0)
            {
                const auto& previous = Records_[Count_ - 1];
                if (record.InputClockSeconds < previous.InputClockSeconds ||
                    (record.Device == previous.Device && record.Sequence <= previous.Sequence))
                {
                    ++Rejected_;
                    Reset();
                    return false;
                }
            }
            chain = record.RecordHash;
            Records_[Count_++] = record;
        }
        if (Count_ == 0) return false;
        Header_.ProfileFingerprint = share.Fingerprint;
        Header_.ProfileRevision = profile.Identity.Revision;
        Header_.ContentRevision = profile.ContentRevision;
        Header_.FirstSequence = Records_[0].Sequence;
        Header_.LastSequence = Records_[Count_ - 1].Sequence;
        Header_.FirstClockSeconds = Records_[0].InputClockSeconds;
        Header_.LastClockSeconds = Records_[Count_ - 1].InputClockSeconds;
        Header_.RecordCount = Count_;
        Header_.ArchiveHash = chain;
        Header_.ContainsPersonalText = false;
        Header_.ContainsNetworkIdentity = false;
        Header_.ReadOnlyEvidence = true;
        Header_.Valid = ValidateHeader();
        return Header_.Valid;
    }

    [[nodiscard]] const ControlEvidenceRecord* At(std::size_t index) const noexcept
    {
        return index < Count_ ? &Records_[index] : nullptr;
    }

    [[nodiscard]] std::size_t Size() const noexcept { return Count_; }
    [[nodiscard]] std::uint64_t Rejected() const noexcept { return Rejected_; }
    [[nodiscard]] const ControlEvidenceHeader& Header() const noexcept { return Header_; }

    [[nodiscard]] bool Verify() const noexcept
    {
        if (!ValidateHeader()) return false;
        std::uint64_t chain = 0;
        for (std::size_t i = 0; i < Count_; ++i)
        {
            const auto& record = Records_[i];
            if (!record.Valid || !record.SafeObserverRecord()) return false;
            const auto expected = HashEvidenceRecord(record, chain);
            if (expected == 0 || expected != record.RecordHash) return false;
            if (i > 0)
            {
                const auto& previous = Records_[i - 1];
                if (record.InputClockSeconds < previous.InputClockSeconds) return false;
                if (record.Device == previous.Device && record.Sequence <= previous.Sequence)
                    return false;
            }
            chain = record.RecordHash;
        }
        return chain == Header_.ArchiveHash;
    }

    [[nodiscard]] std::optional<std::size_t> FindSequence(DeviceId device,
                                                           std::uint64_t sequence) const noexcept
    {
        if (!device.Valid() || sequence == 0) return std::nullopt;
        for (std::size_t i = 0; i < Count_; ++i)
            if (Records_[i].Device == device && Records_[i].Sequence == sequence)
                return i;
        return std::nullopt;
    }

    [[nodiscard]] std::optional<std::size_t> FindAtOrAfterClock(double clockSeconds) const noexcept
    {
        if (!Finite(clockSeconds) || clockSeconds < 0.0 || Count_ == 0) return std::nullopt;
        const auto* begin = Records_.data();
        const auto* end = begin + static_cast<std::ptrdiff_t>(Count_);
        const auto* it = std::lower_bound(begin, end, clockSeconds,
            [](const ControlEvidenceRecord& record, double clock)
            {
                return record.InputClockSeconds < clock;
            });
        if (it == end) return std::nullopt;
        return static_cast<std::size_t>(it - begin);
    }

private:
    [[nodiscard]] bool ValidateHeader() const noexcept
    {
        return Header_.SchemaVersion == ControlEvidenceSchemaVersion &&
               Header_.ProfileFingerprint != 0 && Header_.ProfileRevision != 0 &&
               Header_.ContentRevision != 0 && Header_.RecordCount == Count_ &&
               Count_ > 0 && Header_.FirstSequence != 0 && Header_.LastSequence != 0 &&
               Finite(Header_.FirstClockSeconds) && Finite(Header_.LastClockSeconds) &&
               Header_.FirstClockSeconds >= 0.0 &&
               Header_.LastClockSeconds >= Header_.FirstClockSeconds &&
               Header_.ArchiveHash != 0 && !Header_.ContainsPersonalText &&
               !Header_.ContainsNetworkIdentity && Header_.ReadOnlyEvidence;
    }

    std::array<ControlEvidenceRecord, ControlEvidenceCapacity> Records_{};
    std::size_t Count_ = 0;
    ControlEvidenceHeader Header_{};
    std::uint64_t Rejected_ = 0;
};

inline ControlEvidenceReview ReviewControlEvidence(const ControlEvidenceArchive& archive) noexcept
{
    ControlEvidenceReview review;
    if (!archive.Verify() || archive.Size() == 0) return review;
    double magnitudeSum = 0.0;
    DeviceId lastDevice{};
    std::uint64_t priorSequence = 0;
    DeviceId priorSequenceDevice{};
    double priorClock = -1.0;
    bool clockMonotonic = true;
    bool sequenceMonotonic = true;
    for (std::size_t i = 0; i < archive.Size(); ++i)
    {
        const auto* record = archive.At(i);
        if (!record || !record->SafeObserverRecord()) return {};
        ++review.Records;
        review.Accepted += record->Accepted ? 1u : 0u;
        review.Rejected += record->Accepted ? 0u : 1u;
        review.Consumed += record->Consumed ? 1u : 0u;
        if (record->Control.IsAxis()) ++review.Analog;
        else ++review.Digital;
        switch (DefaultLayer(record->Action))
        {
        case BindingLayer::Driving: ++review.DrivingActions; break;
        case BindingLayer::Menu:
        case BindingLayer::Garage:
        case BindingLayer::Replay: ++review.MenuActions; break;
        case BindingLayer::Global: ++review.GlobalActions; break;
        }
        const double magnitude = std::abs(record->OutputValue);
        magnitudeSum += magnitude;
        review.MaximumAbsoluteOutput = std::max(review.MaximumAbsoluteOutput, magnitude);
        if (lastDevice.Valid() && record->Device != lastDevice) ++review.DeviceSwitches;
        lastDevice = record->Device;
        if (priorClock >= 0.0 && record->InputClockSeconds < priorClock) clockMonotonic = false;
        priorClock = record->InputClockSeconds;
        if (priorSequenceDevice == record->Device && priorSequence != 0)
        {
            if (record->Sequence <= priorSequence) sequenceMonotonic = false;
            else if (record->Sequence > priorSequence + 1)
                review.SequenceGaps += record->Sequence - priorSequence - 1;
        }
        priorSequenceDevice = record->Device;
        priorSequence = record->Sequence;
    }
    const auto& header = archive.Header();
    review.DurationSeconds = header.LastClockSeconds - header.FirstClockSeconds;
    review.MeanAbsoluteOutput = magnitudeSum / static_cast<double>(review.Records);
    review.ClockMonotonic = clockMonotonic;
    review.SequenceMonotonic = sequenceMonotonic;
    review.HashChainValid = archive.Verify();
    review.ReadOnly = header.ReadOnlyEvidence && !header.ContainsPersonalText &&
                      !header.ContainsNetworkIdentity;
    review.Valid = review.Records == header.RecordCount &&
                   review.Accepted + review.Rejected == review.Records &&
                   Finite(review.DurationSeconds) && review.DurationSeconds >= 0.0 &&
                   Finite(review.MeanAbsoluteOutput) && Finite(review.MaximumAbsoluteOutput) &&
                   review.ClockMonotonic && review.SequenceMonotonic &&
                   review.HashChainValid && review.ReadOnly;
    return review;
}

class ControlEvidenceCursor final
{
public:
    [[nodiscard]] bool Attach(const ControlEvidenceArchive& archive) noexcept
    {
        if (!archive.Verify())
        {
            Archive_ = nullptr;
            Index_ = 0;
            return false;
        }
        Archive_ = &archive;
        Index_ = 0;
        return true;
    }

    void Detach() noexcept
    {
        Archive_ = nullptr;
        Index_ = 0;
    }

    [[nodiscard]] bool Attached() const noexcept { return Archive_ != nullptr; }
    [[nodiscard]] std::size_t Index() const noexcept { return Index_; }

    [[nodiscard]] const ControlEvidenceRecord* Current() const noexcept
    {
        return Archive_ ? Archive_->At(Index_) : nullptr;
    }

    [[nodiscard]] bool Next() noexcept
    {
        if (!Archive_ || Index_ + 1 >= Archive_->Size()) return false;
        ++Index_;
        return true;
    }

    [[nodiscard]] bool Previous() noexcept
    {
        if (!Archive_ || Index_ == 0) return false;
        --Index_;
        return true;
    }

    [[nodiscard]] bool SeekIndex(std::size_t index) noexcept
    {
        if (!Archive_ || index >= Archive_->Size()) return false;
        Index_ = index;
        return true;
    }

    [[nodiscard]] bool SeekClock(double clockSeconds) noexcept
    {
        if (!Archive_) return false;
        const auto index = Archive_->FindAtOrAfterClock(clockSeconds);
        if (!index) return false;
        Index_ = *index;
        return true;
    }

    [[nodiscard]] bool SeekSequence(DeviceId device, std::uint64_t sequence) noexcept
    {
        if (!Archive_) return false;
        const auto index = Archive_->FindSequence(device, sequence);
        if (!index) return false;
        Index_ = *index;
        return true;
    }

    [[nodiscard]] ControlEvidenceReplayFrame Replay() const noexcept
    {
        ControlEvidenceReplayFrame frame;
        const auto* record = Current();
        if (!record || !record->SafeObserverRecord()) return frame;
        frame.RecordIndex = Index_;
        frame.Sequence = record->Sequence;
        frame.Action = record->Action;
        frame.Device = record->Device;
        frame.OutputValue = record->OutputValue;
        frame.SourceClockSeconds = record->InputClockSeconds;
        frame.Accepted = record->Accepted;
        frame.Consumed = record->Consumed;
        frame.IssuesEngineCommand = false;
        frame.AwardsRaceProgress = false;
        frame.Valid = true;
        return frame;
    }

private:
    const ControlEvidenceArchive* Archive_ = nullptr;
    std::size_t Index_ = 0;
};

inline bool EvidenceSafeToPersist(const ControlEvidenceArchive& archive) noexcept
{
    const auto& header = archive.Header();
    return archive.Verify() && header.Valid && header.ReadOnlyEvidence &&
           !header.ContainsPersonalText && !header.ContainsNetworkIdentity;
}

} // namespace latebrake::controls
