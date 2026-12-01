#include "ReplayStudio/ReplayStudioArchiveIO.h"
#include "ReplayStudio/ReplayStudioExport.h"
#include "ReplayStudio/ReplayStudioHeatmap.h"
#include "ReplayStudio/ReplayStudioSearch.h"
#include "ReplayStudio/ReplayStudioDigest.h"
#include "ReplayStudio/ReplayStudioInsightDeck.h"
#include "ReplayStudio/ReplayStudioProgressGrid.h"
#include "ReplayStudio/ReplayStudioQuantiles.h"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <locale>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace latebrake::studio;

struct Arguments final {
    std::string operation;
    std::filesystem::path input{};
    std::filesystem::path output{};
    int slot=0;
    int other=-1;
    double minimumSpeedKmh=0.0;
    double maximumSpeedKmh=540.0;
    double startSeconds=0.0;
    double endSeconds=0.0;
    bool filterTime=false;
    bool consent=false;
    bool privateExport=false;
    bool includeCoordinates=false;
    bool includeActorId=false;
    bool includeTimes=false;
    bool valid=false;
};

void PrintUsage() {
    std::cerr<<"Usage: replay-studio <inspect|quality|traffic|events|heatmap|search|csv|digest|brakes|line|margins|inputs|insights|quantiles> <archive.lbrs> [options]\n"
        "  --slot 0..5      Select an observed car (default: 0)\n"
        "  --other 0..5     Select another car for gap searches\n"
        "  --min-speed N    Minimum sampled speed in km/h\n"
        "  --max-speed N    Maximum sampled speed in km/h\n"
        "  --start N --end N   Filter by active-clock interval\n"
        "  --out FILE       Output path for --operation csv\n"
        "  --consent        Explicit opt-in for local exports\n"
        "  --private        Enable raw private local data with --consent\n"
        "  --actor          Include raw actor IDs, requires --private\n"
        "  --coordinates    Include raw world positions, requires --private\n"
        "  --times          Include precise clock times, requires --private\n"
        "All analysis is replay-only; it cannot grant race credit.\n";
}

template<class T>
bool ParseNumber(std::string_view text,T& output) {
    T value{};
    if constexpr (std::is_integral_v<T>) {
        const auto [end,error]=std::from_chars(text.data(),
            text.data()+text.size(),value);
        if(error!=std::errc{}||end!=text.data()+text.size())return false;
    } else {
        const auto [end,error]=std::from_chars(text.data(),
            text.data()+text.size(),value,std::chars_format::general);
        if(error!=std::errc{}||end!=text.data()+text.size()||!Finite(value))
            return false;
    }
    output=value;
    return true;
}

