#pragma once
#include "ReplayStudio/ReplayStudioExport.h"
#include "ReplayStudio/ReplayStudioSvg.h"
#include "ReplayStudio/ReplayStudioCourse.h"
#include "ReplayStudio/ReplayStudioRivalDebrief.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

namespace latebrake::studio {

// Offline, zero-JavaScript HTML report. This is a descriptive visualization
// of accepted chassis samples, never a track-contact, finish or race verdict.
// It purposely does not expose session tokens, raw actor IDs, coordinates,
// or source timestamps. No network-linked resources, scripts or iframes.
inline constexpr std::size_t MaximumHtmlBytes=512*1024;
struct HtmlPolicy final {
    bool explicitLocalConsent=false;
    bool compact=false;
    bool printFriendly=false;
    bool includeVisualTrack=false;
    bool includeRawWorldCoordinates=false;
    bool includeActorIds=false;
    bool includePreciseClock=false;
    bool permitExternalResources=false;
    bool permitJavaScript=false;
    bool networkPublish=false;
    int focusSlot=0;
};
struct HtmlResult final {
    bool valid=false;
    std::string html{};
    std::size_t carRows=0;
    bool scriptFree=true;
    bool networkFree=true;
    bool rawIdentifiers=false;
    bool worldCoordinates=false;
    bool preciseTimestamps=false;
};
inline bool SafeHtmlPolicy(const HtmlPolicy& p) noexcept {
    return p.explicitLocalConsent&&ValidSlot(p.focusSlot)&&
        !p.includeRawWorldCoordinates&&!p.includeActorIds&&
        !p.includePreciseClock&&!p.permitExternalResources&&
        !p.permitJavaScript&&!p.networkPublish;
}
inline bool SafeHtmlCaption(std::string_view text) noexcept {
    if(text.empty()||text.size()>100)return false;
    for(unsigned char c:text) {
        if(c<32||c==127)return false;
    }
    return true;
}
inline std::string EscapeHtml(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for(unsigned char c:text) {
        switch(c) {
            case '&':out+="&amp;";break;
            case '<':out+="&lt;";break;
            case '>':out+="&gt;";break;
            case '"':out+="&quot;";break;
            case '\'':out+="&#39;";break;
            default:
                if(c>=32&&c!=127)out+=static_cast<char>(c);
                break;
        }
    }
    return out;
}
inline const char* HtmlQualityText(QualityGrade grade) noexcept {
    switch(grade) {
        case QualityGrade::NoEvidence:return "Not enough source evidence";
        default:return QualityGradeName(grade);
    }
}
inline void EmitHtmlCss(std::ostringstream& out,bool compact,bool printFriendly) {
    out<<"<style>\n"
       <<":root{color-scheme:dark;font-family:system-ui,Segoe UI,Arial,sans-serif;"
         "background:#0d1622;color:#edf4fc}"
       <<"*{box-sizing:border-box}body{margin:0 auto;max-width:1180px;padding:24px}"
       <<"header{border-bottom:2px solid #f6bf52;padding-bottom:14px;margin-bottom:20px}"
       <<"h1,h2,h3{margin:.2em 0 .65em}h1{font-size:1.8rem}h2{font-size:1.3rem}"
       <<"p{line-height:1.55;max-width:80ch}"
       <<".muted{color:#afc0d1}.danger{color:#ffbf9b}.safe{color:#a9f1ca}"
       <<".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(215px,1fr));gap:12px}"
       <<".card{border:1px solid #3d536b;border-radius:12px;background:#172738;padding:15px}"
       <<".stat{font-weight:700;font-size:1.65rem;letter-spacing:.01em}"
       <<".eyebrow{text-transform:uppercase;letter-spacing:.11em;font-size:.72rem;color:#b5cadc}"
       <<"table{border-collapse:collapse;width:100%;min-width:690px}th,td{padding:11px 13px;"
         "border-bottom:1px solid #3e5368;text-align:right}th:first-child,td:first-child{text-align:left}"
       <<"th{color:#f6cc7b;background:#1e3144}tbody tr:nth-child(even){background:#172839}"
       <<".tablewrap{overflow-x:auto}caption{text-align:left;margin:0 0 8px;color:#c4d4e3}"
       <<".chart{display:flex;align-items:end;gap:4px;height:140px;padding:15px 0 8px;"
         "border-bottom:1px solid #5c6b7d}.bar{flex:1;min-width:4px;background:#3eafca;"
         "border-radius:3px 3px 0 0}"
       <<".track{width:100%;max-height:440px;object-fit:contain;background:#192b3c}"
       <<".footer{padding-top:14px;border-top:1px solid #34485a;margin-top:24px}"
       <<"@media(max-width:600px){body{padding:12px}h1{font-size:1.35rem}"
         "table{min-width:560px}th,td{padding:8px 10px}}";
    if(compact)out<<"body{max-width:900px}.card{padding:10px}.grid{gap:7px}";
    if(printFriendly)out<<"@media print{:root{background:#fff;color:#111}body{padding:0}"
        ".card{background:#fff;border-color:#777}.muted{color:#444}"
        ".eyebrow{color:#333}th{background:#eee;color:#222}"
        "tbody tr:nth-child(even){background:#f7f7f7}}";
    out<<"</style>\n";
}
inline void EmitHtmlSummary(std::ostringstream& out,const Session& session) {
    const auto& r=session.Readout();
    const auto& quality=session.Quality();
    out<<"<section aria-label=\"Session overview\"><h2>Source overview</h2><div class=\"grid\">";
    auto card=[&](std::string_view label,std::string value) {
        out<<"<div class=\"card\"><div class=\"eyebrow\">"<<label
           <<"</div><div class=\"stat\">"<<value<<"</div></div>";
    };
    card("Accepted six-car frames",std::to_string(r.acceptedFrames));
    card("Observed duration",FormatNumber(r.lastSeconds-r.firstSeconds,2)+" s");
    card("Evidence quality",EscapeHtml(HtmlQualityText(r.quality)));
    card("Source-derived events",std::to_string(r.eventCount));
    card("Source frame gaps",std::to_string(r.sourceFrameGaps));
    card("Coverage ratio",FormatNumber(quality.coverage*100.0,1)+"%");
    out<<"</div><p class=\"muted\">Accepted frames are observational evidence. "
          "This review does not authenticate the original road surface, award credits, "
          "calculate official positions or change physics.</p></section>\n";
}
inline void EmitHtmlCarTable(std::ostringstream& out,const Session& session,int focus) {
    const auto& r=session.Readout();
    const auto& stats=session.Statistics();
    out<<"<section aria-label=\"Observed car statistics\"><h2>Six-car motion table</h2>"
          "<div class=\"tablewrap\"><table><caption>Source samples only; speeds, "
          "path distances and gaps are descriptive</caption>"
          "<thead><tr><th scope=\"col\">Observed slot</th>"
          "<th scope=\"col\">Mean speed km/h</th>"
          "<th scope=\"col\">Peak speed km/h</th>"
          "<th scope=\"col\">Path m</th>"
          "<th scope=\"col\">Braking s</th>"
          "<th scope=\"col\">Nearest gap m</th></tr></thead><tbody>";
    for(std::size_t i=0;i<CarCount;++i) {
        const bool active=static_cast<int>(i)==focus;
        out<<"<tr"<<(active?" class=\"safe\"":"")<<"><th scope=\"row\">"
           <<(i==0?"Player observation":"AI observation")<<' '<<i
           <<(active?" (selected)":"")<<"</th><td>"
           <<FormatNumber(r.sampledSpeedKmh[i],1)<<"</td><td>"
           <<FormatNumber(stats.cars[i].speedKmh.maximum,1)<<"</td><td>"
           <<FormatNumber(r.sampledDistanceMeters[i],1)<<"</td><td>"
           <<FormatNumber(r.brakingSeconds[i],2)<<"</td><td>"
           <<FormatNumber(r.closestOpponentMeters[i],2)<<"</td></tr>";
    }
    out<<"</tbody></table></div></section>\n";
}
inline void EmitHtmlSpeedChart(std::ostringstream& out,const Session& session,int focus) {
    const auto& stats=session.Statistics().cars[static_cast<std::size_t>(focus)];
    if(!stats.valid)return;
    std::uint64_t maximum=0,total=0;
    for(auto count:stats.speedHistogram) {maximum=std::max(maximum,count);total+=count;}
    out<<"<section aria-label=\"Sampled speed distribution\"><h2>Selected car speed distribution</h2>"
          "<p class=\"muted\">Each bar represents accepted source frames in a 36 km/h band. "
          "This is not an official timing histogram.</p>"
          "<div class=\"chart\" role=\"img\" aria-label=\"Sample speed histogram\">";
    for(std::size_t i=0;i<SpeedBuckets;++i) {
        const double percentage=maximum?100.0*static_cast<double>(stats.speedHistogram[i])/
            static_cast<double>(maximum):0.0;
        const int height=std::clamp(static_cast<int>(std::round(percentage)),1,100);
        out<<"<span class=\"bar\" style=\"height:"<<height
           <<"%\" title=\"Speed band "<<i<<" has "<<stats.speedHistogram[i]
           <<" source samples\"></span>";
    }
    out<<"</div><p class=\"muted\">Samples classified: "<<total<<"</p></section>\n";
}
inline HtmlResult BuildReplayHtml(const Session& session,
    HtmlPolicy policy,std::string_view caption="LateBrake source replay review") {
    HtmlResult result;
    if(!session.Sealed()||!session.Readout().valid||!SafeHtmlPolicy(policy)||
       !SafeHtmlCaption(caption))return result;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">"
          "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
          "<meta name=\"referrer\" content=\"no-referrer\">"
          "<meta http-equiv=\"Content-Security-Policy\" "
          "content=\"default-src 'none'; style-src 'unsafe-inline'; img-src data:; "
          "base-uri 'none'; form-action 'none'\">"
          "<title>"<<EscapeHtml(caption)<<"</title>";
    EmitHtmlCss(out,policy.compact,policy.printFriendly);
    out<<"</head><body><header><h1>"<<EscapeHtml(caption)
       <<"</h1><p class=\"muted\">Local offline replay evidence review";
    if(session.Imported())out<<" (imported, not native-authenticated)";
    out<<"</p></header>";
    EmitHtmlSummary(out,session);
    EmitHtmlCarTable(out,session,policy.focusSlot);
    EmitHtmlSpeedChart(out,session,policy.focusSlot);
    if(policy.includeVisualTrack) {
        SvgExportPolicy svg;
        svg.explicitLocalConsent=true;
        svg.focusSlot=policy.focusSlot;
        svg.includeSampledPaths=true;
        auto image=RenderReplaySvg(session.Frames(),svg,"Sampled car path on authored course");
        if(!image.valid)return result;
        out<<"<section><h2>Source path schematic</h2><figure>"
           <<image.content<<"<figcaption>Decorative authored course and sampled positions. "
             "Not a collision or road-surface verdict.</figcaption></figure></section>";
    }
    out<<"<footer class=\"footer muted\">OFFLINE REVIEW ONLY - no official "
          "results, records, rewards or gameplay authority; no network requests.</footer>"
          "</body></html>\n";
    result.html=out.str();
    if(result.html.size()>MaximumHtmlBytes) return {};
    result.valid=true;
    result.carRows=CarCount;
    return result;
}

} // namespace latebrake::studio
