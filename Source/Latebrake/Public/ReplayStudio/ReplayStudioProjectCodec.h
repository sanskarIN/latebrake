#pragma once
#include "ReplayStudio/ReplayStudioProject.h"
#include "ReplayStudio/ReplayStudioArchive.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace latebrake::studio {

inline constexpr std::array<std::uint8_t,8> ProjectMagic{
    'L','B','P','R','O','J','2','!'
};
inline constexpr std::uint32_t ProjectCodecVersion=2;
inline constexpr std::size_t MaximumProjectBytes=96'000;

struct ProjectCodecReceipt final {
    bool accepted=false;
    Reject reason=Reject::MalformedArchive;
    std::size_t bytes=0;
    std::size_t clips=0;
    std::size_t annotations=0;
    std::uint32_t checksum=0;
    bool gameplayChanged=false;
    bool containsRawPhysics=false;
};

struct EncodedProject final {
    ProjectCodecReceipt receipt{};
    std::vector<std::uint8_t> bytes{};
};

inline bool WriteProjectString(ArchiveWriter& writer,
    std::string_view text,std::size_t maximum) {
    if(!SafeAnnotationText(text,maximum)||text.size()>255)return false;
    if(!writer.Byte(static_cast<std::uint8_t>(text.size())))return false;
    for(const unsigned char byte:text)
        if(!writer.Byte(byte))return false;
    return true;
}

inline bool ReadProjectString(ArchiveReader& reader,
    std::array<char,ProjectNameBytes>& result) noexcept {
    std::uint8_t bytes=0;
    if(!reader.Byte(bytes)||bytes==0||bytes>=result.size())return false;
    result.fill('\0');
    for(std::size_t i=0;i<bytes;++i) {
        std::uint8_t byte=0;
        if(!reader.Byte(byte))return false;
        result[i]=static_cast<char>(byte);
    }
    return SafeAnnotationText(AnnotationText(result),result.size());
}

template<std::size_t N>
inline bool ReadProjectString(ArchiveReader& reader,
    std::array<char,N>& result) noexcept {
    std::uint8_t bytes=0;
    if(!reader.Byte(bytes)||bytes==0||bytes>=N)return false;
    result.fill('\0');
    for(std::size_t i=0;i<bytes;++i) {
        std::uint8_t byte=0;
        if(!reader.Byte(byte))return false;
        result[i]=static_cast<char>(byte);
    }
    return SafeAnnotationText(AnnotationText(result),N);
}

inline EncodedProject EncodeProject(const ProjectSnapshot& project,
    const Timeline& timeline,bool explicitLocalConsent) {
    EncodedProject result;
    result.receipt.reason=Reject::InvalidAction;
    if(!explicitLocalConsent||!ValidProjectSnapshot(project,timeline))return result;
    ArchiveWriter writer;
    for(const auto byte:ProjectMagic)if(!writer.Byte(byte))return result;
    if(!writer.U32(ProjectCodecVersion)||
       !writer.U64(project.attempt)||!writer.U64(project.revision)||
       !writer.U64(project.editRevision)||
       !writer.U32(static_cast<std::uint32_t>(project.clips.count))||
       !writer.U32(static_cast<std::uint32_t>(project.annotations.count))||
       !writer.U32(0u)||
       !WriteProjectString(writer,project.Name(),ProjectNameBytes))return result;
    for(std::size_t i=0;i<project.clips.count;++i) {
        const auto& clip=project.clips.clips[i];
        if(!writer.U64(clip.id)||!writer.U64(clip.firstFrame)||
           !writer.U64(clip.lastFrame)||
           !writer.U32(static_cast<std::uint32_t>(clip.focus))||
           !writer.Double(clip.range.start)||
           !writer.Double(clip.range.end)||
           !writer.Double(clip.speed)||
           !WriteProjectString(writer,clip.Title(),ClipTitleBytes))return result;
    }
    for(std::size_t i=0;i<project.annotations.count;++i) {
        const auto& note=project.annotations.annotations[i];
        if(!writer.U64(note.id)||!writer.U64(note.sourceFrame)||
           !writer.Double(note.seconds)||
           !writer.U32(static_cast<std::uint32_t>(note.focusSlot))||
           !writer.U32(static_cast<std::uint32_t>(note.kind))||
           !writer.Byte(note.humanReviewConfirmed?1u:0u)||
           !WriteProjectString(writer,note.Body(),AnnotationBodyBytes)||
           !WriteProjectString(writer,note.Tag(),AnnotationTagBytes))return result;
    }
    if(writer.Read().size()+4>MaximumProjectBytes)return result;
    const auto checksum=ArchiveChecksum(writer.Read());
    if(!writer.U32(checksum))return result;
    result.bytes=writer.Release();
    result.receipt={true,Reject::None,result.bytes.size(),
        project.clips.count,project.annotations.count,checksum,false,false};
    return result;
}

