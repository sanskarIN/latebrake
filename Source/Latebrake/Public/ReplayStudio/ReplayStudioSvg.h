#pragma once
#include "ReplayStudio/ReplayStudioCourse.h"
#include "ReplayStudio/ReplayStudioTrails.h"
#include "ReplayStudio/ReplayStudioAnnotations.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

namespace latebrake::studio {

struct SvgExportPolicy final {
    bool explicitLocalConsent=false;
    bool includeSampledPaths=false;
    bool publishToNetwork=false;
    bool includeActorIdentifiers=false;
    bool allowScript=false;
    bool allowExternalImages=false;
    int focusSlot=0;
    std::size_t maximumSegments=160;
};

inline bool ValidSvgExportPolicy(SvgExportPolicy policy) noexcept {
    return policy.explicitLocalConsent&&!policy.publishToNetwork&&
        !policy.allowScript&&!policy.allowExternalImages&&
        !policy.includeActorIdentifiers&&ValidSlot(policy.focusSlot)&&
        policy.maximumSegments>=4&&policy.maximumSegments<=MaximumTrailSegments;
}

inline std::string EscapeSvgText(std::string_view raw) {
    std::string result;
    result.reserve(raw.size());
    for(const char c:raw) {
        switch(c) {
        case '&':result+="&amp;";break;
        case '<':result+="&lt;";break;
        case '>':result+="&gt;";break;
        case '"':result+="&quot;";break;
        case '\'':result+="&apos;";break;
        default:
            if(static_cast<unsigned char>(c)>=0x20u&&
               static_cast<unsigned char>(c)<0x7fu)result+=c;
            break;
        }
    }
    return result;
}

struct SvgResult final {
    bool valid=false;
    std::string content{};
    std::size_t pathSegments=0;
    bool includesRawActorIds=false;
    bool includesWorldCoordinates=false;
    bool hasScripts=false;
    bool accessesNetwork=false;
};

inline SvgResult RenderReplaySvg(const Timeline& timeline,
    const SvgExportPolicy& policy,std::string_view caption="LateBrake sampled replay") {
    SvgResult result;
    if(!timeline.HasPlayback()||!ValidSvgExportPolicy(policy)||
       !SafeAnnotationText(caption,160))return result;
    constexpr Rect canvas{25,50,950,650};
    constexpr double width=1000.0;
    constexpr double height=750.0;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<std::fixed<<std::setprecision(2);
    out<<"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 "
       <<width<<' '<<height<<"\" role=\"img\">\n";
    out<<"<title>"<<EscapeSvgText(caption)<<"</title>\n";
    out<<"<desc>Source-only observed six-car replay. This is not a "
          "collision or race result verdict.</desc>\n";
    out<<"<rect width=\"1000\" height=\"750\" fill=\"#0c1723\"/>\n";
    out<<"<rect x=\"25\" y=\"50\" width=\"950\" height=\"650\" "
          "fill=\"#162839\" rx=\"12\"/>\n";
    out<<"<text x=\"38\" y=\"32\" fill=\"#fff2cf\" "
          "font-size=\"18\">"<<EscapeSvgText(caption)<<"</text>\n";
    out<<"<g fill=\"none\" stroke=\"#9daab5\" "
          "stroke-linecap=\"round\" stroke-linejoin=\"round\">\n";
    for(std::size_t i=0;i<ReferenceCircuitCorners.size();++i) {
        const auto a=ProjectScreen(ReferenceCircuitCorners[i],canvas);
        const auto b=ProjectScreen(ReferenceCircuitCorners[
            (i+1)%ReferenceCircuitCorners.size()],canvas);
        if(!a.valid||!b.valid)return {};
        out<<"<line x1=\""<<a.x<<"\" y1=\""<<a.y<<"\" x2=\""
           <<b.x<<"\" y2=\""<<b.y<<"\" stroke-width=\"5\"/>\n";
        out<<"<circle cx=\""<<a.x<<"\" cy=\""<<a.y
           <<"\" r=\"8\" fill=\"#fbbf5c\" stroke=\"#162839\"/>\n";
    }
    out<<"</g>\n";
    if(policy.includeSampledPaths) {
        const auto trail=BuildReplayTrail(timeline,policy.focusSlot,
            canvas,{},false,policy.maximumSegments);
        if(!trail.valid)return {};
        out<<"<g fill=\"none\" stroke=\"#47d9eb\" "
              "stroke-width=\"3\" stroke-linecap=\"round\">\n";
        for(std::size_t i=0;i<trail.segmentCount;++i) {
            const auto& s=trail.segments[i];
            if(!s.valid||!s.begin.valid||!s.end.valid)return {};
            out<<"<line x1=\""<<s.begin.x<<"\" y1=\""<<s.begin.y
               <<"\" x2=\""<<s.end.x<<"\" y2=\""<<s.end.y
               <<"\" opacity=\"0.85\"/>\n";
            ++result.pathSegments;
        }
        out<<"</g>\n";
    }
    out<<"<text x=\"38\" y=\"729\" fill=\"#b9c7d2\" "
          "font-size=\"14\">LOCAL VIEW | SIX-CAR OBSERVATIONS | "
          "NOT OFFICIAL RACE DATA</text>\n";
    out<<"</svg>\n";
    result.content=out.str();
    result.valid=result.content.size()<200'000;
    result.includesWorldCoordinates=policy.includeSampledPaths;
    return result;
}

} // namespace latebrake::studio
