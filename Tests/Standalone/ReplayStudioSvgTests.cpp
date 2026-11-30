#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioSvg.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(100);
    SvgExportPolicy policy;
    assert(!RenderReplaySvg(timeline,policy).valid);
    policy.explicitLocalConsent=true;
    auto image=RenderReplaySvg(timeline,policy,"Track & map");
    assert(image.valid);
    assert(image.pathSegments==0);
    assert(image.content.find("Track &amp; map")!=std::string::npos);
    assert(image.content.find("<script") == std::string::npos);
    assert(image.content.find("https://") == std::string::npos);
    assert(!image.hasScripts);
    assert(!image.accessesNetwork);
    assert(!image.includesRawActorIds);
    assert(!image.includesWorldCoordinates);
    policy.includeSampledPaths=true;
    image=RenderReplaySvg(timeline,policy);
    assert(image.valid);
    assert(image.pathSegments>0);
    assert(image.includesWorldCoordinates);
    assert(image.content.find("#47d9eb")!=std::string::npos);
    assert(!image.hasScripts);
    policy.includeActorIdentifiers=true;
    assert(!RenderReplaySvg(timeline,policy).valid);
    policy.includeActorIdentifiers=false;
    policy.publishToNetwork=true;
    assert(!RenderReplaySvg(timeline,policy).valid);
    assert(EscapeSvgText("<>\"&'")=="&lt;&gt;&quot;&amp;&apos;");
}
