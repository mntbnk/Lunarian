#pragma once
#include "controller-read-services.hpp"
#include "controller-config-checks.hpp"
#include "sound-temporary-list-checks.hpp"
#include "display-mode-services.hpp"
#include "semaphore-services.hpp"
#include "main-second-metadata-checks.hpp"
#include "display-mode-return-checks.hpp"
#include "ge-stall-update-checks.hpp"
#include "ge-finish-callback-checks.hpp"
#include "gu-finish-return-checks.hpp"
#include "display-framebuffer-checks.hpp"
#ifdef FF4_MAIN_AFTER_DISPLAY_PROBE
#include "main-after-display-checks.hpp"
#endif
#ifdef FF4_DEVMODULE_RETURN_PROBE
#include "devmodule-return-checks.hpp"
#endif
#ifdef FF4_GRAPHICS_ARENA_PROBE
#include "graphics-arena-checks.hpp"
#endif
#ifdef FF4_MAIN_AFTER_MODE_WAIT_PROBE
#include "main-after-mode-wait-checks.hpp"
#endif
#ifdef FF4_SASCORE_RETURN_PROBE
#include "sascore-return-checks.hpp"
#endif
#ifdef FF4_ATRAC_MODULE_LOAD_PROBE
#include "atrac-module-load-checks.hpp"
#endif
#ifdef FF4_DISPLAY_MODE_BUFFER_REQUEST_PROBE
#include "display-mode-buffer-request-checks.hpp"
#endif
namespace ff4 {
inline void check_native_startup_read(psprecomp::Runtime &rt,ThreadServices &threads,SemaphoreServices *semaphores=nullptr,MemoryStickServices *storage=nullptr,InterruptServices *interrupts=nullptr
#ifdef FF4_DEVMODULE_RETURN_PROBE
    ,std::shared_ptr<UtilityModuleServices::State> modules={}
#endif
    ,std::shared_ptr<ControllerConfigServices::State> shared_config={}
){
    (void)semaphores;
#ifdef FF4_DISPLAY_MODE_WAIT_PROBE
    threads.allow_idle_delay=true;
    DisplayModeServices display_mode;
#ifdef FF4_DISPLAY_MODE_PEER_PROBE
    display_mode.allow_ready_peer=true;
#endif
    display_mode.bind(rt,threads);
    const auto display_timer_serial=threads.timer_serial;
#endif
    auto check=[&](bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native startup read mismatch: ")+why+": "+rt.stop_reason());};
    check(rt.stop_reason()=="Missing HLE import sceCtrl::sceCtrlReadBufferPositive" && rt.cpu().pc==0x08a2f6d8 &&
          threads.current_id()==0x109 && threads.virtual_us==16684,"original read boundary");
    const auto before=rt.cpu();const auto sp=before.gpr[29],object=before.gpr[16];
    check(before.gpr[4]==sp && before.gpr[5]==8 && before.gpr[31]==0x0891de10,"actual read request");
    // Reference-style virtual-console initialization, not fixture keystrokes.
    // No modeled sampling event has happened yet; the first is at17502.
    auto config=shared_config?std::move(shared_config):std::make_shared<ControllerConfigServices::State>();
#ifdef FF4_CONTROLLER_CONFIG_PROBE
    check(config->mode==1 && config->cycle==0 && config->modes==1,"shared analog controller configuration from native setup");
#endif
    auto samples=std::make_shared<ControllerSamples>(config,ControllerSamples::Input{0,128,128},0);
    ControllerSamplingClock clock(*samples,0);check(clock.next_deadline()>threads.virtual_us,"no missed sampling event");
    ControllerReadServices reads(samples,[&threads](std::uint32_t reader){
        const auto id=reader?std::optional<std::uint32_t>{reader}:threads.current_id();
        return id==0x109 && threads.can_handoff && threads.can_handoff();
    });
    reads.bind(rt);
    const auto bytes=rt.memory().bytes();std::vector<std::uint8_t> expected_ram(bytes.begin(),bytes.end());
    const auto base=psprecomp::GuestMemory::kPhysicalBase;
    const std::array<std::uint8_t,16> initial{0,0,0,0,0,0,0,0,128,128,0,0,0,0,0,0};
    std::copy(initial.begin(),initial.end(),expected_ram.begin()+(sp-base));
    auto expected=before;expected.set_gpr(2,1);
    std::map<std::uint32_t,psprecomp::AllegrexContext> contexts;
    for(const auto &[id,t]:threads.threads)contexts[id]=t.context;
    std::unique_ptr<SoundTemporaryListChecks> list_checks;
    unsigned calls=0;ControllerConfigObservationScope scope;
    controller_config_observer=[&](auto &runtime,auto &cpu){
        if(list_checks && cpu.pc!=before.pc){list_checks->observe_import(runtime,cpu);return;}
        ++calls;
        check(calls==1 && ThreadServices::same_context(cpu,expected) &&
              std::equal(expected_ram.begin(),expected_ram.end(),runtime.memory().bytes().begin()),"read publication exact CPU/RAM");
    };
    psprecomp::set_runtime_post_import_hook(&observe_controller_config);
    for(unsigned i=0;i<8;++i)expected.set_gpr(16+i,rt.memory().load32(sp+132+i*4));
    expected.set_gpr(30,rt.memory().load32(sp+164));
    // Independent prediction from the neutral path of0891DCFC and its epilogue.
    auto final_cpu=expected;final_cpu.set_gpr(4,0x3f0);final_cpu.set_gpr(5,0);final_cpu.set_gpr(6,0);
    final_cpu.set_gpr(7,object+0x22);final_cpu.set_gpr(8,16);final_cpu.set_gpr(9,0);
    final_cpu.set_gpr(29,sp+176);final_cpu.set_gpr(31,0x0891e3a4);final_cpu.pc=0x0880cc74;
    final_cpu.set_fpr_bits(12,0x80000000);final_cpu.set_fpr_bits(13,0);final_cpu.set_fpr_bits(14,0xbc000000);final_cpu.set_fpr_bits(15,0x3c000000);
    auto completed_ram=expected_ram;
    auto word=[&](unsigned address,unsigned value){std::memcpy(completed_ram.data()+(address-base),&value,4);};
    word(object+0x38,0x80000000);word(object+0x3c,0);completed_ram.at(object+0x43-base)=1;
    const bool optional=rt.has_function(0x0880cc74),route=rt.has_function(0x08928aa0);unsigned entries=0,route_entries=0;
    auto optional_cpu=final_cpu,manager_cpu=final_cpu,state_cpu=final_cpu;unsigned manager_entries=0,state_entries=0;
    std::vector<std::uint8_t> state_ram,selection_ram,reconcile_ram;
    auto reconcile_cpu=final_cpu;unsigned reconcile_entries=0;
    auto selection_cpu=final_cpu;unsigned selection_entries=0;
    const bool manager=rt.has_function(0x08928abc),manager_update=rt.has_function(0x08928acc);
    const bool sound_state=rt.has_function(0x08926fac);
    const bool selection=rt.has_function(0x0892f52c);
    const bool reconcile=rt.has_function(0x08926d00);
    const bool temporary_list=rt.has_function(0x08a28dcc);
    const auto input_cpu=final_cpu;const auto input_ram=completed_ram;
    const auto root=rt.memory().load32(0x08ac9cb8),system=rt.memory().load32(0x08ab6dd0),secondary=rt.memory().load32(0x08ac9d88),third=rt.memory().load32(0x08ac9da8);
    if(optional){
        std::cout<<"Optional object inputs: system="<<std::hex<<system<<" secondary="<<secondary<<" root="<<root<<'\n';
        check(rt.has_function(0x08926828) && !system && secondary,"actual optional-object predicate inputs");
        controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
            if(pc==0x0880cc74){++entries;check(ThreadServices::same_context(cpu,input_cpu) &&
                std::equal(input_ram.begin(),input_ram.end(),runtime.memory().bytes().begin()),"input completion before predicates");}
            if(route && pc==0x08928aa0){++route_entries;check(ThreadServices::same_context(cpu,optional_cpu) &&
                std::equal(input_ram.begin(),input_ram.end(),runtime.memory().bytes().begin()),"actual secondary-object branch entry");}
            if(manager_update && pc==0x08928acc){++manager_entries;check(ThreadServices::same_context(cpu,manager_cpu) &&
                std::equal(input_ram.begin(),input_ram.end(),runtime.memory().bytes().begin()),"manager getter exact entry CPU/RAM");}
            if(sound_state && pc==0x08926fac){++state_entries;check(ThreadServices::same_context(cpu,state_cpu) &&
                std::equal(state_ram.begin(),state_ram.end(),runtime.memory().bytes().begin()),"sound-state entry CPU/RAM");}
            if(selection && pc==0x0892f52c){++selection_entries;check(ThreadServices::same_context(cpu,selection_cpu) &&
                std::equal(selection_ram.begin(),selection_ram.end(),runtime.memory().bytes().begin()),"selection entry CPU/RAM");}
            if(reconcile && pc==0x08926d00){++reconcile_entries;check(ThreadServices::same_context(cpu,reconcile_cpu) &&
                std::equal(reconcile_ram.begin(),reconcile_ram.end(),runtime.memory().bytes().begin()),"reconciliation entry CPU/RAM");}
            if(list_checks)list_checks->observe(runtime,cpu,pc);
        };
        psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
        final_cpu.set_gpr(2,1);final_cpu.set_gpr(4,0x08ad0000);final_cpu.set_gpr(17,root);
        final_cpu.set_gpr(31,root?0x0891e3e4:0x0891e400);final_cpu.pc=root?0x08926844:0x08928aa0;
        optional_cpu=final_cpu;
        if(route){
            check(!root && rt.has_function(0x08926844),"checked zero-root route");
            std::cout<<"Additional object input: "<<std::hex<<third<<'\n';
            final_cpu.set_gpr(2,third?1:secondary);final_cpu.set_gpr(4,third?third:secondary);
            final_cpu.set_gpr(31,third?0x0891e410:0x0891e428);final_cpu.pc=third?0x08928abc:0x08926fac;
        }
    }
    if(manager){
        check(route && third,"manager getter route");
        const auto target=rt.memory().load32(third);
        std::cout<<"Additional manager target="<<std::hex<<target<<" active-list="<<rt.memory().load32(target+0x24)<<'\n';
        final_cpu.set_gpr(2,target);final_cpu.set_gpr(4,target);
        final_cpu.set_gpr(31,0x0891e418);final_cpu.pc=0x08928acc;
        manager_cpu=final_cpu;
        if(manager_update){
            check(rt.memory().load32(target+0x24)==0,"observed empty active sound-record list");
            const auto frame=final_cpu.gpr[29]-16;
            word(frame,final_cpu.gpr[16]);word(frame+4,final_cpu.gpr[17]);
            word(frame+8,final_cpu.gpr[18]);word(frame+12,final_cpu.gpr[31]);
            final_cpu.set_gpr(2,secondary);final_cpu.set_gpr(4,secondary);
            final_cpu.set_gpr(31,0x0891e428);final_cpu.pc=0x08926fac;
        }
    }
    if(sound_state){
        check(manager_update,"sound-state prerequisite route");state_cpu=final_cpu;state_ram=completed_ram;
        const auto frame=final_cpu.gpr[29]-96;
        for(unsigned i=0;i<4;++i)word(frame+28+4*i,final_cpu.fpr_bits(20+2*i));
        for(unsigned i=0;i<8;++i)word(frame+44+4*i,final_cpu.gpr[16+i]);
        word(frame+76,final_cpu.gpr[30]);word(frame+80,final_cpu.gpr[31]);
        final_cpu.set_gpr(20,secondary);final_cpu.set_gpr(4,rt.memory().load32(secondary));
        final_cpu.set_gpr(29,frame);final_cpu.set_gpr(31,0x08926ff4);final_cpu.pc=0x0892f52c;
        std::cout<<"Sound-state first input="<<std::hex<<final_cpu.gpr[4]<<" selection-root="<<rt.memory().load32(0x08aca1b0)<<'\n';
    }
    if(selection){
        check(sound_state && rt.memory().load32(0x08aca1b0)==0,"actual empty selection root");
        selection_cpu=final_cpu;selection_ram=completed_ram;
        const auto frame=final_cpu.gpr[29]-48;
        word(frame,final_cpu.fpr_bits(20));
        for(unsigned i=0;i<8;++i)word(frame+4+4*i,final_cpu.gpr[16+i]);
        word(frame+36,final_cpu.gpr[31]);
        final_cpu.set_gpr(4,secondary);final_cpu.set_gpr(31,0x08926ffc);final_cpu.pc=0x08926d00;
    }
    if(reconcile){
        check(selection,"reconciliation prerequisite");reconcile_cpu=final_cpu;reconcile_ram=completed_ram;
        const auto frame=final_cpu.gpr[29]-80;
        word(frame+20,final_cpu.gpr[4]);word(frame+24,final_cpu.fpr_bits(20));word(frame+28,final_cpu.fpr_bits(22));
        for(unsigned i=0;i<8;++i)word(frame+32+4*i,final_cpu.gpr[16+i]);
        word(frame+64,final_cpu.gpr[30]);word(frame+68,final_cpu.gpr[31]);
        final_cpu.set_fpr_bits(20,0);final_cpu.set_fpr_bits(22,0);
        final_cpu.set_gpr(4,frame);final_cpu.set_gpr(5,0);final_cpu.set_gpr(29,frame);
        final_cpu.set_gpr(31,0x08926d4c);final_cpu.pc=0x08a28dcc;
    }
    if(temporary_list){check(reconcile,"temporary list prerequisite");
        list_checks=std::make_unique<SoundTemporaryListChecks>(rt,threads,final_cpu,completed_ram);}
    // Keep post-import expectations separate from final restored saved registers.
    expected=before;expected.set_gpr(2,1);
    rt.run(before.pc,10000);
    std::cout<<"STARTUP READ STOP: "<<rt.stop_reason()<<" pc="<<std::hex<<rt.cpu().pc<<" ra="<<rt.cpu().gpr[31]<<" sp="<<rt.cpu().gpr[29]<<'\n';
    check(calls==1 && reads.state->reads==1 && !reads.state->peeks && !reads.state->refused && !reads.state->waits && !samples->unread(),"one initialized record consumed");
    const auto stop=temporary_list?list_checks->expected_stop(rt):reconcile?"No recompiled function registered at 0x08A28DCC":selection?"No recompiled function registered at 0x08926D00":sound_state?"No recompiled function registered at 0x0892F52C":manager_update?"No recompiled function registered at 0x08926FAC":manager?"No recompiled function registered at 0x08928ACC":route?(third?"No recompiled function registered at 0x08928ABC":"No recompiled function registered at 0x08926FAC"):
        (optional?(root?"No recompiled function registered at 0x08926844":"No recompiled function registered at 0x08928AA0"):"No recompiled function registered at 0x0880CC74");
    check(entries==unsigned(optional) && route_entries==unsigned(route) && manager_entries==unsigned(manager_update) && state_entries==unsigned(sound_state) && selection_entries==unsigned(selection) && reconcile_entries==unsigned(reconcile) && rt.stop_reason()==stop,"next real helper");
    if(list_checks)list_checks->verify(rt);
    else{
        check(ThreadServices::same_context(rt.cpu(),final_cpu),"original input update CPU");
        check(std::equal(completed_ram.begin(),completed_ram.end(),rt.memory().bytes().begin()),"original input update RAM");
    }
    check(rt.memory().load32(0x08ac9cd8)==(rt.has_function(0x08a2beb8)?object:0u) && threads.current_id()==0x109 && threads.virtual_us==16684 &&
          threads.threads.at(0x106).delay_until==16800 && threads.threads.at(0x100).delay_until==17684 && threads.threads.at(0x102).delay_until==41684 &&
          clock.next_deadline()==17502,"retained object publication and all deadlines");
    for(const auto &[id,t]:threads.threads){
#ifdef FF4_DISPLAY_MODE_WAIT_PROBE
        if(id==0x109){check(ThreadServices::same_context(t.context,rt.cpu()),"display owner's saved continuation");continue;}
#endif
        check(ThreadServices::same_context(t.context,contexts.at(id)),"saved contexts");
    }
#ifdef FF4_DISPLAY_MODE_WAIT_PROBE
    check(display_mode.state->mode==DisplayModeServices::Mode{0,480,272} &&
        display_mode.state->pending==DisplayModeServices::Wait{0x109,0x08a0efc4,33367} && display_mode.state->requests==1 &&
        !display_mode.state->completions && !display_mode.state->refused && threads.pending_idle_delay &&
        threads.pending_idle_delay->from==0x109 && threads.pending_idle_delay->deadline==33367 &&
        threads.pending_idle_delay->order==display_timer_serial+1 && threads.timer_serial==display_timer_serial,
        "display mode retained and next-vblank wait staged without skipping earlier events");
    std::cout<<"Display LCD mode retained; native continuation waits for33367; audio16800 and input17502 remain earlier; no native wait completion claimed\n";
#endif
    std::cout<<"Original input update consumed the explicit startup record; exact CPU/RAM and timers passed; no live sample was manufactured\n";
    if(optional)std::cout<<"Original predicates selected the actual existing secondary object path; checked intermediate CPU/RAM boundaries passed\n";
    if(manager_update)std::cout<<"Original sound manager getter and empty-list updater returned; exact stack/CPU/RAM and secondary getter passed\n";
    if(sound_state)std::cout<<"Original sound-state update reached its selection helper; exact 96-byte frame effects and complete CPU/RAM passed\n";
    if(selection)std::cout<<"Original empty-root selection helper returned; exact 48-byte frame effects, restored CPU/RAM and next call passed\n";
    if(reconcile)std::cout<<"Original record reconciliation reached its zero-count temporary-list constructor; exact 80-byte frame effects and complete CPU/RAM passed\n";
#ifdef FF4_DISPLAY_AUDIO_PROBE
    clear_controller_config_observation();
#ifdef FF4_IDLE_SEMAPHORE_PROBE
    threads.allow_idle_semaphore=true;constexpr bool idle_semaphore=true;
#else
    constexpr bool idle_semaphore=false;
#endif
    check(semaphores && semaphores->objects.contains(0x4000),"actual shared semaphore table");
    const auto stable_ram=rt.memory().bytes(),stable_vram=rt.memory().vram_bytes();
    const auto sound_cpu=threads.threads.at(0x106).context,display_cpu=threads.threads.at(0x109).context;
    const auto idle_before=threads.idle_resumes,delays_before=threads.delays,expired_before=threads.expired_delays;
    const auto handoffs_before=threads.completed_handoffs,switches_before=threads.completed_wait_switches;
    const auto ge=list_checks->next_object_checks->ge_checks->state_lists.state;
    const auto ge_registers=ge->registers;const auto ge_lists=ge->lists;
    const auto event=threads.resume_idle_at_next_timer(rt,clock.next_deadline());
    check(event && event->from==0x109 && event->to==0x106 && event->wait==ThreadServices::WaitKind::delay &&
        event->deadline==33367 && threads.virtual_us==16800 && ThreadServices::same_context(rt.cpu(),sound_cpu) &&
        threads.threads.at(0x109).delay_until==33367,"earlier SoundMain timer selected before display/input");
    std::optional<psprecomp::AllegrexContext> lock_cpu;std::vector<std::uint8_t> lock_ram;
    std::deque<std::uint32_t> waiters;unsigned blocks_before=0;
    controller_update_observer=[&](auto &runtime,auto &cpu,unsigned pc){
        if(pc!=0x08932194 || !runtime.memory().contains(cpu.gpr[4],12) || runtime.memory().load32(cpu.gpr[4]+4)!=0x4000)return;
        check(!lock_cpu && threads.current_id()==0x106 && runtime.memory().load32(cpu.gpr[4]+4)==0x4000,"actual SoundMain shared lock entry");
        const auto &sem=semaphores->objects.at(0x4000);check(sem.count==0,"actual unavailable semaphore");waiters=sem.waiters;blocks_before=semaphores->blocks;
        lock_cpu=cpu;lock_ram=runtime.memory().bytes();
        const auto &sound=threads.threads.at(0x106);
        for(unsigned i=0;i<lock_ram.size();++i)if(lock_ram[i]!=stable_ram[i]){
            const auto address=i+psprecomp::GuestMemory::kPhysicalBase;
            check(address>=sound.stack_base && address<sound.stack_base+sound.stack_size,"SoundMain writes before lock stay inside its own stack");
        }
        auto put=[&](unsigned address,unsigned value){std::memcpy(lock_ram.data()+address-psprecomp::GuestMemory::kPhysicalBase,&value,4);};
        const auto frame=cpu.gpr[29]-16;put(frame,cpu.gpr[16]);put(frame+4,cpu.gpr[31]);
        lock_cpu->set_gpr(16,cpu.gpr[4]);lock_cpu->set_gpr(4,0x4000);lock_cpu->set_gpr(5,1);lock_cpu->set_gpr(6,0);
        lock_cpu->set_gpr(29,frame);lock_cpu->set_gpr(31,0x089321b4);lock_cpu->pc=0x08a2f808;
        std::cout<<"SoundMain actual shared lock="<<std::hex<<cpu.gpr[4]<<" semaphore name="<<sem.name<<" count=0; no ownership/release invented\n";
    };
    psprecomp::set_runtime_pre_dispatch_hook(&observe_controller_update_dispatch);
    psprecomp::set_runtime_pre_chained_call_hook(&observe_controller_update_chain);
    rt.run(rt.cpu().pc,10000);
    check(lock_cpu.has_value(),"observed original module lock");
    auto expected_lock=*lock_cpu;
    if(idle_semaphore){expected_lock.set_gpr(2,0);expected_lock.pc=expected_lock.gpr[31];}
    check(rt.stop_reason()==(idle_semaphore?"Idle semaphore wait pending":"Unsupported wait scheduling state/idle/interrupts") &&
        ThreadServices::same_context(rt.cpu(),expected_lock) && rt.memory().bytes()==lock_ram && rt.memory().vram_bytes()==stable_vram,
        "original shared lock and wait result exact CPU/RAM/VRAM");
    check(threads.current_id()==0x106 && !threads.best_ready() && !threads.pending_idle_delay && !threads.pending_handoff &&
        !threads.threads.at(0x106).waiting_semaphore && threads.virtual_us==16800 && clock.next_deadline()==17502 &&
        threads.threads.at(0x100).delay_until==17684 && threads.threads.at(0x102).delay_until==41684 &&
        threads.threads.at(0x109).delay_until==33367 && !display_mode.complete(threads,rt.cpu()),"no fake wait completion or skipped deadline");
    if(idle_semaphore){
        check(threads.pending_idle_semaphore==ThreadServices::IdleSemaphore{0x106,0x4000} &&
            !threads.resume_idle_at_next_timer(rt,clock.next_deadline()) && threads.virtual_us==16800 &&
            threads.pending_idle_semaphore==ThreadServices::IdleSemaphore{0x106,0x4000},"semaphore wait staged; earlier input event prevents timer jump");
    }else check(!threads.pending_idle_semaphore,"unsupported profile did not stage wait");
    const auto &sem=semaphores->objects.at(0x4000);
    if(idle_semaphore)waiters.push_back(0x106);
    check(sem.count==0 && sem.waiters==waiters && semaphores->blocks==blocks_before+unsigned(idle_semaphore) &&
        threads.idle_resumes==idle_before+1 && threads.delays==delays_before+1 && threads.expired_delays==expired_before+1 &&
        threads.completed_handoffs==handoffs_before+1 && threads.completed_wait_switches==switches_before+1 &&
        threads.timer_serial==display_timer_serial+1 && ge->registers==ge_registers && ge->lists==ge_lists &&
        ge->submissions==2 && !ge->refused,"real timer commit, correct semaphore state and preserved GE state");
    for(const auto &[id,t]:threads.threads)check(ThreadServices::same_context(t.context,id==0x109?display_cpu:(id==0x106 && idle_semaphore?expected_lock:contexts.at(id))),"audio pass saved contexts");
    clear_controller_config_observation();
    std::cout<<"Display worker parked for33367; original SoundMain resumed at16800 and reached contended semaphore4000; "<<(idle_semaphore?"waiter queued without token; input17502 prevents timer jump":"unsupported idle wait verified; input17502 preserved")<<"; exact CPU/RAM/VRAM passed\n";
#ifdef FF4_NEUTRAL_INPUT_PROBE
    // Explicit deterministic test scenario, separate from live host input.
    const auto queued_cpu=rt.cpu(),main_cpu=threads.threads.at(0x100).context;
    const auto neutral_ram=rt.memory().bytes(),neutral_vram=rt.memory().vram_bytes();
    check(idle_semaphore && samples->unread()==0 && clock.sample_idle_at_boundary(rt,threads,{0,128,128}) &&
        threads.virtual_us==17502 && clock.next_deadline()==34185 && samples->unread()==1 &&
        ThreadServices::same_context(rt.cpu(),queued_cpu) && rt.memory().bytes()==neutral_ram && rt.memory().vram_bytes()==neutral_vram,
        "explicit neutral test input delivered at exact sampling event");
    const auto packet=samples->prepare(1,false);check(packet && packet->samples().size()==1 && packet->samples()[0].timestamp==17502 &&
        packet->samples()[0].buttons==0 && packet->samples()[0].x==128 && packet->samples()[0].y==128,"neutral packet retained for actual game reader");
    const auto next=threads.resume_idle_at_next_timer(rt,clock.next_deadline());
    check(next && next->from==0x106 && next->to==0x100 && next->wait==ThreadServices::WaitKind::semaphore && next->resource==0x4000 &&
        threads.virtual_us==17684 && !threads.pending_idle_semaphore && threads.threads.at(0x106).waiting_semaphore==0x4000 &&
        ThreadServices::same_context(rt.cpu(),main_cpu) && rt.memory().bytes()==neutral_ram && rt.memory().vram_bytes()==neutral_vram,
        "semaphore park commits and actual metadata continuation is selected after input");
    check(sem.count==0 && sem.waiters==waiters && threads.threads.at(0x109).delay_until==33367 &&
        threads.threads.at(0x102).delay_until==41684 && !display_mode.complete(threads,rt.cpu()) &&
        ge->registers==ge_registers && ge->lists==ge_lists && samples->unread()==1 &&
        threads.idle_resumes==idle_before+2 && threads.expired_delays==expired_before+2 && threads.delays==delays_before+1 &&
        threads.timer_serial==display_timer_serial+1,"input/timer/queue order and pending display/module work preserved");
    std::cout<<"Explicit neutral input event17502 delivered; SoundMain parked on4000; actual main metadata continuation selected at17684 pc="
             <<std::hex<<rt.cpu().pc<<" result="<<rt.cpu().gpr[2]<<'\n';
#ifdef FF4_SECOND_METADATA_PROBE
    check_native_second_metadata(rt,threads,storage);
    check(samples->unread()==1 && clock.next_deadline()==34185 && sem.count==0 && sem.waiters==waiters &&
        ge->registers==ge_registers && ge->lists==ge_lists,"input/semaphore/GPU unchanged during original main continuation");
#ifdef FF4_DISPLAY_RETURN_PROBE
    check(display_mode.complete(threads,rt.cpu()) && !display_mode.state->pending && display_mode.state->completions==1,
        "actual display mode wait completion at selected saved continuation");
    check_native_display_mode_return(rt,threads);
    check(!display_mode.complete(threads,rt.cpu()) && display_mode.state->completions==1 && samples->unread()==1 &&
        clock.next_deadline()==34185 && sem.count==0 && sem.waiters==waiters && ge->registers==ge_registers && ge->lists==ge_lists,
        "single display mode completion; unread input, semaphore and stalled GE preserved");
#ifdef FF4_GE_STALL_UPDATE_PROBE
    check_native_ge_stall_update(rt,threads,ge,list_checks->next_object_checks->ge_checks->callbacks.state);
    check(samples->unread()==1 && clock.next_deadline()==34185 && sem.count==0 && sem.waiters==waiters,
        "stall processing preserves unread input and contended module semaphore");
#ifdef FF4_GE_FINISH_CALLBACK_PROBE
    check(interrupts!=nullptr,"actual interrupt mask/context");
    check_native_ge_finish_callback(rt,threads,*interrupts,ge,list_checks->next_object_checks->ge_checks->callbacks.state);
    check(samples->unread()==1 && clock.next_deadline()==34185 && sem.count==0 && sem.waiters==waiters,
        "finish callback preserves unread input and contended module semaphore");
#ifdef FF4_GU_FINISH_RETURN_PROBE
    check_native_gu_finish_return(rt,threads,*interrupts,*ge);
    check(samples->unread()==1 && clock.next_deadline()==34185 && sem.count==0 && sem.waiters==waiters,
        "original finish return preserves input and contended module semaphore");
#ifdef FF4_DISPLAY_FRAMEBUFFER_PROBE
    auto framebuffer=check_native_display_framebuffer(rt,threads,*interrupts,display_mode.state,*ge);
    check(framebuffer.state->pending && !framebuffer.state->current && samples->unread()==1 && clock.next_deadline()==34185 &&
        sem.count==0 && sem.waiters==waiters,"pending framebuffer preserves earlier input and contended module semaphore");
#ifdef FF4_MAIN_AFTER_DISPLAY_PROBE
    const auto main_gpu_registers=ge->registers;const auto main_gpu_lists=ge->lists;
    check_native_main_after_display(rt,threads,framebuffer,clock,*samples);
    check(sem.count==0 && sem.waiters==waiters && ge->registers==main_gpu_registers && ge->lists==main_gpu_lists,
        "actual Main continuation preserves GPU state and contended SoundMain semaphore");
#ifdef FF4_DEVMODULE_RETURN_PROBE
    check_native_devmodule_return(rt,threads,framebuffer,modules);
    check(sem.count==0 && sem.waiters==waiters && samples->unread()==2 && clock.next_deadline()==50868 &&
        ge->registers==main_gpu_registers && ge->lists==main_gpu_lists,"module continuation preserves input, semaphore and GPU state");
#ifdef FF4_GRAPHICS_ARENA_PROBE
    check_native_graphics_arena(rt,threads,framebuffer);
    check(sem.count==0 && sem.waiters==waiters && samples->unread()==2 && clock.next_deadline()==50868 &&
        ge->registers==main_gpu_registers && ge->lists==main_gpu_lists,"graphics arena preserves input, semaphore and GPU state");
#ifdef FF4_MAIN_AFTER_MODE_WAIT_PROBE
    check_native_main_after_mode_wait(rt,threads,framebuffer,clock,*samples);
    check(sem.count==0 && sem.waiters==waiters && samples->unread()==2 && clock.next_deadline()==50868 &&
        ge->registers==main_gpu_registers && ge->lists==main_gpu_lists,"Main after mode wait preserves input, SoundMain contention and GPU state");
#ifdef FF4_SASCORE_RETURN_PROBE
    check_native_sascore_return(rt,threads,framebuffer,clock,*samples,modules);
    check(sem.count==0 && sem.waiters==waiters && samples->unread()==3 && clock.next_deadline()==67552 &&
        ge->registers==main_gpu_registers && ge->lists==main_gpu_lists,"SASCORE return preserves input, SoundMain contention and GPU state");
#ifdef FF4_ATRAC_MODULE_LOAD_PROBE
    check_native_atrac_module_load(rt,threads,framebuffer,clock,*samples,modules);
    check(sem.count==0 && sem.waiters==waiters && samples->unread()==3 && clock.next_deadline()==67552 &&
        ge->registers==main_gpu_registers && ge->lists==main_gpu_lists,"ATRAC module load preserves input, SoundMain contention and GPU state");
#ifdef FF4_DISPLAY_MODE_BUFFER_REQUEST_PROBE
    check_native_display_mode_buffer_request(rt,threads,framebuffer,clock,*samples);
    check(sem.count==0 && sem.waiters==waiters && ge->registers==main_gpu_registers && ge->lists==main_gpu_lists,
        "display framebuffer request preserves SoundMain contention and GPU state");
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#endif
}
}
