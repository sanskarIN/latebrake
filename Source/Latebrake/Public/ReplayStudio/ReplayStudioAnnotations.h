#pragma once
#include "ReplayStudio/ReplayStudioClips.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace latebrake::studio {

inline constexpr std::size_t AnnotationCapacity=96;
inline constexpr std::size_t AnnotationBodyBytes=160;
inline constexpr std::size_t AnnotationTagBytes=32;

enum class AnnotationKind : std::uint8_t {
    DriverNote, BrakingMarker, CornerMarker, TrafficMarker,
    CameraCue, ReviewQuestion, AnalystFinding
};

inline bool SafeAnnotationText(std::string_view text,
    std::size_t maximum) noexcept {
    if(text.empty()||text.size()>=maximum||text.front()==' '||
       text.back()==' ')return false;
    for(const unsigned char c:text)
        if(c<0x20||c>0x7e||c=='<'||c=='>'||c=='\\')return false;
    return true;
}

template<std::size_t N>
inline bool CopyAnnotationText(std::array<char,N>& target,
    std::string_view text) noexcept {
    if(!SafeAnnotationText(text,N))return false;
    target.fill('\0');
    std::copy(text.begin(),text.end(),target.begin());
    return true;
}

template<std::size_t N>
inline std::string_view AnnotationText(const std::array<char,N>& text) noexcept {
    std::size_t end=0;
    while(end<N&&text[end]!=0)++end;
    return {text.data(),end};
}

struct Annotation final {
    std::uint64_t id=0;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t sourceFrame=0;
    double seconds=0.0;
    int focusSlot=-1;
    AnnotationKind kind=AnnotationKind::DriverNote;
    std::array<char,AnnotationBodyBytes> body{};
    std::array<char,AnnotationTagBytes> tag{};
    bool valid=false;
    bool humanReviewConfirmed=false;
    bool simulationAuthority=false;
    std::string_view Body() const noexcept {return AnnotationText(body);}
    std::string_view Tag() const noexcept {return AnnotationText(tag);}
};

inline bool ValidAnnotation(const Annotation& a,
    const Timeline& timeline) noexcept {
    if(!a.valid||a.simulationAuthority||a.id==0||!ValidSlot(a.focusSlot)||
       a.attempt!=timeline.First()->attempt||a.revision!=timeline.First()->revision||
       !SafeAnnotationText(a.Body(),AnnotationBodyBytes)||
       !SafeAnnotationText(a.Tag(),AnnotationTagBytes)||
       !Finite(a.seconds)||a.seconds<=0.0)return false;
    const auto frame=timeline.FindFrame(a.sourceFrame);
    return frame && std::abs(timeline.At(*frame)->activeSeconds-a.seconds)<=TimeEpsilon;
}

struct AnnotationRecord final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t nextId=1;
    std::size_t count=0;
    std::array<Annotation,AnnotationCapacity> annotations{};
    const Annotation* At(std::size_t index) const noexcept {
        return index<count?&annotations[index]:nullptr;
    }
};

inline bool ValidAnnotationRecord(const AnnotationRecord& record,
    const Timeline& timeline) noexcept {
    if(!record.valid||!timeline.HasPlayback()||
       record.attempt!=timeline.First()->attempt||
       record.revision!=timeline.First()->revision||
       record.count>AnnotationCapacity||record.nextId==0)return false;
    std::uint64_t highest=0;
    for(std::size_t i=0;i<record.count;++i) {
        const auto& current=record.annotations[i];
        if(!ValidAnnotation(current,timeline))return false;
        highest=std::max(highest,current.id);
        for(std::size_t j=0;j<i;++j)
            if(record.annotations[j].id==current.id)return false;
    }
    return record.nextId>highest;
}

class AnnotationNotebook final {
public:
    bool Bind(const Timeline& timeline) noexcept {
        Reset();
        if(!timeline.HasPlayback())return false;
        record_.valid=true;
        record_.attempt=timeline.First()->attempt;
        record_.revision=timeline.First()->revision;
        return true;
    }
    void Reset() noexcept {record_={};}
    const AnnotationRecord& Read() const noexcept {return record_;}
    bool Add(const Timeline& timeline,std::uint64_t sourceFrame,
        int focus,AnnotationKind kind,std::string_view body,
        std::string_view tag,bool humanReviewConfirmed=false) noexcept {
        if(!ValidAnnotationRecord(record_,timeline)||
           record_.count>=AnnotationCapacity ||
           record_.nextId==std::numeric_limits<std::uint64_t>::max()||
           !ValidSlot(focus))return false;
        const auto index=timeline.FindFrame(sourceFrame);
        if(!index)return false;
        Annotation item;
        item.id=record_.nextId;
        item.attempt=record_.attempt;
        item.revision=record_.revision;
        item.sourceFrame=sourceFrame;
        item.seconds=timeline.At(*index)->activeSeconds;
        item.focusSlot=focus;
        item.kind=kind;
        item.valid=true;
        item.humanReviewConfirmed=humanReviewConfirmed;
        if(!CopyAnnotationText(item.body,body)||
           !CopyAnnotationText(item.tag,tag)||
           !ValidAnnotation(item,timeline))return false;
        record_.annotations[record_.count++]=item;
        ++record_.nextId;
        return true;
    }
    bool Remove(const Timeline& timeline,std::uint64_t id) noexcept {
        if(!ValidAnnotationRecord(record_,timeline)||id==0)return false;
        for(std::size_t i=0;i<record_.count;++i) {
            if(record_.annotations[i].id!=id)continue;
            for(std::size_t j=i+1;j<record_.count;++j)
                record_.annotations[j-1]=record_.annotations[j];
            record_.annotations[--record_.count]={};
            return true;
        }
        return false;
    }
    bool Update(const Timeline& timeline,std::uint64_t id,
        std::string_view body,std::string_view tag) noexcept {
        if(!ValidAnnotationRecord(record_,timeline)||id==0)return false;
        for(std::size_t i=0;i<record_.count;++i) {
            if(record_.annotations[i].id!=id)continue;
            Annotation next=record_.annotations[i];
            if(!CopyAnnotationText(next.body,body)||
               !CopyAnnotationText(next.tag,tag)||
               !ValidAnnotation(next,timeline))return false;
            record_.annotations[i]=next;
            return true;
        }
        return false;
    }
    bool ConfirmHumanReview(const Timeline& timeline,
        std::uint64_t id,bool confirmed) noexcept {
        if(!ValidAnnotationRecord(record_,timeline)||id==0)return false;
        for(std::size_t i=0;i<record_.count;++i)
            if(record_.annotations[i].id==id) {
                record_.annotations[i].humanReviewConfirmed=confirmed;
                return true;
            }
        return false;
    }
    std::size_t Search(std::string_view term,
        std::array<std::uint64_t,AnnotationCapacity>& out,
        int focus=-1) const noexcept {
        out.fill(0);
        if(term.empty()||(!ValidSlot(focus)&&focus!=-1))return 0;
        std::size_t count=0;
        for(std::size_t i=0;i<record_.count;++i) {
            const auto& item=record_.annotations[i];
            if(focus>=0&&focus!=item.focusSlot)continue;
            if(item.Body().find(term)!=std::string_view::npos ||
               item.Tag().find(term)!=std::string_view::npos)
                out[count++]=item.id;
        }
        return count;
    }
    bool Restore(const Timeline& timeline,const AnnotationRecord& record) noexcept {
        if(!ValidAnnotationRecord(record,timeline))return false;
        record_=record;
        return true;
    }
private:
    AnnotationRecord record_{};
};

} // namespace latebrake::studio
