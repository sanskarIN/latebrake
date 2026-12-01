#pragma once
#include "ReplayStudio/ReplayStudioProjectCodec.h"
#include "ReplayStudio/ReplayStudioPreferences.h"
#include "ReplayStudio/ReplayStudioPrivacyGate.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <span>
#include <utility>
#include <vector>

namespace latebrake::studio {

// A local-only, inspectable delivery bundle. The binary archive and
// independent edit project have separate checksums, and the outer envelope
// prevents accidentally combining edits with a different capture.
inline constexpr std::array<std::uint8_t,8> BundleMagic{
    {'L','B','R','B','N','D','0','3'}};
inline constexpr std::uint32_t BundleVersion=3;
inline constexpr std::size_t BundleMaximumBytes=
    MaximumArchiveBytes+MaximumProjectBytes+PreferencesMaxBytes+64;
inline constexpr std::size_t BundleHeaderBytes=8+4+4+4+4+8+8+4;

enum class BundleFailure : std::uint8_t {
    None, NoConsent, BadNativeEvidence, MissingProject, TooLarge,
    WrongMagic, VersionMismatch, LengthMismatch, BadCrc,
    ArchiveRejected, ProjectRejected, MetadataMismatch,
    PreferencesRejected, OutOfMemory
};

struct BundleReceipt final {
    bool valid=false;
    BundleFailure failure=BundleFailure::MissingProject;
    std::size_t bytes=0;
    std::size_t archiveBytes=0;
    std::size_t projectBytes=0;
    std::size_t preferencesBytes=0;
    std::uint32_t checksum=0;
    std::uint64_t attempt=0;
    bool imported=false;
    bool writesSave=false;
    bool uploads=false;
    bool grantsAuthority=false;
};
struct StudioBundle final {
    BundleReceipt receipt{};
    std::vector<std::uint8_t> bytes{};
};
struct LoadedStudioBundle final {
    BundleReceipt receipt{};
    std::unique_ptr<Session> session{};
    ProjectSnapshot project{};
    StudioPreferences preferences{};
};

inline bool ReadBundleMetadata(std::span<const std::uint8_t> bytes,
    std::uint32_t& archiveLength,std::uint32_t& projectLength,
    std::uint32_t& preferenceLength,std::uint64_t& attempt,
    std::uint64_t& revision,std::uint32_t& checksum,
    BundleFailure& failure) noexcept {
    failure=BundleFailure::LengthMismatch;
    if(bytes.size()<BundleHeaderBytes+4||bytes.size()>BundleMaximumBytes)return false;
    ArchiveReader reader(bytes);
    for(auto expected:BundleMagic) {
        std::uint8_t actual=0;
        if(!reader.Byte(actual)||actual!=expected) {
            failure=BundleFailure::WrongMagic;return false;
        }
    }
    std::uint32_t version=0;
    if(!reader.U32(version))return false;
    if(version!=BundleVersion) {failure=BundleFailure::VersionMismatch;return false;}
    if(!reader.U32(archiveLength)||!reader.U32(projectLength)||
       !reader.U32(preferenceLength)||!reader.U64(attempt)||
       !reader.U64(revision)||!reader.U32(checksum))return false;
    if(archiveLength<ArchiveHeaderBytes+4||
       archiveLength>MaximumArchiveBytes ||
       projectLength<16||projectLength>MaximumProjectBytes ||
       preferenceLength>PreferencesMaxBytes || attempt==0||revision==0)
        return false;
    const std::size_t total=BundleHeaderBytes+
        static_cast<std::size_t>(archiveLength)+projectLength+preferenceLength+4;
    if(total!=bytes.size())return false;
    failure=BundleFailure::None;
    return true;
}

inline StudioBundle CreateStudioBundle(const Session& session,
    const ProjectSnapshot& project,StudioPreferences preferences,
    PrivacyReceipt explicitLocalConsent,bool includePreferences=true) {
    StudioBundle result;
    if(!explicitLocalConsent.accepted||
       explicitLocalConsent.reason!=PrivacyReject::None ||
       explicitLocalConsent.scope!=PrivacyScope::CompleteRawArchive) {
        result.receipt.failure=BundleFailure::NoConsent;
        return result;
    }
    if(!session.Sealed()||session.Imported()||
       !session.Readout().valid||session.Readout().acceptedFrames<2) {
        result.receipt.failure=BundleFailure::BadNativeEvidence;
        return result;
    }
    if(!ValidProjectSnapshot(project,session.Frames())) {
        result.receipt.failure=BundleFailure::MissingProject;
        return result;
    }
    auto encodedArchive=session.SaveLocalArchive(
        PolicyForArchivePermit(explicitLocalConsent));
    if(!encodedArchive.receipt.valid) {
        result.receipt.failure=BundleFailure::ArchiveRejected;
        return result;
    }
    auto encodedProject=EncodeProject(project,session.Frames(),true);
    if(!encodedProject.receipt.accepted) {
        result.receipt.failure=BundleFailure::ProjectRejected;
        return result;
    }
    // Consent tokens are NEVER serialized, even when users opt in to
    // store ordinary non-sensitive visual settings.
    preferences.allowLocalArchiveExport=false;
    preferences.allowRawSampleExport=false;
    auto encodedPrefs=includePreferences?EncodePreferences(preferences):
        EncodedPreferences{};
    if(includePreferences&&!encodedPrefs.receipt.valid) {
        result.receipt.failure=BundleFailure::PreferencesRejected;
        return result;
    }
    const auto a=encodedArchive.bytes.size();
    const auto p=encodedProject.bytes.size();
    const auto q=encodedPrefs.bytes.size();
    if(a>MaximumArchiveBytes||p>MaximumProjectBytes||q>PreferencesMaxBytes||
       BundleHeaderBytes+a+p+q+4>BundleMaximumBytes) {
        result.receipt.failure=BundleFailure::TooLarge;
        return result;
    }
    // The bundle may exceed a single raw ArchiveWriter's quota because it
    // contains *both* a full 480-frame capture and an independent editor
    // project. Use an envelope-specific bounded writer instead.
    std::vector<std::uint8_t> envelope;
    envelope.reserve(BundleHeaderBytes+a+p+q+4);
    const auto pushByte=[&](std::uint8_t byte)->bool {
        if(envelope.size()>=BundleMaximumBytes)return false;
        envelope.push_back(byte);
        return true;
    };
    const auto pushU32=[&](std::uint32_t value)->bool {
        for(unsigned i=0;i<4;++i)
            if(!pushByte(static_cast<std::uint8_t>((value>>(8*i))&0xffu)))
                return false;
        return true;
    };
    const auto pushU64=[&](std::uint64_t value)->bool {
        for(unsigned i=0;i<8;++i)
            if(!pushByte(static_cast<std::uint8_t>((value>>(8*i))&0xffu)))
                return false;
        return true;
    };
    for(auto byte:BundleMagic)if(!pushByte(byte))return result;
    // Header checksum covers all embedded bytes, while the envelope
    // checksum also protects the header itself.
    std::vector<std::uint8_t> sections;
    sections.reserve(a+p+q);
    sections.insert(sections.end(),encodedArchive.bytes.begin(),
        encodedArchive.bytes.end());
    sections.insert(sections.end(),encodedProject.bytes.begin(),
        encodedProject.bytes.end());
    sections.insert(sections.end(),encodedPrefs.bytes.begin(),
        encodedPrefs.bytes.end());
    const auto sectionCrc=ArchiveChecksum(sections);
    if(!pushU32(BundleVersion)||
       !pushU32(static_cast<std::uint32_t>(a))||
       !pushU32(static_cast<std::uint32_t>(p))||
       !pushU32(static_cast<std::uint32_t>(q))||
       !pushU64(session.Readout().attempt)||
       !pushU64(session.Readout().revision)||
       !pushU32(sectionCrc))return result;
    if(envelope.size()+sections.size()+4>BundleMaximumBytes)return result;
    envelope.insert(envelope.end(),sections.begin(),sections.end());
    const auto envelopeCrc=ArchiveChecksum(envelope);
    if(!pushU32(envelopeCrc))return result;
    result.bytes=std::move(envelope);
    result.receipt={true,BundleFailure::None,result.bytes.size(),a,p,q,
        envelopeCrc,session.Readout().attempt,false,false,false,false};
    return result;
}

inline LoadedStudioBundle LoadStudioBundle(
    std::span<const std::uint8_t> bytes) noexcept {
    LoadedStudioBundle result;
    std::uint32_t a=0,p=0,q=0,sectionCrc=0;
    std::uint64_t attempt=0,revision=0;
    BundleFailure failure=BundleFailure::LengthMismatch;
    if(!ReadBundleMetadata(bytes,a,p,q,attempt,revision,sectionCrc,failure)) {
        result.receipt.failure=failure;return result;
    }
    std::uint32_t envelopeCrc=0;
    ArchiveReader tail(bytes.last(4));
    if(!tail.U32(envelopeCrc)||
       ArchiveChecksum(bytes.first(bytes.size()-4))!=envelopeCrc) {
        result.receipt.failure=BundleFailure::BadCrc;return result;
    }
    const auto sections=bytes.subspan(BundleHeaderBytes,
        static_cast<std::size_t>(a)+p+q);
    if(ArchiveChecksum(sections)!=sectionCrc) {
        result.receipt.failure=BundleFailure::BadCrc;return result;
    }
    auto session=std::unique_ptr<Session>(new(std::nothrow) Session{});
    if(!session) {
        result.receipt.failure=BundleFailure::OutOfMemory;return result;
    }
    if(!session->LoadArchive(sections.first(a))) {
        result.receipt.failure=BundleFailure::ArchiveRejected;return result;
    }
    if(session->Readout().attempt!=attempt||
       session->Readout().revision!=revision||!session->Imported()) {
        result.receipt.failure=BundleFailure::MetadataMismatch;return result;
    }
    ProjectSnapshot project;
    auto projectReceipt=DecodeProject(sections.subspan(a,p),
        session->Frames(),project);
    if(!projectReceipt.accepted||!ValidProjectSnapshot(project,session->Frames())) {
        result.receipt.failure=BundleFailure::ProjectRejected;return result;
    }
    StudioPreferences preferences;
    if(q>0) {
        auto receipt=DecodePreferences(sections.subspan(a+p,q),preferences);
        if(!receipt.valid) {
            result.receipt.failure=BundleFailure::PreferencesRejected;return result;
        }
    }
    if(!ApplyProject(project,*session)) {
        result.receipt.failure=BundleFailure::ProjectRejected;return result;
    }
    result.project=project;
    result.preferences=preferences;
    result.session=std::move(session);
    result.receipt={true,BundleFailure::None,bytes.size(),a,p,q,
        envelopeCrc,attempt,true,false,false,false};
    return result;
}

} // namespace latebrake::studio
