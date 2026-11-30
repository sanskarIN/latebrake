#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace latebrake::studio {

inline constexpr std::array<std::uint8_t,8> ArchiveMagic{
    'L','B','R','S','T','U','D','2'
};
inline constexpr std::uint32_t ArchiveVersion=2;
inline constexpr std::size_t ArchiveHeaderBytes=8+4+4+4+4;
inline constexpr std::size_t ArchiveCarBytes=8+11*8+1;
inline constexpr std::size_t ArchiveFrameBytes=3*8+2*8+CarCount*ArchiveCarBytes;
inline constexpr std::size_t MaximumArchiveBytes=
    ArchiveHeaderBytes+MaximumSamples*ArchiveFrameBytes+4;

struct ArchivePolicy final {
    bool userConfirmedLocalArchive=false;
    bool includeRawActorIdentifiers=false;
    bool allowImportedDataToChangeGameplay=false;
    bool allowCloudUpload=false;
};

inline bool ValidArchivePolicy(const ArchivePolicy& policy) noexcept {
    return policy.userConfirmedLocalArchive &&
        policy.includeRawActorIdentifiers &&
        !policy.allowImportedDataToChangeGameplay &&
        !policy.allowCloudUpload;
}

struct ArchiveReceipt final {
    bool valid=false;
    Reject reason=Reject::MalformedArchive;
    std::size_t bytes=0;
    std::size_t frames=0;
    std::uint32_t checksum=0;
    std::uint64_t attempt=0;
    bool sourceOnly=true;
    bool gameplayChanged=false;
    bool cloudTransfer=false;
};

inline std::uint32_t ArchiveChecksum(std::span<const std::uint8_t> bytes) noexcept {
    std::uint32_t crc=0xffffffffu;
    for(const std::uint8_t byte:bytes) {
        crc^=byte;
        for(int bit=0;bit<8;++bit) {
            const std::uint32_t mask=0u-(crc&1u);
            crc=(crc>>1u)^(0xedb88320u&mask);
        }
    }
    return ~crc;
}

class ArchiveWriter final {
public:
    bool Byte(std::uint8_t value) {
        if(data_.size()>=MaximumArchiveBytes)return false;
        data_.push_back(value);
        return true;
    }
    bool U32(std::uint32_t value) {
        for(unsigned i=0;i<4;++i)
            if(!Byte(static_cast<std::uint8_t>((value>>(i*8))&0xffu)))return false;
        return true;
    }
    bool U64(std::uint64_t value) {
        for(unsigned i=0;i<8;++i)
            if(!Byte(static_cast<std::uint8_t>((value>>(i*8))&0xffu)))return false;
        return true;
    }
    bool Double(double value) {
        if(!Finite(value))return false;
        return U64(std::bit_cast<std::uint64_t>(value));
    }
    bool Point3(Point p) {
        return Double(p.x)&&Double(p.y)&&Double(p.z);
    }
    bool Car(const CarSample& car) {
        if(!ValidCar(car))return false;
        const std::uint8_t flags=static_cast<std::uint8_t>(
            (car.physicalBodyObserved?1u:0u)|
            (car.roadContactObserved?2u:0u)|
            (car.engineClockRunning?4u:0u));
        return U64(car.actor)&&Point3(car.position)&&Point3(car.velocity)&&
            Double(car.headingRadians)&&Double(car.steering)&&
            Double(car.throttle)&&Double(car.brake)&&
            Double(car.roadConfidence)&&Byte(flags);
    }
    bool FrameData(const Frame& frame) {
        if(ValidateFrame(frame)!=Reject::None)return false;
        if(!U64(frame.attempt)||!U64(frame.revision)||
           !U64(frame.sourceFrame)||!Double(frame.activeSeconds)||
           !Double(frame.deltaSeconds))return false;
        for(const auto& car:frame.cars)if(!Car(car))return false;
        return true;
    }
    const std::vector<std::uint8_t>& Read() const noexcept {return data_;}
    std::vector<std::uint8_t> Release() noexcept {return std::move(data_);}
private:
    std::vector<std::uint8_t> data_{};
};

