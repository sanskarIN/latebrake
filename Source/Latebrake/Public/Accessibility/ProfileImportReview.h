#pragma once

#include "Accessibility/ProfileCodec.h"
#include "Accessibility/ProfileComparison.h"
#include "Accessibility/ProfileValidation.h"

#include <cstdint>

namespace latebrake::accessibility
{
enum class ImportReviewCode : std::uint8_t
{
    Accepted,
    InvalidEnvelope,
    InvalidProfile,
    FutureVersion,
    ReplacesBindings,
    ChangesPreferredDevice,
    EnablesAssistance,
    ChangesMotionComfort,
};

struct ProfileImportReview final
{
    std::array<ImportReviewCode, 8> codes{};
    std::size_t count = 0;
    ControlProfile decoded{};
    ProfileComparison comparison{};
    bool canImport = false;
    bool requiresConfirmation = false;

    void Add(ImportReviewCode code) noexcept
    {
        if (count < codes.size())
        {
            codes[count++] = code;
        }
    }
};

inline ProfileImportReview ReviewProfileImport(
    const ProfileSnapshot& snapshot,
    const ControlProfile& current)
{
    ProfileImportReview review;
    if (!SnapshotEnvelopeValid(snapshot))
    {
        review.Add(ImportReviewCode::InvalidEnvelope);
        return review;
    }
    if (snapshot.header.schema > CurrentControlProfileVersion)
    {
        review.Add(ImportReviewCode::FutureVersion);
        return review;
    }
    if (!DecodeProfileSnapshot(snapshot, review.decoded))
    {
        review.Add(ImportReviewCode::InvalidProfile);
        return review;
    }
    review.comparison = CompareProfiles(current, review.decoded);
    if (!review.comparison.Equal())
    {
        for (std::size_t i = 0; i < review.comparison.count; ++i)
        {
            switch (review.comparison.differences[i].kind)
            {
                case ProfileDifferenceKind::BindingAdded:
                case ProfileDifferenceKind::BindingRemoved:
                case ProfileDifferenceKind::BindingChanged:
                    review.Add(ImportReviewCode::ReplacesBindings);
                    i = review.comparison.count;
                    break;
                default:
                    break;
            }
        }
        if (current.preferredDevice != review.decoded.preferredDevice)
        {
            review.Add(ImportReviewCode::ChangesPreferredDevice);
        }
        if ((current.assists.steering == AssistMode::Off &&
             review.decoded.assists.steering != AssistMode::Off) ||
            (current.assists.throttle == AssistMode::Off &&
             review.decoded.assists.throttle != AssistMode::Off) ||
            (current.assists.braking == AssistMode::Off &&
             review.decoded.assists.braking != AssistMode::Off))
        {
            review.Add(ImportReviewCode::EnablesAssistance);
        }
        if (current.motion.preset != review.decoded.motion.preset)
        {
            review.Add(ImportReviewCode::ChangesMotionComfort);
        }
        review.requiresConfirmation = true;
    }
    review.canImport = CanActivateProfile(review.decoded);
    if (review.canImport)
    {
        review.Add(ImportReviewCode::Accepted);
    }
    return review;
}
} // namespace latebrake::accessibility
