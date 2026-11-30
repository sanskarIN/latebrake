#pragma once

#include "Controls/ControlProfilePersistence.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace latebrake::controls
{
inline constexpr std::size_t ProfileBackupCapacity = 8;

struct ProfileBackupEntry final
{
    std::uint64_t Revision = 0;
    std::uint64_t Fingerprint = 0;
    std::string Serialized{};
    double CreatedAtSeconds = 0.0;
    bool Valid = false;
};

class ProfileBackupRing final
{
public:
    void Reset() noexcept
    {
        Entries_ = {};
        Count_ = 0;
        Next_ = 0;
        Total_ = 0;
    }

    [[nodiscard]] bool Capture(const PersistedControlProfile& profile,
                               double clockSeconds)
    {
        if (!profile.Valid() || !Finite(clockSeconds) || clockSeconds < 0.0) return false;
        const auto serialized = SerializeProfile(profile);
        if (serialized.empty() || serialized.size() > MaximumSerializedProfileBytes) return false;
        ProfileBackupEntry entry;
        entry.Revision = profile.ContentRevision;
        entry.Fingerprint = ProfileHash64(serialized);
        entry.Serialized = serialized;
        entry.CreatedAtSeconds = clockSeconds;
        entry.Valid = true;
        Entries_[Next_] = std::move(entry);
        Next_ = (Next_ + 1) % ProfileBackupCapacity;
        Count_ = std::min(Count_ + 1, ProfileBackupCapacity);
        ++Total_;
        return true;
    }

    [[nodiscard]] const ProfileBackupEntry* Newest(std::size_t offset = 0) const noexcept
    {
        if (offset >= Count_) return nullptr;
        const auto index = (Next_ + ProfileBackupCapacity - 1 - offset) % ProfileBackupCapacity;
        return &Entries_[index];
    }

    [[nodiscard]] ProfileLoadResult Restore(std::size_t offset = 0) const
    {
        const auto* entry = Newest(offset);
        if (!entry || !entry->Valid) return {};
        auto result = ParseProfile(entry->Serialized);
        if (!result.Valid || ProfileHash64(entry->Serialized) != entry->Fingerprint)
        {
            result.Valid = false;
            result.Fault = ProfileLoadFault::ChecksumMismatch;
        }
        return result;
    }

    [[nodiscard]] std::size_t Size() const noexcept { return Count_; }
    [[nodiscard]] std::uint64_t Total() const noexcept { return Total_; }

private:
    std::array<ProfileBackupEntry, ProfileBackupCapacity> Entries_{};
    std::size_t Count_ = 0;
    std::size_t Next_ = 0;
    std::uint64_t Total_ = 0;
};

} // namespace latebrake::controls