bool ParseArguments(int argc,char** argv,Arguments& out) {
    if(argc<3)return false;
    out.operation=argv[1];
    out.input=argv[2];
    if(out.operation!="inspect"&&out.operation!="quality"&&
       out.operation!="traffic"&&out.operation!="events"&&
       out.operation!="heatmap"&&out.operation!="search"&&
       out.operation!="csv"&&out.operation!="digest"&&
       out.operation!="brakes"&&out.operation!="line"&&
       out.operation!="margins"&&out.operation!="inputs"&&
       out.operation!="insights"&&out.operation!="quantiles")return false;
    bool startProvided=false,endProvided=false;
    for(int i=3;i<argc;++i) {
        const std::string_view token=argv[i];
        if(token=="--consent")out.consent=true;
        else if(token=="--private")out.privateExport=true;
        else if(token=="--actor")out.includeActorId=true;
        else if(token=="--coordinates")out.includeCoordinates=true;
        else if(token=="--times")out.includeTimes=true;
        else {
            if(i+1>=argc)return false;
            const std::string_view value=argv[++i];
            if(token=="--slot") {
                if(!ParseNumber(value,out.slot))return false;
            } else if(token=="--other") {
                if(!ParseNumber(value,out.other))return false;
            } else if(token=="--min-speed") {
                if(!ParseNumber(value,out.minimumSpeedKmh))return false;
            } else if(token=="--max-speed") {
                if(!ParseNumber(value,out.maximumSpeedKmh))return false;
            } else if(token=="--start") {
                if(!ParseNumber(value,out.startSeconds))return false;
                startProvided=true;
            } else if(token=="--end") {
                if(!ParseNumber(value,out.endSeconds))return false;
                endProvided=true;
            } else if(token=="--out")out.output=value;
            else return false;
        }
    }
    if(startProvided!=endProvided)return false;
    if(startProvided) {
        out.filterTime=true;
        if(!TimeRange{out.startSeconds,out.endSeconds}.Valid())return false;
    }
    if(!ValidSlot(out.slot)||(!ValidSlot(out.other)&&out.other!=-1)||
       out.other==out.slot)return false;
    if(!Finite(out.minimumSpeedKmh)||out.minimumSpeedKmh<0.0||
       !Finite(out.maximumSpeedKmh)||
       out.maximumSpeedKmh<out.minimumSpeedKmh||
       out.maximumSpeedKmh>540.0)return false;
    if((out.includeActorId||out.includeCoordinates||out.includeTimes)&&
       (!out.consent||!out.privateExport))return false;
    if(out.operation=="csv" && (out.output.empty()||!out.consent))return false;
    if(out.operation!="csv"&&!out.output.empty())return false;
    out.valid=true;
    return true;
}

void EmitQuality(const EvidenceQuality& q) {
    std::cout<<"{\"valid\":"<<(q.valid?"true":"false")
        <<",\"grade\":\""<<QualityGradeName(q.grade)
        <<"\",\"frames\":"<<q.frames
        <<",\"frameGaps\":"<<q.frameGaps
        <<",\"coverage\":"<<FormatNumber(q.coverage,5)
        <<",\"jitterIntervals\":"<<q.jitteredIntervals
        <<",\"sourceOnly\":true,\"nativeAuthenticated\":false}\n";
}

void EmitTraffic(const TrafficStatistics& traffic,int slot) {
    auto focus=FocusTraffic(traffic,slot);
    std::cout<<"{\"valid\":"<<(focus.valid?"true":"false")
        <<",\"slot\":"<<slot
        <<",\"nearestOpponent\":"<<focus.nearestOpponent
        <<",\"nearestGapMeters\":"<<FormatNumber(focus.nearestGapCm/100.0)
        <<",\"nearbySampledSeconds\":"<<
            FormatNumber(focus.totalProximitySeconds)
        <<",\"officialRankingKnown\":false}\n";
}

void EmitHeatmap(const CarHeatmap& heat) {
    std::cout<<"{\"valid\":"<<(heat.valid?"true":"false")
        <<",\"slot\":"<<heat.slot
        <<",\"observations\":"<<heat.observations
        <<",\"occupiedCells\":"<<heat.OccupiedCells()
        <<",\"cells\":[";
    bool first=true;
    for(std::size_t y=0;y<HeatmapHeight;++y)
        for(std::size_t x=0;x<HeatmapWidth;++x) {
            const auto* cell=heat.Cell(x,y);
            if(!cell||cell->samples==0)continue;
            if(!first)std::cout<<',';
            first=false;
            std::cout<<"{\"x\":"<<x<<",\"y\":"<<y
                <<",\"samples\":"<<cell->samples
                <<",\"speedKmh\":"<<FormatNumber(cell->AverageSpeedKmh(),2)
                <<",\"brake\":"<<FormatNumber(cell->AverageBrake(),3)<<'}';
        }
    std::cout<<"],\"officialRoadVerdict\":false}\n";
}

