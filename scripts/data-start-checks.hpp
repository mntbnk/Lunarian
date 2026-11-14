#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include "data-idle-checks.hpp"
#include <iostream>
#include <source_location>
namespace ff4 {
inline void check_data_start(psprecomp::Runtime &rt,UmdActivationServices &activation,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,bool pools=false,
    bool idle=false,std::vector<ThreadServices::Handoff> *history=nullptr,bool bgm_start=false,bool bgm_process=false,bool bgm_idle=false,bool bgm1=false,bool background_start=false,bool background_idle=false,bool idle_resume=false,bool sound_state2=false,bool idle_delay=false,bool umd_event=false,bool umd_prohibit=false,bool disc_ctor=false,bool disc_buffer=false,bool disc_finish=false,bool disc_process=false,bool umd_delivery=false,bool dev_resume=false) {
    const auto initial=rt.cpu(); const auto before=inspect_manager(rt,manager,size);
    std::map<std::uint32_t,std::vector<std::uint8_t>> payloads;
    for (const auto &block:before.blocks) if (block.used) {
        auto &bytes=payloads[block.header+16]; bytes.resize(block.size); rt.memory().copy_out(block.header+16,bytes);
    }
    const auto serial=rt.memory().load32(0x08aca1c8),flags=rt.memory().load32(manager+20);
    const auto next_state=rt.memory().load32(0x08ac96c0);
    const auto thread_snapshot=activation.threads.threads; const auto ready=activation.threads.ready_queue;
    if (rt.memory().load32(0x08ac96c8)!=0) throw std::runtime_error("Data pointer initialized before actual startup");
    if (pools && (next_state!=0 || rt.memory().load32(0x08ac96c4)!=0)) throw std::runtime_error("Auxiliary pools already initialized before startup");
    if (idle && (rt.memory().load32(0x08aca310)!=0x105 || rt.memory().load8(0x08aca32c)!=0)) throw std::runtime_error("Unexpected Data thread-table row before execution");
    rt.run(initial.pc,10000);
    const auto heap=inspect_manager(rt,manager,size);
    std::cout << "DATA START STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
              << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29]
              << " root=" << rt.memory().load32(0x08ac96c8) << std::dec << " blocks=" << heap.blocks.size()
              << " used=" << heap.used << '\n';
    auto check=[](bool b,const std::source_location where=std::source_location::current()) {
        if (!b) throw std::runtime_error("Native Data startup checkpoint mismatch at line "+std::to_string(where.line()));
    };
    auto &mem=rt.memory(); const auto &cpu=rt.cpu(); auto &threads=activation.threads;
    check(rt.stop_reason()==(idle?"Thread wait switch pending":(pools?"No recompiled function registered at 0x088FB1F0":"No recompiled function registered at 0x088F8F80")) &&
          cpu.pc==(idle?0x089327c8u:(pools?0x088fb1f0u:0x088f8f80u)) &&
          cpu.gpr[31]==(idle?0x089327c8u:(pools?0x08932b84u:0x088fab90u)) &&
          cpu.gpr[29]==initial.gpr[29]-(idle?64u:(pools?16u:32u)) &&
          threads.current_id()==0x105 && psprecomp::runtime_thread_uid()==0x105 && rt.has_function(cpu.pc)==idle);
    std::set<std::uint32_t> created;
    auto allocation=[&](std::uint32_t pointer,std::uint32_t length) {
        check(!payloads.contains(pointer) && created.insert(pointer).second &&
              std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
                  return b.used && b.header+16==pointer && b.size==length;
              }));
    };
    const auto root=mem.load32(0x08ac96c8); allocation(root,32);
    const auto mutex=mem.load32(root+8); allocation(mutex,64);
    check(mem.load8(root+16)==(idle?1:0) && mem.load32(mutex)==2 && mem.load32(mutex+4)==0xffffffff &&
          mem.load32(mutex+8)==0 && mem.load32(mutex+12)==0 && mem.load32(mutex+16)==0x08a6a7b0 &&
          mem.load32(mutex+20)==mutex+24 && mem.load32(mutex+24)==0 && mem.load32(mutex+28)==0 &&
          mem.load32(mutex+32)==0x300 && mem.load32(mutex+36)==0 && mem.load32(mutex+40)==0x2006);
    for (unsigned i=0;i<2;++i) {
        const auto object=mem.load32(root+4*i); allocation(object,48);
        check(mem.load32(object+12)==serial+1+i && mem.load32(object+32)==0x08af2584);
        for (const auto offset:{0u,4u,8u,16u,20u,36u,40u,44u}) check(mem.load32(object+offset)==0);
    }
    const auto descriptor=mem.load32(root+12); allocation(descriptor,32);
    const auto data=mem.load32(descriptor),bitmap=mem.load32(descriptor+8);
    allocation(data,6416); allocation(bitmap,16);
    check(mem.load32(descriptor+4)==6400 && mem.load32(descriptor+12)==100 && mem.load32(descriptor+16)==64);
    for (unsigned i=0;i<3;++i) check(mem.load32(bitmap+4*i)==0);
    if (pools) {
        auto pool=[&](std::uint32_t address,std::uint32_t stride,std::uint32_t count,std::uint32_t payload) {
            const auto descriptor=mem.load32(address); allocation(descriptor,32);
            const auto data=mem.load32(descriptor),bitmap=mem.load32(descriptor+8);
            allocation(data,payload); allocation(bitmap,16);
            check(mem.load32(descriptor+4)==stride*count && mem.load32(descriptor+12)==stride && mem.load32(descriptor+16)==count);
            for (unsigned i=0;i<count/32+1;++i) check(mem.load32(bitmap+4*i)==0);
        };
        pool(0x08ac96c0,40,80,3216); pool(0x08ac96c4,1,64,80);
        check(rt.has_function(0x088f8f80) && rt.has_function(0x088facf0));
        if (idle) {
            check(rt.has_function(0x088fb1f0) && cpu.gpr[4]==1 && cpu.gpr[5]==5 && cpu.gpr[6]==0x105 && cpu.gpr[7]==0x105 &&
                  cpu.gpr[16]==0x08aca310 && mem.load32(cpu.gpr[16])==0x105 && cpu.gpr[17]==0 &&
                  mem.load8(0x08aca32c)==1 && mem.load32(cpu.gpr[29])==root &&
                  mem.load32(cpu.gpr[29]+4)==0x088fb328 && mem.load32(cpu.gpr[29]+16)==initial.gpr[16] &&
                  mem.load32(cpu.gpr[29]+20)==initial.gpr[17] && mem.load32(cpu.gpr[29]+24)==initial.gpr[18] &&
                  mem.load32(cpu.gpr[29]+28)==initial.gpr[19] && mem.load32(cpu.gpr[29]+32)==initial.gpr[20] &&
                  mem.load32(cpu.gpr[29]+36)==0x08932b84 && mem.load32(cpu.gpr[29]+48)==initial.gpr[31]);
        } else check(cpu.gpr[16]==initial.gpr[16] && cpu.gpr[17]==initial.gpr[17] && mem.load32(cpu.gpr[29])==initial.gpr[31]);
    } else {
        check(mem.load32(0x08ac96c0)==next_state && cpu.gpr[16]==0x08ad0000 && cpu.gpr[17]==(flags&1));
        check(mem.load32(cpu.gpr[29])==0 && mem.load32(cpu.gpr[29]+4)==initial.gpr[16] &&
              mem.load32(cpu.gpr[29]+8)==initial.gpr[17] && mem.load32(cpu.gpr[29]+12)==0x08932b64 &&
              mem.load32(cpu.gpr[29]+16)==initial.gpr[31]);
    }
    check(created.size()==(pools?13u:7u) && heap.blocks.size()==before.blocks.size()+(pools?13u:7u) &&
          heap.used==before.used+(pools?10048u:6656u) && mem.load32(0x08aca1c8)==serial+2 &&
          mem.load32(manager+20)==flags && cpu.gpr[2]==(idle?0u:root));
    if (!idle) check(cpu.gpr[4]==root);
    for (unsigned i=18;i<29;++i) if (i<24 || i>=26) check(cpu.gpr[i]==initial.gpr[i]);
    check(cpu.gpr[30]==initial.gpr[30] && cpu.fcr31==initial.fcr31 && cpu.vfpu_ctrl==initial.vfpu_ctrl);
    for (unsigned i=0;i<32;++i) check(cpu.fpr_bits(i)==initial.fpr_bits(i));
    for (unsigned i=0;i<128;++i) check(std::bit_cast<std::uint32_t>(cpu.vfpu[i])==std::bit_cast<std::uint32_t>(initial.vfpu[i]));
    for (const auto &[pointer,original]:payloads) {
        std::vector<std::uint8_t> actual(original.size()); mem.copy_out(pointer,actual); check(actual==original);
    }
    check(paused.size()==6 && stacks.size()==6);
    for (const auto &[id,context]:paused) {
        const auto &t=threads.threads.at(id); const auto &original=stacks.at(id);
        std::vector<std::uint8_t> actual(original.size()); mem.copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,context) && actual==original);
    }
    for (const auto &[id,t]:threads.threads) {
        const auto &original=thread_snapshot.at(id);
        check(ThreadServices::same_context(t.context,(idle && id==0x105)?cpu:original.context) && t.running==original.running && t.ready==original.ready &&
              t.sleeping==original.sleeping && t.waiting_semaphore==original.waiting_semaphore &&
              t.waiting_umd==original.waiting_umd && t.delay_until==original.delay_until && t.timer_order==original.timer_order);
    }
    check(threads.ready_queue==ready && threads.completed_handoffs==9 && threads.completed_wait_switches==7 &&
          threads.pending_handoff.has_value()==idle && threads.virtual_us==0 && threads.timer_serial==4 &&
          threads.expired_delays==0 && threads.expired_vblank_waits==0 && !activation.activated &&
          activation.activation_deadline==4000 && activation.callbacks.objects.at(0x3003).notify_count==1 &&
          activation.callbacks.objects.at(0x3003).notify_argument==0x32 && mem.load8(0x08aca32c)==(idle?1:0));
    check_startup_objects(rt,manager,size,pools?119:113,pools?102272:98880);
    std::cout << "Actual Data root/pointer, two records, mutex and 64-slot pool plus all previous heap payload checks passed\n";
    std::cout << (idle?"Actual Data empty-list idle marker, unlocked mutex and real SleepThreadCB continuation checks passed\n":
                 (pools?"Actual auxiliary pools, Data initializer/readiness/getter return and exact untranslated processing-entry checks passed\n":
                        "Six paused stacks/contexts and pending media state preserved; Data initializer remains at an untranslated next helper\n"));
    if (idle) { check(history!=nullptr); finish_data_idle(rt,activation,*history,paused,stacks,manager,size,bgm_start,bgm_process,bgm_idle,bgm1,background_start,background_idle,idle_resume,sound_state2,idle_delay,umd_event,umd_prohibit,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume); }
}
}
