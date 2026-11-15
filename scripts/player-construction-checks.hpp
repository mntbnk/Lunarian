#pragma once
#include "manager-checks.hpp"
#include "lwmutex-services.hpp"
#include "thread-services.hpp"
#include <source_location>
namespace ff4 {
// Dedicated live-checkpoint experiment. Never resume normal boot afterward.
inline void check_native_player_construction(psprecomp::Runtime &rt,ThreadServices &threads,
    const LwMutexServices &mutexes,std::uint32_t manager,std::uint32_t size){
    auto check=[](bool ok,std::source_location where=std::source_location::current()){
        if(!ok)throw std::runtime_error("Native player construction invariant failed at line "+std::to_string(where.line()));
    };
    auto &mem=rt.memory();const auto saved=rt.cpu();const auto current=threads.current_id();
    check(current==0x106&&psprecomp::runtime_thread_uid()==0x106&&!threads.pending_handoff&&!threads.pending_idle_delay&&!threads.pending_idle_sleep);
    check(mem.load32(0x08aca0b0)==0&&mem.load32(0x08aca0b8)==0);
    check(mem.load32(0x08aca090)==0x0892a328&&mem.load32(0x08aca098)==0x0892a50c);
    const auto original_heap=inspect_manager(rt,manager,size);check(original_heap.blocks.size()==101&&original_heap.used==57872);
    auto old_payloads=mem.bytes();
    // Slots 6..8 are playback workers, distinct from BGM worker slots 9..11.
    check(mem.load32(0x08aca350)==0xffffffff&&mem.load32(0x08aca3b0)==0x107);
    const auto old_threads=threads.threads.size();
    const auto old_starts=threads.argument_starts,old_creates=mutexes.creates;
    const auto old_argument_bytes=threads.argument_bytes,now=threads.virtual_us,serial=threads.timer_serial;
    const auto source0=mem.load32(0x08aca068),source1=mem.load32(0x08aca06c);
    check(source0&&source1&&source0!=source1);
    std::vector<std::uint8_t> source0_before(224),source1_before(224);mem.copy_out(source0,source0_before);mem.copy_out(source1,source1_before);
    constexpr auto returned=0x09ffe100u;
    rt.register_function(returned,[](auto &r,auto &){r.stop("Player factory probe returned");},"player_factory_probe_return");
    for(unsigned r=16;r<=23;++r)rt.cpu().set_gpr(r,0x12340000+r);
    rt.cpu().set_gpr(4,0);rt.cpu().set_gpr(5,0);rt.cpu().set_gpr(31,returned);
    rt.run(0x0892acbc,10000);
    std::cout<<"Native player factory boundary: "<<rt.stop_reason()<<'\n';
    check(rt.stop_reason()=="Priority handoff pending"&&threads.pending_handoff&&threads.pending_handoff->from==0x106&&threads.pending_handoff->to==0x109);
    const auto heap=inspect_manager(rt,manager,size);
    auto allocated=[&](unsigned pointer,unsigned length){
        return std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b){return b.used&&pointer>=b.header+16&&std::uint64_t(pointer)+length<=std::uint64_t(b.header)+16+b.size;});
    };
    const auto table=mem.load32(0x08aca0b0),sync=mem.load32(0x08aca0b8),p=mem.load32(table);
    const auto ring=mem.load32(p+28),work=mem.load32(p+40),uid=mem.load32(sync+40);
    check(heap.blocks.size()==106&&heap.used==70656);
    check(allocated(table,52)&&allocated(sync,56)&&allocated(p,240)&&allocated(ring,4096)&&allocated(work,8192));
    auto raw_block=[&](unsigned payload,unsigned length){
        const auto found=std::find_if(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b){return b.used&&b.header+16==payload&&b.size==length;});
        check(found!=heap.blocks.end());return found->header;
    };
    const auto ring_raw=ring-mem.load8(ring-1)-1,work_raw=work-mem.load8(work-1)-1;
    const std::set<unsigned> new_blocks{raw_block(table,64),raw_block(sync,64),raw_block(p,240),raw_block(ring_raw,4160),raw_block(work_raw,8256)};
    check(new_blocks.size()==5);
    old_payloads[source0+198-psprecomp::GuestMemory::kPhysicalBase]=0;
    for(const auto &old:original_heap.blocks)if(old.used){
        check(!new_blocks.contains(old.header));
        check(std::any_of(heap.blocks.begin(),heap.blocks.end(),[&](const auto &b){return b.used&&b.header==old.header&&b.size==old.size;}));
        for(unsigned i=0;i<old.size;++i)check(mem.load8(old.header+16+i)==old_payloads[old.header+16+i-psprecomp::GuestMemory::kPhysicalBase]);
    }
    check(mem.load32(table+4)==0&&mem.load32(table+8)==0&&mem.load32(table+48)==1);
    check((ring&63)==0&&(work&63)==0&&ring!=work&&p!=sync&&p!=table&&sync!=table);
    check(mem.load32(p)==sync&&mem.load32(p+8)==0&&mem.load32(p+12)==0&&mem.load32(p+16)==0);
    for(unsigned i=0;i<4096;++i)check(mem.load8(ring+i)==0);
    for(unsigned i=0;i<8192;++i)check(mem.load8(work+i)==0);
    for(auto off:{20u,24u,32u,36u,44u,48u,68u,72u,76u,80u,212u,216u})check(mem.load32(p+off)==0);
    for(auto off:{4u,5u,6u,52u,60u,220u,221u,228u,229u})check(mem.load8(p+off)==0);
    check(mem.load32(p+56)==0xffffffff&&mem.load32(p+64)==0x3f800000&&mem.load32(p+232)==0xffffffff);
    for(unsigned i=84;i<212;++i)check(mem.load8(p+i)==0);
    check(mem.load32(sync)==2&&mem.load32(sync+8)==0&&mutexes.creates==old_creates+1&&mutexes.objects.contains(uid)&&mutexes.objects.at(uid).address==sync+24&&mem.load32(sync+24)==0&&mem.load32(sync+28)==0);
    source0_before[198]=0;std::vector<std::uint8_t> source_after(224);mem.copy_out(source0,source_after);check(source_after==source0_before);
    mem.copy_out(source1,source_after);check(source_after==source1_before);
    check(threads.threads.size()==old_threads+1&&threads.argument_starts==old_starts+1&&threads.argument_bytes==old_argument_bytes+4&&threads.virtual_us==now&&threads.timer_serial==serial);
    const auto &child=threads.threads.at(0x109);const auto child_before=child.context;
    check(child.entry==0x08932e68&&child.priority==0x10&&child.attributes==0&&child.started&&child.ready&&!child.running&&child.stack_size==0x8000&&child.gp==saved.gpr[28]);
    check(child_before.gpr[4]==4&&mem.load32(child_before.gpr[5])==0&&child_before.gpr[5]>=child.stack_base&&child_before.gpr[5]+4<=child.stack_base+child.stack_size);
    // StartThread yielded before its parent committed the game table's UID.
    check(mem.load32(0x08aca350)==0xffffffff&&rt.cpu().pc==0x089324a0&&rt.cpu().gpr[31]==0x089324a0&&rt.cpu().gpr[2]==0);
    const auto parent=rt.cpu(),parent_thread=threads.threads.at(0x106).context;
    check(ThreadServices::same_context(parent,parent_thread));
    auto expected=mem.bytes();const auto frame=child_before.gpr[29]-16;
    auto put=[&](unsigned address,unsigned value){for(unsigned i=0;i<4;++i)expected[address-psprecomp::GuestMemory::kPhysicalBase+i]=(value>>(8*i))&255;};
    put(frame,child_before.gpr[16]);put(frame+4,child_before.gpr[31]);
    check(threads.complete_handoff(rt)&&threads.current_id()==0x109&&psprecomp::runtime_thread_uid()==0x109);
    rt.run(rt.cpu().pc,10000);
    check(rt.stop_reason()=="No recompiled function registered at 0x0892BB30"&&rt.cpu().pc==0x0892bb30);
    auto expected_cpu=child_before;expected_cpu.pc=0x0892bb30;expected_cpu.set_gpr(2,p);expected_cpu.set_gpr(4,p);expected_cpu.set_gpr(5,table);expected_cpu.set_gpr(16,0);expected_cpu.set_gpr(29,frame);expected_cpu.set_gpr(31,0x08932e94);
    check(mem.bytes()==expected&&ThreadServices::same_context(rt.cpu(),expected_cpu)&&ThreadServices::same_context(threads.threads.at(0x106).context,parent));
    check(mem.load32(0x08aca350)==0xffffffff&&!threads.pending_handoff&&threads.virtual_us==now&&threads.timer_serial==serial&&inspect_manager(rt,manager,size).used==heap.used);
    std::cout<<"Native player allocation passed: real shared mutex, aligned/zeroed ring and work buffers, source flags and owned worker argument\n";
    std::cout<<"Native playback worker handoff passed: exact CPU/RAM at untranslated outer processor 0892BB30; parent factory and game-table UID remain uncommitted\n";
}
}
