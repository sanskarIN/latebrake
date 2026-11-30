#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace latebrake::studio {

// Human-reviewable offline evidence interchange. CSV content has no trusted
// provenance merely because its numeric samples satisfy physics bounds.
// This is deliberately not an engine admission, save-file, or award format.
inline constexpr std::string_view StudioCsvHeader=
    "frame,seconds,delta,attempt,revision,slot,actor,x_cm,y_cm,z_cm,"
    "vx_cmps,vy_cmps,vz_cmps,heading,steering,throttle,brake,road_confidence,"
    "body_observed,road_contact,clock_running";
inline constexpr std::size_t CsvColumnCount=21;
inline constexpr std::size_t CsvMaximumRowLength=1024;
inline constexpr std::size_t CsvMaximumDataBytes=MaximumSamples*CarCount*CsvMaximumRowLength;

enum class CsvError : std::uint8_t {
    None, EmptyInput, TooLarge, UnsupportedHeader, InvalidRow,
    WrongColumns, InvalidInteger, InvalidNumber, InvalidBoolean,
    MissingSlot, DuplicateSlot, InconsistentFrame, TooManyFrames,
    RejectedPhysicalSample, UnsupportedQuotation
};
struct CsvReadResult final {
    bool valid=false;
    CsvError error=CsvError::EmptyInput;
    std::size_t row=0;
    std::size_t column=0;
    std::size_t frames=0;
    std::size_t samples=0;
    bool isImported=true;
    bool isGameplayAuthoritative=false;
    bool awardsAffected=false;
};
struct CsvWriterPolicy final {
    bool explicitlyAllowRawLocations=false;
    bool explicitlyAllowActorIds=false;
    std::size_t maximumBytes=CsvMaximumDataBytes;
};
struct CsvWriteResult final {
    bool valid=false;
    CsvError error=CsvError::EmptyInput;
    std::size_t frames=0;
    std::size_t rows=0;
    std::string csv;
    bool gameplayChanged=false;
};

inline bool CsvCleanAscii(std::string_view text) noexcept {
    if(text.empty()||text.size()>CsvMaximumDataBytes)return false;
    for(unsigned char byte:text)
        if(byte>127 || byte==0 || byte=='\t')return false;
    return true;
}
inline std::string_view CsvTrimCR(std::string_view s) noexcept {
    if(!s.empty()&&s.back()=='\r')s.remove_suffix(1);
    return s;
}
inline bool ParseCsvInteger(std::string_view text,std::uint64_t& value) noexcept {
    if(text.empty()||text.size()>20)return false;
    for(char c:text)if(c<'0'||c>'9')return false;
    auto [end,status]=std::from_chars(text.data(),text.data()+text.size(),value);
    return status==std::errc{}&&end==text.data()+text.size();
}
inline bool ParseCsvDouble(std::string_view text,double& value) noexcept {
    if(text.empty()||text.size()>64)return false;
    for(char c:text) {
        if(!((c>='0'&&c<='9')||c=='.'||c=='-'||c=='+'||c=='e'||c=='E'))
            return false;
    }
    auto [end,status]=std::from_chars(text.data(),text.data()+text.size(),value,
        std::chars_format::general);
    return status==std::errc{}&&end==text.data()+text.size()&&Finite(value);
}
inline bool ParseCsvBool(std::string_view text,bool& value) noexcept {
    if(text=="1") {value=true;return true;}
    if(text=="0") {value=false;return true;}
    return false;
}

inline bool SplitCsvRow(std::string_view text,
    std::array<std::string_view,CsvColumnCount>& columns) noexcept {
    if(text.empty()||text.size()>CsvMaximumRowLength||
       text.find('"')!=std::string_view::npos)return false;
    std::size_t current=0;
    for(std::size_t i=0;i<CsvColumnCount;++i) {
        if(current>text.size())return false;
        std::size_t next=text.find(',',current);
        if(i+1==CsvColumnCount && next!=std::string_view::npos)return false;
        if(i+1<CsvColumnCount && next==std::string_view::npos)return false;
        if(next==std::string_view::npos)next=text.size();
        columns[i]=text.substr(current,next-current);
        if(columns[i].empty())return false;
        current=next+1;
    }
    return true;
}

