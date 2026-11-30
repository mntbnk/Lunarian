// Diagnostic harness: baseline, version services, or dormant-thread creation.
#include "version-services.hpp"
#include "thread-services.hpp"
#include "worker-checks.hpp"
#include "handoff-checks.hpp"
#include "format-checks.hpp"
#include "stdio-services.hpp"
#include "interrupt-services.hpp"
#include "lwmutex-services.hpp"
#include "mutex-checks.hpp"
#include "sound-checks.hpp"
#include "sound-pool-checks.hpp"
#include "manager-checks.hpp"
#include "callback-services.hpp"
#include "callback-body-checks.hpp"
#include "callback-vblank-continuation.hpp"
#include "callback-wait-checks.hpp"
#include "thread-attribute-services.hpp"
#include "main-attribute-checks.hpp"
#ifdef FF4_MEDIA_PROBE
#include "umd-medium-checks.hpp"
#endif
#include "memstick-services.hpp"
#include "system-callback-services.hpp"
#include "semaphore-services.hpp"
#include "semaphore-checks.hpp"
#include "kernel-mutex-services.hpp"
#include "allocator-checks.hpp"
#include "psprecomp/runtime.hpp"
#include "psprecomp/elf32.hpp"
#include <iostream>
#include <set>
#ifdef FF4_AVCODEC_LOAD_PROBE
#include "avcodec-load-checks.hpp"
#endif
#ifdef FF4_STORAGE_CAPACITY_PROBE
#include "storage-capacity-checks.hpp"
#endif
#ifdef FF4_STORAGE_METADATA_PROBE
#include "storage-metadata-checks.hpp"
#endif
#ifdef FF4_CONTROLLER_CONFIG_PROBE
#include "controller-config-checks.hpp"
#endif
#ifdef FF4_SYSTEM_PREFERENCES_PROBE
#include "system-preferences-checks.hpp"
#endif
#ifdef FF4_CONTROLLER_READ_PROBE
#include "controller-startup-checks.hpp"
#endif
#ifdef FF4_PLAYER_CONSTRUCT_PROBE
#include "player-construction-checks.hpp"
#endif
#ifdef FF4_EXPORT_SOUND_CONTEXT
#include <fstream>
#endif
namespace psprecomp { void register_generated_functions(Runtime &); }
static std::set<std::uint32_t> constructor_targets, constructors_entered;
static void count_outer(psprecomp::Runtime &,psprecomp::AllegrexContext &,std::uint32_t pc,std::int32_t) {
    if (constructor_targets.contains(pc)) constructors_entered.insert(pc);
}
static void count_chained(psprecomp::Runtime &,psprecomp::AllegrexContext &,std::uint32_t pc,std::uint32_t) {
    if (constructor_targets.contains(pc)) constructors_entered.insert(pc);
}
int main(int argc, char **argv) {
    if (argc!=2 && argc!=3) return 2;
    const bool baseline=argc==3 && std::string(argv[2])=="--baseline";
    const bool with_threads=argc==3 && std::string(argv[2])=="--threads";
    const bool dev_resume=argc==3 && std::string(argv[2])=="--dev-resume";
    const bool umd_delivery=dev_resume || (argc==3 && std::string(argv[2])=="--umd-callback-sleep");
    const bool disc_process=umd_delivery || (argc==3 && std::string(argv[2])=="--disc-process");
    const bool disc_finish=disc_process || (argc==3 && std::string(argv[2])=="--disc-finish");
    const bool disc_buffer=disc_finish || (argc==3 && std::string(argv[2])=="--disc-buffer");
    const bool disc_ctor=disc_buffer || (argc==3 && std::string(argv[2])=="--disc-ctor");
    const bool umd_prohibit=disc_ctor || (argc==3 && std::string(argv[2])=="--umd-prohibit");
    const bool umd_event=umd_prohibit || (argc==3 && std::string(argv[2])=="--umd-event");
    const bool idle_delay=umd_event || (argc==3 && std::string(argv[2])=="--idle-delay");
    const bool sound_state2=idle_delay || (argc==3 && std::string(argv[2])=="--sound-state2");
    const bool idle_resume=sound_state2 || (argc==3 && std::string(argv[2])=="--idle-resume");
    const bool background_idle=idle_resume || (argc==3 && std::string(argv[2])=="--background-idle");
    const bool background_start=background_idle || (argc==3 && std::string(argv[2])=="--background-start");
    const bool bgm1=background_start || (argc==3 && std::string(argv[2])=="--bgm1");
    const bool bgm_idle=bgm1 || (argc==3 && std::string(argv[2])=="--bgm-idle");
    const bool bgm_process=bgm_idle || (argc==3 && std::string(argv[2])=="--bgm-process");
    const bool bgm_start=bgm_process || (argc==3 && std::string(argv[2])=="--bgm-start");
    const bool data_idle=bgm_start || (argc==3 && std::string(argv[2])=="--data-idle");
    const bool data_pools=data_idle || (argc==3 && std::string(argv[2])=="--data-pools");
    const bool data_start=data_pools || (argc==3 && std::string(argv[2])=="--data-start");
    const bool decode_idle=data_start || (argc==3 && std::string(argv[2])=="--decode-idle");
    const bool decode_registration=decode_idle || (argc==3 && std::string(argv[2])=="--decode-register");
    const bool decode_start=decode_registration || (argc==3 && std::string(argv[2])=="--decode-start");
    const bool umd_drive_wait=decode_start || (argc==3 && std::string(argv[2])=="--umd-drive-wait");
    const bool umd_activate=umd_drive_wait || (argc==3 && std::string(argv[2])=="--umd-activate");
    const bool umd_medium=umd_activate || (argc==3 && std::string(argv[2])=="--umd-medium");
    const bool umd_registration=umd_medium || (argc==3 && std::string(argv[2])=="--umd-registration");
    const bool disc_start=umd_registration || (argc==3 && std::string(argv[2])=="--disc-start");
    const bool main_attributes=disc_start || (argc==3 && std::string(argv[2])=="--main-attributes");
    const bool callback_wait=main_attributes || (argc==3 && std::string(argv[2])=="--callback-wait");
    const bool callback_bodies=callback_wait || (argc==3 && std::string(argv[2])=="--callback-bodies");
    const bool exit_status=callback_bodies || (argc==3 && std::string(argv[2])=="--exit-status");
    const bool vfpu_threads=exit_status || (argc==3 && std::string(argv[2])=="--vfpu-threads");
    const bool vblank_waits=vfpu_threads || (argc==3 && std::string(argv[2])=="--vblank-waits");
    const bool timed_waits=vblank_waits || (argc==3 && std::string(argv[2])=="--timed-waits");
    const bool wakeups=timed_waits || (argc==3 && std::string(argv[2])=="--wakeups");
    const bool thread_args=wakeups || (argc==3 && std::string(argv[2])=="--thread-args");
    const bool kernel_mutexes=thread_args || (argc==3 && std::string(argv[2])=="--kernel-mutexes");
    const bool semaphores=kernel_mutexes || (argc==3 && std::string(argv[2])=="--semaphores");
    const bool handoff=semaphores || (argc==3 && std::string(argv[2])=="--handoff");
    const bool workers=handoff || (argc==3 && std::string(argv[2])=="--workers");
    const bool system=workers || (argc==3 && std::string(argv[2])=="--system-callbacks");
    const bool memstick=system || (argc==3 && std::string(argv[2])=="--memstick");
    const bool callbacks=memstick || (argc==3 && std::string(argv[2])=="--callbacks");
    const bool mutex=callbacks || (argc==3 && std::string(argv[2])=="--mutex");
    const bool allocator=mutex || (argc==3 && std::string(argv[2])=="--allocator");
    const bool console=allocator || (argc==3 && std::string(argv[2])=="--stdout");
    const bool heap=console || (argc==3 && std::string(argv[2])=="--heap");
    const bool run_thread=heap || (argc==3 && std::string(argv[2])=="--run-thread");
    if (argc==3 && !baseline && !with_threads && !run_thread) return 2;
    try {
        ff4::VersionServices versions;
        ff4::ThreadServices threads;
        threads.allow_user_workers=workers;
        threads.allow_priority_handoff=handoff;
        threads.allow_wait_switches=semaphores;
        threads.allow_start_arguments=thread_args;
        threads.allow_multiple_timers=vblank_waits;
        threads.allow_vfpu_threads=vfpu_threads;
        ff4::PartitionServices partitions{threads.memory};
        ff4::StdioServices stdio;
        ff4::InterruptServices interrupts;
        threads.can_handoff=[&interrupts] {return interrupts.enabled && !interrupts.in_interrupt;};
        ff4::LwMutexServices mutexes;
        mutexes.current_thread=[&threads] {
            std::uint32_t id=0;
            for (const auto &[uid,t]:threads.threads) if (t.running) {
                if (id) return 0u; // no ambiguous ownership
                id=uid;
            }
            return id;
        };
        ff4::CallbackServices callback_state;
        ff4::UmdCallbackServices umd_state{callback_state};
        callback_state.current_thread=mutexes.current_thread;
        ff4::KernelMutexServices kernel_mutex_state;
        kernel_mutex_state.current_thread=mutexes.current_thread;
        threads.has_pending_callbacks=[&callback_state](std::uint32_t id){return callback_state.pending_for(id);};
        ff4::SemaphoreServices semaphore_state{threads,callback_state};
        // A virtual inserted/FAT-ready device profile; no filesystem is mounted.
        ff4::MemoryStickServices memory_stick{callback_state,true,true};
        // Static virtual power profile, independent of this PC's battery state.
        ff4::SystemCallbackServices system_callbacks{callback_state,versions,true,true,100};
        psprecomp::Runtime runtime;
        if (!baseline) versions.bind(runtime);
        if (with_threads || run_thread) threads.bind(runtime);
        if (run_thread) threads.bind_start(runtime);
        auto elf=psprecomp::Elf32Image::from_file(argv[1]);
        auto reloc=elf.load_and_relocate(runtime.memory());
        auto module=elf.find_module_info(runtime.memory());
        if (!module || reloc.invalid || reloc.unsupported) return 3;
        if (heap) {
            threads.memory=ff4::UserMemory{0x08804000,0x0a000000};
            std::uint64_t loaded_end=0x08804000;
            for (std::size_t i=0;i<elf.segments().size();++i) {
                const auto &s=elf.segments()[i];
                if (s.type==1) loaded_end=std::max(loaded_end,
                    static_cast<std::uint64_t>(elf.segment_runtime_address(i))+s.memory_size);
            }
            loaded_end=(loaded_end+255)&~255ull;
            if (loaded_end>0x0a000000 ||
                !threads.memory.reserve(0x08804000,static_cast<std::uint32_t>(loaded_end-0x08804000),"ELF/BSS") ||
                !threads.memory.reserve(0x09fe0000,0x20000,"root stack/trampoline")) return 12;
            partitions.bind(runtime);
            if (console) stdio.bind(runtime);
            if (allocator) interrupts.bind(runtime);
            if (mutex) mutexes.bind(runtime);
            if (callbacks) callback_state.bind(runtime);
            if (memstick) memory_stick.bind(runtime);
            if (system) system_callbacks.bind(runtime);
            if (semaphores) {semaphore_state.bind(runtime); threads.bind_sleep(runtime);}
            if (wakeups) threads.bind_wakeup(runtime);
            if (timed_waits) threads.bind_delay(runtime);
            if (vblank_waits) threads.bind_vblank(runtime);
            if (exit_status) threads.bind_exit_status(runtime);
            if (kernel_mutexes) kernel_mutex_state.bind(runtime);
            for (unsigned i=0;i<39;++i) constructor_targets.insert(runtime.memory().load32(0x08af31d8+8*i));
            if (constructor_targets.size()!=39 || runtime.memory().load32(0x08af31d8+8*39)!=0) return 12;
            psprecomp::set_runtime_pre_dispatch_hook(&count_outer);
            psprecomp::set_runtime_pre_chained_call_hook(&count_chained);
        }
        auto &cpu=runtime.cpu();
        cpu.gpr[29]=0x09ff0000; // provisional stack inside modeled 32 MiB RAM
        cpu.gpr[28]=module->gp;
        cpu.gpr[4]=0; cpu.gpr[5]=0; // diagnostic module_start(0, nullptr)
        psprecomp::register_generated_functions(runtime);
        if (run_thread) {
            constexpr auto root_return=0x09ff1000u;
            cpu.gpr[31]=root_return;
            runtime.register_function(root_return,
                [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
                    if (ctx.gpr[2]!=0 || ctx.gpr[29]!=0x09ff0000)
                        rt.stop("Unexpected root return state");
                    else rt.stop("Bootstrap root completed");
                },"root_return");
            runtime.run(elf.runtime_entry(),100);
            if (runtime.stop_reason()!="Bootstrap root completed" || threads.ready_id!=0x100) return 11;
            auto &t=threads.threads.at(*threads.ready_id);
            // Native call stacks have fully unwound before changing PSP context.
            cpu=t.context;
            if (!threads.activate_bootstrap(0x100)) return 11;
            psprecomp::set_runtime_thread_identity(0x100,t.name);
            runtime.register_function(cpu.gpr[31],
                [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &) {
                    rt.stop("Game thread returned: exit lifecycle unimplemented");
                },"thread_return");
            std::cout << "Root completed; starting " << t.name << " pc=" << std::hex << cpu.pc
                      << " sp=" << cpu.gpr[29] << " k0=" << cpu.gpr[26] << '\n';
            runtime.run(cpu.pc,10000);
            std::map<std::uint32_t,psprecomp::AllegrexContext> paused_contexts;
            std::map<std::uint32_t,std::vector<std::uint8_t>> paused_stacks;
            std::vector<ff4::ThreadServices::Handoff> switch_history;
            if (handoff) {
                unsigned switches=0;
                while (threads.pending_handoff && (runtime.stop_reason()=="Priority handoff pending" ||
                                                   runtime.stop_reason()=="Thread wait switch pending")) {
                    if (++switches>8) return 11;
                    const auto from=threads.pending_handoff->from;
                    const auto to=threads.pending_handoff->to;
                    const auto event=*threads.pending_handoff;
                    if (paused_contexts.contains(to)) {
                        const auto &target=threads.threads.at(to);
                        const auto &expected=paused_stacks.at(to);
                        std::vector<std::uint8_t> actual(expected.size());
                        runtime.memory().copy_out(target.stack_base,actual);
                        if (actual!=expected || !ff4::ThreadServices::same_context(target.context,paused_contexts.at(to))) return 11;
                        std::cout << "Verified paused uid=" << std::hex << to << " before resumption\n";
                        paused_contexts.erase(to); paused_stacks.erase(to);
                    }
                    const auto &parent=threads.threads.at(from);
                    paused_contexts[from]=cpu;
                    auto &bytes=paused_stacks[from]; bytes.resize(parent.stack_size);
                    runtime.memory().copy_out(parent.stack_base,bytes);
                    if (!threads.complete_handoff(runtime)) return 11;
                    switch_history.push_back(event);
                    std::cout << (event.wait==ff4::ThreadServices::WaitKind::none?"Priority":"Wait")
                              << " switch to uid=" << std::hex << psprecomp::runtime_thread_uid()
                              << " pc=" << cpu.pc << " sp=" << cpu.gpr[29] << '\n';
                    runtime.run(cpu.pc,10000);
                }
            }
            if (heap) {
                psprecomp::set_runtime_pre_dispatch_hook(nullptr);
                psprecomp::set_runtime_pre_chained_call_hook(nullptr);
            }
            std::cout << "THREAD STOP: " << runtime.stop_reason() << " pc=" << std::hex << cpu.pc
                      << " ra=" << cpu.gpr[31] << " sp=" << cpu.gpr[29] << '\n';
            if (heap) {
                for (const auto &[base,block]:threads.memory.blocks)
                    std::cout << "MEM " << base << "-" << base+block.size << " " << block.owner << '\n';
                std::cout << "Constructor entries observed=" << std::dec << constructors_entered.size() << "/39\n";
                if (console) {
                    stdio.save(std::filesystem::path(argv[1]).parent_path().parent_path()/"reports/game-stdout.log");
                    std::cout << "Stdout bytes=" << stdio.output.size() << " writes=" << stdio.writes
                              << " descriptor_queries=" << stdio.descriptor_queries << '\n';
                    if (allocator) {
                        std::cout << "interrupts enabled=" << interrupts.enabled << " suspends=" << interrupts.suspends
                                  << " resumes=" << interrupts.resumes << '\n';
                        const auto manager=runtime.memory().load32(0x08aca1d8);
                        if (!runtime.memory().contains(manager,0x40)) return 11;
                        const auto size=runtime.memory().load32(manager+4);
                        std::cout << "Game manager=" << std::hex << manager << " size=" << size << '\n';
                        if (mutex) {
                            std::cout << "Mutex creates=" << std::dec << mutexes.creates << " locks=" << mutexes.locks
                                      << " unlocks=" << mutexes.unlocks << '\n';
                            if (memstick) {
                                if (handoff) {
                                    if (semaphores) {
                                        std::cout << "Semaphores=" << semaphore_state.objects.size() << " acquires=" << semaphore_state.acquires
                                                  << " signals=" << semaphore_state.signals << " blocks=" << semaphore_state.blocks
                                                  << " wait_switches=" << threads.completed_wait_switches << '\n';
                                        for (const auto &[id,thread]:threads.threads)
                                            std::cout << "T " << std::hex << id << " entry=" << thread.entry << " ready=" << thread.ready
                                                      << " running=" << thread.running << " sleeping=" << thread.sleeping << '\n';
                                        ff4::check_semaphore_checkpoint(runtime,threads,semaphore_state,manager,size,switch_history,kernel_mutexes,thread_args,wakeups,timed_waits,vblank_waits,vfpu_threads,exit_status,callback_wait);
                                        ff4::check_sound_object(runtime,mutexes,manager,size,thread_args,wakeups);
#ifdef FF4_PLAYER_CONSTRUCT_PROBE
                                        if (!thread_args || wakeups) throw std::runtime_error("Unexpected player construction checkpoint");
                                        ff4::check_native_player_construction(runtime,threads,mutexes,kernel_mutex_state,manager,size);
                                        return 0;
#endif
#ifdef FF4_EXPORT_SOUND_CONTEXT
                                        // A private diagnostic capture, after the real constructor,
                                        // allocator and lock checks. Never resume this snapshot as boot.
                                        if (!thread_args || wakeups) throw std::runtime_error("Unexpected sound export checkpoint");
                                        const auto destination=std::filesystem::path(argv[1]).parent_path().parent_path()/"atrac-manager-context"/"ram.bin";
                                        std::filesystem::create_directories(destination.parent_path());
                                        std::ofstream capture(destination,std::ios::binary|std::ios::trunc);
                                        const auto &bytes=runtime.memory().bytes();
                                        capture.write(reinterpret_cast<const char *>(bytes.data()),bytes.size());
                                        capture.close();
                                        if (!capture) throw std::runtime_error("Sound context capture failed");
                                        std::cout << "Exported checked native sound-manager RAM; no CPU/thread continuation exported\n";
                                        return 0;
#endif
                                        if (thread_args) ff4::check_sound_pools(runtime,manager,size,mutexes);
                                        if (!kernel_mutexes) ff4::check_sound_subworker_request(runtime,manager,size);
                                        else {
                                            std::cout << "Kernel mutex objects=" << kernel_mutex_state.objects.size()
                                                      << " locks=" << kernel_mutex_state.locks << " unlocks=" << kernel_mutex_state.unlocks << '\n';
                                            ff4::check_sound_subworker_constructed(runtime,threads,kernel_mutex_state,manager,size,thread_args,wakeups,bgm_start);
                                        }
                                        if (mutexes.creates!=(thread_args?6u:5u) || mutexes.locks!=(thread_args?102u:59u) || mutexes.unlocks!=(thread_args?102u:59u) ||
                                            constructors_entered.size()!=39 || stdio.output.size()!=8 || stdio.writes!=1 ||
                                            stdio.descriptor_queries!=1 || !interrupts.enabled || interrupts.suspends!=1 ||
                                            interrupts.resumes!=1 || manager!=0x08b0a010 || size!=0x013ffc00 ||
                                            callback_state.objects.size()!=3 || callback_state.owned.size()!=1 ||
                                            !callback_state.owned.contains(0x100) ||
                                            callback_state.owned.at(0x100)!=std::vector<std::uint32_t>{0x3000,0x3001,0x3002} ||
                                            memory_stick.registrations!=std::vector<std::uint32_t>{0x3000} ||
                                            system_callbacks.exit_id!=0x3001 || system_callbacks.power_slots[0]!=0x3002 ||
                                            paused_contexts.size()!=2 || !paused_contexts.contains(vblank_waits?0x102:0x100) ||
                                            !paused_contexts.contains(timed_waits?0x106:0x102)) return 11;
                                        auto pending_intact=[&] {
                                            for (unsigned i=0;i<3;++i) {
                                                const auto &cb=callback_state.objects.at(0x3000+i);
                                                if (cb.owner!=0x100 || cb.notify_count!=(i==1?0u:1u) ||
                                                    cb.notify_argument!=(i==0?1u:(i==1?0u:0x10e4u)) ||
                                                    runtime.has_function(cb.entry)!=(callback_bodies && i!=1)) return false;
                                            }
                                            return runtime.memory().load32(0x08ac9730)==0;
                                        };
                                        if (!pending_intact()) return 11;
                                        ff4::check_startup_objects(runtime,manager,size,thread_args?101:58,thread_args?57872:40800);
                                        const auto root=runtime.memory().load32(0x08ac9720);
                                        if (!runtime.memory().contains(root,128)) return 11;
                                        ff4::check_device_setup(runtime,manager,size,runtime.memory().load32(root),0x3000,true);
                                        if (callback_bodies) {
                                            ff4::CallbackVblankContinuation continuation;
                                            if (callback_wait && !continuation.arm(runtime,threads,callback_state,0x08a2f6b8)) return 11;
                                            ff4::check_callback_bodies(runtime,callback_state,threads,callback_wait);
                                            if (callback_wait) {
                                                const auto interrupted=cpu;
                                                if (!continuation.resume(runtime,threads,callback_state)) return 11;
                                                const auto event=*threads.pending_handoff;
                                                auto expected_parent=interrupted;
                                                expected_parent.pc=expected_parent.gpr[31]; expected_parent.set_gpr(2,0);
                                                if (continuation.saved || continuation.resumed!=1 || !ff4::ThreadServices::same_context(expected_parent,cpu)) return 11;
                                                paused_contexts[event.from]=cpu;
                                                const auto &waiting=threads.threads.at(event.from);
                                                auto &bytes=paused_stacks[event.from]; bytes.resize(waiting.stack_size);
                                                runtime.memory().copy_out(waiting.stack_base,bytes);
                                                const auto main_initial=threads.threads.at(0x109).context;
                                                if (event.to!=0x109 || !threads.complete_handoff(runtime)) return 11;
                                                switch_history.push_back(event);
                                                runtime.run(cpu.pc,10000);
                                                std::cout << "CALLBACK WAIT STOP: " << runtime.stop_reason() << " pc=" << std::hex << cpu.pc
                                                          << " ra=" << cpu.gpr[31] << " sp=" << cpu.gpr[29]
                                                          << " uid=" << psprecomp::runtime_thread_uid() << '\n';
                                                ff4::check_callback_wait_frontier(runtime,threads,callback_state,switch_history,
                                                    paused_contexts,paused_stacks,main_initial,manager,size);
                                                if (main_attributes) {
                                                    ff4::ThreadAttributeServices attributes{threads}; attributes.bind(runtime);
                                                    runtime.run(cpu.pc,10000);
                                                    std::cout << "MAIN ATTRIBUTE STOP: " << runtime.stop_reason() << " pc=" << std::hex << cpu.pc
                                                              << " ra=" << cpu.gpr[31] << " sp=" << cpu.gpr[29]
                                                              << " uid=" << psprecomp::runtime_thread_uid() << '\n';
                                                    ff4::advance_main_attribute_checkpoint(runtime,threads,attributes,callback_state,switch_history,
                                                        paused_contexts,paused_stacks,main_initial,manager,size,disc_start,umd_registration,&umd_state,umd_delivery);
#ifdef FF4_MEDIA_PROBE
                                                    if (umd_medium) ff4::check_umd_medium(runtime,threads,callback_state,
                                                        paused_contexts,paused_stacks,manager,size,umd_state,versions,switch_history,umd_activate,umd_drive_wait,decode_start,decode_registration,decode_idle,data_start,data_pools,data_idle,bgm_start,bgm_process,bgm_idle,bgm1,background_start,background_idle,idle_resume,sound_state2,idle_delay,umd_event,umd_prohibit,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume);
                                                    if (bgm_process) {
                                                        if (kernel_mutex_state.creates!=2 || kernel_mutex_state.locks!=(bgm1?8u:(bgm_idle?5u:4u)) || kernel_mutex_state.unlocks!=(bgm1?8u:(bgm_idle?5u:4u)))
                                                            throw std::runtime_error("Bgm0 kernel mutex operation counts mismatch");
                                                        for (const auto &[id,obj]:kernel_mutex_state.objects)
                                                            if (obj.count!=0 || obj.owner!=0xffffffff)
                                                                throw std::runtime_error("Bgm0 left a kernel mutex locked");
                                                        std::cout << (bgm1?"Bgm0/Bgm1 six real kernel mutex pairs and final ownership checks passed\n":(bgm_idle?"Bgm0 three real kernel mutex lock/unlock pairs and final ownership checks passed\n":"Bgm0 two real kernel mutex lock/unlock pairs and final ownership checks passed\n"));
                                                    }
                                                    if (background_start) {
                                                        const auto root=runtime.memory().load32(0x08aca1e8);
                                                        const auto sync=runtime.memory().load32(root+4);
                                                        const auto &object=mutexes.objects.at(0x2007);
                                                        if (mutexes.creates!=(disc_ctor?9u:8u) || mutexes.objects.size()!=(disc_ctor?9u:8u) || mutexes.next_id!=(disc_ctor?0x2009u:0x2008u) ||
                                                            object.address!=sync+24 || object.attributes!=0x300 ||
                                                            object.name!=runtime.memory().read_c_string(0x08a703b8,128).substr(0,31))
                                                            throw std::runtime_error("Background lightweight mutex host/guest registration mismatch");
                                                        std::cout << "Actual Background lightweight mutex host/guest registration checks passed\n";
                                                    }
                                                    if (disc_ctor) {
                                                        const auto &object=mutexes.objects.at(0x2008);
                                                        const auto disc=disc_finish?runtime.memory().load32(0x08ac96f0):cpu.gpr[16];
                                                        if (object.address!=runtime.memory().load32(disc+68)+24 || object.attributes!=0x300 ||
                                                            object.name!=runtime.memory().read_c_string(0x08a6a844,128).substr(0,31))
                                                            throw std::runtime_error("Disc constructor lightweight mutex host/guest mismatch");
                                                        std::cout << "Actual Disc mutex host/guest registration checks passed\n";
                                                    }
                                                    if (sound_state2) {
                                                        const auto &semaphore=semaphore_state.objects.at(0x4000);
                                                        if (semaphore_state.creates!=1 || semaphore_state.acquires!=(dev_resume?242u:(umd_delivery?241u:(idle_delay?61u:7u))) || semaphore_state.signals!=(umd_delivery?241u:(idle_delay?61u:7u)) ||
                                                            semaphore_state.blocks!=0 || semaphore_state.wakes!=0 || semaphore.count!=(dev_resume?0u:1u) || !semaphore.waiters.empty())
                                                            throw std::runtime_error("Sound state-two device semaphore polling mismatch");
                                                        std::cout << (dev_resume?"Actual DevModule held semaphore, 242 acquires/241 signals and no request completion checks passed\n":(umd_delivery?"Actual post-callback state-two polling, 241 semaphore pairs and no request completion checks passed\n":(idle_delay?"Actual repeated state-two polling, 61 semaphore pairs and no request completion checks passed\n":"Actual state-two three semaphore acquire/release pairs and no request completion checks passed\n")));
                                                    }
                                                    const auto dev_stop=runtime.has_function(0x0891d32c)?"Missing HLE import sceUtility::0x2A2B3DE0":"No recompiled function registered at 0x0891D32C";
#ifdef FF4_MODULE_CONTRACT
                                                    const auto expected_dev_stop="Utility module backend unavailable: 0x00000300";
#else
                                                    const auto expected_dev_stop=dev_stop;
#endif
                                                    if (umd_event && (threads.virtual_us!=(umd_delivery?16684u:4000u) || threads.current_id()!=(umd_delivery?0x102u:0x103u) ||
                                                        threads.completed_handoffs!=(umd_delivery?16u:14u) || runtime.stop_reason()!=(dev_resume?expected_dev_stop:(umd_delivery?"First vblank selected; DevModule continuation not executed":(disc_process?"SleepThreadCB callback delivery unimplemented":(disc_finish?"No recompiled function registered at 0x088FC08C":(disc_buffer?"No recompiled function registered at 0x088FBBE8":(disc_ctor?"No recompiled function registered at 0x08930D4C":(umd_prohibit?"No recompiled function registered at 0x088FBCDC":"Missing HLE import sceUmdUser::0x87533940")))))))))
                                                        throw std::runtime_error("UMD event mode did not reach its required final checkpoint");
#else
                                                    if (umd_medium) throw std::runtime_error("Build the media probe to use --umd-medium");
#endif
                                                }
                                            }
#ifdef FF4_AVCODEC_LOAD_PROBE
                                            std::shared_ptr<ff4::UtilityModuleServices::State> loaded_utility_modules;
                                            if(dev_resume)loaded_utility_modules=ff4::check_avcodec_load(runtime,threads,mutexes);
#endif
#ifdef FF4_STORAGE_CAPACITY_PROBE
                                            if(dev_resume)ff4::check_native_storage_capacity(runtime,threads,memory_stick);
#endif
#ifdef FF4_STORAGE_METADATA_PROBE
                                            if(dev_resume)ff4::check_native_storage_metadata(runtime,threads);
#endif
#ifdef FF4_CONTROLLER_CONFIG_PROBE
                                            std::shared_ptr<ff4::ControllerConfigServices::State> controller_config;
                                            if(dev_resume)controller_config=ff4::check_native_controller_config(runtime,threads);
#endif
#ifdef FF4_SYSTEM_PREFERENCES_PROBE
                                            if(dev_resume)ff4::check_native_system_preferences(runtime,threads);
#endif
#ifdef FF4_CONTROLLER_READ_PROBE
                                            if(dev_resume)ff4::check_native_startup_read(runtime,threads,&semaphore_state,&memory_stick,&interrupts
#ifdef FF4_DEVMODULE_RETURN_PROBE
                                                ,loaded_utility_modules
#endif
#ifdef FF4_CONTROLLER_CONFIG_PROBE
                                                ,controller_config
#endif
                                            );
#endif
                                            return 10;
                                        }
                                        check_recompiled_mutex(runtime,vblank_waits?0x100:(timed_waits?0x102:0x106));
                                        ff4::check_recompiled_manager(runtime,manager,size);
                                        check_recompiled_allocator(runtime,manager,size);
                                        if (!interrupts.enabled || interrupts.suspends!=interrupts.resumes || !pending_intact()) return 11;
                                        for (const auto &[id,expected_context]:paused_contexts) {
                                            const auto &expected=paused_stacks.at(id);
                                            std::vector<std::uint8_t> actual(expected.size());
                                            runtime.memory().copy_out(threads.threads.at(id).stack_base,actual);
                                            if (actual!=expected || !ff4::ThreadServices::same_context(expected_context,
                                                                                                  threads.threads.at(id).context)) return 11;
                                        }
                                        std::cout << "Paused stacks/contexts and pending callbacks preserved after semaphore/sleep progress\n";
                                        return 10;
                                    }
                                    std::cout << "Handoffs completed=" << threads.completed_handoffs << " uid="
                                              << std::hex << psprecomp::runtime_thread_uid() << '\n';
                                    const auto &parent=threads.threads.at(0x100).context;
                                    std::cout << "Saved parent pc=" << parent.pc << " sp=" << parent.gpr[29]
                                              << " v0=" << parent.gpr[2] << '\n';
                                    ff4::check_handoff_checkpoint(runtime,threads,manager,size);
                                    if (mutexes.creates!=3 || mutexes.locks!=19 || mutexes.unlocks!=19 ||
                                        constructors_entered.size()!=39 || stdio.output.size()!=8 || stdio.writes!=1 ||
                                        stdio.descriptor_queries!=1 || !interrupts.enabled || interrupts.suspends!=1 ||
                                        interrupts.resumes!=1 || manager!=0x08b0a010 || size!=0x013ffc00 ||
                                        callback_state.objects.size()!=3 || callback_state.owned.size()!=1 ||
                                        !callback_state.owned.contains(0x100) ||
                                        callback_state.owned.at(0x100)!=std::vector<std::uint32_t>{0x3000,0x3001,0x3002} ||
                                        memory_stick.registrations!=std::vector<std::uint32_t>{0x3000} ||
                                        system_callbacks.exit_id!=0x3001 || system_callbacks.power_slots[0]!=0x3002 ||
                                        paused_contexts.size()!=1 || !paused_contexts.contains(0x100)) return 11;
                                    auto check_pending=[&] {
                                        for (unsigned i=0;i<3;++i) {
                                            const auto &cb=callback_state.objects.at(0x3000+i);
                                            if (cb.owner!=0x100 || cb.notify_count!=(i==1?0u:1u) ||
                                                cb.notify_argument!=(i==0?1u:(i==1?0u:0x10e4u)) ||
                                                runtime.has_function(cb.entry)) return false;
                                        }
                                        return true;
                                    };
                                    if (!check_pending()) return 11;
                                    for (const auto &[id,obj]:mutexes.objects)
                                        if (runtime.memory().load32(obj.address)!=0 ||
                                            runtime.memory().load32(obj.address+4)!=0) return 11;
                                    ff4::check_startup_objects(runtime,manager,size,19,1200);
                                    const auto root=runtime.memory().load32(0x08ac9720);
                                    if (!runtime.memory().contains(root,128)) return 11;
                                    ff4::check_device_setup(runtime,manager,size,runtime.memory().load32(root),0x3000,true);
                                    check_recompiled_mutex(runtime,0x102);
                                    if (mutexes.locks!=21 || mutexes.unlocks!=21) return 11;
                                    ff4::check_recompiled_manager(runtime,manager,size);
                                    check_recompiled_allocator(runtime,manager,size);
                                    if (!interrupts.enabled || interrupts.suspends!=interrupts.resumes || !check_pending()) return 11;
                                    const auto &expected=paused_stacks.at(0x100);
                                    std::vector<std::uint8_t> actual(expected.size());
                                    runtime.memory().copy_out(threads.threads.at(0x100).stack_base,actual);
                                    if (actual!=expected || !ff4::ThreadServices::same_context(paused_contexts.at(0x100),
                                                                                          threads.threads.at(0x100).context)) return 11;
                                    std::cout << "Paused parent stack/context and pending notifications preserved\n";
                                    return 10;
                                }
                                if (workers) {
                                    std::cout << "Workers objects=" << std::dec << threads.threads.size()
                                              << " ready=" << threads.ready_queue.size() << '\n';
                                    for (const auto &[id,worker]:threads.threads)
                                        std::cout << "T " << std::hex << id << " entry=" << worker.entry
                                                  << " priority=" << worker.priority << " base=" << worker.stack_base
                                                  << " size=" << worker.stack_size << " ready=" << worker.ready
                                                  << " running=" << worker.running << '\n';
                                }
                                std::cout << "MS registrations=" << memory_stick.registrations.size()
                                          << " callbacks=" << callback_state.objects.size() << '\n';
                                for (const auto &[id,cb]:callback_state.objects)
                                    std::cout << "CB " << std::hex << id << " pending=" << cb.notify_count
                                              << " arg=" << cb.notify_argument << '\n';
                                if (system) {
                                    std::cout << "Exit ID=" << std::hex << system_callbacks.exit_id.value_or(0)
                                              << " power slot 0=" << system_callbacks.power_slots[0] << '\n';
                                    if (!workers) {
                                        std::cout << "Worker request name=" << runtime.memory().read_c_string(cpu.gpr[4],32)
                                                  << " entry=" << cpu.gpr[5] << " priority=" << cpu.gpr[6]
                                                  << " stack=" << cpu.gpr[7] << " attributes=" << cpu.gpr[8]
                                                  << " options=" << cpu.gpr[9] << '\n';
                                    }
                                }
                                const auto expected_stop=workers?"Worker start requires priority handoff":
                                    system?"Unsupported thread creation attributes/options":
                                    "Missing HLE import LoadExecForUser::sceKernelRegisterExitCallback";
                                if (runtime.stop_reason()!=expected_stop ||
                                    cpu.pc!=(workers?0x08a2f798u:(system?0x08a2f7d0u:0x08a2f8e8u)) ||
                                    cpu.gpr[31]!=(workers?0x089324a0u:(system?0x08932488u:0x088f0d4cu)) ||
                                    cpu.gpr[29]!=(system?0x09fdf9d0u:0x09fdf9f0u) ||
                                    (!system && cpu.gpr[4]!=0x3001) ||
                                    mutexes.creates!=3 || mutexes.locks!=16 || mutexes.unlocks!=16 ||
                                    mutexes.objects.size()!=3 || !mutexes.objects.contains(0x2000) ||
                                    mutexes.objects.at(0x2000).address!=0x08af3f08 ||
                                    constructors_entered.size()!=39 || stdio.output.size()!=8 ||
                                    stdio.writes!=1 || stdio.descriptor_queries!=1 ||
                                    !interrupts.enabled || interrupts.suspends!=1 || interrupts.resumes!=1 ||
                                    manager!=0x08b0a010 || size!=0x013ffc00 ||
                                    partitions.handles.size()!=1 || partitions.handles.at(0x1000)!=0x08b0a000 ||
                                    runtime.memory().load32(t.context.gpr[26]+0xc0)!=0x100 ||
                                    memory_stick.registrations!=std::vector<std::uint32_t>{0x3000} ||
                                    callback_state.objects.size()!=(system?3u:2u) || !callback_state.objects.contains(0x3000) ||
                                    !callback_state.objects.contains(0x3001) ||
                                    callback_state.owned.size()!=1 || !callback_state.owned.contains(0x100) ||
                                    callback_state.owned.at(0x100)!=(system?std::vector<std::uint32_t>{0x3000,0x3001,0x3002}:
                                                                                        std::vector<std::uint32_t>{0x3000,0x3001})) return 11;
                                if (system) {
                                    if (system_callbacks.exit_id!=0x3001 || system_callbacks.exit_registrations!=1 ||
                                        system_callbacks.power_registrations!=1 || !callback_state.objects.contains(0x3002) ||
                                        threads.threads.size()!=(workers?3u:1u) || threads.next_id!=(workers?0x103u:0x101u) ||
                                        threads.memory.blocks.size()!=(workers?6u:4u) ||
                                        threads.stack_top!=(workers?0x09fcb800u:0x09fd6000u)) return 11;
                                    if (workers) {
                                        if (cpu.gpr[4]!=0x102 || cpu.gpr[5]!=0 || cpu.gpr[6]!=0 || cpu.gpr[2]!=0x102) return 11;
                                        ff4::check_worker_checkpoint(runtime,threads,background_start);
                                    } else if (cpu.gpr[4]!=0x08a70518 || cpu.gpr[5]!=0x08932b1c || cpu.gpr[6]!=0x6f ||
                                               cpu.gpr[7]!=0x2800 || cpu.gpr[8]!=0 || cpu.gpr[9]!=0) return 11;
                                    for (unsigned i=0;i<16;++i)
                                        if (system_callbacks.power_slots[i]!=(i==0?0x3002u:0u)) return 11;
                                    const auto &power_cb=callback_state.objects.at(0x3002);
                                    if (power_cb.owner!=0x100 || power_cb.entry!=0x088f0ce4 || power_cb.common_argument!=0 ||
                                        power_cb.notify_count!=1 || power_cb.notify_argument!=0x10e4 ||
                                        runtime.has_function(power_cb.entry)) return 11;
                                } else if (system_callbacks.exit_id || system_callbacks.exit_registrations ||
                                           system_callbacks.power_registrations) return 11;
                                const auto &exit_cb=callback_state.objects.at(0x3001);
                                if (exit_cb.owner!=0x100 || exit_cb.entry!=0x088f0cb8 || exit_cb.common_argument!=0 ||
                                    exit_cb.notify_count!=0 || exit_cb.notify_argument!=0 || runtime.has_function(exit_cb.entry)) return 11;
                                const auto &cb=callback_state.objects.at(0x3000);
                                if (cb.owner!=0x100 || cb.entry!=0x088fe4c4 || cb.common_argument!=0 ||
                                    cb.notify_count!=1 || cb.notify_argument!=1 || runtime.has_function(cb.entry) ||
                                    runtime.memory().load32(0x08ac9730)!=0 ||
                                    runtime.memory().load32(0x08aca1e0)!=0) return 11;
                                for (const auto &[id,obj]:mutexes.objects) {
                                    if (!runtime.memory().contains(obj.address,32) || obj.attributes!=0x300) return 11;
                                    for (unsigned i=0;i<8;++i) {
                                        const auto expected=i==2?0x300u:(i==4?id:0u);
                                        if (runtime.memory().load32(obj.address+4*i)!=expected) return 11;
                                    }
                                }
                                const auto root=runtime.memory().load32(0x08ac9720);
                                if (!runtime.memory().contains(root,128)) return 11;
                                ff4::check_startup_objects(runtime,manager,size,16,1056);
                                ff4::check_device_setup(runtime,manager,size,runtime.memory().load32(root),0x3000,true);
                                check_recompiled_mutex(runtime);
                                if (mutexes.locks!=18 || mutexes.unlocks!=18) return 11;
                                ff4::check_recompiled_manager(runtime,manager,size);
                                check_recompiled_allocator(runtime,manager,size);
                                if (!interrupts.enabled || interrupts.suspends!=interrupts.resumes ||
                                    cb.notify_count!=1 || cb.notify_argument!=1 ||
                                    runtime.memory().load32(0x08ac9730)!=0) return 11;
                                if (system && (callback_state.objects.at(0x3002).notify_count!=1 ||
                                               callback_state.objects.at(0x3002).notify_argument!=0x10e4)) return 11;
                                std::cout << "Notifications remain pending; no callback delivery claimed\n";
                                return 10;
                            }
                            const auto expected_reason=callbacks?"Missing HLE import IoFileMgrForUser::sceIoDevctl":
                                "Missing HLE import ThreadManForUser::sceKernelCreateCallback";
                            if (runtime.stop_reason()!=expected_reason ||
                                cpu.pc!=(callbacks?0x08a2f948u:0x08a2f778u) ||
                                cpu.gpr[31]!=(callbacks?0x088fe2d4u:0x088fe29cu) || cpu.gpr[29]!=0x09fdf9d0 ||
                                mutexes.creates!=2 || mutexes.locks!=15 || mutexes.unlocks!=15 ||
                                mutexes.objects.size()!=2 || !mutexes.objects.contains(0x2000) ||
                                mutexes.objects.at(0x2000).address!=0x08af3f08 ||
                                mutexes.objects.at(0x2000).attributes!=0x300 ||
                                runtime.memory().load32(0x08aca1e0)!=0 ||
                                constructors_entered.size()!=39 || stdio.output.size()!=8 ||
                                stdio.writes!=1 || stdio.descriptor_queries!=1 ||
                                !interrupts.enabled || interrupts.suspends!=1 || interrupts.resumes!=1 ||
                                manager!=0x08b0a010 || size!=0x013ffc00 ||
                                partitions.handles.size()!=1 || partitions.handles.at(0x1000)!=0x08b0a000 ||
                                runtime.memory().load32(t.context.gpr[26]+0xc0)!=0x100) return 11;
                            for (unsigned i=0;i<8;++i) {
                                const auto expected=i==2?0x300u:(i==4?0x2000u:0u);
                                if (runtime.memory().load32(0x08af3f08+4*i)!=expected) return 11;
                            }
                            if (callbacks) {
                                std::cout << "Callbacks=" << callback_state.objects.size() << " device="
                                          << runtime.memory().read_c_string(cpu.gpr[4],128)
                                          << " command=" << std::hex << cpu.gpr[5] << " input=" << cpu.gpr[6]
                                          << " input_size=" << cpu.gpr[7] << '\n';
                                if (callback_state.objects.size()!=1 || !callback_state.objects.contains(0x3000) ||
                                    callback_state.owned.size()!=1 || !callback_state.owned.contains(0x100) ||
                                    callback_state.owned.at(0x100)!=std::vector<std::uint32_t>{0x3000} ||
                                    runtime.memory().read_c_string(cpu.gpr[4],128)!="fatms0:" ||
                                    cpu.gpr[5]!=0x02415821 || cpu.gpr[6]!=cpu.gpr[29] || cpu.gpr[7]!=4 ||
                                    cpu.gpr[8]!=0 || cpu.gpr[9]!=0 ||
                                    runtime.memory().load32(cpu.gpr[6])!=0x3000) return 11;
                                const auto &cb=callback_state.objects.at(0x3000);
                                if (cb.owner!=0x100 || cb.entry!=0x088fe4c4 || cb.common_argument!=0 ||
                                    cb.notify_count!=0 || cb.notify_argument!=0 ||
                                    cb.name!=runtime.memory().read_c_string(0x08a6a93c,31) ||
                                    runtime.has_function(cb.entry)) return 11;
                                std::cout << "Callback name=" << cb.name << " owner=" << std::hex << cb.owner
                                          << " entry=" << cb.entry << " (registered, not executed)\n";
                            } else if (!callback_state.objects.empty() ||
                                       cpu.gpr[5]!=0x088fe4c4 || cpu.gpr[6]!=0) {
                                return 11;
                            }
                            std::cout << "Mutex name=" << mutexes.objects.at(0x2000).name << '\n';
                            ff4::check_startup_objects(runtime,manager,size,15,992);
                            ff4::check_device_setup(runtime,manager,size,cpu.gpr[16],callbacks?0x3000:0);
                            check_recompiled_mutex(runtime);
                            if (mutexes.locks!=17 || mutexes.unlocks!=17) return 11;
                            ff4::check_recompiled_manager(runtime,manager,size);
                            check_recompiled_allocator(runtime,manager,size);
                            if (!interrupts.enabled || interrupts.suspends!=interrupts.resumes) return 11;
                            return 10;
                        }
                        if (runtime.stop_reason()!="Missing HLE import ThreadManForUser::0x19CFF145" ||
                            cpu.pc!=0x08a2f848 || cpu.gpr[31]!=0x08931948 || cpu.gpr[29]!=0x09fdf9e0 ||
                            !interrupts.enabled || interrupts.suspends!=1 || interrupts.resumes!=1 ||
                            manager<0x08b0a000 || static_cast<std::uint64_t>(manager)+size>0x09f0a000 ||
                            constructors_entered.size()!=39 || stdio.output.size()!=8 ||
                            runtime.memory().load32(t.context.gpr[26]+0xc0)!=0x100) return 11;
                        check_recompiled_allocator(runtime,manager,size);
                        if (!interrupts.enabled || interrupts.suspends!=interrupts.resumes) return 11;
                        return 10;
                    }
                    if (runtime.stop_reason()!="Missing HLE import Kernel_Library::0x092968F4" ||
                        cpu.pc!=0x08a2f8f8 || cpu.gpr[31]!=0x08a04998 || cpu.gpr[29]!=0x09fdf990 ||
                        stdio.output.size()!=8 || stdio.writes!=1 || stdio.descriptor_queries!=1 ||
                        constructors_entered.size()!=39 ||
                        partitions.handles.size()!=1 || partitions.handles.at(0x1000)!=0x08b0a000 ||
                        runtime.memory().load32(0x08af3f64)!=0x09f0a000 ||
                        runtime.memory().load32(t.context.gpr[26]+0xc0)!=0x100) return 11;
                    std::cout << "Stdout and next-stop state checks passed\n";
                    return 10;
                }
                if (runtime.stop_reason()!="Missing HLE import StdioForUser::0xA6BAB2E9" ||
                    cpu.pc!=0x08a2f898 || cpu.gpr[31]!=0x089ff05c || cpu.gpr[29]!=0x09fdf8e0 ||
                    constructors_entered.size()!=39 ||
                    partitions.handles.size()!=1 || partitions.handles.at(0x1000)!=0x08b0a000 ||
                    runtime.memory().load32(0x08af3f60)!=0x08b0a000 ||
                    runtime.memory().load32(0x08af3f64)!=0x09f0a000 ||
                    runtime.memory().load32(t.context.gpr[26]+0xc0)!=0x100 ||
                    runtime.memory().load16(0x08ab647e)!=0xa8 ||
                    runtime.memory().load32(0x08ab70ec)!=0x3f800000 ||
                    runtime.memory().load32(0x08ab7168)!=0x483f8000 ||
                    runtime.memory().load32(0x08ab7604)!=0x08af2214) return 11;
                std::cout << "Heap values, preserved thread metadata and next-stop checks passed\n";
                check_recompiled_format(runtime);
                return 10;
            }
            std::cout << "partition=" << cpu.gpr[4] << " allocation_name="
                      << runtime.memory().read_c_string(cpu.gpr[5],128)
                      << " type=" << cpu.gpr[6] << " size=" << cpu.gpr[7]
                      << " address_or_alignment=" << cpu.gpr[8] << '\n';
            if (runtime.stop_reason()!="Missing HLE import SysMemUserForUser::sceKernelAllocPartitionMemory" ||
                cpu.pc!=0x08a2f878 || cpu.gpr[31]!=0x089fef38 || cpu.gpr[29]!=0x09effab0 ||
                versions.sdk_calls!=1 || versions.compiler_calls!=1) return 11;
            std::cout << "Thread execution state checks passed\n";
            return 10;
        }
        runtime.run(elf.runtime_entry(),100);
        std::cout << "STOP: " << runtime.stop_reason() << '\n' << std::hex
                  << "pc=" << cpu.pc << " ra=" << cpu.gpr[31]
                  << " sp=" << cpu.gpr[29] << " a0=" << cpu.gpr[4] << '\n';
        if (baseline && (runtime.stop_reason() != "Missing HLE import SysMemUserForUser::0x1B4217BC" ||
            cpu.pc!=0x08a2f870 || cpu.gpr[31]!=0x089fe9e4 ||
            cpu.gpr[29]!=0x09feffe0 || cpu.gpr[4]!=0x06030510)) {
            std::cerr << "Unexpected first-stop state\n"; return 11;
        }
        if (!baseline) {
            std::cout << "sdk=" << versions.sdk.value_or(0) << " compiler=" << versions.compiler.value_or(0)
                      << " sdk_calls=" << versions.sdk_calls << " compiler_calls=" << versions.compiler_calls << '\n';
            if (versions.sdk!=0x06030510 || versions.compiler!=0x30306 ||
                versions.sdk_calls!=1 || versions.compiler_calls!=1) return 11;
            if (!with_threads && (
                runtime.stop_reason()!="Missing HLE import ThreadManForUser::sceKernelCreateThread" ||
                cpu.pc!=0x08a2f7d0 || cpu.gpr[31]!=0x089fea88 || cpu.gpr[29]!=0x09feffe0)) return 11;
            if (!with_threads) std::cout << "thread_name=" << runtime.memory().read_c_string(cpu.gpr[4],128)
                      << " entry=" << cpu.gpr[5] << " priority=" << cpu.gpr[6]
                      << " stack_size=" << cpu.gpr[7] << " attributes=" << cpu.gpr[8]
                      << " options=" << cpu.gpr[9] << '\n';
            if (with_threads) {
                std::cout << "created_threads=" << threads.threads.size() << " start_id=" << cpu.gpr[4]
                          << " argument_bytes=" << cpu.gpr[5] << " argument_pointer=" << cpu.gpr[6] << '\n';
                if (runtime.stop_reason()!="Missing HLE import ThreadManForUser::sceKernelStartThread" ||
                    cpu.pc!=0x08a2f798 || cpu.gpr[31]!=0x089feaa0 ||
                    threads.threads.size()!=1 || cpu.gpr[4]!=0x100 || cpu.gpr[5]!=0 || cpu.gpr[6]!=0) return 11;
                const auto &t=threads.threads.at(0x100);
                if (t.name!="user_main" || t.entry!=0x089fead0 || t.stack_size!=0xa000) return 11;
                std::cout << "dormant_stack=" << t.stack_base << " size=" << t.stack_size << '\n';
            }
        }
        std::cout << "Probe state checks passed\n";
        // A missing service is an intentional diagnostic stop, not a game boot.
        return 10;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
