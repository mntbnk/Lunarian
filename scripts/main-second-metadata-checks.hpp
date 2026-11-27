#pragma once
#include "storage-metadata-services.hpp"
#include "controller-config-checks.hpp"
#include "memstick-services.hpp"
#include "storage-protection-checks.hpp"
#include <cstdlib>
namespace ff4 {
// Prediction of the reviewed first-missing-file branch, independent of AOT execution.
inline void check_native_second_metadata(psprecomp::Runtime &rt,ThreadServices &threads,MemoryStickServices *storage=nullptr){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Second metadata mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto sp=before.gpr[29];
    check(threads.current_id()==0x100 && threads.virtual_us==17684 && before.pc==0x088fe8d4 &&
        before.gpr[2]==StorageMetadata::missing && before.gpr[18]==0 && before.gpr[22]==0 && before.gpr[30]==0x08ac9728,
        "reviewed first missing-file continuation");
    const auto filename_ptr=rt.memory().load32(0x08ac972c);
    const auto filename=rt.memory().read_c_string(filename_ptr,256);
    const auto path=rt.memory().read_c_string(rt.memory().load32(0x08ac97a0),256)+
        rt.memory().read_c_string(rt.memory().load32(0x08ac9d24),256)+rt.memory().read_c_string(0x08a6b020,256)+filename;
    check(path.size()+1<=256,"second native path capacity");
    auto ram=rt.memory().bytes();const auto vram=rt.memory().vram_bytes();auto expected=before;
    auto word=[&](unsigned address,unsigned value){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
    ram.at(sp+0x100-psprecomp::GuestMemory::kPhysicalBase)=0;
    word(sp-16,before.gpr[16]);word(sp-12,before.gpr[17]);word(sp-8,1);word(sp-4,0x088fe8c8);
    std::copy(path.begin(),path.end(),ram.begin()+sp-psprecomp::GuestMemory::kPhysicalBase);
    ram.at(sp+path.size()-psprecomp::GuestMemory::kPhysicalBase)=0;
    for(auto [reg,value]:{std::pair{2u,sp},{4u,sp},{5u,sp+0x108},{6u,filename_ptr+unsigned(filename.size())+1},
        {7u,sp+unsigned(path.size())+1},{8u,0u},{9u,0u},{18u,1u},{23u,before.gpr[23]+0x40},
        {30u,0x08ac972cu},{31u,0x088fe8d4u}})expected.set_gpr(reg,value);
    expected.pc=0x08a2f990;
    const auto root=std::getenv("FF4_MEMSTICK_ROOT");check(root && *root,"real storage root");
    StorageMetadataServices metadata(root);metadata.bind(rt,threads,1000,true);
    unsigned calls=0,builders=0;const auto serial=threads.timer_serial;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(pc==0x08902310)++builders;
        if(pc!=0x08a2f990)return;
        ++calls;check(cpu.pc==0x08a2f990 && ThreadServices::same_context(cpu,expected) && runtime.memory().bytes()==ram &&
            runtime.memory().vram_bytes()==vram && runtime.memory().read_c_string(cpu.gpr[4],256)==path,"actual second Getstat entry CPU/RAM/VRAM/path");
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);
    psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    rt.run(before.pc,10000);
    clear_controller_config_observation();
    check(calls==1 && builders==1 && metadata.state->queries==1 && metadata.state->last && metadata.state->last->path==path &&
        metadata.state->last->output==sp+0x108,"one original path build and real host query");
    const auto &record=*metadata.state->last;
    expected.set_gpr(2,record.value.result);expected.pc=expected.gpr[31];
    if(!record.value.result)std::copy(record.value.fields.begin(),record.value.fields.end(),ram.begin()+sp+0x108-psprecomp::GuestMemory::kPhysicalBase);
    check(rt.stop_reason()=="Idle delay pending" && ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram &&
        rt.memory().vram_bytes()==vram && threads.virtual_us==17684 && threads.pending_idle_delay &&
        threads.pending_idle_delay->from==0x100 && threads.pending_idle_delay->deadline==18684 &&
        threads.pending_idle_delay->order==serial+1 && threads.timer_serial==serial &&
        ThreadServices::same_context(threads.threads.at(0x100).context,expected),"exact real metadata result staged without premature continuation");
    check(threads.threads.at(0x106).waiting_semaphore==0x4000 && threads.threads.at(0x109).delay_until==33367 &&
        threads.threads.at(0x102).delay_until==41684,"other blocked threads preserved");
    std::cout<<"Original Main first missing-file branch built second path="<<path<<"; real Getstat result="<<std::hex<<record.value.result
        <<" staged until18684; exact CPU/RAM/VRAM passed\n";
#ifdef FF4_STORAGE_RETURN_PROBE
    check(record.value.result==StorageMetadata::missing && rt.memory().load8(sp+0x100)==0 &&
        rt.memory().load8(sp+0x198)==0,"reviewed second missing-file path");
    const auto event=threads.resume_idle_at_next_timer(rt,34185);
    check(event && event->from==0x100 && event->to==0x100 && event->deadline==18684 && threads.virtual_us==18684 &&
        !threads.pending_idle_delay && ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram &&
        rt.memory().vram_bytes()==vram,"second metadata timer returns original main context");
    auto request_cpu=expected;auto request_ram=ram;
    request_ram.at(sp+0x101-psprecomp::GuestMemory::kPhysicalBase)=0;
    // The scan restores its caller's saved registers, then clears scan flags.
    for(unsigned reg=16;reg<=23;++reg)request_cpu.set_gpr(reg,rt.memory().load32(sp+0x19c+4*(reg-16)));
    request_cpu.set_gpr(30,rt.memory().load32(sp+0x1bc));
    check(rt.memory().load32(sp+0x1c0)==0x088fec60,"actual scan caller return");
    const auto device=request_cpu.gpr[16],root_object=rt.memory().load32(0x08ac9720);
    check(rt.memory().load8(0x08ac9724)==1 && rt.memory().load8(root_object+4)==1 && rt.memory().load32(device+0x114)==0xffffffff &&
        request_cpu.gpr[17]==0x08ad0000 && request_cpu.gpr[18]==0x08ad0000,"reviewed retained FAT-ready route");
    for(unsigned offset:{4u,5u,0x108u})request_ram.at(device+offset-psprecomp::GuestMemory::kPhysicalBase)=0;
    // Retained FAT-ready state takes the write-protection query before unlock.
    request_cpu.set_gpr(2,0);request_cpu.set_gpr(4,0x08a6a924);request_cpu.set_gpr(5,0x02425824);
    request_cpu.set_gpr(6,0);request_cpu.set_gpr(7,0);request_cpu.set_gpr(8,sp+0x1d0);request_cpu.set_gpr(9,4);
    request_cpu.set_gpr(29,sp+0x1d0);request_cpu.set_gpr(31,0x088fed10);request_cpu.pc=0x08a2f948;
    unsigned requests=0;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(pc!=0x08a2f948)return;
        ++requests;check(ThreadServices::same_context(cpu,request_cpu) && runtime.memory().bytes()==request_ram &&
            runtime.memory().vram_bytes()==vram,"original scan return and write-protection request full CPU/RAM/VRAM");
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);
    psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    rt.run(rt.cpu().pc,10000);clear_controller_config_observation();
    check(requests==1 && rt.stop_reason()=="Unsupported devctl device" && ThreadServices::same_context(rt.cpu(),request_cpu) &&
        rt.memory().bytes()==request_ram && rt.memory().vram_bytes()==vram && threads.virtual_us==18684 &&
        threads.threads.at(0x106).waiting_semaphore==0x4000 && threads.threads.at(0x109).delay_until==33367 &&
        threads.threads.at(0x102).delay_until==41684,"unsupported write-protection operation leaves exact request and other waits intact");
    std::cout<<"Original second missing-file return completed scan and cleared native request flags; next real requirement ms0: write-protection devctl02425824; diagnostic stop="<<rt.stop_reason()
        <<" pc="<<std::hex<<rt.cpu().pc<<" ra="<<rt.cpu().gpr[31]<<" sp="<<rt.cpu().gpr[29]<<'\n';
#ifdef FF4_STORAGE_PROTECTION_PROBE
    check(storage!=nullptr,"actual storage service");check_native_storage_protection(rt,threads,*storage);
#endif
#endif
}
}