inline ProjectCodecReceipt DecodeProject(std::span<const std::uint8_t> bytes,
    const Timeline& timeline,ProjectSnapshot& destination) noexcept {
    destination={};
    ProjectCodecReceipt receipt;
    if(!timeline.HasPlayback()||bytes.size()<50||bytes.size()>MaximumProjectBytes)
        return receipt;
    if(!std::equal(ProjectMagic.begin(),ProjectMagic.end(),bytes.begin())) {
        receipt.reason=Reject::UnsupportedArchive;
        return receipt;
    }
    ArchiveReader checksumReader(bytes.last(4));
    std::uint32_t checksum=0;
    if(!checksumReader.U32(checksum))return receipt;
    if(ArchiveChecksum(bytes.first(bytes.size()-4))!=checksum) {
        receipt.reason=Reject::ChecksumMismatch;
        return receipt;
    }
    ArchiveReader reader(bytes.first(bytes.size()-4));
    std::uint8_t discarded=0;
    for(std::size_t i=0;i<ProjectMagic.size();++i)
        if(!reader.Byte(discarded))return receipt;
    std::uint32_t version=0,clipCount=0,noteCount=0,flags=0;
    ProjectSnapshot project;
    if(!reader.U32(version)||version!=ProjectCodecVersion ||
       !reader.U64(project.attempt)||!reader.U64(project.revision)||
       !reader.U64(project.editRevision)||
       !reader.U32(clipCount)||!reader.U32(noteCount)||
       !reader.U32(flags)||flags!=0u ||
       clipCount>MaximumClips || noteCount>AnnotationCapacity ||
       !ReadProjectString(reader,project.name)) {
        receipt.reason=Reject::UnsupportedArchive;
        return receipt;
    }
    project.schemaVersion=2;
    project.valid=true;
    project.clips.valid=true;
    project.clips.attempt=project.attempt;
    project.clips.revision=project.revision;
    project.annotations.valid=true;
    project.annotations.attempt=project.attempt;
    project.annotations.revision=project.revision;
    std::uint64_t highestClipId=0;
    for(std::uint32_t i=0;i<clipCount;++i) {
        Clip clip;
        std::uint32_t focus=0;
        if(!reader.U64(clip.id)||!reader.U64(clip.firstFrame)||
           !reader.U64(clip.lastFrame)||!reader.U32(focus)||
           !reader.Double(clip.range.start)||
           !reader.Double(clip.range.end)||
           !reader.Double(clip.speed)||
           !ReadProjectString(reader,clip.title)||
           focus>=CarCount)return receipt;
        clip.valid=true;
        clip.attempt=project.attempt;
        clip.revision=project.revision;
        clip.focus=static_cast<int>(focus);
        highestClipId=std::max(highestClipId,clip.id);
        project.clips.clips[project.clips.count++]=clip;
    }
    std::uint64_t highestNoteId=0;
    for(std::uint32_t i=0;i<noteCount;++i) {
        Annotation note;
        std::uint32_t focus=0,kind=0;
        std::uint8_t reviewed=0;
        if(!reader.U64(note.id)||!reader.U64(note.sourceFrame)||
           !reader.Double(note.seconds)||!reader.U32(focus)||
           !reader.U32(kind)||!reader.Byte(reviewed)||reviewed>1u||
           !ReadProjectString(reader,note.body)||
           !ReadProjectString(reader,note.tag)||
           focus>=CarCount || kind>static_cast<std::uint32_t>(
               AnnotationKind::AnalystFinding))return receipt;
        note.valid=true;
        note.attempt=project.attempt;
        note.revision=project.revision;
        note.focusSlot=static_cast<int>(focus);
        note.kind=static_cast<AnnotationKind>(kind);
        note.humanReviewConfirmed=reviewed!=0;
        highestNoteId=std::max(highestNoteId,note.id);
        project.annotations.annotations[project.annotations.count++]=note;
    }
    if(reader.Position()!=bytes.size()-4||
       highestClipId==std::numeric_limits<std::uint64_t>::max()||
       highestNoteId==std::numeric_limits<std::uint64_t>::max())return receipt;
    project.clips.nextId=highestClipId+1;
    project.annotations.nextId=highestNoteId+1;
    if(!ValidProjectSnapshot(project,timeline)) {
        receipt.reason=Reject::IncompleteEvidence;
        return receipt;
    }
    destination=project;
    receipt={true,Reject::None,bytes.size(),project.clips.count,
        project.annotations.count,checksum,false,false};
    return receipt;
}

} // namespace latebrake::studio
