#pragma once
#include "display-framebuffer-services.hpp"
#include "controller-config-checks.hpp"
#include "manager-checks.hpp"
#include <cstring>
#ifdef FF4_GRAPHICS_GLOBAL_PROBE
#include "graphics-global-checks.hpp"
#endif
namespace ff4 {
inline void check_native_graphics_arena(psprecomp::Runtime &rt,ThreadServices &threads,DisplayFramebufferServices &framebuffer){
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Graphics arena mismatch: ")+why+": "+rt.stop_reason());};
    const auto before=rt.cpu();const auto sp=before.gpr[29],object=before.gpr[16];
    const auto initial_ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();auto ram=initial_ram;
    const auto manager=rt.memory().load32(0x08aca1d8),size=rt.memory().load32(manager+4),flags=rt.memory().load32(manager+20);
    const auto heap=inspect_manager(rt,manager,size);const bool construct=rt.has_function(0x08930298);
    const bool range=rt.has_function(0x08930188);check(!range || construct,"complete range profile");
    const auto buffer=framebuffer.state->current;const auto serial=threads.timer_serial;
    const auto delays=threads.delays,expired=threads.expired_delays,waits=threads.vblank_waits,expired_waits=threads.expired_vblank_waits;
    const auto handoffs=threads.completed_handoffs,switches=threads.completed_wait_switches,idle=threads.idle_resumes;
    std::map<unsigned,psprecomp::AllegrexContext> contexts;for(const auto &[id,t]:threads.threads)contexts[id]=t.context;
    check(before.pc==0x0891eab4 && threads.current_id()==0x109 && threads.virtual_us==50050 && object==rt.memory().load32(0x08ac9ce4) &&
        object && !rt.memory().load32(object+0x48) && buffer==DisplayFramebufferServices::Buffer{0x04088000,512,3} &&
        !framebuffer.state->pending && framebuffer.state->latches==1 && threads.ready_queue==std::deque<unsigned>{0x100} &&
        threads.threads.at(0x102).delay_until==66684,"actual resumed graphics worker and empty arena");
    auto load=[&](unsigned address){unsigned value=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;
        check(at<=ram.size()-4,"prediction read range");std::memcpy(&value,ram.data()+at,4);return value;};
    auto word=[&](unsigned address,unsigned value){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;
        check(at<=ram.size()-4,"prediction write range");std::memcpy(ram.data()+at,&value,4);};
    // Semantic front-split prediction for the actual single-free-block path.
    // No guest stores are injected: this RAM image is compared to native writes.
    auto allocate=[&](unsigned bytes){const auto rounded=(bytes+15)&~15u;const auto free=load(manager+0x34),tail=load(manager+0x28);
        check(free && tail && !load(free+4) && load(free)==manager+0x30 && load(free+12)>rounded+16 && !load(tail+4),"single free source and used tail");
        const auto rest=free+16+rounded,length=load(free+12)-rounded-16;
        word(manager+0x34,rest);word(manager+0x38,rest);word(rest,manager+0x30);word(rest+4,0);word(rest+8,rest+16);word(rest+12,length);
        word(tail+4,free);word(free,tail);word(free+4,0);word(free+8,free+16);word(free+12,rounded);word(manager+0x28,free);
        word(manager+8,load(manager+8)+rounded);word(manager+12,load(manager+12)-rounded-16);word(manager+16,load(manager+16)+1);
        return free+16;
    };
    auto entry=before;entry.set_gpr(4,object);entry.set_gpr(31,0x0891eabc);entry.pc=0x0891e908;
    word(sp-28,before.gpr[16]);word(sp-24,before.gpr[17]);word(sp-20,before.gpr[18]);word(sp-16,0x0891eabc);
    word(object+0x2c,0x154000);word(object+0x30,0x100);const auto first_ram=ram;
    auto query=entry;query.set_gpr(4,0x150000);query.set_gpr(5,0x100);query.set_gpr(17,0x154000);query.set_gpr(29,sp-32);
    query.set_gpr(31,0x0891e940);query.pc=0x08a2f698;const auto first=query;
    word(object+0x34,0x04154000);word(object+0x38,0x04174000);word(object+0x40,0x04174000);const auto second_ram=ram;
    query.set_gpr(2,0x04000000);query.set_gpr(4,0x04174000);query.set_gpr(5,0x20000);query.set_gpr(31,0x0891e95c);const auto second=query;
    word(object+0x3c,0x04200000);word(sp-32,0);
    auto allocation=before;allocation.set_gpr(2,flags&1);allocation.set_gpr(4,28);allocation.set_gpr(5,0);allocation.set_gpr(6,0);
    allocation.set_gpr(17,0x154000);allocation.set_gpr(18,flags&1);allocation.set_gpr(29,sp-32);allocation.set_gpr(31,0x0891e9ac);allocation.pc=0x089312ec;
    // Original allocator frame followed by original manager-unlock frame.
    for(unsigned r=16;r<=22;++r)word(sp-64+4*(r-16),allocation.gpr[r]);word(sp-36,0x0891e9ac);word(sp-48,0x0891e9c0);
    const auto arena=allocate(28);
    auto expected=before;
    for(const auto [reg,value]:{std::pair{2u,0u},{4u,arena},{5u,0x04174000u},{6u,0x8c000u},{7u,0x1000u},{8u,16u},{9u,1u},
        {17u,arena},{18u,flags&1},{29u,sp-32},{31u,0x0891e9e8u}})expected.set_gpr(reg,value);expected.pc=0x08930298;
    const auto constructor_cpu=expected;const auto constructor_ram=ram;unsigned descriptor=0,records=0;
    if(construct){
        // Constructor owns a 64-byte descriptor and4096 16-byte bookkeeping
        // records in main RAM. Their payloads stay untouched before range setup.
        const auto frame=sp-64;
        for(unsigned r=16;r<=21;++r)word(frame+4*(r-16),constructor_cpu.gpr[r]);word(frame+24,constructor_cpu.gpr[31]);
        word(arena,0x08af2594);word(arena+0x14,16);
        descriptor=allocate(64);word(arena+4,descriptor);
        records=allocate(0x10000);word(arena+8,records);word(arena+12,0x1000);
        // The second allocation overwrites the first allocation's saved frame.
        for(const auto [reg,value]:{std::pair{16u,0x1000u},{17u,0x8c000u},{18u,arena},{19u,0x04174000u},{20u,flags&1},{21u,0x10000u},{22u,before.gpr[22]}})
            word(frame-32+4*(reg-16),value);
        word(frame-4,0x08930350);word(frame-16,0x08930364);
        expected=constructor_cpu;
        for(const auto [reg,value]:{std::pair{4u,arena},{5u,0x04174000u},{6u,0x8c000u},{7u,descriptor-16},{8u,records},{9u,0u},
            {16u,0x1000u},{17u,0x8c000u},{18u,arena},{19u,0x04174000u},{20u,records},{21u,0x10000u},{29u,frame},{31u,0x0893037cu}})expected.set_gpr(reg,value);
        expected.pc=0x08930188;
    }
    const auto range_cpu=expected;const auto range_ram=ram;
    if(range){
        const auto frame=sp-80;
        word(frame,0x1000);word(frame+4,0x8c000);word(frame+8,arena);word(frame+12,0x0893037c);
        std::fill(ram.begin()+records-psprecomp::GuestMemory::kPhysicalBase,ram.begin()+records+0x10000-psprecomp::GuestMemory::kPhysicalBase,0);
        word(arena+0x10,1);word(descriptor,0x04174000);word(descriptor+4,0x8c000);word(descriptor+8,0);
        word(descriptor+12,0x8c000);word(descriptor+16,1);word(descriptor+24,0);
        for(unsigned i=32;i<64;i+=4)word(descriptor+i,0);
        word(descriptor+52,records);word(descriptor+56,records);
        word(records,descriptor+48);word(records+8,0x04174000);word(records+12,0x8c000);
        // Real constructor return, parent publication and its final byte store.
        ram.at(arena+24-psprecomp::GuestMemory::kPhysicalBase)=0;
        ram.at(arena+25-psprecomp::GuestMemory::kPhysicalBase)=0;
        word(object+0x48,arena);
        expected=before;
        for(const auto [reg,value]:{std::pair{2u,arena},{4u,arena},{5u,1u},{6u,1u},{7u,0u},{8u,0u},{9u,1u},{10u,0u},{31u,0x0891eabcu}})expected.set_gpr(reg,value);
        expected.pc=0x0891eabc;
    }
    const auto initializer_return_cpu=expected;
    if(range){
        check(rt.memory().load32(sp+8)==0x0891eb60,"actual enclosing configuration caller");
        expected.set_gpr(16,rt.memory().load32(sp));expected.set_gpr(17,rt.memory().load32(sp+4));
        expected.set_gpr(29,sp+16);expected.set_gpr(31,0x0891eb68);expected.pc=0x08907d5c;
    }
    unsigned entries=0,queries=0,query_results=0,allocations=0,locks=0,unlocks=0,lock_results=0,unlock_results=0,constructors=0;
    unsigned range_entries=0,head_initializers=0,record_finders=0,clears=0,returns=0;
#ifdef FF4_GRAPHICS_GLOBAL_PROBE
    GraphicsGlobalChecks globals(rt,threads,framebuffer,expected,ram);
#endif
    ControllerConfigObservationScope scope;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
#ifdef FF4_GRAPHICS_GLOBAL_PROBE
        globals.observe(runtime,cpu,pc);
        if(!globals.route.empty())return;
#endif
        if(pc==0x0891e908){++entries;check(ThreadServices::same_context(cpu,entry) && runtime.memory().bytes()==initial_ram,"original initializer entry full CPU/RAM");}
        if(pc==0x08a2f698){check(queries<2,"query count");const auto &cpu_expected=queries==0?first:second;const auto &image=queries==0?first_ram:second_ram;
            check(ThreadServices::same_context(cpu,cpu_expected) && runtime.memory().bytes()==image,"both original EDRAM requests full CPU/RAM");++queries;}
        if(pc==0x089312ec){++allocations;check(cpu.gpr[4]==(allocations==1?28u:(allocations==2?64u:0x10000u)) && allocations<=unsigned(construct?3:1),"original allocation sizes/order");
            if(allocations==1)check(ThreadServices::same_context(cpu,allocation),"full original first allocator entry CPU");}
        if(pc==0x089319dc)++locks;if(pc==0x0893195c)++unlocks;
        if(pc==0x08930298){++constructors;check(ThreadServices::same_context(cpu,constructor_cpu) && runtime.memory().bytes()==constructor_ram,"original constructor entry full CPU/RAM");}
        if(pc==0x08930188){++range_entries;check(range && ThreadServices::same_context(cpu,range_cpu) && runtime.memory().bytes()==range_ram,"original range initializer entry full CPU/RAM");}
        if(range && pc==0x08930e6c)++head_initializers;
        if(range && pc==0x08930124)++record_finders;
        if(range && pc==0x089ffd2c){++clears;check(cpu.gpr[4]==records && cpu.gpr[5]==0 && cpu.gpr[6]==0x10000,"original metadata clear bounds");}
        if(range && pc==0x0891eabc){++returns;
            check(ThreadServices::same_context(cpu,initializer_return_cpu) && runtime.memory().bytes()==ram,"real initializer return and published arena exact CPU/RAM");}
        check(threads.virtual_us==50050 && runtime.memory().vram_bytes()==vram,"no implicit time or pixel writes");
    };
    controller_config_observer=[&](auto &runtime,auto &cpu){
#ifdef FF4_GRAPHICS_GLOBAL_PROBE
        globals.post_import(runtime,cpu);
        if(!globals.route.empty())return;
#endif
        if(cpu.pc==0x08a2f698){check(query_results<2,"EDRAM result count");auto result=query_results==0?first:second;result.set_gpr(2,0x04000000);
            check(ThreadServices::same_context(cpu,result) && runtime.memory().bytes()==(query_results==0?first_ram:second_ram),"backed address query exact CPU/RAM result");++query_results;}
        if(cpu.pc==0x08a2f908){check(cpu.gpr[2]==0 && cpu.gpr[4]==0x08af3f08,"real manager mutex acquire");++lock_results;}
        if(cpu.pc==0x08a2f900){check(cpu.gpr[2]==0 && cpu.gpr[4]==0x08af3f08,"real manager mutex release");++unlock_results;}
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    psprecomp::set_runtime_post_import_hook(&observe_controller_config);
    rt.run(before.pc,10000);clear_controller_config_observation();
#ifdef FF4_GRAPHICS_GLOBAL_PROBE
    check(entries==1 && queries==2 && query_results==2 && constructors==1 && allocations==3 && locks==3 && unlocks==3 &&
        lock_results==3 && unlock_results==3 && range_entries==1 && head_initializers==3 && record_finders==1 && clears==1 && returns==1,"prior arena sequence complete");
    globals.verify(rt);
    const bool extra_object=globals.pool && globals.pool->allocator && globals.pool->allocator->object;
    const bool extra_commands=extra_object && globals.pool->allocator->object->command_phase();
    const unsigned command_bytes=extra_commands?GraphicsOrthographicChecks::kBytes:0,command_consumed=extra_commands?GraphicsOrthographicChecks::kConsumed:0;
    const auto *buffer_phase=extra_commands?globals.pool->allocator->object->command_phase()->buffers.get():nullptr;
    const bool peer_wait=buffer_phase && buffer_phase->peer_wait;
    const auto global_heap=inspect_manager(rt,manager,size);
    check(global_heap.blocks.size()==heap.blocks.size()+3+unsigned(extra_object)+unsigned(extra_commands) && global_heap.used==heap.used+32+64+0x10000+(extra_object?640:0)+command_bytes &&
        global_heap.free+32+64+0x10000+48+(extra_object?656:0)+command_consumed==heap.free && rt.memory().load32(manager+20)==flags && rt.memory().load32(object+0x48)==arena,
        "complete arena heap and publication preserved by globals continuation");
    check(threads.timer_serial==serial && threads.delays==delays+unsigned(peer_wait) && threads.expired_delays==expired && threads.vblank_waits==waits &&
        threads.expired_vblank_waits==expired_waits && threads.completed_handoffs==handoffs && threads.completed_wait_switches==switches &&
        threads.idle_resumes==idle && bool(threads.pending_handoff)==peer_wait && !threads.pending_idle_delay && threads.ready_id==0x100,
        "globals continuation preserves all timer accounting and scheduling");
    for(const auto &[id,t]:threads.threads){const auto &wanted=peer_wait && id==0x109?buffer_phase->expected:contexts.at(id);
        check(ThreadServices::same_context(t.context,wanted),"all saved contexts after globals continuation and exact staged display owner");}
    return;
#endif
    const auto after=inspect_manager(rt,manager,size);const unsigned count=construct?3:1,bytes=construct?32+64+0x10000:32;
    std::cout<<"Arena checked counts entry/query/result/ctor/alloc/lock/unlock/lock-result/unlock-result/range/head/find/clear/return="
        <<std::dec<<entries<<','<<queries<<','<<query_results<<','<<constructors<<','<<allocations<<','<<locks<<','<<unlocks<<','<<lock_results<<','<<unlock_results<<','
        <<range_entries<<','<<head_initializers<<','<<record_finders<<','<<clears<<','<<returns<<" CPU/RAM/VRAM="<<ThreadServices::same_context(rt.cpu(),expected)<<','
        <<(rt.memory().bytes()==ram)<<','<<(rt.memory().vram_bytes()==vram)<<'\n';
    check(entries==1 && queries==2 && query_results==2 && constructors==unsigned(construct) && allocations==count && locks==count && unlocks==count &&
        lock_results==count && unlock_results==count && range_entries==unsigned(range) && head_initializers==unsigned(range)*3 &&
        record_finders==unsigned(range) && clears==unsigned(range) && returns==unsigned(range) &&
        rt.stop_reason()==(range?"No recompiled function registered at 0x08907D5C":(construct?"No recompiled function registered at 0x08930188":"No recompiled function registered at 0x08930298")) &&
        ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"full predicted native CPU/RAM/VRAM and next actual dependency");
    check(after.blocks.size()==heap.blocks.size()+count && after.used==heap.used+bytes && after.free+bytes+16*count==heap.free &&
        rt.memory().load32(manager+20)==flags && rt.memory().load32(object+0x48)==(range?arena:0),"complete heap partition/accounting and correct arena publication boundary");
    check(threads.virtual_us==50050 && threads.timer_serial==serial && threads.delays==delays && threads.expired_delays==expired &&
        threads.vblank_waits==waits && threads.expired_vblank_waits==expired_waits && threads.completed_handoffs==handoffs &&
        threads.completed_wait_switches==switches && threads.idle_resumes==idle && !threads.pending_handoff && !threads.pending_idle_delay &&
        threads.ready_queue==std::deque<unsigned>{0x100} && threads.ready_id==0x100 && threads.current_id()==0x109 &&
        framebuffer.state->current==buffer && !framebuffer.state->pending && framebuffer.state->latches==1,"all scheduling and latched display state preserved");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,contexts.at(id)),"all saved contexts preserved");
    std::cout<<"Original graphics arena configured VRAM04174000..04200000, allocated32-byte owner";
    if(construct)std::cout<<",64-byte descriptor and65536-byte records";
    std::cout<<"; full CPU/RAM/VRAM and heap prediction passed; ";
    if(range)std::cout<<"original range initialized, arena published and configuration returned; next08907D5C; no pixel writes\n";
    else std::cout<<"next "<<(construct?"range initializer08930188":"constructor08930298")<<"; no arena publication or pixel writes\n";
}
}
