#pragma once
#include "ReplayStudio/ReplayStudioInputFocus.h"
#include "ReplayStudio/ReplayStudioRivalDebrief.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace latebrake::studio {

// Readable, technology-agnostic UI descriptions. This file does not claim
// screen-reader support until a native platform accessibility adapter exists.
struct UiColor final {
    double red=0.0;
    double green=0.0;
    double blue=0.0;
    double alpha=1.0;
};

inline bool ValidUiColor(UiColor c) noexcept {
    return Finite(c.red)&&Finite(c.green)&&Finite(c.blue)&&Finite(c.alpha)&&
        c.red>=0.0&&c.red<=1.0&&c.green>=0.0&&c.green<=1.0&&
        c.blue>=0.0&&c.blue<=1.0&&c.alpha>=0.0&&c.alpha<=1.0;
}
inline double LinearizeSrgb(double channel) noexcept {
    return channel<=0.04045?channel/12.92:
        std::pow((channel+0.055)/1.055,2.4);
}
inline double RelativeLuminance(UiColor c) noexcept {
    if(!ValidUiColor(c))return -1.0;
    return 0.2126*LinearizeSrgb(c.red)+
           0.7152*LinearizeSrgb(c.green)+
           0.0722*LinearizeSrgb(c.blue);
}
inline UiColor CompositeOver(UiColor foreground,UiColor background) noexcept {
    if(!ValidUiColor(foreground)||!ValidUiColor(background))return {};
    const double a=foreground.alpha;
    return {a*foreground.red+(1-a)*background.red,
            a*foreground.green+(1-a)*background.green,
            a*foreground.blue+(1-a)*background.blue,1.0};
}
inline double ContrastRatio(UiColor first,UiColor second) noexcept {
    const double a=RelativeLuminance(first);
    const double b=RelativeLuminance(second);
    if(a<0.0||b<0.0)return 0.0;
    return (std::max(a,b)+0.05)/(std::min(a,b)+0.05);
}

enum class ContrastLevel : std::uint8_t {
    Unknown, Insufficient, NonTextAcceptable, LargeTextAcceptable,
    StandardTextAcceptable, EnhancedTextAcceptable
};
inline ContrastLevel ClassifyContrast(double ratio) noexcept {
    if(!Finite(ratio)||ratio<=0.0)return ContrastLevel::Unknown;
    if(ratio>=7.0)return ContrastLevel::EnhancedTextAcceptable;
    if(ratio>=4.5)return ContrastLevel::StandardTextAcceptable;
    if(ratio>=3.0)return ContrastLevel::LargeTextAcceptable;
    if(ratio>=2.0)return ContrastLevel::NonTextAcceptable;
    return ContrastLevel::Insufficient;
}

struct AccessiblePalette final {
    bool valid=false;
    UiColor ink{};
    UiColor background{};
    UiColor selected{};
    UiColor focusRing{};
    double textContrast=0.0;
    double selectedContrast=0.0;
    double focusContrast=0.0;
    bool standardTextEligible=false;
    bool smallGlyphEligible=false;
};
inline AccessiblePalette AuditPalette(UiColor ink,UiColor background,
    UiColor selected,UiColor focusRing) noexcept {
    AccessiblePalette out;
    if(!ValidUiColor(ink)||!ValidUiColor(background)||
       !ValidUiColor(selected)||!ValidUiColor(focusRing))return out;
    const UiColor backdrop=CompositeOver(background,{0,0,0,1});
    const UiColor text=CompositeOver(ink,backdrop);
    const UiColor picked=CompositeOver(selected,backdrop);
    const UiColor ring=CompositeOver(focusRing,backdrop);
    out.valid=true;
    out.ink=ink;out.background=background;
    out.selected=selected;out.focusRing=focusRing;
    out.textContrast=ContrastRatio(text,backdrop);
    out.selectedContrast=ContrastRatio(picked,backdrop);
    out.focusContrast=ContrastRatio(ring,backdrop);
    out.standardTextEligible=out.textContrast>=4.5;
    out.smallGlyphEligible=out.focusContrast>=3.0;
    return out;
}

