#pragma once
#include "ReplayStudio/ReplayStudioArchive.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace latebrake::studio {

enum class FileStatus : std::uint8_t {
    Success, BadPath, MissingFile, NotRegularFile, FileTooLarge,
    OpenFailed, ReadFailed, WriteFailed, DestinationExists,
    TemporaryFileExists, RenameFailed, NotAuthorized, InvalidArchive
};

inline const char* FileStatusName(FileStatus status) noexcept {
    switch(status) {
    case FileStatus::Success:return "success";
    case FileStatus::BadPath:return "bad-path";
    case FileStatus::MissingFile:return "missing-file";
    case FileStatus::NotRegularFile:return "not-regular-file";
    case FileStatus::FileTooLarge:return "file-too-large";
    case FileStatus::OpenFailed:return "open-failed";
    case FileStatus::ReadFailed:return "read-failed";
    case FileStatus::WriteFailed:return "write-failed";
    case FileStatus::DestinationExists:return "destination-exists";
    case FileStatus::TemporaryFileExists:return "temporary-file-exists";
    case FileStatus::RenameFailed:return "rename-failed";
    case FileStatus::NotAuthorized:return "not-authorized";
    case FileStatus::InvalidArchive:return "invalid-archive";
    }
    return "unknown";
}

struct FileReceipt final {
    FileStatus status=FileStatus::BadPath;
    std::size_t bytes=0;
    bool succeeded=false;
    bool transmitted=false;
    bool overwroteExisting=false;
};

inline bool ValidLocalPath(const std::filesystem::path& path) noexcept {
    if(path.empty() || path.native().size()>2048)return false;
    for(const auto& component:path) {
        if(component=="..")return false;
    }
    return true;
}

inline FileReceipt ReadArchiveFile(const std::filesystem::path& path,
    std::vector<std::uint8_t>& out) {
    out.clear();
    FileReceipt result;
    if(!ValidLocalPath(path))return result;
    std::error_code ec;
    const auto status=std::filesystem::symlink_status(path,ec);
    if(ec||!std::filesystem::exists(status)) {
        result.status=FileStatus::MissingFile;
        return result;
    }
    if(!std::filesystem::is_regular_file(status)) {
        result.status=FileStatus::NotRegularFile;
        return result;
    }
    const auto length=std::filesystem::file_size(path,ec);
    if(ec) {
        result.status=FileStatus::ReadFailed;
        return result;
    }
    if(length>MaximumArchiveBytes||length<ArchiveHeaderBytes+4) {
        result.status=FileStatus::FileTooLarge;
        return result;
    }
    std::ifstream stream(path,std::ios::binary);
    if(!stream) {
        result.status=FileStatus::OpenFailed;
        return result;
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
    stream.read(reinterpret_cast<char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
    if(!stream || static_cast<std::size_t>(stream.gcount())!=bytes.size()) {
        result.status=FileStatus::ReadFailed;
        return result;
    }
    // A file changed between stat and read must be rejected, not parsed
    // as a correct snapshot of an unknown set of bytes.
    char extra=0;
    if(stream.get(extra)) {
        result.status=FileStatus::ReadFailed;
        return result;
    }
    if(!stream.eof()) {
        result.status=FileStatus::ReadFailed;
        return result;
    }
    out=std::move(bytes);
    return {FileStatus::Success,out.size(),true,false,false};
}

inline FileReceipt LoadArchiveFile(const std::filesystem::path& path,
    Timeline& destination) {
    destination.Reset();
    std::vector<std::uint8_t> bytes;
    const auto read=ReadArchiveFile(path,bytes);
    if(!read.succeeded)return read;
    const auto decoded=DecodeArchive(bytes,destination);
    if(!decoded.valid) {
        destination.Reset();
        return {FileStatus::InvalidArchive,bytes.size(),false,false,false};
    }
    return {FileStatus::Success,bytes.size(),true,false,false};
}

inline FileReceipt SaveArchiveFile(const std::filesystem::path& destination,
    std::span<const std::uint8_t> bytes,
    const ArchivePolicy& policy) {
    FileReceipt result;
    if(!ValidArchivePolicy(policy)) {
        result.status=FileStatus::NotAuthorized;
        return result;
    }
    if(!ValidLocalPath(destination))return result;
    Timeline verified;
    if(!DecodeArchive(bytes,verified).valid) {
        result.status=FileStatus::InvalidArchive;
        return result;
    }
    std::error_code ec;
    if(std::filesystem::exists(destination,ec)||ec) {
        result.status=FileStatus::DestinationExists;
        return result;
    }
    auto temp=destination;
    temp+=".latebrake-partial";
    if(std::filesystem::exists(temp,ec)||ec) {
        result.status=FileStatus::TemporaryFileExists;
        return result;
    }
    {
        std::ofstream out(temp,std::ios::binary|std::ios::out|std::ios::trunc);
        if(!out) {
            result.status=FileStatus::OpenFailed;
            return result;
        }
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        out.flush();
        if(!out) {
            out.close();
            std::filesystem::remove(temp,ec);
            result.status=FileStatus::WriteFailed;
            return result;
        }
    }
    if(std::filesystem::exists(destination,ec)||ec) {
        std::filesystem::remove(temp,ec);
        result.status=FileStatus::DestinationExists;
        return result;
    }
    std::filesystem::rename(temp,destination,ec);
    if(ec) {
        std::filesystem::remove(temp,ec);
        result.status=FileStatus::RenameFailed;
        return result;
    }
    return {FileStatus::Success,bytes.size(),true,false,false};
}

inline FileReceipt SaveTextFile(const std::filesystem::path& destination,
    std::string_view content,bool explicitConsent) {
    FileReceipt result;
    if(!explicitConsent) {
        result.status=FileStatus::NotAuthorized;
        return result;
    }
    if(!ValidLocalPath(destination) || content.size()>4'000'000u ||
       content.empty())return result;
    std::error_code ec;
    if(std::filesystem::exists(destination,ec)||ec) {
        result.status=FileStatus::DestinationExists;
        return result;
    }
    auto temp=destination;
    temp+=".latebrake-partial";
    if(std::filesystem::exists(temp,ec)||ec) {
        result.status=FileStatus::TemporaryFileExists;
        return result;
    }
    {
        std::ofstream out(temp,std::ios::binary|std::ios::out|std::ios::trunc);
        if(!out) {
            result.status=FileStatus::OpenFailed;
            return result;
        }
        out.write(content.data(),static_cast<std::streamsize>(content.size()));
        out.flush();
        if(!out) {
            out.close();
            std::filesystem::remove(temp,ec);
            result.status=FileStatus::WriteFailed;
            return result;
        }
    }
    if(std::filesystem::exists(destination,ec)||ec) {
        std::filesystem::remove(temp,ec);
        result.status=FileStatus::DestinationExists;
        return result;
    }
    std::filesystem::rename(temp,destination,ec);
    if(ec) {
        std::filesystem::remove(temp,ec);
        result.status=FileStatus::RenameFailed;
        return result;
    }
    return {FileStatus::Success,content.size(),true,false,false};
}

} // namespace latebrake::studio
