#include "ge-state-list-services.hpp"
#include "thread-services.hpp"
#include <bit>
#include <iostream>
using Service=ff4::GeStateListServices;
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;Service service;
    static constexpr unsigned address=0x08801000;
    Fixture(){service.bind(rt);for(unsigned i=1;i<32;++i)rt.cpu().set_gpr(i,0x12670000+i);rt.cpu().set_fpr_bits(13,0x7fc12345);rt.cpu().vfpu[25]=std::bit_cast<float>(0x7fc54321u);rt.memory().store32(0x04000000,0xaabbccdd);}
    void words(std::initializer_list<unsigned> data){unsigned offset=0;for(auto word:data){rt.memory().store32(address+offset,word);offset+=4;}}
    void call(bool refused=false,unsigned stall=0,unsigned callback=0xffffffff,unsigned options=0,unsigned start=address){
        auto &cpu=rt.cpu();cpu.set_gpr(4,start);cpu.set_gpr(5,stall);cpu.set_gpr(6,callback);cpu.set_gpr(7,options);
        auto expected=cpu;if(!refused)expected.set_gpr(2,service.state->next_id);
        const auto ram=rt.memory().bytes(),vram=rt.memory().vram_bytes();const auto registers=service.state->registers;const auto lists=service.state->lists;
        const auto id=service.state->next_id,count=service.state->submissions;
        rt.invoke_import("sceGe_user",0xab49e76a,cpu);
        check(rt.stopped()==refused && ff4::ThreadServices::same_context(cpu,expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"list complete CPU/RAM/VRAM");
        if(refused)check(service.state->registers==registers && service.state->lists==lists && service.state->next_id==id && service.state->submissions==count,"refused list published partial effects");
    }
};
int main(){try{
    Fixture f;f.words({0x10080000,0x13000001,0x01001234,0x02004320,0x42010203,0x3a000000,0x3b3f8000,0x3b400000,0x40000000,0x413f0000,0xc4000000,0xcb000000,0xcc000000,0x0f000000,0x0c000000});
    f.call();const auto &r=f.service.state->registers;
    check(r.vertex==0x08001334 && r.index==0x08004420 && r.offset==0x100 && r.commands[0x42]==0x42010203,"address/base/offset and config state");
    check(r.world.bits[0]==0x3f800000 && r.world.bits[1]==0x40000000 && !r.world.bits[2] && r.world.cursor==2 && r.commands[0x3a]==0x3a000002 && r.commands[0x3b]==0x3b000000,"matrix streaming, visible cursor/data and unknown tail");
    check(r.texture.bits[0]==0x3f000000 && r.texture.cursor==1 && r.texture_flushes==1 && r.texture_syncs==1 && r.empty_palette_loads==1,"texture matrix and empty cache/palette operations");
    check(f.service.state->lists.at(0x35000000)==Service::List{Fixture::address,Fixture::address+60,15,true,true},"retained completed list after FINISH END");
    f.call(false,0,0xffffffff,0,Fixture::address|0x40000000);check(f.service.state->lists.size()==2 && f.service.state->next_id==0x35000002,"mapped list alias and distinct IDs");
    Fixture zeros;zeros.service.state->registers.world.bits.fill(0xdeadbeef);zeros.service.state->registers.world.cursor=9;
    zeros.words({0x3a000000,0x3b000000,0x3b000000,0x0f000000,0x0c000000});zeros.call();
    check(zeros.service.state->registers.world.bits[0]==0 && zeros.service.state->registers.world.bits[1]==0 && zeros.service.state->registers.world.bits[2]==0xdeadbeef,"identical matrix writes advance cursor without clearing unwritten elements");
    Fixture boundaries;boundaries.words({0x2a00ffdf,0x2b3f8000,0x3cfffff0,0x3d400000,0x3effffff,0x3f404000,0x0f000000,0x0c000000});boundaries.call();
    const auto &edge_matrix=boundaries.service.state->registers;
    check(edge_matrix.bone.bits[95]==0x3f800000 && edge_matrix.bone.cursor==96 && !edge_matrix.bone.bits[0] &&
        edge_matrix.view.bits[0]==0x40000000 && edge_matrix.view.cursor==1 &&
        edge_matrix.projection.bits[15]==0x40400000 && edge_matrix.projection.cursor==16 && !edge_matrix.projection.bits[0],"matrix number masks, last valid writes and nonwrapping cursors");
    for(const auto op:{0x04000000u,0x08000000u,0x0e000000u,0xea000000u,0xc4000001u,0xcb000001u,0xcc000001u,0x29000000u,0x0f000001u,0x0c000000u,0x3b000000u}){
        Fixture invalid;invalid.words({0x42012345,op,0x0f000000,0x0c000000});invalid.call(true);
    }
    for(const auto number:{0x2a000060u,0x3a00000cu,0x3c00000cu,0x4000000cu}){
        Fixture invalid;invalid.words({number,((number>>24)+1)<<24,0x0f000000,0x0c000000});invalid.call(true);
    }
    Fixture pair;pair.words({0x0f000000,0x42000000,0x0c000000});pair.call(true);
    Fixture budget;budget.call(true); // Zero-filled commands never terminate.
    for(unsigned mode=0;mode<6;++mode){Fixture invalid;invalid.words({0x0f000000,0x0c000000});
        invalid.call(true,mode==0?Fixture::address:0,mode==1?0:0xffffffff,mode==2?Fixture::address:0,mode==3?0:mode==4?Fixture::address+1:mode==5?0x09fffffc:Fixture::address);
    }
    Fixture capacity;capacity.words({0x0f000000,0x0c000000});capacity.service.state->next_id=0x35000010;capacity.call(true);
    Fixture edge;edge.rt.memory().store32(0x09fffffc,0x42012345);edge.call(true,0,0xffffffff,0,0x09fffffc);
    Fixture sync;sync.words({0x0f000000,0x0c000000});sync.call();const auto before=sync.rt.cpu();
    sync.rt.invoke_import("sceGe_user",0x03444eb4,sync.rt.cpu());
    check(sync.rt.stopped() && sync.rt.stop_reason().starts_with("Missing HLE import sceGe_user::") && ff4::ThreadServices::same_context(sync.rt.cpu(),before) && sync.service.state->lists.size()==1,"list sync stays unbound");
    Fixture contract;contract.words({0x42012345,0x0f000000,0x0c000000});contract.call();
    const auto contract_cpu=contract.rt.cpu();const auto contract_ram=contract.rt.memory().bytes(),contract_vram=contract.rt.memory().vram_bytes();
    const auto contract_registers=contract.service.state->registers;const auto contract_lists=contract.service.state->lists;
    using Timing=Service::SyncTiming;using Context=Service::SyncContext;
    for(const auto mode:{0u,1u}){unsigned result=0xdeadbeef;std::string error="old error";
        check(Service::completed_sync_result(*contract.service.state,0x35000000,mode,Context{Timing::DiagnosticSynchronousNoCharge,true,false},result,error) && result==0 && error.empty(),"completed-list wait/poll contract");
    }
    for(unsigned test=0;test<8;++test){auto state=*contract.service.state;unsigned result=0xdeadbeef;std::string error;
        Context context{Timing::DiagnosticSynchronousNoCharge,true,false};unsigned id=0x35000000,mode=0;
        if(test==0)context.timing=Timing::Unknown;
        if(test==1)mode=2;
        if(test==2)id=0x35000001;
        if(test==3)context.dispatch_enabled=false;
        if(test==4)context.in_interrupt=true;
        if(test==5)state.lists.at(id).completed=false;
        if(test==6)state.lists.at(id).finish=false;
        if(test==7)state.lists.at(id).words=1;
        const auto lists=state.lists;
        check(!Service::completed_sync_result(state,id,mode,context,result,error) && result==0xdeadbeef && !error.empty() && state.lists==lists,"sync refusal preserves output and lists");
    }
    unsigned poll_result=0xdeadbeef;std::string poll_error;
    check(Service::completed_sync_result(*contract.service.state,0x35000000,1,Context{Timing::DiagnosticSynchronousNoCharge,false,true},poll_result,poll_error) && poll_result==0,"poll does not require waiting context");
    check(ff4::ThreadServices::same_context(contract_cpu,contract.rt.cpu()) && contract.rt.memory().bytes()==contract_ram && contract.rt.memory().vram_bytes()==contract_vram && contract.service.state->registers==contract_registers && contract.service.state->lists==contract_lists && contract.service.state->submissions==1 && !contract.service.state->refused,"read-only sync contract CPU/RAM/VRAM/state");
    Fixture draw;draw.words({0x42012345,0x0f000000,0x0c000000});draw.call();draw.call();
    const auto draw_registers=draw.service.state->registers;const auto draw_cpu=draw.rt.cpu();
    const auto draw_ram=draw.rt.memory().bytes(),draw_vram=draw.rt.memory().vram_bytes();
    unsigned draw_result=0xdeadbeef;std::string draw_error;Context draw_context{Timing::DiagnosticSynchronousNoCharge,true,false};
    check(Service::completed_draw_sync(*draw.service.state,1,draw_context,draw_result,draw_error) && !draw.service.state->lists.at(0x35000000).retired,"draw poll preserves active completed lists");
    for(unsigned test=0;test<5;++test){auto state=*draw.service.state;auto context=draw_context;unsigned mode=0,result=0xdeadbeef;std::string error;
        if(test==0)context.timing=Timing::Unknown;
        if(test==1)mode=2;
        if(test==2)context.dispatch_enabled=false;
        if(test==3)context.in_interrupt=true;
        if(test==4)state.lists.at(0x35000001).completed=false;
        const auto lists=state.lists;
        check(!Service::completed_draw_sync(state,mode,context,result,error) && result==0xdeadbeef && state.lists==lists,"draw refusal is atomic across all lists");
    }
    check(Service::completed_draw_sync(*draw.service.state,0,draw_context,draw_result,draw_error) && draw_result==0 && draw.service.state->lists.at(0x35000000).retired && draw.service.state->lists.at(0x35000001).retired,"waiting draw sync retires both completed lists");
    draw_result=0xdeadbeef;check(!Service::completed_sync_result(*draw.service.state,0x35000000,1,draw_context,draw_result,draw_error) && draw_result==0xdeadbeef,"retired list is unavailable to ListSync");
    Service::State empty;check(Service::completed_draw_sync(empty,0,draw_context,draw_result,draw_error) && draw_result==0,"idle empty queue completion");
    check(draw.service.state->registers==draw_registers && ff4::ThreadServices::same_context(draw.rt.cpu(),draw_cpu) && draw.rt.memory().bytes()==draw_ram && draw.rt.memory().vram_bytes()==draw_vram,"draw retirement preserves registers and full CPU/RAM/VRAM");
    psprecomp::Runtime lifetime;std::shared_ptr<Service::State> retained;
    {Service service;retained=service.state;service.bind(lifetime);}
    lifetime.memory().store32(Fixture::address,0x0f000000);lifetime.memory().store32(Fixture::address+4,0x0c000000);
    lifetime.cpu().set_gpr(4,Fixture::address);lifetime.cpu().set_gpr(6,0xffffffff);lifetime.invoke_import("sceGe_user",0xab49e76a,lifetime.cpu());
    check(!lifetime.stopped() && retained->lists.size()==1,"retained frontend lifetime");
    {
        psprecomp::Runtime unified;Service service;ff4::GeCallbackServices cb;cb.bind(unified);
        unified.cpu().set_gpr(4,0x08804000);unified.invoke_import("sceGe_user",0xa4fc06a4,unified.cpu());
        service.bind(unified,cb.state);
        auto ctx=[](psprecomp::Runtime &,const psprecomp::AllegrexContext &){return Context{Timing::DiagnosticSynchronousNoCharge,true,false};};
        Service::bind_list_sync(unified,service.state,ctx);Service::bind_draw_sync(unified,service.state,ctx);
        constexpr unsigned list1=0x08801000,list2=0x08801200,opts=0x08802000,stk=0x08803000;
        unified.memory().store32(list1,0x0f000000);unified.memory().store32(list1+4,0x0c000000);
        unified.memory().store32(opts,16);unified.memory().store32(opts+4,0);unified.memory().store32(opts+8,4);unified.memory().store32(opts+12,stk);
        auto &cpu=unified.cpu();
        cpu.set_gpr(4,list1);cpu.set_gpr(5,0);cpu.set_gpr(6,0xffffffff);cpu.set_gpr(7,0);
        unified.invoke_import("sceGe_user",0xab49e76a,cpu);
        check(!unified.stopped() && cpu.gpr[2]==0x35000000,"unified unstalled enqueue #1");
        cpu.set_gpr(4,0x35000000);cpu.set_gpr(5,0);unified.invoke_import("sceGe_user",0x03444eb4,cpu);
        check(!unified.stopped() && cpu.gpr[2]==0 && service.state->list_syncs==1,"bound ListSync #1");
        cpu.set_gpr(4,0);unified.invoke_import("sceGe_user",0xb287bd61,cpu);
        check(!unified.stopped() && cpu.gpr[2]==0 && service.state->draw_syncs==1 && service.state->lists.at(0x35000000).retired,"bound DrawSync #1");
        cpu.set_gpr(4,list2);cpu.set_gpr(5,list2);cpu.set_gpr(6,0);cpu.set_gpr(7,opts);
        unified.invoke_import("sceGe_user",0xab49e76a,cpu);
        check(!unified.stopped() && cpu.gpr[2]==0x35000001 && service.state->lists.at(0x35000001).stalled.has_value(),"unified stalled enqueue after unstalled");
        cpu.set_gpr(4,list1);cpu.set_gpr(5,0);cpu.set_gpr(6,0xffffffff);cpu.set_gpr(7,0);
        unified.invoke_import("sceGe_user",0xab49e76a,cpu);
        check(!unified.stopped() && cpu.gpr[2]==0x35000002 && service.state->lists.at(0x35000002).completed,"unified unstalled enqueue still works after stalled enqueue");
        cpu.set_gpr(4,0x35000002);cpu.set_gpr(5,1);unified.invoke_import("sceGe_user",0x03444eb4,cpu);
        check(!unified.stopped() && cpu.gpr[2]==0 && service.state->list_syncs==2,"bound ListSync #2 on later unstalled list");
    }
    std::cout<<"GE state lists: register/address effects, streaming matrix bits and preserved tails, FINISH/END lifecycle, empty palette/cache operations, aliases/IDs, full CPU/RAM/VRAM, atomic unsupported/range/budget refusals, lifetime and unbound sync passed\n";
    std::cout<<"Completed-list sync contract: state-derived wait/poll, explicit timing/context, eight refusals and read-only CPU/RAM/VRAM/state passed; game HLE remains unbound\n";
    std::cout<<"Draw sync contract: poll/wait, all-list validation/retirement, atomic refusals, retired-ID refusal, empty queue and CPU/RAM/VRAM preservation passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
