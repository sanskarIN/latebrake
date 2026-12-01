#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioArchive.h"
#include <cassert>
#include <cstdint>
#include <limits>
#include <vector>
using namespace latebrake::studio;
int main() {
    auto source=fixture::MakeTimeline(100);
    ArchivePolicy noConsent;
    assert(!EncodeArchive(source,noConsent).receipt.valid);
    ArchivePolicy consent;
    consent.userConfirmedLocalArchive=true;
    consent.includeRawActorIdentifiers=true;
    auto package=EncodeArchive(source,consent);
    assert(package.receipt.valid);
    assert(package.receipt.frames==100);
    assert(package.receipt.bytes==package.bytes.size());
    assert(package.bytes.size()==ArchiveHeaderBytes+100*ArchiveFrameBytes+4);
    assert(!package.receipt.gameplayChanged);
    assert(!package.receipt.cloudTransfer);
    Timeline decoded;
    auto receipt=DecodeArchive(package.bytes,decoded);
    assert(receipt.valid);
    assert(decoded.Size()==100);
    assert(decoded.First()->sourceFrame==source.First()->sourceFrame);
    assert(decoded.Last()->activeSeconds==source.Last()->activeSeconds);
    assert(decoded.Last()->cars[3].actor==103);
    assert(decoded.Evaluate(1.025).valid);
    auto broken=package.bytes;
    broken[ArchiveHeaderBytes+75]^=0x20u;
    assert(DecodeArchive(broken,decoded).reason==Reject::ChecksumMismatch);
    assert(decoded.Size()==0);
    broken=package.bytes;
    broken.pop_back();
    assert(!DecodeArchive(broken,decoded).valid);
    broken=package.bytes;
    broken[0]='X';
    assert(DecodeArchive(broken,decoded).reason==Reject::UnsupportedArchive);
    broken=package.bytes;
    broken[8]^=0x02;
    assert(DecodeArchive(broken,decoded).reason==Reject::UnsupportedArchive);
    broken=package.bytes;
    broken[12]=0xff;
    assert(!DecodeArchive(broken,decoded).valid);
    assert(!DecodeArchive(std::span<const std::uint8_t>{},decoded).valid);
    assert(!EncodeArchive(source,{true,true,true,false}).receipt.valid);
    assert(!EncodeArchive(source,{true,true,false,true}).receipt.valid);
    Timeline one;
    assert(one.Record(fixture::MakeFrame(1,0.05)).accepted);
    assert(!EncodeArchive(one,consent).receipt.valid);
    const auto count=MaximumSamples+32;
    Timeline rolling;
    for(std::size_t i=1;i<=count;++i)
        assert(rolling.Record(fixture::MakeFrame(i,i*0.05)).accepted);
    auto round=EncodeArchive(rolling,consent);
    assert(round.receipt.frames==MaximumSamples);
    assert(DecodeArchive(round.bytes,decoded).valid);
    assert(decoded.First()->sourceFrame==33);
    assert(decoded.Last()->sourceFrame==count);
}
