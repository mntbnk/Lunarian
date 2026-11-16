#pragma once
#include "callback-services.hpp"
#include "storage-capacity.hpp"
#include <optional>

namespace ff4 {
// Virtual device profile; optional directory-backed capacity, callback
// registration, and explicit refusal of other filesystem/device operations.
struct MemoryStickServices {
    CallbackServices &callbacks;
    bool inserted,fat_ready;
    std::vector<std::uint32_t> registrations;
    std::optional<StorageCapacity> capacity;
    std::optional<StorageCapacity::Sample> last_capacity;
    unsigned capacity_queries=0;
    static bool main_range(psprecomp::Runtime &rt,std::uint32_t p,std::uint32_t size){
        return psprecomp::GuestMemory::canonical(p)>=psprecomp::GuestMemory::kPhysicalBase && rt.memory().contains(p,size);
    }
    void capacity_call(psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx){
        const auto input=ctx.gpr[6];
        if(!capacity){rt.stop("Storage capacity backend unavailable");return;}
        if(!inserted || !fat_ready){rt.stop("Storage capacity requires inserted/FAT-ready state");return;}
        if(ctx.gpr[7]!=4 || ctx.gpr[8] || ctx.gpr[9] || (input&3) || !main_range(rt,input,4)){
            rt.stop("Storage capacity input ABI unsupported");return;
        }
        const auto output=rt.memory().load32(input);
        if((output&3) || !main_range(rt,output,20)) {rt.stop("Storage capacity output range unsupported");return;}
        const auto a=psprecomp::GuestMemory::canonical(input),b=psprecomp::GuestMemory::canonical(output),name=psprecomp::GuestMemory::canonical(ctx.gpr[4]);
        if((b<a+4 && a<b+20) || (b<name+5 && name<b+20)) {rt.stop("Storage capacity buffer alias unsupported");return;}
        StorageCapacity::Sample value{};
        try{value=capacity->sample();}
        catch(const std::exception &){rt.stop("Host storage capacity query failed");return;}
        for(unsigned i=0;i<5;++i)rt.memory().store32(output+4*i,value.words[i]);
        last_capacity=value;++capacity_queries;ctx.set_gpr(2,0);
    }
    void bind(psprecomp::Runtime &rt) {
        rt.register_hle("IoFileMgrForUser",0x54f5fb11,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                constexpr char device[]="fatms0:";
                const auto name=ctx.gpr[4],command=ctx.gpr[5],input=ctx.gpr[6],length=ctx.gpr[7];
                bool capacity_name=main_range(rt,name,5);
                constexpr char ms[]="ms0:";
                if(capacity_name)for(unsigned i=0;i<sizeof(ms);++i)capacity_name &= rt.memory().load8(name+i)==static_cast<std::uint8_t>(ms[i]);
                if(capacity && command==0x02425818 && capacity_name){
                    capacity_call(rt,ctx);return;
                }
                if (!rt.memory().contains(name,sizeof(device))) {
                    rt.stop("Unsupported devctl device name address"); return;
                }
                for (unsigned i=0;i<sizeof(device);++i) {
                    if (rt.memory().load8(name+i)!=static_cast<std::uint8_t>(device[i])) {
                        rt.stop("Unsupported devctl device"); return;
                    }
                }
                if (command!=0x02415821 || ctx.gpr[8] || ctx.gpr[9]) {
                    rt.stop("Unsupported Memory Stick devctl command/output"); return;
                }
                if (length<4 || !rt.memory().contains(input,length)) {
                    ctx.set_gpr(2,0x80010016); return;
                }
                const auto id=rt.memory().load32(input);
                if (!callbacks.objects.contains(id) || registrations.size()>=32) {
                    ctx.set_gpr(2,0x80010016); return;
                }
                // Keep duplicate registrations, as the inspected reference does.
                // Refused notification must not leave a successful registration.
                registrations.push_back(id);
                if (inserted && !callbacks.queue_notification(rt,id,fat_ready?1:0)) {
                    registrations.pop_back(); return;
                }
                ctx.set_gpr(2,0);
            });
    }
};
}
