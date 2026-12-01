#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioExport.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    const auto source=fixture::MakeTimeline(30);
    Session session;
    for(std::size_t i=0;i<source.Size();++i)
        assert(session.Record(*source.At(i)));
    assert(session.Seal());
    ExportPermission permission;
    assert(!ExportSessionSummaryJson(session,permission).valid);
    permission.explicitUserConsent=true;
    auto json=ExportSessionSummaryJson(session,permission);
    assert(json.valid);
    assert(json.content.find("\"version\":2")!=std::string::npos);
    assert(json.content.find("\"simulationAuthority\":false")!=std::string::npos);
    assert(json.content.find("actorId")==std::string::npos);
    assert(json.observations==30);
    auto csv=ExportSessionCsv(session,permission);
    assert(csv.valid&&csv.observations==180);
    assert(csv.content.find("world_x_cm")==std::string::npos);
    assert(csv.content.find("active_seconds")==std::string::npos);
    permission.includeWorldCoordinates=true;
    permission.includeRawActorIds=true;
    permission.includePreciseSourceTimes=true;
    csv=ExportSessionCsv(session,permission,{0.25,0.5},true);
    assert(csv.valid&&csv.observations==36);
    assert(csv.content.find("actor_id")!=std::string::npos);
    assert(csv.content.find("world_x_cm")!=std::string::npos);
    assert(csv.content.find("active_seconds")!=std::string::npos);
    assert(csv.containsRawActorIds);
    assert(csv.containsWorldCoordinates);
    assert(csv.containsPreciseSourceTimes);
    assert(ExportSessionSummaryJson(session,permission).containsRawActorIds);
    permission.publishToNetwork=true;
    assert(!ExportSessionCsv(session,permission).valid);
    assert(!ExportSessionSummaryJson(session,permission).valid);
    permission.publishToNetwork=false;
    assert(session.Notes().Add(session.Frames(),5,0,
        AnnotationKind::DriverNote,"=2+2","@urgent"));
    auto notes=ExportAnnotationsCsv(session,permission);
    assert(notes.valid&&notes.observations==1);
    assert(notes.content.find("\"'=2+2\"")!=std::string::npos);
    assert(notes.content.find("\"'@urgent\"")!=std::string::npos);
    assert(ExportEventsCsv(session,permission).valid);
    assert(EscapeJson("hello\"world\\")=="hello\\\"world\\\\");
    assert(CsvCell("=SUM(2,2)")=="\"'=SUM(2,2)\"");
    assert(CsvCell("x\"y")=="\"x\"\"y\"");
}
