#pragma once
#include "ReplayStudio/ReplayStudioCsv.h"
#include "ReplayStudio/ReplayStudioExport.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

// Consent state is intentionally ephemeral and cannot be loaded from a
// replay project or user preferences. Only a focused local UI event can
// authorize one export. The permit is single-use and session-bound.
enum class PrivacyScope : std::uint8_t {
    SafeSummary, PreciseTimes, RawActorIds, RawCoordinates,
    CompleteRawArchive, CompleteRawCsv
};
enum class PrivacyReject : std::uint8_t {
    None, NoNativeSession, ImportedSource, Unfocused,
    UserDeclined, WrongAttempt, Expired, DuplicateRequest,
    MissingFields, AlreadyConsumed, BadRequest
};

struct PrivacyConsentRequest final {
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t promptSequence=0;
    PrivacyScope scope=PrivacyScope::SafeSummary;
    double wallSeconds=0.0;
    bool locallyFocused=false;
    bool resultsMenuVisible=false;
    bool explicitAccept=false;
    bool exportsOnlyToUserDevice=true;
    bool nativeCapturedSource=false;
    bool imported=false;
};

struct PrivacyPermit final {
    bool valid=false;
    PrivacyScope scope=PrivacyScope::SafeSummary;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t sequence=0;
    double issuedAt=0.0;
    double expiresAt=0.0;
    bool consumed=false;
    bool canUpload=false;
    bool mutatesGameplay=false;
    bool persistsAcrossSessions=false;
};

struct PrivacyReceipt final {
    bool accepted=false;
    PrivacyReject reason=PrivacyReject::BadRequest;
    std::uint64_t sequence=0;
    PrivacyScope scope=PrivacyScope::SafeSummary;
    bool modifiedGame=false;
};

inline bool ValidPrivacyScope(PrivacyScope scope) noexcept {
    return scope<=PrivacyScope::CompleteRawCsv;
}
inline bool IsRawPrivacyScope(PrivacyScope scope) noexcept {
    return scope==PrivacyScope::RawActorIds ||
       scope==PrivacyScope::RawCoordinates ||
       scope==PrivacyScope::CompleteRawArchive ||
       scope==PrivacyScope::CompleteRawCsv;
}

class PrivacyGate final {
public:
    void Reset() noexcept {
        permit_={};
        attempt_=0;
        revision_=0;
        lastPromptSequence_=0;
        approvalCount_=0;
        denialCount_=0;
        lastReject_=PrivacyReject::None;
    }
    bool Bind(const Session& session) noexcept {
        if(!session.Sealed()||session.Imported()||
           !session.Readout().valid||session.Readout().attempt==0) {
            Reset();return false;
        }
        if(session.Readout().attempt!=attempt_||
           session.Readout().revision!=revision_) {
            Reset();
            attempt_=session.Readout().attempt;
            revision_=session.Readout().revision;
        }
        return true;
    }
    const PrivacyPermit& CurrentPermit() const noexcept {return permit_;}
    std::uint64_t Approvals() const noexcept {return approvalCount_;}
    std::uint64_t Denials() const noexcept {return denialCount_;}
    PrivacyReject LastReject() const noexcept {return lastReject_;}
    PrivacyReceipt Request(const PrivacyConsentRequest& request) noexcept {
        PrivacyReceipt out;
        out.sequence=request.promptSequence;
        out.scope=request.scope;
        PrivacyReject reject=PrivacyReject::None;
        if(attempt_==0)reject=PrivacyReject::NoNativeSession;
        else if(request.imported||!request.nativeCapturedSource)
            reject=PrivacyReject::ImportedSource;
        else if(!request.locallyFocused||!request.resultsMenuVisible)
            reject=PrivacyReject::Unfocused;
        else if(request.attempt!=attempt_||request.revision!=revision_)
            reject=PrivacyReject::WrongAttempt;
        else if(request.promptSequence==0||
            request.promptSequence<=lastPromptSequence_)
            reject=PrivacyReject::DuplicateRequest;
        else if(!Finite(request.wallSeconds)||request.wallSeconds<0.0||
            request.wallSeconds>1e12||!ValidPrivacyScope(request.scope)||
            !request.exportsOnlyToUserDevice)
            reject=PrivacyReject::BadRequest;
        else if(!request.explicitAccept)
            reject=PrivacyReject::UserDeclined;
        if(reject!=PrivacyReject::None) {
            lastReject_=reject;
            ++denialCount_;
            out.reason=reject;
            return out;
        }
        lastPromptSequence_=request.promptSequence;
        permit_={true,request.scope,attempt_,revision_,request.promptSequence,
            request.wallSeconds,request.wallSeconds+30.0,false,
            false,false,false};
        ++approvalCount_;
        lastReject_=PrivacyReject::None;
        out.accepted=true;
        out.reason=PrivacyReject::None;
        return out;
    }
    PrivacyReceipt Consume(PrivacyScope needed,std::uint64_t attempt,
        double wallSeconds) noexcept {
        PrivacyReceipt out;
        out.sequence=permit_.sequence;
        out.scope=needed;
        PrivacyReject reject=PrivacyReject::None;
        if(!permit_.valid)reject=PrivacyReject::NoNativeSession;
        else if(permit_.consumed)reject=PrivacyReject::AlreadyConsumed;
        else if(!Finite(wallSeconds)||wallSeconds<permit_.issuedAt||
            wallSeconds>permit_.expiresAt)reject=PrivacyReject::Expired;
        else if(attempt!=permit_.attempt||attempt_!=permit_.attempt)
            reject=PrivacyReject::WrongAttempt;
        else if(!ValidPrivacyScope(needed)||permit_.scope!=needed)
            reject=PrivacyReject::MissingFields;
        if(reject!=PrivacyReject::None) {
            out.reason=reject;
            lastReject_=reject;
            ++denialCount_;
            return out;
        }
        permit_.consumed=true;
        permit_.valid=false;
        out.accepted=true;
        out.reason=PrivacyReject::None;
        return out;
    }
    void OnFocusLost() noexcept {permit_={};}
    void OnMenuClosed() noexcept {permit_={};}
    void OnRestart() noexcept {Reset();}
    void OnImport() noexcept {Reset();}
private:
    PrivacyPermit permit_{};
    std::uint64_t attempt_=0;
    std::uint64_t revision_=0;
    std::uint64_t lastPromptSequence_=0;
    std::uint64_t approvalCount_=0;
    std::uint64_t denialCount_=0;
    PrivacyReject lastReject_=PrivacyReject::None;
};

inline CsvWriterPolicy PolicyForCsvPermit(const PrivacyReceipt& receipt,
    std::size_t maximumBytes=CsvMaximumDataBytes) noexcept {
    if(!receipt.accepted||receipt.reason!=PrivacyReject::None ||
       receipt.scope!=PrivacyScope::CompleteRawCsv)return {};
    return {true,true,maximumBytes};
}
inline ArchivePolicy PolicyForArchivePermit(const PrivacyReceipt& receipt) noexcept {
    ArchivePolicy policy;
    if(receipt.accepted&&receipt.reason==PrivacyReject::None &&
       receipt.scope==PrivacyScope::CompleteRawArchive) {
        policy.userConfirmedLocalArchive=true;
        policy.includeRawActorIdentifiers=true;
    }
    return policy;
}

} // namespace latebrake::studio
