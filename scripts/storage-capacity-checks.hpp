#pragma once
#include "memstick-services.hpp"
#include "thread-services.hpp"
#include "storage-scan-checks.hpp"
#include <cstdlib>
#include <functional>
#include <iostream>
namespace psprecomp {void set_runtime_post_import_hook(void (*)(Runtime &,AllegrexContext &)) noexcept;}
namespace ff4 {
inline std::function<void(psprecomp::Runtime &,psprecomp::AllegrexContext &)> capacity_observer;
inline void observe_capacity_result(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu){if(capacity_observer)capacity_observer(rt,cpu);}
struct CapacityObservationScope {
    ~CapacityObservationScope(){psprecomp::set_runtime_post_import_hook(nullptr);capacity_observer={};}
};
inline void check_native_storage_capacity(psprecomp::Runtime &rt,ThreadServices &threads,MemoryStickServices &device){
    auto check=[&](bool b,const char *why){if(!b)throw std::runtime_error(std::string("Native capacity mismatch: ")+why+": "+rt.stop_reason());};
    const auto path=std::getenv("FF4_MEMSTICK_ROOT");check(path && *path,"configured local storage path");
    check(rt.stop_reason()=="Unsupported devctl device" && rt.cpu().pc==0x08a2f948 && threads.current_id()==0x100 &&
          !device.capacity && !device.capacity_queries,"capacity entry");
    device.capacity.emplace(path);
    const auto before=rt.cpu();const auto bytes=rt.memory().bytes();std::vector<std::uint8_t> expected_ram(bytes.begin(),bytes.end());
    const auto root=rt.memory().load32(0x08ac9720),object=rt.memory().load32(root),sync=rt.memory().load32(root+32);
    const auto output=rt.memory().load32(before.gpr[6]);check(output==root+8,"actual nested capacity pointer");
    unsigned publications=0;
    std::map<std::uint32_t,psprecomp::AllegrexContext> contexts;
    for(const auto &[id,t]:threads.threads)contexts[id]=t.context;
    auto write=[&](std::uint32_t address,std::uint32_t value){
        const auto offset=address-psprecomp::GuestMemory::kPhysicalBase;check(offset<=expected_ram.size()-4,"expected capacity RAM range");
        std::memcpy(expected_ram.data()+offset,&value,4);
    };
    CapacityObservationScope scope;
    ScanObservationScope scan_scope;
    std::unique_ptr<StorageScanChecks> scan_checks;
    const bool scan=rt.has_function(0x088fe844);
    auto scan_entry=before;scan_entry.set_gpr(2,0);scan_entry.set_gpr(4,object);scan_entry.set_gpr(5,1);scan_entry.set_gpr(31,0x088fec60);scan_entry.pc=0x088fe844;
    capacity_observer=[&](auto &runtime,auto &cpu){
        ++publications;check(cpu.pc==before.pc && device.capacity_queries==1 && device.last_capacity.has_value(),"capacity publication identity");
        auto expected=before;expected.set_gpr(2,0);check(ThreadServices::same_context(cpu,expected),"import result CPU");
        const auto &value=*device.last_capacity;
        check(value.words[0]==value.bytes.capacity/32768 && value.words[1]==value.bytes.available/32768 &&
              value.words[2]==value.words[0] && value.words[3]==512 && value.words[4]==64,"real host-backed virtual volume snapshot");
        for(unsigned i=0;i<5;++i)write(output+4*i,value.words[i]);
        check(std::equal(expected_ram.begin(),expected_ram.end(),runtime.memory().bytes().begin()),"exact capacity publication RAM");
        if(scan){
            auto entry_ram=expected_ram;entry_ram.at(root+4-psprecomp::GuestMemory::kPhysicalBase)=1;
            const auto offset=object+0x114-psprecomp::GuestMemory::kPhysicalBase;const std::uint32_t handle=0xffffffff;
            std::memcpy(entry_ram.data()+offset,&handle,4);
            scan_checks=std::make_unique<StorageScanChecks>(runtime,scan_entry,entry_ram);
        }
    };
    if(scan){
        scan_observer=[&](auto &runtime,auto &cpu,unsigned pc){if(scan_checks)scan_checks->observe(runtime,cpu,pc);};
        psprecomp::set_runtime_pre_dispatch_hook(&observe_scan_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_scan_chain);
    }
    psprecomp::set_runtime_post_import_hook(&observe_capacity_result);
    rt.run(before.pc,10000);
    std::cout<<"CAPACITY RESUME STOP: "<<rt.stop_reason()<<" pc="<<std::hex<<rt.cpu().pc<<" ra="<<rt.cpu().gpr[31]<<" sp="<<rt.cpu().gpr[29]<<'\n';
    check(publications==1 && device.capacity_queries==1,"capacity completion count");
    if(scan){check(bool(scan_checks),"scan observation initialized");scan_checks->verify(rt);}
    else{
        check(rt.stop_reason()=="No recompiled function registered at 0x088FE844","next native requirement");
        expected_ram.at(root+4-psprecomp::GuestMemory::kPhysicalBase)=1;write(object+0x114,0xffffffff);
        check(ThreadServices::same_context(rt.cpu(),scan_entry) && std::equal(expected_ram.begin(),expected_ram.end(),rt.memory().bytes().begin()),"complete native continuation CPU/RAM");
    }
    check(threads.virtual_us==16684 && threads.threads.at(0x106).delay_until==16800 && threads.threads.at(0x102).delay_until==41684 &&
          rt.memory().load32(sync+8)==1 && rt.memory().load32(sync+24)==1 && rt.memory().load32(sync+28)==0x100,"pending device lock/timers");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,contexts.at(id)),"saved thread contexts");
    std::cout<<(scan?"Real-capacity continuation reached original file-metadata import with exact CPU/RAM and held lock preserved\n":
        "Real local-volume capacity published through nested guest pointer; native request advanced to next device helper with exact CPU/RAM and held lock preserved\n");
}
}
