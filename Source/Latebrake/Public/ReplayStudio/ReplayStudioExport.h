#pragma once
#include "ReplayStudio/ReplayStudioSession.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace latebrake::studio {

struct ExportPermission final {
    bool explicitUserConsent=false;
    bool localOnly=true;
    bool includeRawActorIds=false;
    bool includeWorldCoordinates=false;
    bool includePreciseSourceTimes=false;
    bool publishToNetwork=false;
    bool allowGameplayImport=false;
};

inline bool ValidExportPermission(const ExportPermission& p) noexcept {
    return p.explicitUserConsent && p.localOnly &&
        !p.publishToNetwork && !p.allowGameplayImport;
}

struct ExportResult final {
    bool valid=false;
    std::string content{};
    std::size_t observations=0;
    bool containsRawActorIds=false;
    bool containsWorldCoordinates=false;
    bool containsPreciseSourceTimes=false;
    bool transmitted=false;
};

inline std::string EscapeJson(std::string_view text) {
    static constexpr std::array<char,16> Hex{
        '0','1','2','3','4','5','6','7','8','9','a','b','c','d','e','f'
    };
    std::string out;
    out.reserve(text.size()+4);
    for(const unsigned char c:text) {
        switch(c) {
        case '"':out+="\\\"";break;
        case '\\':out+="\\\\";break;
        case '\n':out+="\\n";break;
        case '\r':out+="\\r";break;
        case '\t':out+="\\t";break;
        default:
            if(c<0x20) {
                out+="\\u00";
                out+=Hex[c>>4u];
                out+=Hex[c&0x0fu];
            } else out+=static_cast<char>(c);
            break;
        }
    }
    return out;
}

inline std::string CsvCell(std::string_view value) {
    // Prefix spreadsheet formula-like data before CSV quoting, not after.
    // Data remains a human-readable string rather than a formula.
    const bool guard=!value.empty() &&
        (value[0]=='='||value[0]=='+'||value[0]=='-'||value[0]=='@'||
         value[0]=='\t'||value[0]=='\r');
    std::string result;
    result.reserve(value.size()+5);
    result+='"';
    if(guard)result+='\'';
    for(const char c:value) {
        if(c=='"')result+="\"\"";
        else if(c=='\r'||c=='\n')result+=' ';
        else result+=c;
    }
    result+='"';
    return result;
}

inline std::string FormatNumber(double value,int digits=3) {
    if(!Finite(value)||digits<0||digits>9)return "null";
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream<<std::fixed<<std::setprecision(digits)<<value;
    return stream.str();
}

inline ExportResult ExportSessionSummaryJson(const Session& session,
    const ExportPermission& permission) {
    ExportResult result;
    if(!session.Sealed() || !session.Readout().valid ||
       !ValidExportPermission(permission))return result;
    const auto& readout=session.Readout();
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"{\"format\":\"latebrake-replay-summary\",\"version\":2";
    out<<",\"sourceOnly\":true,\"simulationAuthority\":false";
    out<<",\"imported\":"<<(session.Imported()?"true":"false");
    out<<",\"attempt\":"<<readout.attempt;
    out<<",\"frames\":"<<readout.acceptedFrames;
    out<<",\"quality\":\""<<QualityGradeName(readout.quality)<<"\"";
    out<<",\"durationSeconds\":"<<FormatNumber(readout.lastSeconds-
        readout.firstSeconds,2);
    out<<",\"eventCount\":"<<readout.eventCount;
    out<<",\"sourceFrameGaps\":"<<readout.sourceFrameGaps;
    out<<",\"actors\":[";
    for(std::size_t i=0;i<CarCount;++i) {
        if(i)out<<',';
        out<<"{\"slot\":"<<i;
        if(permission.includeRawActorIds)
            out<<",\"actorId\":"<<session.Frames().First()->cars[i].actor;
        out<<",\"meanSampledSpeedKmh\":"<<
            FormatNumber(readout.sampledSpeedKmh[i],2);
        out<<",\"sampledPathMeters\":"<<
            FormatNumber(readout.sampledDistanceMeters[i],2);
        out<<",\"brakingSeconds\":"<<
            FormatNumber(readout.brakingSeconds[i],3);
        out<<",\"closestObservedOpponentMeters\":"<<
            FormatNumber(readout.closestOpponentMeters[i],2);
        out<<'}';
    }
    out<<"]}";
    result.valid=true;
    result.content=out.str();
    result.observations=readout.acceptedFrames;
    result.containsRawActorIds=permission.includeRawActorIds;
    return result;
}

