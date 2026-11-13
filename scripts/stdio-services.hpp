#pragma once
#include "psprecomp/runtime.hpp"
#include <fstream>
#include <vector>
#include <stdexcept>
namespace ff4 {
// A real byte-preserving diagnostic stdout device, not general file I/O.
struct StdioServices {
    std::vector<std::uint8_t> output;
    unsigned writes=0, descriptor_queries=0;
    static constexpr std::size_t capture_limit=1024*1024;
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("StdioForUser",0xa6bab2e9,
            [this](psprecomp::Runtime &,psprecomp::AllegrexContext &ctx) {
                ++descriptor_queries; ctx.set_gpr(2,1);
            });
        rt.register_hle("IoFileMgrForUser",0x42ec03ac,
            [this](psprecomp::Runtime &runtime,psprecomp::AllegrexContext &ctx) {
                const auto fd=ctx.gpr[4], address=ctx.gpr[5], count=ctx.gpr[6];
                if (fd!=1) { runtime.stop("Unsupported write descriptor"); return; }
                if (count>0x7fffffff || (count && !runtime.memory().contains(address,count))) {
                    runtime.stop("Unverified invalid stdout write range"); return;
                }
                if (count>capture_limit-output.size()) { runtime.stop("Diagnostic stdout capture limit reached"); return; }
                std::vector<std::uint8_t> bytes(count);
                if (count) runtime.memory().copy_out(address,bytes);
                output.insert(output.end(),bytes.begin(),bytes.end());
                ++writes; ctx.set_gpr(2,count);
            });
    }
    void save(const std::filesystem::path &path) const {
        std::ofstream out(path,std::ios::binary|std::ios::trunc);
        if (!out) throw std::runtime_error("Cannot create stdout capture");
        if (!output.empty()) out.write(reinterpret_cast<const char *>(output.data()),output.size());
        out.flush();
        if (!out) throw std::runtime_error("Cannot write stdout capture");
    }
};
}
