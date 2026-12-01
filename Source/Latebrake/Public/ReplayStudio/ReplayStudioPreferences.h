#pragma once
#include "ReplayStudio/ReplayStudioAccessibility.h"
#include "ReplayStudio/ReplayStudioArchive.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace latebrake::studio {

// Portable preferences have their own checksum/version namespace and must
// never be routed through the game's player progress save path.
inline constexpr std::array<std::uint8_t,8> PreferencesMagic{
    {'L','B','R','P','R','E','F','2'}};
inline constexpr std::uint32_t PreferencesVersion=2;
inline constexpr std::size_t PreferencesMaxBytes=512;

enum class ReplayBackground : std::uint8_t {
    DarkSlate, HighContrastBlack, LightSlate
};
enum class ReplayDetailLevel : std::uint8_t {
    Compact, Standard, Technical
};

struct StudioPreferences final {
    std::uint32_t version=PreferencesVersion;
    ReplayBackground background=ReplayBackground::DarkSlate;
    ReplayDetailLevel detail=ReplayDetailLevel::Standard;
    AccessibilityPreferences accessibility{};
    bool showTelemetry=true;
    bool showTraffic=true;
    bool showTrails=true;
    bool showHeatmap=false;
    bool showEventFilmstrip=true;
    bool snapToSamples=false;
    bool rememberFocus=false;
    bool allowLocalArchiveExport=false;
    bool allowRawSampleExport=false;
    int preferredFocusSlot=0;
    double trailSeconds=2.0;
    double mapZoom=1.0;
    double markerSize=1.0;
    double playheadSeekSeconds=0.5;
    std::uint64_t savedRevision=0;
};

inline bool ValidStudioPreferences(const StudioPreferences& p) noexcept {
    if(p.version!=PreferencesVersion ||
       p.background>ReplayBackground::LightSlate ||
       p.detail>ReplayDetailLevel::Technical ||
       !ValidAccessibilityPreferences(p.accessibility) ||
       !ValidSlot(p.preferredFocusSlot) ||
       !Finite(p.trailSeconds)||p.trailSeconds<0.25||p.trailSeconds>10.0 ||
       !Finite(p.mapZoom)||p.mapZoom<0.5||p.mapZoom>5.0 ||
       !Finite(p.markerSize)||p.markerSize<0.5||p.markerSize>3.0 ||
       !Finite(p.playheadSeekSeconds)||p.playheadSeekSeconds<0.05||
       p.playheadSeekSeconds>10.0)return false;
    return true;
}

inline std::uint32_t PreferencesFlags(StudioPreferences p) noexcept {
    const auto bit=[](bool flag,unsigned position)->std::uint32_t {
        return flag?(1u<<position):0u;
    };
    return bit(p.showTelemetry,0)|bit(p.showTraffic,1)|
        bit(p.showTrails,2)|bit(p.showHeatmap,3)|
        bit(p.showEventFilmstrip,4)|bit(p.snapToSamples,5)|
        bit(p.rememberFocus,6)|bit(p.allowLocalArchiveExport,7)|
        bit(p.allowRawSampleExport,8)|
        bit(p.accessibility.captionsEnabled,9)|
        bit(p.accessibility.reducedMotion,10)|
        bit(p.accessibility.largeText,11)|
        bit(p.accessibility.highContrast,12)|
        bit(p.accessibility.showInputHints,13)|
        bit(p.accessibility.hideRawActorIds,14)|
        bit(p.accessibility.announcePlaybackClock,15);
}
inline constexpr std::uint32_t PreferencesKnownFlags=(1u<<16u)-1u;
inline void RestorePreferencesFlags(StudioPreferences& p,std::uint32_t flags) noexcept {
    const auto bit=[flags](unsigned position)->bool {
        return (flags&(1u<<position))!=0u;
    };
    p.showTelemetry=bit(0);p.showTraffic=bit(1);
    p.showTrails=bit(2);p.showHeatmap=bit(3);
    p.showEventFilmstrip=bit(4);p.snapToSamples=bit(5);
    p.rememberFocus=bit(6);p.allowLocalArchiveExport=bit(7);
    p.allowRawSampleExport=bit(8);
    p.accessibility.captionsEnabled=bit(9);
    p.accessibility.reducedMotion=bit(10);
    p.accessibility.largeText=bit(11);
    p.accessibility.highContrast=bit(12);
    p.accessibility.showInputHints=bit(13);
    p.accessibility.hideRawActorIds=bit(14);
    p.accessibility.announcePlaybackClock=bit(15);
}

struct PreferencesReceipt final {
    bool valid=false;
    bool checksumVerified=false;
    bool futureVersion=false;
    bool safetyDefaultsApplied=false;
    bool writesGameplaySave=false;
    std::uint32_t crc=0;
    std::size_t bytes=0;
};

struct EncodedPreferences final {
    PreferencesReceipt receipt{};
    std::vector<std::uint8_t> bytes{};
};

