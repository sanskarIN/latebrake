#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioDigest.h"
#include <cassert>
#include <array>
#include <cstdint>
#include <limits>
#include <random>
#include <string>
#include <vector>
using namespace latebrake::studio;

static std::string Hex(const std::string& input) {
    Sha256 hasher;
    assert(hasher.Write(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(input.data()),input.size())));
    auto result=hasher.Final();
    assert(result==hasher.Final());
    assert(!hasher.WriteByte(1));
    return DigestHex(result);
}
int main() {
    assert(Hex("")==
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    assert(Hex("abc")==
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert(Hex("The quick brown fox jumps over the lazy dog")==
        "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");
    assert(Hex(std::string(1'000'000,'a'))==
        "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    std::mt19937_64 random(123456);
    for(int n=0;n<=1024;n+=13) {
        std::string value;
        for(int i=0;i<n;++i)value.push_back(static_cast<char>(random()&255));
        Sha256 full;
        Sha256 chunks;
        assert(full.Write(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(value.data()),value.size())));
        std::size_t pos=0;
        while(pos<value.size()) {
            const auto end=std::min(value.size(),pos+static_cast<std::size_t>(
                random()%71+1));
            assert(chunks.Write(std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(value.data()+pos),end-pos)));
            pos=end;
        }
        assert(chunks.Final()==full.Final());
    }
    Sha256 decimals;
    assert(decimals.WriteDouble(+0.0));
    const auto zero=decimals.Final();
    decimals.Reset();
    assert(decimals.WriteDouble(-0.0));
    assert(zero==decimals.Final());
    decimals.Reset();
    assert(!decimals.WriteDouble(std::numeric_limits<double>::infinity()));
    assert(!decimals.WriteDouble(std::numeric_limits<double>::quiet_NaN()));
    assert(decimals.WriteDouble(1.0));
    assert(decimals.WriteDouble(-1.0));
    assert(decimals.WriteU64(0x0123456789abcdefULL));
    assert(decimals.Final()!=zero);
    const Timeline t=fixture::MakeTimeline(150);
    const auto digest=FingerprintTimeline(t);
    assert(digest.valid);
    assert(digest.sourceFrames==150);
    assert(digest.attempt==17);
    assert(digest.Hex().size()==64);
    assert(digest.Hex()==FingerprintTimeline(t).Hex());
    assert(!digest.nativeOriginAuthenticated);
    assert(!digest.canAuthorizeRaceResult);
    assert(!FingerprintTimeline(Timeline{}).valid);
    Timeline twin;
    for(std::size_t i=0;i<t.Size();++i)
        assert(twin.Record(*t.At(i)).accepted);
    assert(FingerprintTimeline(twin).sha256==digest.sha256);
    Timeline modified;
    for(std::size_t i=0;i<t.Size();++i) {
        auto frame=*t.At(i);
        if(i==10)frame.cars[4].steering=0.1;
        assert(modified.Record(frame).accepted);
    }
    auto altered=FingerprintTimeline(modified);
    assert(altered.valid);
    assert(altered.sha256!=digest.sha256);
    assert(altered.Hex()!=digest.Hex());
    // A valid but different attempt cannot share a canonical recording digest.
    Timeline other;
    for(std::size_t i=0;i<t.Size();++i) {
        auto frame=*t.At(i);
        frame.attempt=1003;
        assert(other.Record(frame).accepted);
    }
    assert(FingerprintTimeline(other).sha256!=digest.sha256);
    auto wrapped=fixture::MakeTimeline(100);
    for(unsigned i=101;i<=650;++i)
        assert(wrapped.Record(fixture::MakeFrame(i,i*0.05)).accepted);
    assert(wrapped.Size()==MaximumSamples);
    auto recent=FingerprintTimeline(wrapped);
    assert(recent.valid);
    assert(recent.sourceFrames==MaximumSamples);
    assert(recent.sha256!=digest.sha256);
}
