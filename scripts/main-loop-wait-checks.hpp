#pragma once
#include "thread-services.hpp"
namespace ff4 {
struct MainLoopWaitChecks {
    psprecomp::AllegrexContext getter_cpu,group_cpu,wait_cpu;
    std::vector<std::uint8_t> entry_ram,ram,vram;
    std::vector<psprecomp::AllegrexContext> query_entries;
    std::vector<std::uint32_t> query_ids;
    std::vector<std::uint32_t> old_queries;
    unsigned getters=0,groups=0,queries=0,results=0,waits=0;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Main loop wait mismatch: ")+why);}
    MainLoopWaitChecks(psprecomp::Runtime &rt,ThreadServices &threads,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &before):
        getter_cpu(cpu),group_cpu(cpu),wait_cpu(cpu),entry_ram(before),ram(before),vram(rt.memory().vram_bytes()),old_queries(threads.exit_status_queries){
        require(rt.memory().load8(0x08ac9634)==0,"actual clear loop flag");
        group_cpu.set_gpr(4,0x08ad0000);group_cpu.set_gpr(2,0);group_cpu.set_gpr(31,0x088f0ed0);group_cpu.pc=0x089325b0;
        auto current=group_cpu;const auto sp=cpu.gpr[29],frame=sp-16;
        auto word=[&](unsigned address,unsigned value){const auto offset=address-psprecomp::GuestMemory::kPhysicalBase;
            require(offset<=ram.size()-4,"predicted frame range");std::memcpy(ram.data()+offset,&value,4);};
        for(unsigned r=16;r<=18;++r)word(frame+4*(r-16),current.gpr[r]);word(frame+12,0x088f0ed0);
        current.set_gpr(16,0x08aca4d0);current.set_gpr(17,0);current.set_gpr(18,1);current.set_gpr(29,frame);
        for(unsigned i=0;i<7;++i){
            const auto index=rt.memory().load32(0x08aca4d0+4*i);
            require(index<18,"reviewed nonnegative status slot");
            const auto uid=rt.memory().load32(0x08aca290+32*index);
            require(uid && uid<=0x7fffffff && threads.threads.contains(uid),"actual worker UID");
            const auto &worker=threads.threads.at(uid);
            const auto active=unsigned(worker.running)+unsigned(worker.ready)+unsigned(worker.sleeping)+unsigned(worker.waiting_controller)+
                unsigned(worker.waiting_semaphore.has_value())+unsigned(worker.waiting_umd.has_value())+unsigned(worker.delay_until.has_value());
            require(worker.started && active==1,"actual live worker status");
            word(frame-16,0x089325dc);
            current.set_gpr(2,0);current.set_gpr(4,uid);current.set_gpr(5,0x08aca290);current.set_gpr(29,frame-16);
            current.set_gpr(31,0x08932584);current.pc=0x08a2f7b8;
            query_entries.push_back(current);query_ids.push_back(uid);
            // The native helper compares the real active-thread error and returns1.
            current.set_gpr(2,1);current.set_gpr(4,0x800201a4);current.set_gpr(29,frame);current.set_gpr(31,0x089325dc);
            current.set_gpr(18,0);current.set_gpr(17,i+1);current.set_gpr(16,0x08aca4d0+4*(i+1));current.set_gpr(4,unsigned(i+1<7));
        }
        current.set_gpr(2,0);for(unsigned r=16;r<=18;++r)current.set_gpr(r,group_cpu.gpr[r]);
        current.set_gpr(29,sp);current.set_gpr(31,0x088f0ee0);current.pc=0x08a2f6b8;wait_cpu=current;
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x088f0cd8){++getters;require(ThreadServices::same_context(cpu,getter_cpu) && rt.memory().bytes()==entry_ram,"original getter entry CPU/RAM");}
        if(pc==0x089325b0){++groups;require(ThreadServices::same_context(cpu,group_cpu) && rt.memory().bytes()==entry_ram,"getter return and group entry CPU/RAM");}
        if(pc==0x08a2f7b8){require(queries<query_entries.size() && ThreadServices::same_context(cpu,query_entries[queries]) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"native worker status query CPU/RAM/VRAM");++queries;}
        if(pc==0x08a2f6b8){++waits;require(ThreadServices::same_context(cpu,wait_cpu) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"native loop wait entry CPU/RAM/VRAM");}
    }
    void post_import(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu){
        if(cpu.pc!=0x08a2f7b8)return;
        require(results<query_entries.size(),"status publication count");auto expected=query_entries[results++];expected.set_gpr(2,0x800201a4);
        require(ThreadServices::same_context(cpu,expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"actual live status result CPU/RAM/VRAM");
    }
    void verify(psprecomp::Runtime &rt,ThreadServices &threads){
        auto expected_queries=old_queries;expected_queries.insert(expected_queries.end(),query_ids.begin(),query_ids.end());
        require(getters==1 && groups==1 && queries==7 && results==7 && waits==1 && threads.exit_status_queries==expected_queries &&
            rt.stop_reason()=="Unsupported wait scheduling state/idle/interrupts" && ThreadServices::same_context(rt.cpu(),wait_cpu) &&
            rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.virtual_us==18684 && threads.current_id()==0x100 &&
            !threads.pending_handoff && !threads.pending_idle_delay,"exact unsupported idle vblank boundary and actual worker status sequence");
        std::cout<<"Original loop flag getter, seven actual live-worker status results and next main-loop vblank wait passed; idle vblank scheduling remains unsupported\n";
    }
};
}