void EmitSearch(const FrameSearchPage& results) {
    std::cout<<"{\"valid\":"<<(results.valid?"true":"false")
        <<",\"matched\":"<<results.matchedTotal
        <<",\"shown\":"<<results.count<<",\"hasMore\":"
        <<(results.hasMore?"true":"false")<<",\"frames\":[";
    for(std::size_t i=0;i<results.count;++i) {
        if(i)std::cout<<',';
        const auto& row=results.rows[i];
        std::cout<<"{\"frame\":"<<row.sourceFrame
            <<",\"speedKmh\":"<<FormatNumber(row.speedKmh,2)
            <<",\"brake\":"<<FormatNumber(row.brake,3);
        if(row.hasPairGap)
            std::cout<<",\"gapMeters\":"<<FormatNumber(row.pairGapCm/100.0,2);
        std::cout<<'}';
    }
    std::cout<<"],\"officialRankingKnown\":false}\n";
}

void EmitDigest(const Timeline& frames) {
    const auto digest=FingerprintTimeline(frames);
    std::cout<<"{\"valid\":"<<(digest.valid?"true":"false")
        <<",\"sha256\":\""<<digest.Hex()<<"\",\"frames\":"<<digest.sourceFrames
        <<",\"nativeAuthenticated\":false,\"raceAuthority\":false}\n";
}

void EmitBrakeZones(const BrakeZoneReview& view) {
    std::cout<<"{\"valid\":"<<(view.valid?"true":"false")
        <<",\"slot\":"<<view.slot
        <<",\"episodes\":"<<view.accepted
        <<",\"brakingSeconds\":"<<FormatNumber(view.brakingSeconds,4)
        <<",\"distanceMeters\":"<<FormatNumber(view.brakingDistanceMeters,3)
        <<",\"zones\":[";
    for(std::size_t i=0;i<view.accepted;++i) {
        const auto& zone=*view.At(i);
        if(i)std::cout<<',';
        std::cout<<"{\"firstSourceFrame\":"<<zone.firstSourceFrame
            <<",\"lastSourceFrame\":"<<zone.lastSourceFrame
            <<",\"durationSeconds\":"<<FormatNumber(zone.observedSeconds,4)
            <<",\"meanBrake\":"<<FormatNumber(zone.averageInput,4)
            <<",\"peakBrake\":"<<FormatNumber(zone.peakInput,4)
            <<",\"distanceMeters\":"<<FormatNumber(zone.observedDistanceMeters,3)
            <<'}';
    }
    std::cout<<"],\"officialBrakingZones\":false}\n";
}

void EmitRacingLine(const LineProfile& line) {
    std::cout<<"{\"valid\":"<<(line.valid?"true":"false")
        <<",\"slot\":"<<line.slot
        <<",\"sourceSamples\":"<<line.sourceSamples
        <<",\"supportedCells\":"<<line.supportedCells
        <<",\"outOfReference\":"<<line.outsideReferenceRoad
        <<",\"cells\":[";
    bool first=true;
    for(std::size_t i=0;i<RacingLineCells;++i) {
        const auto& cell=line.cells[i];
        if(!cell.enoughForVariance)continue;
        if(!first)std::cout<<',';
        first=false;
        std::cout<<"{\"bin\":"<<i
            <<",\"samples\":"<<cell.observations
            <<",\"meanLateralCm\":"<<FormatNumber(cell.lateralCm.mean,2)
            <<",\"spreadCm\":"<<FormatNumber(cell.lateralCm.StdDev(),2)
            <<",\"speedKmh\":"<<FormatNumber(cell.speedKmh.mean,2)
            <<",\"brake\":"<<FormatNumber(cell.brake.mean,3)<<'}';
    }
    std::cout<<"],\"officialTrackLimits\":false}\n";
}

