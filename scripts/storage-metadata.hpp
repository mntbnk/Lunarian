#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>
namespace ff4 {
struct StorageMetadata {
    static constexpr std::uint32_t missing=0x80010002;
    struct Handle {
        HANDLE value=INVALID_HANDLE_VALUE;
        explicit Handle(HANDLE h):value(h){}
        ~Handle(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
        Handle(const Handle &)=delete;Handle &operator=(const Handle &)=delete;
    };
    struct Result {std::uint32_t result=missing;std::array<std::uint8_t,64> fields{};};
    std::filesystem::path root;
    Handle root_handle;
    std::wstring root_name;
    static std::wstring final_name(HANDLE h){
        const auto length=GetFinalPathNameByHandleW(h,nullptr,0,FILE_NAME_NORMALIZED);
        if(!length)throw std::runtime_error("Storage final path unavailable");
        std::wstring value(length,L'\0');const auto written=GetFinalPathNameByHandleW(h,value.data(),length,FILE_NAME_NORMALIZED);
        if(!written || written>=length)throw std::runtime_error("Storage final path changed");value.resize(written);
        while(value.size()>4 && value.back()==L'\\')value.pop_back();return value;
    }
    static bool same(const std::wstring &a,const std::wstring &b){
        return CompareStringOrdinal(a.data(),static_cast<int>(a.size()),b.data(),static_cast<int>(b.size()),TRUE)==CSTR_EQUAL;
    }
    explicit StorageMetadata(const std::filesystem::path &path):root(std::filesystem::canonical(path)),
        root_handle(CreateFileW(root.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,
                                OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr)){
        BY_HANDLE_FILE_INFORMATION info{};
        if(root_handle.value==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(root_handle.value,&info) ||
           !(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || (info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("Storage metadata requires a real directory");
        root_name=final_name(root_handle.value);
    }
    static std::vector<std::string> components(const std::string &path){
        if(!path.starts_with("ms0:/") || path.size()>=256)throw std::runtime_error("Storage path/device unsupported");
        std::vector<std::string> parts;
        for(std::size_t start=5;start<path.size();){
            const auto end=path.find('/',start);auto part=path.substr(start,end==std::string::npos?path.size()-start:end-start);
            if(part.empty() || part=="." || part==".." || part.back()=='.' || part.back()==' ')
                throw std::runtime_error("Storage path component unsupported");
            for(unsigned char c:part)if(c<32 || c>126 || std::string_view("<>:\\|?*\"").find(char(c))!=std::string_view::npos)
                throw std::runtime_error("Storage path character unsupported");
            auto stem=part.substr(0,part.find('.'));for(auto &c:stem)if(c>='a' && c<='z')c-=32;
            if((!stem.empty() && stem.back()==' ') || stem=="CON" || stem=="PRN" || stem=="AUX" || stem=="NUL" ||
               stem=="CONIN$" || stem=="CONOUT$" || stem=="CLOCK$" ||
               (stem.size()==4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && stem[3]>='1' && stem[3]<='9'))
                throw std::runtime_error("Storage reserved device name unsupported");
            parts.push_back(part);if(end==std::string::npos)break;
            start=end+1;if(start==path.size())throw std::runtime_error("Storage trailing separator unsupported");
        }
        if(parts.empty())throw std::runtime_error("Storage volume-root stat unsupported");return parts;
    }
    Result query(const std::string &path) const {
        const auto parts=components(path);auto target=root;
        if(!same(final_name(root_handle.value),root_name))throw std::runtime_error("Storage root moved");
        for(std::size_t i=0;i<parts.size();++i){
            target/=parts[i];const auto attr=GetFileAttributesW(target.c_str());
            if(attr==INVALID_FILE_ATTRIBUTES){
                const auto error=GetLastError();if(error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND)return {};
                throw std::runtime_error("Storage attributes unavailable");
            }
            if(attr&FILE_ATTRIBUTE_REPARSE_POINT)throw std::runtime_error("Storage reparse path unsupported");
            if(i+1<parts.size() && !(attr&FILE_ATTRIBUTE_DIRECTORY))throw std::runtime_error("Storage parent is not a directory");
        }
        Handle file(CreateFileW(target.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,
                                OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
        if(file.value==INVALID_HANDLE_VALUE){
            const auto error=GetLastError();if(error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND)return {};
            throw std::runtime_error("Storage metadata open failed");
        }
        const auto resolved=final_name(file.value);
        if(resolved.size()<=root_name.size() || resolved[root_name.size()]!=L'\\' || !same(resolved.substr(0,root_name.size()),root_name))
            throw std::runtime_error("Storage handle escaped root");
        BY_HANDLE_FILE_INFORMATION info{};
        if(GetFileType(file.value)!=FILE_TYPE_DISK || !GetFileInformationByHandle(file.value,&info) ||
           (info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))throw std::runtime_error("Storage metadata type unsupported");
        Result value;value.result=0;
        auto u16=[&](unsigned at,std::uint16_t v){std::memcpy(value.fields.data()+at,&v,2);};
        auto u32=[&](unsigned at,std::uint32_t v){std::memcpy(value.fields.data()+at,&v,4);};
        const bool dir=(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0,ro=(info.dwFileAttributes&FILE_ATTRIBUTE_READONLY)!=0;
        u32(0,(dir?0x1000u:0x2000u)|(ro?0555u:0777u));u32(4,(dir?0x10u:0x20u)|(ro?1u:0u));
        const std::uint64_t size=dir?0:(std::uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow;
        std::memcpy(value.fields.data()+8,&size,8);
        auto date=[&](unsigned offset,FILETIME time){
            if(!time.dwLowDateTime && !time.dwHighDateTime)return;
            SYSTEMTIME utc{},result{};
            if(!FileTimeToSystemTime(&time,&utc) || !SystemTimeToTzSpecificLocalTime(nullptr,&utc,&result))
                throw std::runtime_error("Storage timestamp unsupported");
            u16(offset,result.wYear);u16(offset+2,result.wMonth);u16(offset+4,result.wDay);u16(offset+6,result.wHour);
            u16(offset+8,result.wMinute);u16(offset+10,result.wSecond);
            const auto ticks=(std::uint64_t(time.dwHighDateTime)<<32)|time.dwLowDateTime;u32(offset+12,static_cast<std::uint32_t>((ticks%10000000)/10));
        };
        date(16,info.ftCreationTime);date(32,info.ftLastAccessTime);date(48,info.ftLastWriteTime);return value;
    }
};
}
