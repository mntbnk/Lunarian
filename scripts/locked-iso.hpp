#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace ff4 {
// Native Windows, immutable single-image media input. No guest filesystem yet.
class LockedIso {
    HANDLE file_=INVALID_HANDLE_VALUE;
    std::uint64_t size_=0;
    std::string digest_;
    void seek(std::uint64_t offset) {
        LARGE_INTEGER position{}; position.QuadPart=static_cast<LONGLONG>(offset);
        if (!SetFilePointerEx(file_,position,nullptr,FILE_BEGIN)) throw std::runtime_error("ISO seek failed");
    }
    void read(void *data,DWORD count) {
        DWORD actual=0;
        if (!ReadFile(file_,data,count,&actual,nullptr) || actual!=count) throw std::runtime_error("ISO read failed/short read");
    }
    std::string hash() {
        struct Hash {
            BCRYPT_ALG_HANDLE algorithm=nullptr; BCRYPT_HASH_HANDLE value=nullptr;
            ~Hash() { if (value) BCryptDestroyHash(value); if (algorithm) BCryptCloseAlgorithmProvider(algorithm,0); }
        } state;
        if (BCryptOpenAlgorithmProvider(&state.algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0 ||
            BCryptCreateHash(state.algorithm,&state.value,nullptr,0,nullptr,0,0)<0)
            throw std::runtime_error("ISO SHA-256 initialization failed");
        seek(0); std::vector<unsigned char> buffer(1024*1024);
        for (std::uint64_t offset=0;offset<size_;) {
            const auto count=static_cast<DWORD>(std::min<std::uint64_t>(buffer.size(),size_-offset));
            read(buffer.data(),count);
            if (BCryptHashData(state.value,buffer.data(),count,0)<0) throw std::runtime_error("ISO SHA-256 update failed");
            offset+=count;
        }
        std::array<unsigned char,32> digest{};
        if (BCryptFinishHash(state.value,digest.data(),static_cast<ULONG>(digest.size()),0)<0)
            throw std::runtime_error("ISO SHA-256 finish failed");
        std::ostringstream text; text<<std::hex<<std::setfill('0');
        for (const auto byte:digest) text<<std::setw(2)<<unsigned(byte);
        return text.str();
    }
    void validate_volume() {
        std::array<unsigned char,2048> pvd{}; seek(16*2048); read(pvd.data(),2048);
        auto le16=[&](unsigned p) { return unsigned(pvd[p])|(unsigned(pvd[p+1])<<8); };
        auto be16=[&](unsigned p) { return (unsigned(pvd[p])<<8)|unsigned(pvd[p+1]); };
        auto le32=[&](unsigned p) { return std::uint32_t(pvd[p])|(std::uint32_t(pvd[p+1])<<8)|
            (std::uint32_t(pvd[p+2])<<16)|(std::uint32_t(pvd[p+3])<<24); };
        auto be32=[&](unsigned p) { return (std::uint32_t(pvd[p])<<24)|(std::uint32_t(pvd[p+1])<<16)|
            (std::uint32_t(pvd[p+2])<<8)|std::uint32_t(pvd[p+3]); };
        if (pvd[0]!=1 || std::string(reinterpret_cast<char *>(pvd.data()+1),5)!="CD001" || pvd[6]!=1 ||
            le16(128)!=2048 || be16(130)!=2048 || le32(80)!=be32(84) ||
            std::uint64_t(le32(80))*2048!=size_ || pvd[156]!=34 || !(pvd[181]&2) ||
            le32(158)!=be32(162) || le32(166)!=be32(170) || !le32(166) ||
            std::uint64_t(le32(158))*2048+le32(166)>size_)
            throw std::runtime_error("Unsupported/invalid ISO primary volume");
    }
public:
    LockedIso(const std::filesystem::path &path,const std::string &expected_hash,std::uint64_t expected_size) {
        // Ordinary Windows writes, delete and rename are denied while held.
        file_=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (file_==INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot open read-only locked ISO");
        try {
            LARGE_INTEGER size{};
            if (GetFileType(file_)!=FILE_TYPE_DISK || !GetFileSizeEx(file_,&size) || size.QuadPart<19*2048 ||
                (size.QuadPart%2048)!=0 || std::uint64_t(size.QuadPart)!=expected_size)
                throw std::runtime_error("Unsupported ISO size/type");
            size_=static_cast<std::uint64_t>(size.QuadPart);
            digest_=hash();
            if (digest_!=expected_hash) throw std::runtime_error("Unreviewed ISO SHA-256");
            validate_volume();
        } catch (...) { CloseHandle(file_); file_=INVALID_HANDLE_VALUE; throw; }
    }
    ~LockedIso() { if (file_!=INVALID_HANDLE_VALUE) CloseHandle(file_); }
    LockedIso(const LockedIso &)=delete;
    LockedIso &operator=(const LockedIso &)=delete;
    bool present() const {
        LARGE_INTEGER size{};
        if (file_==INVALID_HANDLE_VALUE || !GetFileSizeEx(file_,&size) || std::uint64_t(size.QuadPart)!=size_)
            throw std::runtime_error("ISO media handle/size changed");
        return true;
    }
    const std::string &digest() const { return digest_; }
    std::uint64_t size() const { return size_; }
    std::vector<std::uint8_t> read_at(std::uint64_t offset,std::size_t length) {
        if (length>1024*1024 || offset>size_ || length>size_-offset) throw std::runtime_error("ISO read outside bounded image range");
        present(); std::vector<std::uint8_t> bytes(length); seek(offset);
        if (length) read(bytes.data(),static_cast<DWORD>(length));
        return bytes;
    }
};
}