class ArchiveReader final {
public:
    explicit ArchiveReader(std::span<const std::uint8_t> data):data_(data){}
    std::size_t Position() const noexcept {return position_;}
    bool Byte(std::uint8_t& value) noexcept {
        if(position_>=data_.size())return false;
        value=data_[position_++];
        return true;
    }
    bool U32(std::uint32_t& value) noexcept {
        value=0;
        if(data_.size()-position_<4)return false;
        for(unsigned i=0;i<4;++i)
            value|=static_cast<std::uint32_t>(data_[position_++])<<(i*8);
        return true;
    }
    bool U64(std::uint64_t& value) noexcept {
        value=0;
        if(data_.size()-position_<8)return false;
        for(unsigned i=0;i<8;++i)
            value|=static_cast<std::uint64_t>(data_[position_++])<<(i*8);
        return true;
    }
    bool Double(double& value) noexcept {
        std::uint64_t bits=0;
        if(!U64(bits))return false;
        value=std::bit_cast<double>(bits);
        return Finite(value);
    }
    bool Point3(Point& p) noexcept {
        return Double(p.x)&&Double(p.y)&&Double(p.z);
    }
    bool Car(CarSample& car) noexcept {
        std::uint8_t flags=0;
        if(!U64(car.actor)||!Point3(car.position)||!Point3(car.velocity)||
           !Double(car.headingRadians)||!Double(car.steering)||
           !Double(car.throttle)||!Double(car.brake)||
           !Double(car.roadConfidence)||!Byte(flags)||flags!=0x07u)return false;
        car.physicalBodyObserved=true;
        car.roadContactObserved=true;
        car.engineClockRunning=true;
        return ValidCar(car);
    }
    bool FrameData(Frame& frame) noexcept {
        if(!U64(frame.attempt)||!U64(frame.revision)||
           !U64(frame.sourceFrame)||!Double(frame.activeSeconds)||
           !Double(frame.deltaSeconds))return false;
        for(auto& car:frame.cars)if(!Car(car))return false;
        frame.allSixActorsObserved=true;
        frame.sourceOnly=true;
        return ValidateFrame(frame)==Reject::None;
    }
private:
    std::span<const std::uint8_t> data_;
    std::size_t position_=0;
};

struct EncodedArchive final {
    ArchiveReceipt receipt{};
    std::vector<std::uint8_t> bytes{};
};

inline EncodedArchive EncodeArchive(const Timeline& timeline,
    const ArchivePolicy& policy) {
    EncodedArchive result;
    result.receipt.reason=Reject::InvalidAction;
    if(!ValidArchivePolicy(policy)||!timeline.HasPlayback() ||
       timeline.Size()>MaximumSamples)return result;
    ArchiveWriter writer;
    for(const auto letter:ArchiveMagic)if(!writer.Byte(letter))return result;
    if(!writer.U32(ArchiveVersion) ||
       !writer.U32(static_cast<std::uint32_t>(timeline.Size())) ||
       !writer.U32(1u) || !writer.U32(0u))return result;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(!frame||!writer.FrameData(*frame))return result;
        if(i&&ValidateTransition(*timeline.At(i-1),*frame)!=Reject::None)
            return result;
    }
    const auto checksum=ArchiveChecksum(writer.Read());
    if(!writer.U32(checksum))return result;
    result.bytes=writer.Release();
    result.receipt={true,Reject::None,result.bytes.size(),
        timeline.Size(),checksum,timeline.First()->attempt,true,false,false};
    return result;
}

inline ArchiveReceipt DecodeArchive(std::span<const std::uint8_t> bytes,
    Timeline& destination) noexcept {
    ArchiveReceipt receipt;
    destination.Reset();
    if(bytes.size()<ArchiveHeaderBytes+4 ||
       bytes.size()>MaximumArchiveBytes)return receipt;
    if(!std::equal(ArchiveMagic.begin(),ArchiveMagic.end(),bytes.begin())) {
        receipt.reason=Reject::UnsupportedArchive;
        return receipt;
    }
    ArchiveReader reader(bytes);
    std::uint8_t discarded=0;
    for(std::size_t i=0;i<ArchiveMagic.size();++i)
        if(!reader.Byte(discarded))return receipt;
    std::uint32_t version=0,count=0,flags=0,reserved=0;
    if(!reader.U32(version)||!reader.U32(count)||!reader.U32(flags)||
       !reader.U32(reserved))return receipt;
    if(version!=ArchiveVersion||flags!=1u||reserved!=0u) {
        receipt.reason=Reject::UnsupportedArchive;
        return receipt;
    }
    if(count<2||count>MaximumSamples ||
       bytes.size()!=ArchiveHeaderBytes+static_cast<std::size_t>(count)*
           ArchiveFrameBytes+4)return receipt;
    std::uint32_t expected=0;
    ArchiveReader checksumReader(bytes.last(4));
    if(!checksumReader.U32(expected))return receipt;
    const std::uint32_t actual=ArchiveChecksum(bytes.first(bytes.size()-4));
    if(actual!=expected) {
        receipt.reason=Reject::ChecksumMismatch;
        return receipt;
    }
    for(std::uint32_t i=0;i<count;++i) {
        Frame frame;
        if(!reader.FrameData(frame)) {
            destination.Reset();
            receipt.reason=Reject::IncompleteEvidence;
            return receipt;
        }
        const auto admission=destination.Record(frame);
        if(!admission.accepted) {
            destination.Reset();
            // Storage exhaustion is not malformed or fabricated evidence.
            receipt.reason=admission.status==Reject::CapacityExceeded
                ? Reject::CapacityExceeded : Reject::IncompleteEvidence;
            return receipt;
        }
    }
    if(reader.Position()!=bytes.size()-4) {
        destination.Reset();
        return receipt;
    }
    receipt={true,Reject::None,bytes.size(),destination.Size(),
        actual,destination.First()->attempt,true,false,false};
    return receipt;
}

} // namespace latebrake::studio
