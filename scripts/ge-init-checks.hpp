#pragma once
#include "ge-edram-services.hpp"
#include "event-flag-services.hpp"
#include "ge-callback-services.hpp"
#include "ge-state-list-services.hpp"
#include "gu-list-start-checks.hpp"
#include "thread-services.hpp"
#include <cstring>
#include <iostream>
namespace ff4 {
struct GeInitChecks {
    psprecomp::AllegrexContext expected,query_cpu;
    std::vector<std::uint8_t> ram,vram,query_ram;
    GeEdramServices service;
    unsigned requests=0,publications=0;
    psprecomp::AllegrexContext reset_cpu;
    std::vector<std::uint8_t> reset_ram;
    unsigned resets=0;
    bool resetting;
    bool query=false,pending=false;
    EventFlagCreationServices event_flags;
    psprecomp::AllegrexContext flag_cpu;
    std::vector<std::uint8_t> flag_ram;
    bool creating=false,flag_pending=false;
    unsigned flag_requests=0,flag_publications=0;
    GeCallbackServices callbacks;
    psprecomp::AllegrexContext callback_cpu;
    std::vector<std::uint8_t> callback_ram;
    bool registering=false,callback_pending=false;
    unsigned callback_requests=0,callback_publications=0;
    GeStateListServices state_lists;
    psprecomp::AllegrexContext list_cpu;
    std::vector<std::uint8_t> list_ram;
    bool executing=false,list_pending=false;
    unsigned list_requests=0,list_publications=0;
    psprecomp::AllegrexContext sync_cpu;
    std::vector<std::uint8_t> sync_ram;
    bool syncing=false,sync_pending=false;
    unsigned sync_requests=0,sync_publications=0;
    std::shared_ptr<unsigned> sync_calls=std::make_shared<unsigned>(0);
    psprecomp::AllegrexContext draw_cpu;
    std::vector<std::uint8_t> draw_ram;
    bool drawing=false,draw_pending=false;
    unsigned draw_requests=0,draw_publications=0;
    std::shared_ptr<unsigned> draw_calls=std::make_shared<unsigned>(0);
    const ThreadServices *thread_state;
    std::unique_ptr<GuListStartChecks> start_checks;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native GE init mismatch: ")+why);}
    GeInitChecks(psprecomp::Runtime &rt,const ThreadServices *threads=nullptr):expected(rt.cpu()),resetting(rt.has_function(0x08a0ff1c)),thread_state(threads){
        (void)threads;
        [[maybe_unused]] const auto original=expected;
        const auto bytes=rt.memory().bytes();ram.assign(bytes.begin(),bytes.end());vram=rt.memory().vram_bytes();
        const auto flag=rt.memory().load32(0x08af6180);std::cout<<"Original GE initialization flag="<<std::hex<<flag<<'\n';
        require(flag==0,"actual first initialization branch");
        const auto frame=expected.gpr[29]-48;
        auto put=[&](unsigned address,unsigned value){std::memcpy(ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
        for(unsigned i=0;i<4;++i)put(frame+16+4*i,expected.gpr[16+i]);
        put(frame+32,expected.gpr[31]);
        expected.set_gpr(2,0x80000000);expected.set_gpr(3,0x80000020);expected.set_gpr(4,0);
        expected.set_gpr(18,0x08af0000);expected.set_gpr(19,0x08af6180);
        expected.set_gpr(29,frame);expected.set_gpr(31,0x08a0e998);expected.pc=0x08a2f698;
#ifdef FF4_GE_EDRAM_QUERY_PROBE
        query=true;query_cpu=expected;query_ram=ram;service.bind(rt);
        expected.set_gpr(2,psprecomp::GuestMemory::kVramPhysicalBase);
        put(0x08af6194,psprecomp::GuestMemory::kVramPhysicalBase);
        expected.set_gpr(31,0x08a0e9a0);expected.pc=0x08a0ff1c;
#endif
        if(resetting){
            require(query,"GU reset requires backed query");reset_cpu=expected;reset_ram=ram;
            constexpr unsigned global=0x08af6180;
            for(const auto offset:{4u,8u,0x10u,0x2cu,0x30u,0x34u,0x38u,0x44u,0x48u})put(global+offset,0);
            put(global+0x0c,0xffffffff);put(global+0x24,1);put(global+0x28,480);put(global+0x3c,480);put(global+0x40,272);
            // The binary decrements 4 before its signed >=0 back edge:
            // records 0..4 are written; reserved holes remain untouched.
            for(unsigned index=0;index<5;++index){const auto record=global+0x4c+index*0xfc;
                for(const auto offset:{0x10u,0x98u,0xa8u,0xacu,0xb0u,0xb4u,0xb8u,0xbcu,0xc0u,0xc4u,0xc8u,0xccu,0xd0u,0xd8u,0xe0u,0xe4u,0xe8u,0xecu,0xf0u,0xf4u})put(record+offset,0);
                put(record,4);put(record+0x94,100);put(record+0x9c,1);put(record+0xa0,480);put(record+0xa4,272);
                put(record+0xd4,0xffff);put(record+0xdc,1);put(record+0xf8,0xffffffff);
            }
            put(0x08af6150,0);put(0x08af6154,0);
            expected.set_gpr(3,0xffffffff);expected.set_gpr(4,0x08ab4338);expected.set_gpr(5,0x200);expected.set_gpr(6,1);expected.set_gpr(7,0);
            expected.set_gpr(8,0x08af0000);expected.set_gpr(9,0xffff);expected.set_gpr(10,272);expected.set_gpr(11,480);
            expected.set_gpr(12,100);expected.set_gpr(13,4);expected.set_gpr(14,global);expected.set_gpr(15,480);
            expected.set_gpr(31,0x08a0e9b8);expected.pc=0x08a2f7d8;
            std::cout<<"Original GU event flag request name="<<rt.memory().read_c_string(0x08ab4338,32)<<" attr=200 bits=1 options=0\n";
        }
#ifdef FF4_GE_EVENT_FLAG_PROBE
        require(resetting,"event flag creation requires native reset");
        creating=true;flag_cpu=expected;flag_ram=ram;event_flags.bind(rt);
        expected.set_gpr(2,0x6000);expected.set_gpr(3,0x6000);expected.set_gpr(4,frame);
        expected.set_gpr(7,0x08a0fee8);expected.set_gpr(8,0x08a10000);expected.set_gpr(9,0x08a0fe68);expected.set_gpr(10,0x08a10000);
        expected.set_gpr(17,0x08af6150);expected.set_gpr(31,0x08a0e9f4);expected.pc=0x08a2f670;
        put(frame,0x08a0fe68);put(frame+4,0x08af6150);put(frame+8,0x08a0fee8);put(frame+12,0x08af6150);put(0x08af617c,0x6000);
#endif
#ifdef FF4_GE_CALLBACK_PROBE
        require(creating,"GE callback registration requires retained event flag");
        registering=true;callback_cpu=expected;callback_ram=ram;callbacks.bind(rt);
        expected.set_gpr(2,0);expected.set_gpr(4,0x08ab50a0);expected.set_gpr(5,0);expected.set_gpr(6,0xffffffff);expected.set_gpr(7,0);
        expected.set_gpr(16,0);expected.set_gpr(31,0x08a0ea18);expected.pc=0x08a2f678;
        put(0x08af61a0,0);
#endif
#ifdef FF4_GE_STATE_LIST_PROBE
        require(registering,"GE state list requires retained callback registration");
        executing=true;list_cpu=expected;list_ram=ram;state_lists.bind(rt);
        expected.set_gpr(2,0x35000000);expected.set_gpr(4,0x35000000);expected.set_gpr(16,0x35000000);
        expected.set_gpr(31,0x08a0ea30);expected.pc=0x08a2f650;put(0x08af6198,0x35000000);
#endif
#ifdef FF4_GE_LIST_SYNC_PROBE
        require(executing && threads,"ListSync requires processed list and actual thread state");
        syncing=true;sync_cpu=expected;sync_ram=ram;
        rt.register_hle("sceGe_user",0x03444eb4,[owned=state_lists.state,calls=sync_calls,threads](auto &runtime,auto &cpu){
            // This profile has no dispatch-suspension handler or interrupt
            // delivery. Admit only its verified ordinary worker call site.
            if(threads->current_id()!=0x109 || !threads->threads.at(0x109).started ||
               !threads->valid_switch_call(runtime,cpu) || threads->pending_handoff ||
               threads->pending_idle_sleep || threads->pending_idle_delay || threads->pending_idle_controller ||
               cpu.pc!=0x08a2f650 || cpu.gpr[31]!=0x08a0ea30 || cpu.gpr[29]!=0x09fabe40){
                runtime.stop("Unsupported native GE ListSync worker context");return;
            }
            unsigned result=0xffffffff;std::string error;
            if(!GeStateListServices::completed_sync_result(*owned,cpu.gpr[4],cpu.gpr[5],
                {GeStateListServices::SyncTiming::DiagnosticSynchronousNoCharge,true,false},result,error)){
                runtime.stop(error);return;
            }
            runtime.memory().memory_barrier();++*calls;cpu.set_gpr(2,result);
        });
        expected.set_gpr(2,0);expected.set_gpr(4,0);expected.set_gpr(31,0x08a0ea38);expected.pc=0x08a2f680;
#endif
#ifdef FF4_GE_DRAW_SYNC_PROBE
        require(syncing && threads,"DrawSync requires native ListSync and thread state");
        drawing=true;draw_cpu=expected;draw_ram=ram;
        rt.register_hle("sceGe_user",0xb287bd61,[owned=state_lists.state,calls=draw_calls,threads](auto &runtime,auto &cpu){
            if(threads->current_id()!=0x109 || !threads->threads.at(0x109).started || !threads->valid_switch_call(runtime,cpu) ||
               cpu.pc!=0x08a2f680 || cpu.gpr[31]!=0x08a0ea38 || cpu.gpr[29]!=0x09fabe40){runtime.stop("Unsupported native GE DrawSync worker context");return;}
            unsigned result=0xffffffff;std::string error;
            if(!GeStateListServices::completed_draw_sync(*owned,cpu.gpr[4],
                {GeStateListServices::SyncTiming::DiagnosticSynchronousNoCharge,true,false},result,error)){runtime.stop(error);return;}
            runtime.memory().memory_barrier();++*calls;cpu.set_gpr(2,result);
        });
        put(0x08af6180,1);expected.set_gpr(2,0);expected.set_gpr(3,0);expected.set_gpr(4,0);expected.set_gpr(5,0x08afe340);
        expected.set_gpr(6,rt.memory().load32(0x08ac9ce0));
        for(unsigned r=16;r<=19;++r)expected.set_gpr(r,original.gpr[r]);
        expected.set_gpr(29,original.gpr[29]);expected.set_gpr(31,0x0891ea3c);expected.pc=0x08a0ea9c;
#endif
    }
    void observe(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x08a0ea9c && rt.has_function(pc)){
            require(drawing && !start_checks,"one native GU list-start entry");verify(rt);
            start_checks=std::make_unique<GuListStartChecks>(rt,thread_state,state_lists.state);
        }
        if(start_checks){start_checks->observe(rt,cpu,pc);return;}
        if(drawing && pc==0x08a2f680){++draw_requests;require(draw_requests==1 && ThreadServices::same_context(cpu,draw_cpu) && rt.memory().bytes()==draw_ram && rt.memory().vram_bytes()==vram,"DrawSync entry complete CPU/RAM/VRAM");draw_pending=true;}
        if(syncing && pc==0x08a2f650){++sync_requests;require(sync_requests==1 && ThreadServices::same_context(cpu,sync_cpu) && rt.memory().bytes()==sync_ram && rt.memory().vram_bytes()==vram,"ListSync entry complete CPU/RAM/VRAM");sync_pending=true;}
        if(executing && pc==0x08a2f678){++list_requests;require(list_requests==1 && ThreadServices::same_context(cpu,list_cpu) &&
            rt.memory().bytes()==list_ram && rt.memory().vram_bytes()==vram,"GE list entry complete CPU/RAM/VRAM");list_pending=true;}
        if(registering && pc==0x08a2f670){++callback_requests;require(callback_requests==1 && ThreadServices::same_context(cpu,callback_cpu) &&
            rt.memory().bytes()==callback_ram && rt.memory().vram_bytes()==vram,"GE callback entry complete CPU/RAM/VRAM");callback_pending=true;}
        if(creating && pc==0x08a2f7d8){++flag_requests;require(flag_requests==1 && ThreadServices::same_context(cpu,flag_cpu) &&
            rt.memory().bytes()==flag_ram && rt.memory().vram_bytes()==vram,"event flag entry complete CPU/RAM/VRAM");flag_pending=true;}
        if(resetting && pc==0x08a0ff1c){++resets;require(resets==1 && ThreadServices::same_context(cpu,reset_cpu) &&
            std::equal(reset_ram.begin(),reset_ram.end(),rt.memory().bytes().begin()) && rt.memory().vram_bytes()==vram,"retained GU reset entry CPU/RAM/VRAM");}
        if(!query || pc!=0x08a2f698)return;
        ++requests;require(requests==1 && ThreadServices::same_context(cpu,query_cpu) &&
            std::equal(query_ram.begin(),query_ram.end(),rt.memory().bytes().begin()) && rt.memory().vram_bytes()==vram,"EDRAM query entry complete CPU/RAM/VRAM");pending=true;
    }
    void observe_import(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu){
        if(start_checks){start_checks->observe_import(rt,cpu);return;}
        if(draw_pending){auto published=draw_cpu;published.set_gpr(2,0);
            require(ThreadServices::same_context(cpu,published) && rt.memory().bytes()==draw_ram && rt.memory().vram_bytes()==vram && *draw_calls==1,"DrawSync return complete CPU/RAM/VRAM");
            verify_state_list();++draw_publications;draw_pending=false;return;
        }
        if(sync_pending){auto published=sync_cpu;published.set_gpr(2,0);
            require(ThreadServices::same_context(cpu,published) && rt.memory().bytes()==sync_ram && rt.memory().vram_bytes()==vram && *sync_calls==1,"ListSync return complete CPU/RAM/VRAM");
            verify_state_list();++sync_publications;sync_pending=false;return;
        }
        if(list_pending){auto published=list_cpu;published.set_gpr(2,0x35000000);
            require(ThreadServices::same_context(cpu,published) && rt.memory().bytes()==list_ram && rt.memory().vram_bytes()==vram,"GE list return complete CPU/RAM/VRAM");
            verify_state_list();++list_publications;list_pending=false;return;
        }
        if(callback_pending){auto published=callback_cpu;published.set_gpr(2,0);
            require(ThreadServices::same_context(cpu,published) && rt.memory().bytes()==callback_ram && rt.memory().vram_bytes()==vram,"GE callback return complete CPU/RAM/VRAM");
            require(callbacks.state->slots[0]==GeCallbackServices::Descriptor{0x08a0fe68,0x08af6150,0x08a0fee8,0x08af6150},"retained original GE callback descriptor");
            ++callback_publications;callback_pending=false;return;
        }
        if(flag_pending){auto published=flag_cpu;published.set_gpr(2,0x6000);
            require(ThreadServices::same_context(cpu,published) && rt.memory().bytes()==flag_ram && rt.memory().vram_bytes()==vram,"event flag return complete CPU/RAM/VRAM");
            require(event_flags.state->objects.size()==1 && event_flags.state->objects.at(0x6000)==EventFlagCreationServices::Object{"SceGuSignal",0x200,1,1,0},"retained native event flag");
            ++flag_publications;flag_pending=false;return;
        }
        auto published=query_cpu;published.set_gpr(2,psprecomp::GuestMemory::kVramPhysicalBase);
        require(query && pending && ThreadServices::same_context(cpu,published) &&
            std::equal(query_ram.begin(),query_ram.end(),rt.memory().bytes().begin()) && rt.memory().vram_bytes()==vram,"EDRAM address publication complete CPU/RAM/VRAM");
        ++publications;pending=false;
    }
    void verify_state_list(){
        const auto &state=*state_lists.state;const auto &registers=state.registers;
        require(state.lists.size()==1 && state.lists.at(0x35000000)==GeStateListServices::List{0x08ab50a0,0x08ab53f0,212,true,true,drawing && *draw_calls==1},"actual FINISH END list record and retirement");
        unsigned defined=0;
        for(unsigned command=0;command<256;++command)if(registers.commands[command]){
            ++defined;const bool cursor=command==0x2a || command==0x3a || command==0x3c || command==0x3e || command==0x40;
            require(*registers.commands[command]==((command<<24)|unsigned(cursor)),"zero state payload or advanced matrix cursor");
        }
        require(defined==212 && !registers.commands[4] && !registers.commands[0x0e] && !registers.commands[0xea],"212 distinct state-only commands");
        auto first_zero=[](const auto &matrix){if(matrix.cursor!=1 || matrix.bits[0]!=0)return false;for(unsigned i=1;i<matrix.bits.size();++i)if(matrix.bits[i])return false;return true;};
        require(first_zero(registers.bone) && first_zero(registers.world) && first_zero(registers.view) && first_zero(registers.projection) && first_zero(registers.texture),"five first matrix writes and untouched unknown elements");
        require(!registers.vertex && !registers.index && !registers.offset && registers.texture_flushes==1 && registers.texture_syncs==1 && registers.empty_palette_loads==1,"address and empty palette/cache state");
    }
    const char *expected_stop() const {return start_checks?start_checks->expected_stop():drawing?"No recompiled function registered at 0x08A0EA9C":syncing?"Missing HLE import sceGe_user::0xB287BD61":executing?"Missing HLE import sceGe_user::0x03444EB4":registering?"Missing HLE import sceGe_user::0xAB49E76A":creating?"Missing HLE import sceGe_user::0xA4FC06A4":resetting?"Missing HLE import ThreadManForUser::sceKernelCreateEventFlag":query?"No recompiled function registered at 0x08A0FF1C":"Missing HLE import sceGe_user::sceGeEdramGetAddr";}
    void verify(psprecomp::Runtime &rt){
        if(start_checks){start_checks->verify(rt);verify_state_list();return;}
        require(requests==unsigned(query) && publications==unsigned(query) && service.state->queries==unsigned(query) && !service.state->refused && !pending,"query binding and call counts");
        require(resets==unsigned(resetting),"one original GU reset");
        require(draw_requests==unsigned(drawing) && draw_publications==unsigned(drawing) && *draw_calls==unsigned(drawing) && !draw_pending,"DrawSync call counts");
        require(sync_requests==unsigned(syncing) && sync_publications==unsigned(syncing) && *sync_calls==unsigned(syncing) && !sync_pending,"ListSync call counts");
        require(list_requests==unsigned(executing) && list_publications==unsigned(executing) && !list_pending && state_lists.state->submissions==unsigned(executing) && !state_lists.state->refused && state_lists.state->next_id==0x35000000+unsigned(executing),"GE state-list execution counts");
        if(executing)verify_state_list();
        require(callback_requests==unsigned(registering) && callback_publications==unsigned(registering) && !callback_pending && callbacks.state->registrations==unsigned(registering) && !callbacks.state->refused,"GE callback registration counts");
        require(flag_requests==unsigned(creating) && flag_publications==unsigned(creating) && !flag_pending && event_flags.state->creates==unsigned(creating) && !event_flags.state->refused && event_flags.state->next_id==0x6000+unsigned(creating),"event flag calls and retained UID");
        require(ThreadServices::same_context(rt.cpu(),expected) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()) && rt.memory().vram_bytes()==vram,"GE init boundary complete CPU/RAM/VRAM");
        require(rt.memory().load32(0x08af6180)==unsigned(drawing),"original GU initialization marker");
        std::cout<<"Original GE first-init branch reached "<<(drawing?"next native configuration helper after original GU init return":syncing?"draw synchronization after completed-list sync":executing?"list synchronization after processing 212 state-list words":registering?"display-list submission after retained GE callback registration":creating?"GE callback registration after retained event-flag creation":resetting?"event-flag creation after original five-context reset":query?"state-reset helper after backed EDRAM query":"unbound EDRAM query")<<"; exact CPU/RAM/VRAM passed; "<<(executing?"state-only processing; rendering unavailable":"no GE completion supplied")<<'\n';
    }
};
}
