#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>

namespace latebrake::studio {

using Sha256Digest=std::array<std::uint8_t,32>;

// A deterministic content fingerprint, NOT a signature or proof that samples
// originated in Unreal. Do not use a digest to promote untrusted imports into
// gameplay, official race evidence, or native capture authority.
class Sha256 final {
public:
    Sha256() noexcept {Reset();}
    void Reset() noexcept {
        state_={{0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
            0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u}};
        block_={};
        buffered_=0;
        length_=0;
        finished_=false;
    }
    bool Write(std::span<const std::uint8_t> bytes) noexcept {
        if(finished_||bytes.size()>(UINT64_MAX-length_)/8u)return false;
        length_+=static_cast<std::uint64_t>(bytes.size())*8u;
        for(std::uint8_t byte:bytes) {
            block_[buffered_++]=byte;
            if(buffered_==block_.size()) {
                Transform(block_);
                buffered_=0;
            }
        }
        return true;
    }
    bool WriteByte(std::uint8_t byte) noexcept {
        return Write(std::span<const std::uint8_t>(&byte,1));
    }
    bool WriteU64(std::uint64_t number) noexcept {
        for(int i=7;i>=0;--i)
            if(!WriteByte(static_cast<std::uint8_t>(number>>(i*8))))return false;
        return true;
    }
    bool WriteDouble(double value) noexcept {
        if(!Finite(value))return false;
        // Canonicalize negative zero to positive zero, preserving numerical
        // equivalence across different C++ execution paths.
        const auto bits=std::bit_cast<std::uint64_t>(value==0.0?0.0:value);
        return WriteU64(bits);
    }
    Sha256Digest Final() noexcept {
        if(!finished_) {
            const std::uint64_t originalLength=length_;
            block_[buffered_++]=0x80u;
            if(buffered_>56) {
                while(buffered_<64)block_[buffered_++]=0;
                Transform(block_);
                buffered_=0;
            }
            while(buffered_<56)block_[buffered_++]=0;
            for(int i=7;i>=0;--i)
                block_[buffered_++]=static_cast<std::uint8_t>(originalLength>>(i*8));
            Transform(block_);
            buffered_=0;
            finished_=true;
            for(std::size_t i=0;i<state_.size();++i)
                for(int j=0;j<4;++j)
                    digest_[i*4+static_cast<std::size_t>(j)]=
                        static_cast<std::uint8_t>(state_[i]>>(24-8*j));
        }
        return digest_;
    }
private:
    static constexpr std::array<std::uint32_t,64> Constants{{
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,
        0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,
        0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,
        0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,
        0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,
        0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,
        0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,
        0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,
        0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u}};
    static std::uint32_t Rotate(std::uint32_t x,int n) noexcept {
        return (x>>n)|(x<<(32-n));
    }
    void Transform(const std::array<std::uint8_t,64>& data) noexcept {
        std::array<std::uint32_t,64> w{};
        for(int i=0;i<16;++i) {
            std::size_t p=static_cast<std::size_t>(i)*4u;
            w[static_cast<std::size_t>(i)]=
                (static_cast<std::uint32_t>(data[p])<<24)|
                (static_cast<std::uint32_t>(data[p+1])<<16)|
                (static_cast<std::uint32_t>(data[p+2])<<8)|
                static_cast<std::uint32_t>(data[p+3]);
        }
        for(int i=16;i<64;++i) {
            const auto x=w[static_cast<std::size_t>(i-15)];
            const auto y=w[static_cast<std::size_t>(i-2)];
            const std::uint32_t s0=Rotate(x,7)^Rotate(x,18)^(x>>3);
            const std::uint32_t s1=Rotate(y,17)^Rotate(y,19)^(y>>10);
            w[static_cast<std::size_t>(i)]=
                w[static_cast<std::size_t>(i-16)]+s0+
                w[static_cast<std::size_t>(i-7)]+s1;
        }
        std::uint32_t a=state_[0],b=state_[1],c=state_[2],d=state_[3];
        std::uint32_t e=state_[4],f=state_[5],g=state_[6],h=state_[7];
        for(int i=0;i<64;++i) {
            const std::uint32_t s1=Rotate(e,6)^Rotate(e,11)^Rotate(e,25);
            const std::uint32_t choose=(e&f)^((~e)&g);
            const std::uint32_t t1=h+s1+choose+Constants[static_cast<std::size_t>(i)]+
                w[static_cast<std::size_t>(i)];
            const std::uint32_t s0=Rotate(a,2)^Rotate(a,13)^Rotate(a,22);
            const std::uint32_t majority=(a&b)^(a&c)^(b&c);
            const std::uint32_t t2=s0+majority;
            h=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
        }
        state_[0]+=a;state_[1]+=b;state_[2]+=c;state_[3]+=d;
        state_[4]+=e;state_[5]+=f;state_[6]+=g;state_[7]+=h;
    }
    std::array<std::uint32_t,8> state_{};
    std::array<std::uint8_t,64> block_{};
    std::array<std::uint8_t,32> digest_{};
    std::size_t buffered_=0;
    std::uint64_t length_=0;
    bool finished_=false;
};

inline std::string DigestHex(Sha256Digest digest) {
    constexpr char digits[]="0123456789abcdef";
    std::string result;
    result.reserve(64);
    for(const auto byte:digest) {
        result.push_back(digits[byte>>4]);
        result.push_back(digits[byte&15]);
    }
    return result;
}

struct TimelineFingerprint final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::size_t sourceFrames=0;
    Sha256Digest sha256{};
    bool nativeOriginAuthenticated=false;
    bool canAuthorizeRaceResult=false;
    std::string Hex() const {return valid?DigestHex(sha256):std::string{};}
};

inline TimelineFingerprint FingerprintTimeline(const Timeline& timeline) noexcept {
    TimelineFingerprint result;
    if(timeline.Size()<2)return result;
    Sha256 hash;
    constexpr std::array<std::uint8_t,18> domain{{
        'L','A','T','E','B','R','A','K','E','-','R','E','P','L','A','Y','-',1}};
    if(!hash.Write(domain)||!hash.WriteU64(timeline.Size()))return result;
    const Frame* previous=nullptr;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* f=timeline.At(i);
        if(!f||ValidateFrame(*f)!=Reject::None||
           (previous&&ValidateTransition(*previous,*f)!=Reject::None))return {};
        if(!hash.WriteU64(f->attempt)||!hash.WriteU64(f->revision)||
           !hash.WriteU64(f->sourceFrame)||
           !hash.WriteDouble(f->activeSeconds)||
           !hash.WriteDouble(f->deltaSeconds))return {};
        for(const auto& car:f->cars) {
            if(!hash.WriteU64(car.actor))return {};
            for(double field:{car.position.x,car.position.y,car.position.z,
                car.velocity.x,car.velocity.y,car.velocity.z,
                car.headingRadians,car.steering,car.throttle,car.brake,
                car.roadConfidence})
                if(!hash.WriteDouble(field))return {};
            const std::uint8_t flags=static_cast<std::uint8_t>(
                (car.physicalBodyObserved?1:0)|
                (car.roadContactObserved?2:0)|
                (car.engineClockRunning?4:0));
            if(!hash.WriteByte(flags))return {};
        }
        previous=f;
    }
    result.valid=true;
    result.attempt=timeline.First()->attempt;
    result.revision=timeline.First()->revision;
    result.sourceFrames=timeline.Size();
    result.sha256=hash.Final();
    return result;
}

} // namespace latebrake::studio
