#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioHtmlReport.h"
#include <cassert>
#include <memory>
#include <string>
using namespace latebrake::studio;
int main(){
    auto session=std::make_unique<Session>();
    assert(!BuildReplayHtml(*session,{true}).valid);
    auto timeline=fixture::MakeTimeline(80);
    for(std::size_t i=0;i<timeline.Size();++i)
        assert(session->Record(*timeline.At(i)));
    assert(session->Seal());
    auto denied=HtmlPolicy{};
    assert(!BuildReplayHtml(*session,denied).valid);
    denied.explicitLocalConsent=true;
    denied.includeRawWorldCoordinates=true;
    assert(!BuildReplayHtml(*session,denied).valid);
    denied.includeRawWorldCoordinates=false;
    denied.includeActorIds=true;
    assert(!BuildReplayHtml(*session,denied).valid);
    denied.includeActorIds=false;
    denied.includePreciseClock=true;
    assert(!BuildReplayHtml(*session,denied).valid);
    denied.includePreciseClock=false;
    denied.permitJavaScript=true;
    assert(!BuildReplayHtml(*session,denied).valid);
    denied.permitJavaScript=false;
    denied.permitExternalResources=true;
    assert(!BuildReplayHtml(*session,denied).valid);
    denied.permitExternalResources=false;
    denied.networkPublish=true;
    assert(!BuildReplayHtml(*session,denied).valid);
    denied.networkPublish=false;
    denied.focusSlot=6;
    assert(!BuildReplayHtml(*session,denied).valid);
    denied.focusSlot=3;
    assert(!BuildReplayHtml(*session,denied,"\n").valid);
    assert(!BuildReplayHtml(*session,denied,"").valid);
    const auto report=BuildReplayHtml(*session,denied,"<LateBrake & Friends>");
    assert(report.valid);
    assert(report.carRows==6);
    assert(report.scriptFree&&report.networkFree);
    assert(!report.rawIdentifiers&&!report.worldCoordinates&&!report.preciseTimestamps);
    assert(report.html.find("&lt;LateBrake &amp; Friends&gt;")!=std::string::npos);
    assert(report.html.find("<LateBrake & Friends>")==std::string::npos);
    assert(report.html.find("default-src 'none'")!=std::string::npos);
    assert(report.html.find("<script")==std::string::npos);
    assert(report.html.find("src=\"http")==std::string::npos);
    assert(report.html.find("Sample speed histogram")!=std::string::npos);
    assert(report.html.find("no official results")!=std::string::npos);
    assert(report.html.find("Player observation")!=std::string::npos);
    assert(report.html.size()<MaximumHtmlBytes);
    denied.compact=true;denied.printFriendly=true;denied.includeVisualTrack=true;
    auto full=BuildReplayHtml(*session,denied,"A source-only review");
    assert(full.valid);
    assert(full.html.find("<svg")!=std::string::npos);
    assert(full.html.find("@media print")!=std::string::npos);
    assert(full.html.find("Sampled car path")!=std::string::npos);
    assert(full.html.find("<script")==std::string::npos);
    assert(EscapeHtml("\"'<>&") == "&quot;&#39;&lt;&gt;&amp;");
    assert(!SafeHtmlCaption("line\nnewline"));
    std::string tooLong(101,'a');
    assert(!SafeHtmlCaption(tooLong));
    for(int i=0;i<6;++i) {
        denied.focusSlot=i;
        auto each=BuildReplayHtml(*session,denied);
        assert(each.valid);
        assert(each.carRows==6);
    }
    return 0;
}
