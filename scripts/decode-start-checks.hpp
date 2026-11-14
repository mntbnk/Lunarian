#pragma once
#include "umd-activation-services.hpp"
#include "manager-checks.hpp"
#include "decode-idle-checks.hpp"
#include <iostream>
#include <source_location>
namespace ff4 {
inline void check_decode_start(psprecomp::Runtime &rt,UmdActivationServices &activation,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,bool registration=false,
    bool idle=false,std::vector<ThreadServices::Handoff> *history=nullptr,bool data_start=false,bool data_pools=false,bool data_idle=false,bool bgm_start=false,bool bgm_process=false,bool bgm_idle=false,bool bgm1=false,bool background_start=false,bool background_idle=false,bool idle_resume=false,bool sound_state2=false,bool idle_delay=false,bool umd_event=false,bool umd_prohibit=false,bool disc_ctor=false,bool disc_buffer=false,bool disc_finish=false,bool disc_process=false,bool umd_delivery=false,bool dev_resume=false) {
    const auto initial=rt.cpu(); const auto heap_before=inspect_manager(rt,manager,size);
    std::map<std::uint32_t,std::vector<std::uint8_t>> payloads;
    for (const auto &block:heap_before.blocks) if (block.used) {
        auto &bytes=payloads[block.header+16]; bytes.resize(block.size); rt.memory().copy_out(block.header+16,bytes);
    }
    const auto serial=rt.memory().load32(0x08aca1c8);
    const auto flags=rt.memory().load32(manager+20),source=rt.memory().load32(0x08ac96dc);
    const auto group=rt.memory().load32(0x08aca1d0);
    const auto before_threads=activation.threads.threads;
    const auto ready=activation.threads.ready_queue;
    if (rt.memory().load32(0x08ac96d8)!=0) throw std::runtime_error("Decode object unexpectedly initialized before execution");
    if (idle && (rt.memory().load32(0x08aca2f0)!=0x104 || rt.memory().load8(0x08aca30c)!=0))
        throw std::runtime_error("Unexpected Decode game-owned thread-table row before execution");
    rt.run(initial.pc,10000);
    std::cout << "DECODE START STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
              << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29]
              << " object=" << rt.memory().load32(0x08ac96d8) << std::dec
              << " blocks=" << inspect_manager(rt,manager,size).blocks.size()
              << " used=" << inspect_manager(rt,manager,size).used << '\n';
    auto check=[](bool b,const std::source_location where=std::source_location::current()) {
        if (!b) throw std::runtime_error("Native Decode construction checkpoint mismatch at line "+std::to_string(where.line()));
    };
    auto &mem=rt.memory(); const auto &cpu=rt.cpu(); auto &threads=activation.threads;
    check(rt.stop_reason()==(idle?"Thread wait switch pending":(registration?"No recompiled function registered at 0x088FB8D8":"No recompiled function registered at 0x0892FF50")) &&
          cpu.pc==(idle?0x089327c8u:(registration?0x088fb8d8u:0x0892ff50u)) &&
          cpu.gpr[31]==(idle?0x089327c8u:(registration?0x08932bbcu:0x088fb8a0u)) &&
          cpu.gpr[29]==initial.gpr[29]-(idle?64u:(registration?16u:32u)) &&
          threads.current_id()==0x104 && psprecomp::runtime_thread_uid()==0x104 && rt.has_function(cpu.pc)==idle);
    const auto heap=inspect_manager(rt,manager,size); std::set<std::uint32_t> created;
    auto allocation=[&](std::uint32_t pointer,std::uint32_t length) {
        check(!payloads.contains(pointer) && created.insert(pointer).second &&
              std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b) {
                  return b.used && b.header+16==pointer && b.size==length;
              }));
    };
    const auto object=mem.load32(0x08ac96d8); allocation(object,64);
    const auto descriptor=mem.load32(object+48); allocation(descriptor,32);
    const auto data=mem.load32(descriptor),bitmap=mem.load32(descriptor+8);
    allocation(data,34192); allocation(bitmap,16);
    check(mem.load32(descriptor+4)==34176 && mem.load32(descriptor+12)==0x10b0 &&
          mem.load32(descriptor+16)==8 && mem.load32(bitmap)==0 &&
          mem.load32(object+12)==serial+1 && mem.load32(0x08aca1c8)==serial+(registration?2u:1u) &&
          mem.load32(object+32)==0x08af1fcc && mem.load32(object+44)==source);
    for (auto offset:{4u,8u,16u,20u,36u,40u}) check(mem.load32(object+offset)==0);
    check(cpu.gpr[2]==(idle?0u:object) && mem.load32(manager+20)==flags && mem.load32(0x08ac96dc)==source);
    if (!idle) check(cpu.gpr[4]==object);
    if (registration) {
        const auto root=mem.load32(0x08aca1d0); allocation(root,48);
        std::cout << "Decode registered root=" << std::hex << root << " prev=" << mem.load32(object)
                  << " child=" << mem.load32(root+4) << std::dec << '\n';
        check(group==0 && root!=0 && mem.load32(root)==0 && mem.load32(root+4)==object &&
              mem.load32(object)==root && mem.load32(root+12)==serial+2 && mem.load32(root+32)==0x08af2574);
        for (auto offset:{8u,16u,20u}) check(mem.load32(root+offset)==0);
        if (idle) {
            std::cout << "Decode idle game-owned slot=" << std::hex << cpu.gpr[16] << " UID=" << cpu.gpr[6] << std::dec << '\n';
            check(rt.has_function(0x088fb8d8) && rt.has_function(0x088fb8f4) && rt.has_function(0x088fbad8) &&
                  cpu.gpr[4]==1 && cpu.gpr[5]==4 && cpu.gpr[6]==0x104 && cpu.gpr[7]==0x104 &&
                  cpu.gpr[16]==0x08aca2f0 && mem.load32(cpu.gpr[16])==0x104 && cpu.gpr[17]==0 &&
                  mem.load32(object+36)==0 && mem.load32(bitmap)==0 && mem.load8(0x08aca30c)==1 &&
                  mem.load8(0x08aca32c)==0 && mem.load32(cpu.gpr[29])==object &&
                  mem.load32(cpu.gpr[29]+4)==0x088fbbb4 && mem.load32(cpu.gpr[29]+16)==initial.gpr[16] &&
                  mem.load32(cpu.gpr[29]+20)==initial.gpr[17] && mem.load32(cpu.gpr[29]+24)==initial.gpr[18] &&
                  mem.load32(cpu.gpr[29]+28)==initial.gpr[19] && mem.load32(cpu.gpr[29]+32)==0x08932bd4 &&
                  mem.load32(cpu.gpr[29]+48)==initial.gpr[31]);
        } else check(cpu.gpr[5]==root && cpu.gpr[6]==0 && cpu.gpr[16]==initial.gpr[16] && cpu.gpr[17]==initial.gpr[17] &&
                     mem.load32(cpu.gpr[29])==initial.gpr[31]);
    } else {
        check(mem.load32(object)==0 && mem.load32(0x08aca1d0)==group &&
              cpu.gpr[5]==object && cpu.gpr[6]==source && cpu.gpr[16]==0x08ad0000 && cpu.gpr[17]==(flags&1));
        check(mem.load32(cpu.gpr[29])==0 && mem.load32(cpu.gpr[29]+4)==initial.gpr[16] &&
              mem.load32(cpu.gpr[29]+8)==initial.gpr[17] && mem.load32(cpu.gpr[29]+12)==0x08932bb4 &&
              mem.load32(cpu.gpr[29]+16)==initial.gpr[31]);
    }
    for (unsigned i=18;i<29;++i) if (i<24 || i>=26) check(cpu.gpr[i]==initial.gpr[i]);
    check(cpu.gpr[30]==initial.gpr[30] && cpu.fcr31==initial.fcr31 && cpu.vfpu_ctrl==initial.vfpu_ctrl);
    for (unsigned i=0;i<32;++i) check(cpu.fpr_bits(i)==initial.fpr_bits(i));
    for (unsigned i=0;i<128;++i) check(std::bit_cast<std::uint32_t>(cpu.vfpu[i])==std::bit_cast<std::uint32_t>(initial.vfpu[i]));
    for (const auto &[pointer,before]:payloads) {
        std::vector<std::uint8_t> actual(before.size()); mem.copy_out(pointer,actual); check(actual==before);
    }
    check(heap.blocks.size()==heap_before.blocks.size()+(registration?5u:4u) && heap.used==heap_before.used+(registration?34352u:34304u) &&
          created.size()==(registration?5u:4u) && paused.size()==5 && stacks.size()==5);
    for (const auto &[id,saved]:paused) {
        const auto &t=threads.threads.at(id); const auto &before=stacks.at(id);
        std::vector<std::uint8_t> actual(before.size()); mem.copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,saved) && actual==before);
    }
    for (const auto &[id,t]:threads.threads) {
        const auto &before=before_threads.at(id);
        check(ThreadServices::same_context(t.context,(idle && id==0x104)?cpu:before.context) && t.running==before.running && t.ready==before.ready &&
              t.sleeping==before.sleeping && t.waiting_semaphore==before.waiting_semaphore &&
              t.waiting_umd==before.waiting_umd && t.delay_until==before.delay_until && t.timer_order==before.timer_order);
    }
    check(threads.ready_queue==ready && threads.completed_handoffs==8 && threads.completed_wait_switches==6 &&
          threads.pending_handoff.has_value()==idle && threads.virtual_us==0 && threads.timer_serial==4 &&
          threads.expired_delays==0 && threads.expired_vblank_waits==0 && !activation.activated &&
          activation.activation_deadline==4000 && activation.callbacks.objects.at(0x3003).notify_count==1 &&
          activation.callbacks.objects.at(0x3003).notify_argument==0x32 && mem.load32(0x08ac96c8)==0);
    check_startup_objects(rt,manager,size,registration?106:105,registration?92224:92176);
    std::cout << "Actual Decode object, eight-record pool, serial/vtable/frame and all previous heap payload checks passed\n";
    std::cout << (idle?"Actual Decode readiness, empty-list idle call and real SleepThreadCB continuation checks passed\n":
                 (registration?"Actual shared-root registration, Decode initializer return and exact untranslated readiness checks passed\n":
                               "Five paused stacks/contexts, pending Disc activation/notification and exact untranslated registration checks passed\n"));
    if (idle) { check(history!=nullptr); finish_decode_idle(rt,activation,*history,paused,stacks,manager,size,data_start,data_pools,data_idle,bgm_start,bgm_process,bgm_idle,bgm1,background_start,background_idle,idle_resume,sound_state2,idle_delay,umd_event,umd_prohibit,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume); }
}
}
