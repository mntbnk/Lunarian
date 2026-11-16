#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <stdexcept>
namespace ff4 {
struct StorageCapacity {
    struct Sample {std::filesystem::space_info bytes;std::array<std::uint32_t,5> words;};
    std::filesystem::path root;
    static Sample format(std::filesystem::space_info info){
        // Directory-backed virtual volume: 512-byte sectors, 32KiB clusters.
        // Third ABI word retains the reference HLE's total-cluster bound.
        constexpr std::uint64_t cluster=32768;
        if(info.capacity==std::uintmax_t(-1) || info.available>info.free || info.free>info.capacity ||
           info.capacity/cluster>UINT32_MAX)throw std::runtime_error("Host storage capacity is unrepresentable");
        const auto total=static_cast<std::uint32_t>(info.capacity/cluster);
        const auto available=static_cast<std::uint32_t>(info.available/cluster);
        return {info,{total,available,total,512,64}};
    }
    explicit StorageCapacity(const std::filesystem::path &path){
        if(!std::filesystem::is_directory(path))throw std::runtime_error("Storage capacity requires an existing directory");
        root=std::filesystem::canonical(path);
    }
    Sample sample() const {
        if(!std::filesystem::is_directory(root) || std::filesystem::canonical(root)!=root)
            throw std::runtime_error("Storage capacity directory changed or unavailable");
        return format(std::filesystem::space(root));
    }
};
}
