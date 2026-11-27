#pragma once
#include "thread-services.hpp"
namespace ff4 {
struct MainLoopWaitChecks {
    psprecomp::AllegrexContext getter_cpu,group_cpu,wait_cpu;
    std::vector<std::uint8_t> entry_ram,ram,vram;
    std::vector<psprecomp::AllegrexContext> query_entries;
    std::vector<std::uint32_t> query_ids;
    std::vector<std::uint32_t> old_queries;
    unsigned old_delays=0,old_vblanks=0,old_expired_delays=0,old_expired_vblanks=0;
    std::uint64_t old_serial=0;
    std::map<std::uint32_t,psprecomp::AllegrexContext> contexts;
    unsigned getters=0,groups=0,queries=0,results=0,waits=0;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Main loop wait mismatch: ")+why);}
    MainLoopWaitChecks(psprecomp::Runtime &rt,ThreadServices &threads,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &before):
        getter_cpu(cpu),group_cpu(cpu),wait_cpu(cpu),entry_ram(before),ram(before),vram(rt.memory().vram_bytes()),old_queries(threads.exit_status_queries){
        require(rt.memory().load8(0x08ac9634)==0,"actual clear loop flag");
        old_delays=threads.delays;old_vblanks=threads.vblank_waits;old_expired_delays=threads.expired_delays;
        old_expired_vblanks=threads.expired_vblank_waits;old_serial=threads.timer_serial;
        for(const auto &[uid,worker]:threads.threads)contexts[uid]=worker.context;
#ifdef FF4_IDLE_VBLANK_PROBE
        threads.allow_idle_vblank=true;
#endif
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
        require(getters==1 && groups==1 && queries==7 && results==7 && waits==1 && threads.exit_status_queries==expected_queries,"original getter/status/wait sequence");
#ifdef FF4_IDLE_VBLANK_PROBE
        auto returned=wait_cpu;returned.set_gpr(2,0);returned.pc=returned.gpr[31];
        require(rt.stop_reason()=="Idle vblank wait pending" && ThreadServices::same_context(rt.cpu(),returned) && rt.memory().bytes()==ram &&
            rt.memory().vram_bytes()==vram && threads.virtual_us==18684 && threads.current_id()==0x100 && threads.pending_idle_delay &&
            threads.pending_idle_delay->vblank && threads.pending_idle_delay->from==0x100 && threads.pending_idle_delay->deadline==33367 &&
            threads.pending_idle_delay->order==old_serial+1 && threads.timer_serial==old_serial && threads.delays==old_delays &&
            threads.vblank_waits==old_vblanks && !threads.pending_handoff,"original main vblank staged without advancing time/accounting");
        require(threads.threads.at(0x109).delay_until==33367 && !threads.threads.at(0x109).vblank_wait,"actual display-mode wait shares diagnostic deadline");
        const auto selected=threads.threads.at(0x100).priority<threads.threads.at(0x109).priority?0x100u:0x109u;
        const auto other=selected==0x100?0x109u:0x100u;
        const auto selected_cpu=selected==0x100?returned:contexts.at(0x109);
        const auto event=threads.resume_idle_at_next_timer(rt,34185);
        require(event && event->from==0x100 && event->to==selected && event->wait==ThreadServices::WaitKind::vblank && event->deadline==33367 &&
            threads.virtual_us==33367 && !threads.pending_idle_delay && ThreadServices::same_context(rt.cpu(),selected_cpu) &&
            threads.ready_queue==std::deque<std::uint32_t>{other} && threads.ready_id==other && threads.threads.at(other).ready &&
            !threads.threads.at(0x100).vblank_wait && threads.vblank_waits==old_vblanks+1 && threads.expired_vblank_waits==old_expired_vblanks+1 &&
            threads.delays==old_delays && threads.expired_delays==old_expired_delays+1 && threads.timer_serial==old_serial+1 &&
            rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.threads.at(0x106).waiting_semaphore==0x4000 &&
            threads.threads.at(0x102).delay_until==41684,"same-deadline native timers select actual priority/FIFO winner with distinct vblank accounting");
        for(const auto &[uid,worker]:threads.threads)require(ThreadServices::same_context(worker.context,uid==0x100?returned:contexts.at(uid)),"all saved contexts after vblank arbitration");
        std::cout<<"Original loop getter/seven real worker status results and idle vblank passed; same-deadline arbitration selected UID="<<std::hex<<selected
            <<" at33367 pc="<<rt.cpu().pc<<"; selected native continuation not yet executed\n";
#else
        require(
            rt.stop_reason()=="Unsupported wait scheduling state/idle/interrupts" && ThreadServices::same_context(rt.cpu(),wait_cpu) &&
            rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram && threads.virtual_us==18684 && threads.current_id()==0x100 &&
            !threads.pending_handoff && !threads.pending_idle_delay,"exact unsupported idle vblank boundary and actual worker status sequence");
        std::cout<<"Original loop flag getter, seven actual live-worker status results and next main-loop vblank wait passed; idle vblank scheduling remains unsupported\n";
#endif
    }
};
}