void EmitMargins(const MarginReview& view) {
    std::cout<<"{\"valid\":"<<(view.valid?"true":"false")
        <<",\"sampledSeconds\":"<<FormatNumber(view.observedSeconds,4)
        <<",\"pairs\":[";
    for(std::size_t i=0;i<SafetyPairCount;++i) {
        const auto& pair=view.pairs[i];
        if(i)std::cout<<',';
        std::cout<<"{\"firstSlot\":"<<pair.firstSlot
            <<",\"secondSlot\":"<<pair.secondSlot
            <<",\"valid\":"<<(pair.valid?"true":"false")
            <<",\"minimumObservedMeters\":"<<FormatNumber(pair.minimumObservedCm/100.0,3)
            <<",\"nearbySeconds\":"<<FormatNumber(pair.nearSeconds,4)
            <<",\"potentialApproachSeconds\":"<<FormatNumber(pair.potentialApproachSeconds,4)
            <<'}';
    }
    std::cout<<"],\"collisionVerdict\":false,\"officialRanking\":false}\n";
}

void EmitInputs(const ControlBalanceReview& view) {
    std::cout<<"{\"valid\":"<<(view.valid?"true":"false")
        <<",\"slot\":"<<view.slot
        <<",\"seconds\":"<<FormatNumber(view.observedSeconds,4)
        <<",\"modes\":[";
    for(std::size_t i=0;i<ControlModes;++i) {
        if(i)std::cout<<',';
        const auto mode=static_cast<ControlMode>(i);
        std::cout<<"{\"name\":\""<<ControlModeName(mode)
            <<"\",\"seconds\":"<<FormatNumber(view.secondsByMode[i],4)
            <<",\"share\":"<<FormatNumber(view.Share(mode),5)<<'}';
    }
    std::cout<<"],\"driverPenalty\":false}\n";
}

void EmitInsights(const InsightDeck& deck) {
    std::cout<<"{\"valid\":"<<(deck.valid?"true":"false")
        <<",\"focusSlot\":"<<deck.focus
        <<",\"count\":"<<deck.count<<",\"cards\":[";
    for(std::size_t i=0;i<deck.count;++i) {
        const auto& item=*deck.At(i);
        if(i)std::cout<<',';
        std::cout<<"{\"priority\":"<<item.priority
            <<",\"title\":\""<<item.title
            <<"\",\"detail\":\""<<item.detail
            <<"\",\"sampledSeconds\":"<<FormatNumber(item.evidenceSeconds,4)
            <<",\"sampledValue\":"<<FormatNumber(item.observedValue,4)
            <<'}';
    }
    std::cout<<"],\"officialResult\":false}\n";
}

void EmitQuantiles(const QuantileSet& view) {
    std::cout<<"{\"valid\":"<<(view.valid?"true":"false")
        <<",\"channel\":\""<<QuantileLabel(view.channel)
        <<"\",\"samples\":"<<view.samples
        <<",\"min\":"<<FormatNumber(view.minimum,4)
        <<",\"p05\":"<<FormatNumber(view.p05,4)
        <<",\"p25\":"<<FormatNumber(view.p25,4)
        <<",\"median\":"<<FormatNumber(view.median,4)
        <<",\"p75\":"<<FormatNumber(view.p75,4)
        <<",\"p95\":"<<FormatNumber(view.p95,4)
        <<",\"max\":"<<FormatNumber(view.maximum,4)
        <<",\"mean\":"<<FormatNumber(view.arithmeticMean,4)
        <<",\"officialLeaderboard\":false}\n";
}
}