inline EncodedPreferences EncodePreferences(StudioPreferences settings) {
    EncodedPreferences out;
    if(!ValidStudioPreferences(settings))return out;
    ArchiveWriter writer;
    for(auto byte:PreferencesMagic)if(!writer.Byte(byte))return {};
    if(!writer.U32(PreferencesVersion)||
       !writer.U32(PreferencesFlags(settings))||
       !writer.Byte(static_cast<std::uint8_t>(settings.background))||
       !writer.Byte(static_cast<std::uint8_t>(settings.detail))||
       !writer.Byte(static_cast<std::uint8_t>(settings.preferredFocusSlot))||
       !writer.Byte(0)||
       !writer.Double(settings.accessibility.preferredTextScale)||
       !writer.Double(settings.accessibility.preferredPlaybackRate)||
       !writer.Double(settings.trailSeconds)||
       !writer.Double(settings.mapZoom)||
       !writer.Double(settings.markerSize)||
       !writer.Double(settings.playheadSeekSeconds)||
       !writer.U64(settings.savedRevision))return {};
    const auto crc=ArchiveChecksum(writer.Read());
    if(!writer.U32(crc))return {};
    out.bytes=writer.Release();
    if(out.bytes.size()>PreferencesMaxBytes)return {};
    out.receipt={true,true,false,false,false,crc,out.bytes.size()};
    return out;
}

inline PreferencesReceipt DecodePreferences(std::span<const std::uint8_t> bytes,
    StudioPreferences& destination) noexcept {
    destination={};
    PreferencesReceipt out;
    out.bytes=bytes.size();
    if(bytes.size()>PreferencesMaxBytes || bytes.size()<20)return out;
    ArchiveReader reader(bytes);
    for(auto expected:PreferencesMagic) {
        std::uint8_t actual=0;
        if(!reader.Byte(actual)||actual!=expected)return out;
    }
    std::uint32_t version=0,flags=0;
    if(!reader.U32(version)||!reader.U32(flags))return out;
    if(version!=PreferencesVersion){out.futureVersion=version>PreferencesVersion;return out;}
    if((flags&~PreferencesKnownFlags)!=0)return out;
    StudioPreferences candidate;
    std::uint8_t background=0,detail=0,focus=0,reserved=0;
    if(!reader.Byte(background)||!reader.Byte(detail)||
       !reader.Byte(focus)||!reader.Byte(reserved)||reserved!=0)return out;
    candidate.background=static_cast<ReplayBackground>(background);
    candidate.detail=static_cast<ReplayDetailLevel>(detail);
    candidate.preferredFocusSlot=static_cast<int>(focus);
    if(!reader.Double(candidate.accessibility.preferredTextScale)||
       !reader.Double(candidate.accessibility.preferredPlaybackRate)||
       !reader.Double(candidate.trailSeconds)||
       !reader.Double(candidate.mapZoom)||
       !reader.Double(candidate.markerSize)||
       !reader.Double(candidate.playheadSeekSeconds)||
       !reader.U64(candidate.savedRevision))return out;
    std::uint32_t stored=0;
    if(!reader.U32(stored)||reader.Position()!=bytes.size())return out;
    const auto measured=ArchiveChecksum(bytes.first(bytes.size()-4));
    if(measured!=stored)return out;
    out.checksumVerified=true;
    RestorePreferencesFlags(candidate,flags);
    if(!ValidStudioPreferences(candidate))return out;
    // Preserve privacy defaults on imported or untrusted preference files.
    // A file may alter visual settings, but must not silently enable raw
    // coordinate/identity export for a new installation.
    if(candidate.allowRawSampleExport || candidate.allowLocalArchiveExport) {
        candidate.allowRawSampleExport=false;
        candidate.allowLocalArchiveExport=false;
        out.safetyDefaultsApplied=true;
    }
    destination=candidate;
    out.valid=true;out.crc=stored;
    return out;
}

class StudioPreferenceStore final {
public:
    void Reset() noexcept {preferences_={};revision_=0;}
    StudioPreferences Read() const noexcept {return preferences_;}
    std::uint64_t Revision() const noexcept {return revision_;}
    bool Update(StudioPreferences request) noexcept {
        if(!ValidStudioPreferences(request)||revision_==
           std::numeric_limits<std::uint64_t>::max())return false;
        // Export consent is never persisted across sessions.
        request.allowLocalArchiveExport=false;
        request.allowRawSampleExport=false;
        request.savedRevision=revision_+1;
        preferences_=request;
        ++revision_;
        return true;
    }
    bool Restore(std::span<const std::uint8_t> bytes) noexcept {
        StudioPreferences read;
        auto receipt=DecodePreferences(bytes,read);
        if(!receipt.valid)return false;
        preferences_=read;
        revision_=read.savedRevision;
        return true;
    }
    EncodedPreferences Save() const {return EncodePreferences(preferences_);}
private:
    StudioPreferences preferences_{};
    std::uint64_t revision_=0;
};

} // namespace latebrake::studio