inline CsvError ParseCsvCar(const std::array<std::string_view,CsvColumnCount>& col,
    Frame& frame,std::size_t& slot) noexcept {
    std::uint64_t source=0,attempt=0,revision=0,slot64=0,actor=0;
    if(!ParseCsvInteger(col[0],source)||
       !ParseCsvInteger(col[3],attempt)||
       !ParseCsvInteger(col[4],revision)||
       !ParseCsvInteger(col[5],slot64)||
       !ParseCsvInteger(col[6],actor) || slot64>=CarCount)
        return CsvError::InvalidInteger;
    double seconds=0.0,delta=0.0;
    if(!ParseCsvDouble(col[1],seconds)||!ParseCsvDouble(col[2],delta))
        return CsvError::InvalidNumber;
    if(frame.sourceFrame!=0) {
        if(frame.sourceFrame!=source ||frame.attempt!=attempt||
           frame.revision!=revision || frame.activeSeconds!=seconds ||
           frame.deltaSeconds!=delta)return CsvError::InconsistentFrame;
    } else {
        frame.sourceFrame=source;
        frame.attempt=attempt;
        frame.revision=revision;
        frame.activeSeconds=seconds;
        frame.deltaSeconds=delta;
        frame.allSixActorsObserved=true;
        frame.sourceOnly=true;
    }
    slot=static_cast<std::size_t>(slot64);
    auto& car=frame.cars[slot];
    if(car.actor!=0)return CsvError::DuplicateSlot;
    car.actor=actor;
    std::array<double*,11> destinations{{
        &car.position.x,&car.position.y,&car.position.z,
        &car.velocity.x,&car.velocity.y,&car.velocity.z,
        &car.headingRadians,&car.steering,&car.throttle,&car.brake,
        &car.roadConfidence}};
    for(std::size_t i=0;i<destinations.size();++i)
        if(!ParseCsvDouble(col[7+i],*destinations[i]))return CsvError::InvalidNumber;
    if(!ParseCsvBool(col[18],car.physicalBodyObserved)||
       !ParseCsvBool(col[19],car.roadContactObserved)||
       !ParseCsvBool(col[20],car.engineClockRunning))return CsvError::InvalidBoolean;
    return CsvError::None;
}

inline CsvReadResult ParseReplayCsv(std::string_view text,
    Timeline& destination) noexcept {
    destination.Reset();
    CsvReadResult out;
    if(text.empty())return out;
    if(text.size()>CsvMaximumDataBytes) {out.error=CsvError::TooLarge;return out;}
    if(!CsvCleanAscii(text)) {out.error=CsvError::InvalidRow;return out;}
    const std::size_t headerEnd=text.find('\n');
    if(headerEnd==std::string_view::npos ||
       CsvTrimCR(text.substr(0,headerEnd))!=StudioCsvHeader) {
        out.error=CsvError::UnsupportedHeader;
        return out;
    }
    text.remove_prefix(headerEnd+1);
    Frame pending{};
    std::array<bool,CarCount> occupied{};
    std::size_t inFrame=0;
    std::size_t lineNo=1;
    while(!text.empty()) {
        const auto newline=text.find('\n');
        const auto line=CsvTrimCR(text.substr(0,newline));
        if(newline==std::string_view::npos)text={};
        else text.remove_prefix(newline+1);
        ++lineNo;
        if(line.empty()) {
            out.row=lineNo;
            out.error=CsvError::InvalidRow;
            destination.Reset();
            return out;
        }
        std::array<std::string_view,CsvColumnCount> fields{};
        if(!SplitCsvRow(line,fields)) {
            out.row=lineNo;
            out.error=line.find('"')!=std::string_view::npos?
                CsvError::UnsupportedQuotation:CsvError::WrongColumns;
            destination.Reset();
            return out;
        }
        Frame candidate=pending;
        std::size_t slot=0;
        const auto status=ParseCsvCar(fields,candidate,slot);
        if(status!=CsvError::None) {
            out.row=lineNo;out.column=slot;
            out.error=status;
            destination.Reset();return out;
        }
        if(occupied[slot]) {
            out.error=CsvError::DuplicateSlot;out.row=lineNo;
            destination.Reset();return out;
        }
        pending=candidate;
        occupied[slot]=true;
        ++inFrame;
        ++out.samples;
        if(inFrame==CarCount) {
            if(destination.Size()>=MaximumSamples) {
                out.error=CsvError::TooManyFrames;out.row=lineNo;
                destination.Reset();return out;
            }
            auto receipt=destination.Record(pending);
            if(!receipt.accepted) {
                out.error=CsvError::RejectedPhysicalSample;
                out.row=lineNo;destination.Reset();return out;
            }
            ++out.frames;
            pending={};
            occupied.fill(false);
            inFrame=0;
        }
    }
    if(inFrame!=0) {
        out.error=CsvError::MissingSlot;
        destination.Reset();return out;
    }
    if(!destination.HasPlayback()) {
        out.error=CsvError::MissingSlot;
        destination.Reset();return out;
    }
    out.valid=true;
    out.error=CsvError::None;
    return out;
}