int main(int argc,char** argv) {
    try {
        std::cout.imbue(std::locale::classic());
        Arguments args;
        if(!ParseArguments(argc,argv,args)) {
            PrintUsage();
            return 2;
        }
        auto session=std::make_unique<latebrake::studio::Session>();
        std::vector<std::uint8_t> bytes;
        const auto read=latebrake::studio::ReadArchiveFile(args.input,bytes);
        if(!read.succeeded) {
            std::cerr<<"error: "<<latebrake::studio::FileStatusName(read.status)<<'\n';
            return 3;
        }
        if(!session->LoadArchive(bytes)) {
            std::cerr<<"error: invalid replay archive\n";
            return 4;
        }
        const auto permission=latebrake::studio::ExportPermission{
            args.consent,true,args.includeActorId,args.includeCoordinates,
            args.includeTimes,false,false};
        using namespace latebrake::studio;
        if(args.operation=="inspect") {
            ExportPermission inspect=permission;
            inspect.explicitUserConsent=true;
            const auto json=ExportSessionSummaryJson(*session,inspect);
            if(!json.valid)return 5;
            std::cout<<json.content<<'\n';
        } else if(args.operation=="quality") {
            EmitQuality(session->Quality());
        } else if(args.operation=="traffic") {
            EmitTraffic(session->Traffic(),args.slot);
        } else if(args.operation=="events") {
            ExportPermission inspect=permission;
            inspect.explicitUserConsent=true;
            const auto events=ExportEventsCsv(*session,inspect);
            if(!events.valid)return 5;
            std::cout<<events.content;
        } else if(args.operation=="heatmap") {
            const auto heat=BuildCarHeatmap(session->Frames(),args.slot,
                {args.startSeconds,args.endSeconds},args.filterTime);
            if(!heat.valid)return 5;
            EmitHeatmap(heat);
        } else if(args.operation=="search") {
            FrameSearchQuery query;
            query.focusSlot=args.slot;
            query.otherSlot=args.other;
            query.minimumSpeedKmh=args.minimumSpeedKmh;
            query.maximumSpeedKmh=args.maximumSpeedKmh;
            query.filterTime=args.filterTime;
            query.time={args.startSeconds,args.endSeconds};
            EmitSearch(session->Index().Query(query));
        } else if(args.operation=="digest") {
            EmitDigest(session->Frames());
        } else if(args.operation=="brakes") {
            const auto view=AnalyzeBrakeZones(session->Frames(),args.slot,
                {},{args.startSeconds,args.endSeconds},args.filterTime);
            if(!view.valid)return 5;
            EmitBrakeZones(view);
        } else if(args.operation=="line") {
            const auto view=AnalyzeRacingLine(session->Frames(),args.slot,
                {args.startSeconds,args.endSeconds},args.filterTime);
            if(!view.valid)return 5;
            EmitRacingLine(view);
        } else if(args.operation=="margins") {
            const auto view=ReviewSafetyMargins(session->Frames(),{},
                {args.startSeconds,args.endSeconds},args.filterTime);
            if(!view.valid)return 5;
            EmitMargins(view);
        } else if(args.operation=="inputs") {
            const auto view=AnalyzeControlBalance(session->Frames(),args.slot,
                {},{args.startSeconds,args.endSeconds},args.filterTime);
            if(!view.valid)return 5;
            EmitInputs(view);
        } else if(args.operation=="insights") {
            const auto view=MakeInsightDeck(session->Frames(),args.slot);
            if(!view.valid)return 5;
            EmitInsights(view);
        } else if(args.operation=="quantiles") {
            const auto view=SummarizeQuantiles(session->Frames(),args.slot,
                QuantileChannel::SpeedKmh,{args.startSeconds,args.endSeconds},
                args.filterTime);
            if(!view.valid)return 5;
            EmitQuantiles(view);
        } else if(args.operation=="csv") {
            const auto exported=ExportSessionCsv(*session,permission,
                {args.startSeconds,args.endSeconds},args.filterTime);
            if(!exported.valid)return 5;
            const auto saved=SaveTextFile(args.output,exported.content,args.consent);
            if(!saved.succeeded) {
                std::cerr<<"error: "<<FileStatusName(saved.status)<<'\n';
                return 6;
            }
            std::cout<<"{\"saved\":true,\"bytes\":"<<saved.bytes
                <<",\"networkTransfer\":false}\n";
        }
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"error: "<<error.what()<<'\n';
        return 7;
    }
}