inline ExportResult ExportSessionCsv(const Session& session,
    const ExportPermission& permission,TimeRange range={},
    bool filterRange=false) {
    ExportResult result;
    if(!session.Sealed()||!ValidExportPermission(permission)||
       (filterRange&&!range.Valid()))return result;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"source_frame,slot,speed_kmh,throttle,brake,steering,contact_confidence";
    if(permission.includeRawActorIds)out<<",actor_id";
    if(permission.includeWorldCoordinates)out<<",world_x_cm,world_y_cm,world_z_cm";
    if(permission.includePreciseSourceTimes)out<<",active_seconds";
    out<<'\n';
    for(std::size_t i=0;i<session.Frames().Size();++i) {
        const Frame* frame=session.Frames().At(i);
        if(filterRange&&!range.Contains(frame->activeSeconds))continue;
        for(std::size_t slot=0;slot<CarCount;++slot) {
            const auto& car=frame->cars[slot];
            out<<frame->sourceFrame<<','<<slot<<','<<
                FormatNumber(SpeedKmh(Length(car.velocity)),3)<<','<<
                FormatNumber(car.throttle,4)<<','<<
                FormatNumber(car.brake,4)<<','<<
                FormatNumber(car.steering,4)<<','<<
                FormatNumber(car.roadConfidence,4);
            if(permission.includeRawActorIds)out<<','<<car.actor;
            if(permission.includeWorldCoordinates)
                out<<','<<FormatNumber(car.position.x,2)<<','<<
                    FormatNumber(car.position.y,2)<<','<<
                    FormatNumber(car.position.z,2);
            if(permission.includePreciseSourceTimes)
                out<<','<<FormatNumber(frame->activeSeconds,6);
            out<<'\n';
            ++result.observations;
        }
    }
    result.valid=result.observations>0;
    if(result.valid)result.content=out.str();
    result.containsRawActorIds=permission.includeRawActorIds;
    result.containsWorldCoordinates=permission.includeWorldCoordinates;
    result.containsPreciseSourceTimes=permission.includePreciseSourceTimes;
    return result;
}

inline ExportResult ExportEventsCsv(const Session& session,
    const ExportPermission& permission) {
    ExportResult result;
    if(!session.Sealed()||!ValidExportPermission(permission))return result;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"type,focus_slot,other_slot,measure,source_confidence";
    if(permission.includePreciseSourceTimes)out<<",active_seconds";
    out<<'\n';
    for(std::size_t i=0;i<session.Events().Size();++i) {
        const Event* event=session.Events().At(i);
        if(!event||!ValidEvent(*event))return {};
        out<<CsvCell(EventName(event->type))<<','<<event->primary<<','<<
            event->other<<','<<FormatNumber(event->measure,3)<<','<<
            FormatNumber(event->confidence,3);
        if(permission.includePreciseSourceTimes)
            out<<','<<FormatNumber(event->seconds,6);
        out<<'\n';
        ++result.observations;
    }
    result.valid=true;
    result.content=out.str();
    result.containsPreciseSourceTimes=permission.includePreciseSourceTimes;
    return result;
}

inline ExportResult ExportAnnotationsCsv(const Session& session,
    const ExportPermission& permission) {
    ExportResult result;
    if(!session.Sealed()||!ValidExportPermission(permission))return result;
    const auto& notebook=session.Notes().Read();
    if(!ValidAnnotationRecord(notebook,session.Frames()))return result;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"id,kind,slot,source_frame,tag,note,review_confirmed\n";
    for(std::size_t i=0;i<notebook.count;++i) {
        const auto& note=notebook.annotations[i];
        out<<note.id<<','<<static_cast<int>(note.kind)<<','<<
            note.focusSlot<<','<<note.sourceFrame<<','<<
            CsvCell(note.Tag())<<','<<CsvCell(note.Body())<<','<<
            (note.humanReviewConfirmed?"true":"false")<<'\n';
        ++result.observations;
    }
    result.valid=true;
    result.content=out.str();
    return result;
}

} // namespace latebrake::studio