// CSV export requires explicit consent for raw actor identities AND world
// coordinates. There is no anonymous raw format that might imply redaction.
inline CsvWriteResult FormatReplayCsv(const Timeline& timeline,
    CsvWriterPolicy policy) {
    CsvWriteResult out;
    if(!timeline.HasPlayback()||!policy.explicitlyAllowRawLocations||
       !policy.explicitlyAllowActorIds ||policy.maximumBytes<StudioCsvHeader.size())
        return out;
    out.csv=std::string(StudioCsvHeader);out.csv.push_back('\n');
    // to_chars emits locale-independent numeric bytes and rejects buffers
    // that cannot represent a value; no formula or spreadsheet injection.
    const auto field=[&](auto x){
        char bytes[128]{};
        auto [end,err]=std::to_chars(bytes,bytes+sizeof(bytes),x,
            std::chars_format::general);
        if(err==std::errc{})out.csv.append(bytes,end);
        else out.csv.append("ERROR");
        out.csv.push_back(',');
    };
    const auto integer=[&](std::uint64_t x){
        char bytes[32]{};
        auto [end,err]=std::to_chars(bytes,bytes+sizeof(bytes),x);
        if(err==std::errc{})out.csv.append(bytes,end);
        else out.csv.append("ERROR");
        out.csv.push_back(',');
    };
    for(std::size_t n=0;n<timeline.Size();++n) {
        const Frame* frame=timeline.At(n);
        if(!frame||ValidateFrame(*frame)!=Reject::None) {
            out.csv.clear();out.error=CsvError::RejectedPhysicalSample;
            return out;
        }
        for(std::size_t slot=0;slot<CarCount;++slot) {
            const auto& c=frame->cars[slot];
            integer(frame->sourceFrame);
            field(frame->activeSeconds);
            field(frame->deltaSeconds);
            integer(frame->attempt);
            integer(frame->revision);
            integer(static_cast<std::uint64_t>(slot));
            integer(c.actor);
            field(c.position.x);field(c.position.y);field(c.position.z);
            field(c.velocity.x);field(c.velocity.y);field(c.velocity.z);
            field(c.headingRadians);field(c.steering);field(c.throttle);
            field(c.brake);field(c.roadConfidence);
            integer(c.physicalBodyObserved?1u:0u);
            integer(c.roadContactObserved?1u:0u);
            integer(c.engineClockRunning?1u:0u);
            if(out.csv.back()==',')out.csv.back()='\n';
            if(out.csv.size()>policy.maximumBytes ||
               out.csv.size()>CsvMaximumDataBytes) {
                out.csv.clear();out.error=CsvError::TooLarge;
                return out;
            }
            ++out.rows;
        }
        ++out.frames;
    }
    out.valid=true;out.error=CsvError::None;
    return out;
}

} // namespace latebrake::studio
