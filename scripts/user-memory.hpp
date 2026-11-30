#pragma once
#include "psprecomp/runtime.hpp"
#include <map>
#include <optional>
#include <stdexcept>
#include <algorithm>

namespace ff4 {
struct UserMemory {
    std::uint32_t begin, end;
    struct Block { std::uint32_t size; std::string owner; };
    std::map<std::uint32_t,Block> blocks;
    UserMemory(std::uint32_t low, std::uint32_t high):begin(low),end(high) {
        if (low>=high) throw std::runtime_error("Invalid user arena");
    }
    bool reserve(std::uint32_t base,std::uint32_t size,std::string owner) {
        const auto limit=static_cast<std::uint64_t>(base)+size;
        if (!size || base<begin || limit>end) return false;
        for (const auto &[at,block]:blocks)
            if (base<static_cast<std::uint64_t>(at)+block.size && at<limit) return false;
        blocks.emplace(base,Block{size,std::move(owner)}); return true;
    }
    std::optional<std::uint32_t> allocate(std::uint32_t size,std::uint32_t alignment,
                                         bool high,std::string owner) {
        if (!size || !alignment || (alignment&(alignment-1))) return {};
        const auto rounded=(static_cast<std::uint64_t>(size)+255)&~255ull;
        std::optional<std::uint32_t> chosen;
        auto gap=[&](std::uint64_t low,std::uint64_t limit) {
            if (limit<low || limit-low<rounded) return;
            const auto a=std::max(alignment,256u);
            const auto base=high ? ((limit-rounded)&~(static_cast<std::uint64_t>(a)-1))
                                : ((low+a-1)&~(static_cast<std::uint64_t>(a)-1));
            if (base<low || base+rounded>limit) return;
            if (high || !chosen) chosen=static_cast<std::uint32_t>(base);
        };
        std::uint64_t cursor=begin;
        for (const auto &[at,block]:blocks) { gap(cursor,at); cursor=static_cast<std::uint64_t>(at)+block.size; }
        gap(cursor,end);
        if (chosen && !reserve(*chosen,static_cast<std::uint32_t>(rounded),std::move(owner)))
            throw std::runtime_error("Allocator overlap invariant failed");
        return chosen;
    }
    bool release(std::uint32_t base) { return blocks.erase(base)!=0; }
};

struct PartitionServices {
    UserMemory &memory;
    std::map<std::uint32_t,std::uint32_t> handles;
    std::uint32_t next_id=0x1000;
    void bind(psprecomp::Runtime &runtime) {
        runtime.register_hle("SysMemUserForUser",0x237dbd4f,
            [this](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
                const auto alignment=ctx.gpr[8];
                if (ctx.gpr[4]!=2 || ctx.gpr[6]!=3 || !alignment || (alignment&(alignment-1))) {
                    rt.stop("Unsupported partition allocation contract"); return;
                }
                if (!ctx.gpr[5] || !rt.memory().contains(ctx.gpr[5],1)) {
                    rt.stop("Unsupported partition name pointer"); return;
                }
                if (next_id>=0x2000) {
                    rt.stop("Diagnostic partition ID capacity exhausted"); return;
                }
                auto name=rt.memory().read_c_string(ctx.gpr[5],128);
                auto base=memory.allocate(ctx.gpr[7],alignment,false,"partition/"+name);
                if (!base) { ctx.set_gpr(2,0x80020190); return; }
                const auto id=next_id++;
                handles.emplace(id,*base); ctx.set_gpr(2,id);
            });
        runtime.register_hle("SysMemUserForUser",0x9d9a5ba1,
            [this](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
                auto found=handles.find(ctx.gpr[4]);
                if (found==handles.end()) { rt.stop("Unverified invalid partition handle query"); return; }
                ctx.set_gpr(2,found->second);
            });
    }
};
}
