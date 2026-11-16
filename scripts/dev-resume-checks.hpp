#pragma once
#include "callback-services.hpp"
#include "thread-services.hpp"
#include "manager-checks.hpp"
#ifdef FF4_MODULE_CONTRACT
#include "utility-module-services.hpp"
#endif
#include <source_location>
namespace ff4 {
inline void check_dev_resume(psprecomp::Runtime &rt,ThreadServices &threads,const CallbackServices &callbacks,
                              std::uint32_t manager,std::uint32_t size) {
    auto check=[&](bool b,std::source_location where=std::source_location::current()) {
        if(!b)throw std::runtime_error("Native DevModule resume mismatch at line "+std::to_string(where.line())+": "+rt.stop_reason());
    };
    auto &mem=rt.memory();const auto initial=rt.cpu();
    const auto device=mem.load32(0x08ac9cd0),slots=mem.load32(0x08ac9cd4),sync=mem.load32(device+4);
    const bool mapped=rt.has_function(0x0891d32c);
    check(rt.stop_reason()=="First vblank selected; DevModule continuation not executed" &&
          initial.pc==0x08932cfc && threads.current_id()==0x102 && initial.gpr[29]==0x09fd36b0 &&
          mem.load32(device)==3 && mem.load32(sync)==3 && mem.load32(sync+4)==0x4000 && mem.load32(sync+8)==0);
    std::map<std::uint32_t,std::vector<std::uint8_t>> stacks,payloads;
    std::map<std::uint32_t,psprecomp::AllegrexContext> contexts;
    for(const auto &[id,t]:threads.threads){contexts[id]=t.context;auto &bytes=stacks[id];bytes.resize(t.stack_size);mem.copy_out(t.stack_base,bytes);}
    for(const auto &b:inspect_manager(rt,manager,size).blocks)if(b.used){auto &bytes=payloads[b.header+16];bytes.resize(b.size);mem.copy_out(b.header+16,bytes);}
    rt.run(initial.pc,10000);const auto &cpu=rt.cpu();
    std::cout << "DEV RESUME STOP: " << rt.stop_reason() << " pc=" << std::hex << cpu.pc << " ra=" << cpu.gpr[31]
              << " sp=" << cpu.gpr[29] << " module=" << cpu.gpr[4] << " device=" << device << " sync=" << sync << '\n';
    check(rt.stop_reason()==(mapped?"Missing HLE import sceUtility::0x2A2B3DE0":"No recompiled function registered at 0x0891D32C") &&
          cpu.pc==(mapped?0x08a2f420u:0x0891d32cu) && cpu.gpr[31]==(mapped?0x0891d848u:0x0891d840u) &&
          cpu.gpr[29]==initial.gpr[29]-304 && cpu.gpr[4]==(mapped?0x300u:0u) &&
          cpu.gpr[16]==0 && cpu.gpr[17]==0x08ad0000 && cpu.gpr[18]==0 && cpu.gpr[19]==device &&
          cpu.gpr[20]==0x08ac9cc8 && cpu.gpr[21]==0 && cpu.gpr[22]==0 && cpu.gpr[23]==0xffffffff && cpu.gpr[30]==3 &&
          mem.load32(sync+8)==1 && mem.load32(device)==3);
    if(mapped)check(cpu.gpr[2]==0x300 && mem.load32(0x08a6eb5c)==0x300 && mem.load32(0x08a6eb60)==0x301 &&
                   mem.load32(0x08a6eb64)==0x302);
    for(unsigned i=16;i<=23;++i)check(mem.load32(cpu.gpr[29]+256+4*(i-16))==initial.gpr[i]);
    check(mem.load32(cpu.gpr[29]+288)==initial.gpr[30] && mem.load32(cpu.gpr[29]+292)==0x08932cf4 &&
          mem.load32(initial.gpr[29])==0x09fd36c0 && cpu.gpr[26]==initial.gpr[26] && cpu.gpr[28]==initial.gpr[28] &&
          cpu.fcr31==initial.fcr31 && cpu.vfpu_ctrl==initial.vfpu_ctrl);
    for(unsigned i=0;i<32;++i)check(cpu.fpr_bits(i)==initial.fpr_bits(i));
    for(unsigned i=0;i<128;++i)check(std::bit_cast<std::uint32_t>(cpu.vfpu[i])==std::bit_cast<std::uint32_t>(initial.vfpu[i]));
    for(unsigned i=0;i<8;++i)check(mem.load32(slots+8*i)==0xffffffff && mem.load32(slots+8*i+4)==(i<3?1u:0u));
    check(payloads.contains(sync) && payloads.at(sync).size()>=12);
    auto &expected_sync=payloads.at(sync);expected_sync[8]=1;expected_sync[9]=expected_sync[10]=expected_sync[11]=0;
    for(const auto &[pointer,bytes]:payloads){std::vector<std::uint8_t> actual(bytes.size());mem.copy_out(pointer,actual);check(actual==bytes);}
    for(const auto &[id,t]:threads.threads){
        check(ThreadServices::same_context(t.context,contexts.at(id)) && t.running==(id==0x102) &&
              t.ready==(id==0x100 || id==0x109) && !t.vblank_wait && t.delay_until.has_value()==(id==0x106) &&
              t.sleeping==(id==0x101 || id==0x103 || id==0x104 || id==0x105 || id==0x107 || id==0x108));
        if(id!=0x102){std::vector<std::uint8_t> bytes(t.stack_size);mem.copy_out(t.stack_base,bytes);check(bytes==stacks.at(id));}
    }
    check(threads.virtual_us==16684 && threads.ready_queue==std::deque<std::uint32_t>{0x100,0x109} &&
          threads.ready_id==0x100 && threads.completed_handoffs==16 && threads.completed_wait_switches==14 &&
          threads.expired_delays==79 && threads.expired_vblank_waits==3 && threads.timer_serial==83 &&
          threads.threads.at(0x106).delay_until==16800 && threads.threads.at(0x106).timer_order==83 &&
          threads.threads.at(0x102).wakeup_count==2 && !threads.pending_handoff && !threads.pending_idle_sleep && !threads.pending_idle_delay &&
          callbacks.objects.at(0x3003).notify_count==0 && mem.load32(0x08ac97b4)==0x32 &&
          mem.load8(0x08ac97b8)==1 && mem.load8(0x08ac97b9)==1);
    check_startup_objects(rt,manager,size,131,496368);
    std::cout << (mapped?"Actual DevModule request-zero mapping to AVCODEC, held semaphore and exact missing utility-module load checks passed\n":
                         "Actual DevModule request-zero selection, held semaphore and exact missing module mapper checks passed\n");
#ifdef FF4_MODULE_CONTRACT
    check(mapped);
    const auto before=cpu;const auto ram=mem.bytes();std::vector<std::uint8_t> bytes(ram.begin(),ram.end());
    UtilityModuleServices modules;modules.bind(rt);
    rt.run(before.pc,10000);
    check(rt.stop_reason()=="Utility module backend unavailable: 0x00000300" &&
          ThreadServices::same_context(rt.cpu(),before) && std::equal(bytes.begin(),bytes.end(),mem.bytes().begin()) &&
          modules.state->attempts==1 && modules.state->last_module==0x300 && modules.state->unavailable==1 &&
          !modules.state->loads && !modules.state->duplicates && modules.state->loaded.empty() && modules.state->backends.empty());
    std::cout << "Actual utility loader capability gate preserved full CPU/RAM and refused unavailable AVCODEC without fake success\n";
    check(threads.can_request_timed_result(rt,rt.cpu(),25000) &&
          ThreadServices::same_context(rt.cpu(),before) && std::equal(bytes.begin(),bytes.end(),mem.bytes().begin()) &&
          threads.virtual_us==16684 && threads.timer_serial==83 && !threads.pending_handoff &&
          threads.threads.at(0x106).delay_until==16800);
    std::cout << "Actual DevModule boundary accepts read-only timed-result preflight with earlier SoundMain timer retained; no load/wait committed\n";
#endif
}
}
