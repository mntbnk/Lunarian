#pragma once
#include "umd-activation-services.hpp"
#include "umd-replacement-services.hpp"
#include "manager-checks.hpp"
#include "umd-callback-sleep-checks.hpp"
#include <source_location>
namespace ff4 {
inline void check_umd_prohibit(psprecomp::Runtime &rt,UmdActivationServices &activation,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,bool ctor=false,bool buffer=false,bool finish=false,bool process=false,bool delivery=false,bool dev_resume=false) {
    auto check=[&rt](bool b,std::source_location where=std::source_location::current()) {
        if(!b)throw std::runtime_error("Native UMD prohibit mismatch at line "+std::to_string(where.line())+": "+rt.stop_reason());
    };
    auto &mem=rt.memory();auto &threads=activation.threads;const auto initial=rt.cpu();
    const auto stored=threads.threads.at(0x103).context;
    check(rt.stop_reason()=="Missing HLE import sceUmdUser::0x87533940" && threads.current_id()==0x103 &&
          rt.has_function(0x089021d4) && rt.has_function(0x088fbee0) && rt.has_function(0x088fbcdc)==ctor &&
          mem.load32(0x08ac96f0)==0 && mem.load32(0x08ac97b8)==0);
    const auto before=inspect_manager(rt,manager,size);const auto flags=mem.load32(manager+20);
    const auto serial=mem.load32(0x08aca1c8);
    std::map<std::uint32_t,std::vector<std::uint8_t>> payloads;
    for(const auto &block:before.blocks)if(block.used){auto &data=payloads[block.header+16];data.resize(block.size);mem.copy_out(block.header+16,data);}
    UmdReplacementServices policy;policy.bind(rt);rt.run(initial.pc,10000);
    const auto heap=inspect_manager(rt,manager,size);const auto &cpu=rt.cpu();
    const auto object=finish?mem.load32(0x08ac96f0):(ctor?cpu.gpr[16]:cpu.gpr[4]);
    std::cout << "UMD PROHIBIT STOP: " << rt.stop_reason() << " pc=" << std::hex << cpu.pc << " ra=" << cpu.gpr[31]
              << " sp=" << cpu.gpr[29] << " object=" << object << " blocks=" << std::dec << heap.blocks.size() << " used=" << heap.used << '\n';
    check(rt.stop_reason()==(process?"SleepThreadCB callback delivery unimplemented":(finish?"No recompiled function registered at 0x088FC08C":(buffer?"No recompiled function registered at 0x088FBBE8":(ctor?"No recompiled function registered at 0x08930D4C":"No recompiled function registered at 0x088FBCDC")))) &&
          cpu.pc==(process?0x08a2f820u:(finish?0x088fc08cu:(buffer?0x088fbbe8u:(ctor?0x08930d4cu:0x088fbcdcu)))) &&
          cpu.gpr[31]==(process?0x089327c8u:(finish?0x08932c14u:(buffer?0x088fbeacu:(ctor?0x088fbe68u:0x088fbf54u)))) &&
          cpu.gpr[29]==(process?initial.gpr[29]-32:(finish?initial.gpr[29]+16:initial.gpr[29]-(ctor?64u:16u))) &&
          policy.calls==1 && policy.transitions==0 && !policy.replacement_allowed() &&
          heap.blocks.size()==before.blocks.size()+(buffer?6:(ctor?3:1)) && heap.used==before.used+(buffer?393808:(ctor?400:272)) && mem.load32(manager+20)==flags &&
          !payloads.contains(object) && std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b){return b.used && b.header+16==object && b.size==272;}));
    const auto constructor_sp=initial.gpr[29]-64;
    const auto outer=finish?initial.gpr[29]-16:cpu.gpr[29]+(ctor?48:0);
    if(!process)check((finish?(cpu.gpr[16]==initial.gpr[16] && cpu.gpr[17]==initial.gpr[17] && cpu.gpr[18]==initial.gpr[18]):
                  (cpu.gpr[16]==object && cpu.gpr[18]==(flags&1))) &&
          mem.load32(outer+4)==initial.gpr[16] && mem.load32(outer+8)==initial.gpr[17] &&
          mem.load32(outer+12)==initial.gpr[18] && mem.load32(outer+16)==0x08932c0c && mem.load32(outer+32)==0x09fcb6c0);
    if (!ctor) check(cpu.gpr[17]==0x08ad0000 && mem.load32(0x08aca1c8)==serial);
    else {
        const auto mutex=mem.load32(object+68),record=finish?mem.load32(object+60):cpu.gpr[17];
        auto allocated=[&](auto pointer,auto length) { return !payloads.contains(pointer) && pointer!=object &&
            std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b){return b.used && b.header+16==pointer && b.size==length;}); };
        check(rt.has_function(0x0892fae4) && rt.has_function(0x08930d4c)==buffer && mutex!=record && allocated(mutex,64u) && allocated(record,64u));
        check(mem.load32(object+256)==0x08af1fdc && mem.load32(object)==0 && mem.load32(object+4)==0 &&
              mem.load32(object+16)==0 && mem.load32(object+20)==0xffffffff);
        for(auto offset:{8u,9u,10u,11u,14u})check(mem.load8(object+offset)==0);
        check(mem.load8(object+12)==1 && mem.load8(object+13)==1);
        for(auto offset:{36u,40u,44u,48u,52u})check(mem.load32(object+offset)==0);
        check(mem.load32(mutex)==2 && mem.load32(mutex+4)==0xffffffff && mem.load32(mutex+8)==0 && mem.load32(mutex+12)==0 &&
              mem.load32(mutex+16)==0x08a6a844 && mem.load32(mutex+20)==mutex+24 && mem.load32(mutex+24)==0 &&
              mem.load32(mutex+28)==0 && mem.load32(mutex+32)==0x300 && mem.load32(mutex+36)==0 && mem.load32(mutex+40)==0x2008);
        for(auto offset:{0u,4u,8u,16u,20u,44u})check(mem.load32(record+offset)==0);
        if (!buffer) {
        check(mem.load32(record+12)==serial+1 && mem.load32(0x08aca1c8)==serial+1 && mem.load32(record+32)==0x08af3360 &&
              cpu.gpr[4]==0x30000 && cpu.gpr[5]==1 && cpu.gpr[6]==record && cpu.gpr[7]==0 &&
              mem.load32(cpu.gpr[29])==object && mem.load32(cpu.gpr[29]+4)==0x08af3360 && mem.load32(cpu.gpr[29]+8)==record &&
              mem.load32(cpu.gpr[29]+12)==0 && mem.load32(cpu.gpr[29]+16)==0 && mem.load32(cpu.gpr[29]+24)==object &&
              mem.load32(cpu.gpr[29]+28)==0x08ad0000 && mem.load32(cpu.gpr[29]+32)==(flags&1) &&
              mem.load32(cpu.gpr[29]+36)==0x088fbf54);
        } else {
            const auto first=mem.load32(object+56),second=mem.load32(object+60);
            check(first!=second && second==record && allocated(first,64u) && mem.load32(0x08aca1c8)==serial+2);
            std::set<std::uint32_t> allocations;
            for(auto [entry,expected_serial]:{std::pair{first,serial+1},std::pair{second,serial+2}}) {
                check(mem.load32(entry+12)==expected_serial && mem.load32(entry+32)==0x08af3360);
                for(auto offset:{0u,4u,8u,16u,20u,44u})check(mem.load32(entry+offset)==0);
                const auto aligned=mem.load32(entry+36);
                const auto marker=mem.load8(aligned-1);
                const auto raw=aligned-1-marker;
                check((aligned&63)==0 && marker<64 && aligned>raw && aligned-raw<=64 &&
                      allocated(raw,0x30040u) && allocations.insert(raw).second);
                check(static_cast<std::uint64_t>(aligned)+0x30000<=static_cast<std::uint64_t>(raw)+0x30040);
            }
            check(mem.load32(object+228)==1 && mem.load32(object+232)==0);
            if(!process)check(cpu.gpr[4]==object && cpu.gpr[5]==0 &&
                  mem.load32(constructor_sp)==object+4 && mem.load32(constructor_sp+4)==0x08af3360 &&
                  mem.load32(constructor_sp+8)==second && mem.load32(constructor_sp+12)==0 && mem.load32(constructor_sp+16)==1 &&
                  mem.load32(constructor_sp+24)==object && mem.load32(constructor_sp+28)==0x08ad0000 &&
                  mem.load32(constructor_sp+32)==(flags&1) && mem.load32(constructor_sp+36)==0x088fbf54);
            if(finish) {
                check(rt.has_function(0x088fbbe8) && rt.has_function(0x088fc08c)==process &&
                      (process || (cpu.gpr[2]==object && mem.load32(cpu.gpr[29])==0x09fcb6c0)) &&
                      mem.load32(object+240)==0 && mem.load32(object+248)==0);
                for(auto offset:{224u,225u,226u,237u,244u})check(mem.load8(object+offset)==0);
            }
        }
    }
    if(process) {
        const auto frame=cpu.gpr[29]+16,row=cpu.gpr[16];
        std::cout << "DISC PROCESS LIVE: v0=" << std::hex << cpu.gpr[2] << " row=" << row
                  << " s1=" << cpu.gpr[17] << " s2=" << cpu.gpr[18] << " s3=" << cpu.gpr[19] << " s4=" << cpu.gpr[20]
                  << " wrapper_ra=" << mem.load32(cpu.gpr[29]+4) << " method_ra=" << mem.load32(frame+28)
                  << " entry_ra=" << mem.load32(frame+32) << '\n';
        check(rt.has_function(0x088fc0a8) && rt.has_function(0x088fd5ac) && mem.load32(object+256)==0x08af1fdc &&
              mem.load16(0x08af1fe4)==0 && mem.load32(0x08af1fe8)==0x088fd5ac &&
              cpu.gpr[2]==0x103 && cpu.gpr[17]==1 && cpu.gpr[18]==0 && cpu.gpr[19]==0 && cpu.gpr[20]==1 &&
              row==0x08aca2d0 && mem.load32(row)==0x103 && mem.load8(row+28)==1 &&
              mem.load32(cpu.gpr[29])==object && mem.load32(cpu.gpr[29]+4)==0x088fd990 &&
              mem.load32(frame+28)==0x08932c3c && mem.load32(frame+32)==0x09fcb6c0);
        for(unsigned i=16;i<=20;++i)check(mem.load32(frame+8+4*(i-16))==initial.gpr[i]);
        check(!threads.pending_idle_sleep && !threads.threads.at(0x103).sleeping && rt.has_function(0x08902140)==delivery &&
              threads.threads.at(0x103).running && threads.has_pending_callbacks && threads.has_pending_callbacks(0x103));
    }
    for(unsigned i=process?21:19;i<=23;++i)check(cpu.gpr[i]==initial.gpr[i]);
    check(cpu.gpr[28]==initial.gpr[28] && cpu.gpr[30]==initial.gpr[30] && cpu.fcr31==initial.fcr31 && cpu.vfpu_ctrl==initial.vfpu_ctrl);
    for(unsigned i=0;i<32;++i)check(cpu.fpr_bits(i)==initial.fpr_bits(i));
    for(unsigned i=0;i<128;++i)check(std::bit_cast<std::uint32_t>(cpu.vfpu[i])==std::bit_cast<std::uint32_t>(initial.vfpu[i]));
    for(const auto &[id,context]:paused){
        const auto &t=threads.threads.at(id);std::vector<std::uint8_t> data(stacks.at(id).size());mem.copy_out(t.stack_base,data);
        check(data==stacks.at(id)&&ThreadServices::same_context(t.context,context)&&!t.running&&!t.ready);
        const bool vblank=id==0x100 || id==0x102 || id==0x109;
        check(t.vblank_wait==vblank && t.delay_until.has_value()==(vblank || id==0x106) &&
              t.sleeping==(id==0x101 || id==0x104 || id==0x105 || id==0x107 || id==0x108));
        if(vblank)check(t.delay_until==16684 && t.timer_order==(id==0x102?2u:(id==0x100?3u:4u)));
    }
    for(const auto &[pointer,data]:payloads){std::vector<std::uint8_t> actual(data.size());mem.copy_out(pointer,actual);check(actual==data);}
    check(mem.load32(0x08ac96f0)==(finish?object:0) && mem.load32(0x08ac97b4)==0 && mem.load32(0x08ac97b8)==0 &&
          activation.callbacks.objects.at(0x3003).notify_count==1 && activation.callbacks.objects.at(0x3003).notify_argument==0x32 &&
          activation.activated && !activation.activation_deadline && threads.virtual_us==4000 &&
          threads.current_id()==0x103 && threads.completed_handoffs==14 && threads.completed_wait_switches==12 &&
          threads.threads.at(0x106).delay_until==4200 && threads.threads.at(0x106).timer_order==23 &&
          ThreadServices::same_context(threads.threads.at(0x103).context,stored) &&
          threads.timer_serial==23 && threads.expired_delays==19 &&
          threads.expired_vblank_waits==0 && threads.ready_queue.empty() && !threads.pending_handoff && !threads.pending_idle_delay);
    check_startup_objects(rt,manager,size,buffer?131:(ctor?128:126),buffer?496368:(ctor?102960:102832));
    if(process) {
        const auto saved_cpu=cpu;
        check(!threads.resume_idle_at_next_timer(rt) && ThreadServices::same_context(cpu,saved_cpu) &&
              !threads.pending_idle_sleep && threads.current_id()==0x103 && threads.virtual_us==4000 &&
              activation.callbacks.objects.at(0x3003).notify_count==1 && threads.completed_handoffs==14);
        std::cout << "Actual Disc existence/accessor, vtable processing and exact unsupported SleepThreadCB with preserved UMD callback checks passed\n";
    }
    else if(finish)std::cout << "Actual Disc constructor return, published object, final fields, restored frames/registers and exact missing existence check passed\n";
    else if(buffer)std::cout << "Two actual Disc buffers, alignment markers, separate records and exact next missing constructor helper checks passed\n";
    if(!buffer)std::cout << (ctor?"Actual Disc constructor fields, unlocked mutex, first initialized record and exact missing aligned-buffer allocator checks passed\n":
                       "Actual prohibit policy, zero readiness getter, UMD initializer return and Disc allocation before untranslated constructor checks passed\n");
    if(delivery)check_umd_callback_sleep(rt,activation,manager,size,dev_resume);
}
}
