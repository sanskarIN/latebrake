#pragma once
#include "ReplayStudio/ReplayStudioSession.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <string_view>

namespace latebrake::studio {

inline constexpr std::size_t ProjectNameBytes=80;
inline constexpr std::size_t MaximumProjectHistory=12;

struct ProjectSnapshot final {
    bool valid=false;
    std::uint32_t schemaVersion=2;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t editRevision=0;
    std::array<char,ProjectNameBytes> name{};
    ClipSequence clips{};
    AnnotationRecord annotations{};
    bool includesRawPhysics=false;
    bool permitsAuthorityImport=false;
    bool publishApproved=false;
    std::string_view Name() const noexcept {return AnnotationText(name);}
    bool SetName(std::string_view text) noexcept {
        return CopyAnnotationText(name,text);
    }
};

inline bool ValidProjectSnapshot(const ProjectSnapshot& p,
    const Timeline& timeline) noexcept {
    return timeline.HasPlayback()&&p.valid&&p.schemaVersion==2u&&p.attempt!=0&&
        p.revision!=0&&p.attempt==timeline.First()->attempt&&
        p.revision==timeline.First()->revision&&
        SafeAnnotationText(p.Name(),ProjectNameBytes) &&
        ValidClipSequence(p.clips,timeline)&&
        ValidAnnotationRecord(p.annotations,timeline) &&
        !p.includesRawPhysics&&!p.permitsAuthorityImport&&!p.publishApproved;
}

inline std::optional<ProjectSnapshot> CreateProject(
    const Session& session,std::string_view title) noexcept {
    if(!session.Sealed()||!SafeAnnotationText(title,ProjectNameBytes))
        return std::nullopt;
    ProjectSnapshot project;
    project.valid=true;
    project.attempt=session.Readout().attempt;
    project.revision=session.Readout().revision;
    project.clips=session.Clips().Read();
    project.annotations=session.Notes().Read();
    if(!project.SetName(title)||
       !ValidProjectSnapshot(project,session.Frames()))return std::nullopt;
    return project;
}

inline bool ApplyProject(const ProjectSnapshot& source,
    Session& destination) noexcept {
    if(!destination.Sealed()||
       !ValidProjectSnapshot(source,destination.Frames()))return false;
    const ClipSequence oldClips=destination.Clips().Read();
    const AnnotationRecord oldNotes=destination.Notes().Read();
    if(!destination.Clips().Restore(source.clips,destination.Frames()))return false;
    if(!destination.Notes().Restore(destination.Frames(),source.annotations)) {
        destination.Clips().Restore(oldClips,destination.Frames());
        destination.Notes().Restore(destination.Frames(),oldNotes);
        return false;
    }
    return true;
}

struct ProjectMergeReport final {
    bool accepted=false;
    std::size_t clipsAdded=0;
    std::size_t clipsSkipped=0;
    std::size_t annotationsAdded=0;
    std::size_t annotationsSkipped=0;
    bool changedGameplay=false;
};

inline bool ClipsEquivalent(const Clip& a,const Clip& b) noexcept {
    return a.attempt==b.attempt&&a.revision==b.revision&&
        a.firstFrame==b.firstFrame&&a.lastFrame==b.lastFrame&&
        a.focus==b.focus&&a.speed==b.speed&&a.Title()==b.Title();
}

inline bool AnnotationsEquivalent(const Annotation& a,
    const Annotation& b) noexcept {
    return a.attempt==b.attempt&&a.revision==b.revision&&
        a.sourceFrame==b.sourceFrame&&a.focusSlot==b.focusSlot&&
        a.kind==b.kind&&a.Body()==b.Body()&&a.Tag()==b.Tag();
}

inline ProjectMergeReport MergeProjects(ProjectSnapshot& destination,
    const ProjectSnapshot& source,const Timeline& timeline) noexcept {
    ProjectMergeReport report;
    if(!ValidProjectSnapshot(destination,timeline)||
       !ValidProjectSnapshot(source,timeline))return report;
    ProjectSnapshot merged=destination;
    for(std::size_t i=0;i<source.clips.count;++i) {
        const auto& clip=source.clips.clips[i];
        bool duplicate=false;
        for(std::size_t j=0;j<merged.clips.count;++j)
            if(ClipsEquivalent(clip,merged.clips.clips[j])) {
                duplicate=true;break;
            }
        if(duplicate) {
            ++report.clipsSkipped;
            continue;
        }
        if(merged.clips.count>=MaximumClips||
           merged.clips.nextId==std::numeric_limits<std::uint64_t>::max())
            return {};
        Clip next=clip;
        next.id=merged.clips.nextId++;
        merged.clips.clips[merged.clips.count++]=next;
        ++report.clipsAdded;
    }
    for(std::size_t i=0;i<source.annotations.count;++i) {
        const auto& note=source.annotations.annotations[i];
        bool duplicate=false;
        for(std::size_t j=0;j<merged.annotations.count;++j)
            if(AnnotationsEquivalent(note,merged.annotations.annotations[j])) {
                duplicate=true;break;
            }
        if(duplicate) {
            ++report.annotationsSkipped;
            continue;
        }
        if(merged.annotations.count>=AnnotationCapacity||
           merged.annotations.nextId==
               std::numeric_limits<std::uint64_t>::max())return {};
        Annotation next=note;
        next.id=merged.annotations.nextId++;
        merged.annotations.annotations[merged.annotations.count++]=next;
        ++report.annotationsAdded;
    }
    if(!ValidProjectSnapshot(merged,timeline))return {};
    if(report.clipsAdded||report.annotationsAdded) {
        if(merged.editRevision==std::numeric_limits<std::uint64_t>::max())
            return {};
        ++merged.editRevision;
        destination=merged;
    }
    report.accepted=true;
    return report;
}

class ProjectHistory final {
public:
    ProjectHistory() noexcept = default;
    ProjectHistory(const ProjectHistory&) = delete;
    ProjectHistory& operator=(const ProjectHistory&) = delete;
    ProjectHistory(ProjectHistory&&) noexcept = default;
    ProjectHistory& operator=(ProjectHistory&&) noexcept = default;
    void Reset() noexcept {
        current_={};
        history_.reset();
        future_.reset();
        past_=0;
        next_=0;
    }
    bool Bind(const ProjectSnapshot& project,
        const Timeline& timeline) noexcept {
        if(!ValidProjectSnapshot(project,timeline))return false;
        Reset();
        current_=project;
        return true;
    }
    const ProjectSnapshot& Read() const noexcept {return current_;}
    std::size_t UndoCount() const noexcept {return past_;}
    std::size_t RedoCount() const noexcept {return next_;}
    bool Commit(const ProjectSnapshot& project,
        const Timeline& timeline) noexcept {
        if(!ValidProjectSnapshot(current_,timeline)||
           !ValidProjectSnapshot(project,timeline)||
           project.attempt!=current_.attempt||
           project.revision!=current_.revision||
           project.editRevision<=current_.editRevision)return false;
        if(!Push(history_,past_,current_))return false;
        current_=project;
        next_=0;
        return true;
    }
    bool Undo(const Timeline& timeline) noexcept {
        if(!past_||!ValidProjectSnapshot(current_,timeline))return false;
        if(!history_)return false;
        const auto restore=(*history_)[past_-1];
        if(!ValidProjectSnapshot(restore,timeline))return false;
        if(!Push(future_,next_,current_))return false;
        --past_;
        current_=restore;
        return true;
    }
    bool Redo(const Timeline& timeline) noexcept {
        if(!next_||!ValidProjectSnapshot(current_,timeline))return false;
        if(!future_)return false;
        const auto restore=(*future_)[next_-1];
        if(!ValidProjectSnapshot(restore,timeline))return false;
        if(!Push(history_,past_,current_))return false;
        --next_;
        current_=restore;
        return true;
    }
private:
    using History=std::array<ProjectSnapshot,MaximumProjectHistory>;
    static bool Push(std::unique_ptr<History>& values,
        std::size_t& size,const ProjectSnapshot& value) noexcept {
        if(!values) {
            values.reset(new(std::nothrow) History{});
            if(!values)return false;
        }
        if(size<MaximumProjectHistory)(*values)[size++]=value;
        else {
            for(std::size_t i=1;i<MaximumProjectHistory;++i)
                (*values)[i-1]=(*values)[i];
            (*values)[MaximumProjectHistory-1]=value;
        }
        return true;
    }
    ProjectSnapshot current_{};
    std::unique_ptr<History> history_{};
    std::unique_ptr<History> future_{};
    std::size_t past_=0;
    std::size_t next_=0;
};

} // namespace latebrake::studio