struct AccessibilityPreferences final {
    bool captionsEnabled=true;
    bool reducedMotion=false;
    bool largeText=false;
    bool highContrast=false;
    bool showInputHints=true;
    bool hideRawActorIds=true;
    bool announcePlaybackClock=false;
    double preferredTextScale=1.0;
    double preferredPlaybackRate=1.0;
};
inline bool ValidAccessibilityPreferences(AccessibilityPreferences p) noexcept {
    return Finite(p.preferredTextScale)&&
        p.preferredTextScale>=0.8&&p.preferredTextScale<=2.0&&
        Finite(p.preferredPlaybackRate)&&
        p.preferredPlaybackRate>=0.125&&p.preferredPlaybackRate<=2.0;
}

struct SpokenCaption final {
    bool valid=false;
    double seconds=0.0;
    int focus=-1;
    bool playbackOnly=true;
    bool namesRealPerson=false;
    bool revealsRawActorId=false;
    bool announcesUnverifiedClaim=false;
    std::array<char,192> text{};
    std::string_view Text() const noexcept {
        std::size_t length=0;
        while(length<text.size()&&text[length])++length;
        return {text.data(),length};
    }
};

inline SpokenCaption BuildObservationCaption(const Observation& observation,
    int focus,AccessibilityPreferences settings={}) noexcept {
    SpokenCaption out;
    if(!ValidObservation(observation)||!ValidSlot(focus)||
       !settings.captionsEnabled || !ValidAccessibilityPreferences(settings))
        return out;
    const auto& car=observation.cars[static_cast<std::size_t>(focus)];
    const double kmh=SpeedKmh(Length(car.velocity));
    if(!Finite(kmh))return out;
    int closest=-1;
    double gap=std::numeric_limits<double>::infinity();
    for(int i=0;i<static_cast<int>(CarCount);++i) {
        if(i==focus)continue;
        const double measured=Distance(car.position,
            observation.cars[static_cast<std::size_t>(i)].position);
        if(measured<gap) {closest=i;gap=measured;}
    }
    if(closest<0||!Finite(gap))return out;
    char temp[192]{};
    const int written=std::snprintf(temp,sizeof(temp),
        "Observed car %d: %.0f kilometers per hour; brake %.0f percent; nearest sampled car %d at %.1f meters. No race verdict.",
        focus+1,kmh,100.0*car.brake,closest+1,gap/100.0);
    if(written<=0 || static_cast<std::size_t>(written)>=out.text.size())return out;
    std::copy_n(temp,static_cast<std::size_t>(written),out.text.begin());
    out.valid=true;
    out.seconds=observation.seconds;
    out.focus=focus;
    return out;
}

struct AccessibleControl final {
    bool valid=false;
    StudioFocusTarget target=StudioFocusTarget::Timeline;
    const char* role="button";
    const char* name="unavailable";
    const char* shortcut="";
    bool keyboardOperable=true;
    bool requiresMouse=false;
    bool mutatesGameplay=false;
};

inline AccessibleControl DescribeStudioControl(StudioFocusTarget target) noexcept {
    switch(target) {
    case StudioFocusTarget::Timeline:
        return {true,target,"slider","Replay timeline","Left and Right",true,false,false};
    case StudioFocusTarget::PlayPause:
        return {true,target,"button","Play or pause preview","Space",true,false,false};
    case StudioFocusTarget::StepBack:
        return {true,target,"button","Step back","J",true,false,false};
    case StudioFocusTarget::StepForward:
        return {true,target,"button","Step forward","L",true,false,false};
    case StudioFocusTarget::Focus:
        return {true,target,"button","Next replay car","Down arrow",true,false,false};
    case StudioFocusTarget::Speed:
        return {true,target,"button","Playback speed","R or S",true,false,false};
    case StudioFocusTarget::Clips:
        return {true,target,"list","Edited clips","Page up or down",true,false,false};
    case StudioFocusTarget::View:
        return {true,target,"region","Replay map","",true,false,false};
    case StudioFocusTarget::Captions:
        return {true,target,"button","Toggle captions","C",true,false,false};
    case StudioFocusTarget::Trails:
        return {true,target,"button","Toggle observed trails","",true,false,false};
    case StudioFocusTarget::Settings:
        return {true,target,"button","Replay preferences","",true,false,false};
    case StudioFocusTarget::Close:
        return {true,target,"button","Close Replay Studio","Escape",true,false,false};
    default:return {};
    }
}

} // namespace latebrake::studio
