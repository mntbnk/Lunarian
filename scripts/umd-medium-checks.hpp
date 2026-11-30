#pragma once
#include "umd-medium-services.hpp"
#include "umd-activation-services.hpp"
#include "umd-drive-wait-checks.hpp"
#include "thread-services.hpp"
#include "callback-services.hpp"
#include "manager-checks.hpp"
#include "iso-volume.hpp"
#include <cstdlib>
#include <iostream>
namespace ff4 {
inline void check_umd_medium(psprecomp::Runtime &rt,ThreadServices &threads,CallbackServices &callbacks,
    const std::map<std::uint32_t,psprecomp::AllegrexContext> &paused,
    const std::map<std::uint32_t,std::vector<std::uint8_t>> &stacks,std::uint32_t manager,std::uint32_t size,
    const UmdCallbackServices &registry,const VersionServices &versions,std::vector<ThreadServices::Handoff> &history,
    bool activate=false,bool drive_wait=false,bool decode_start=false,bool decode_registration=false,bool decode_idle=false,bool data_start=false,bool data_pools=false,
    bool data_idle=false,bool bgm_start=false,bool bgm_process=false,bool bgm_idle=false,bool bgm1=false,bool background_start=false,bool background_idle=false,bool idle_resume=false,bool sound_state2=false,bool idle_delay=false,bool umd_event=false,bool umd_prohibit=false,bool disc_ctor=false,bool disc_buffer=false,bool disc_finish=false,bool disc_process=false,bool umd_delivery=false,bool dev_resume=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Dump-backed UMD medium checkpoint mismatch"); };
    check(rt.stop_reason()=="Missing HLE import sceUmdUser::sceUmdCheckMedium");
    const auto path=_wgetenv(L"FF4_ISO_PATH");
    if (!path || !*path) throw std::runtime_error("FF4_ISO_PATH must identify your own reviewed ISO");
    auto image=std::make_shared<LockedIso>(std::filesystem::path(path),"87280dda6ea5901babc6025d208254117d03d4f69f1ccfd847531f1fde8f0e3f",880771072);
    UmdMediumServices medium{image}; medium.bind(rt);
    const auto ready=threads.ready_queue;
    auto expected=rt.cpu();
    std::cout << "Verified read-only ISO bytes=" << std::dec << image->size() << " SHA256=" << image->digest() << '\n';
    rt.run(rt.cpu().pc,10000);
    std::cout << "UMD MEDIUM STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
              << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29] << '\n';
    expected.pc=0x08a2f528; expected.gpr[31]=0x08902258; expected.gpr[2]=1;
    expected.gpr[4]=1; expected.gpr[5]=0x08a6b018;
    check(rt.stop_reason()=="Missing HLE import sceUmdUser::sceUmdActivate" &&
          ThreadServices::same_context(expected,rt.cpu()) && medium.queries==1 && image->present() &&
          rt.memory().read_c_string(expected.gpr[5],7)=="disc0:" &&
          threads.current_id()==0x103 && psprecomp::runtime_thread_uid()==0x103 &&
          threads.ready_queue==ready && threads.completed_handoffs==7 && threads.completed_wait_switches==5 &&
          !threads.pending_handoff && threads.virtual_us==0 && threads.timer_serial==4 &&
          threads.expired_delays==0 && threads.expired_vblank_waits==0 && rt.memory().load32(0x08ac96c8)==0 &&
          callbacks.objects.size()==4 && callbacks.objects.at(0x3003).owner==0x103 && !callbacks.pending_for(0x103));
    for (const auto &[id,saved]:paused) {
        const auto &t=threads.threads.at(id); const auto &before=stacks.at(id);
        std::vector<std::uint8_t> actual(before.size()); rt.memory().copy_out(t.stack_base,actual);
        check(ThreadServices::same_context(t.context,saved) && actual==before);
    }
    check_startup_objects(rt,manager,size,101,57872);
    std::cout << "Verified dump-backed inserted result and real activation request, exact CPU and preserved paused-state checks passed\n";
    if (activate) {
        UmdActivationServices activation{threads,callbacks,registry,versions};
        if (umd_event) activation.readable_backend=[image] {
            IsoVolume volume{image->size(),[image](auto offset,auto count){return image->read_at(offset,count);}};
            const auto header=volume.read_file(volume.find("PSP_GAME/PARAM.SFO"),0,20);
            const auto id=volume.read_file(volume.find("UMD_DATA.BIN"),0,10);
            if (header[0]!=0 || header[1]!='P' || header[2]!='S' || header[3]!='F' ||
                std::string(id.begin(),id.end())!="ULUS-10560") throw std::runtime_error("ISO metadata does not match reviewed PSP volume");
            std::cout << "Actual locked-ISO filesystem lookup and metadata reads validated before UMD readiness\n";
            return true;
        };
        activation.media_present=[image]{return image->present();}; activation.bind(rt);
        rt.run(rt.cpu().pc,10000);
        std::cout << "UMD ACTIVATION STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
                  << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29] << '\n';
        expected.pc=0x08a2f510; expected.gpr[31]=0x08902260; expected.gpr[2]=0; expected.gpr[4]=0x20;
        check(rt.stop_reason()=="Missing HLE import sceUmdUser::sceUmdWaitDriveStat" &&
              ThreadServices::same_context(expected,rt.cpu()) && activation.requests.size()==1 &&
              activation.activation_deadline==4000 && !activation.activated && medium.queries==1);
        const auto &request=activation.requests.front(); const auto &cb=callbacks.objects.at(0x3003);
        check(request.owner==0x103 && request.mode==1 && request.name==0x08a6b018 && request.callback==0x3003 &&
              request.notification==0x32 && request.at==0 && request.deadline==4000 &&
              cb.owner==0x103 && cb.notify_count==1 && cb.notify_argument==0x32 && rt.has_function(cb.entry)==umd_delivery &&
              rt.memory().load32(0x08ac97b4)==0 && rt.memory().load8(0x08ac97b8)==0 &&
              threads.current_id()==0x103 && threads.virtual_us==0 && threads.timer_serial==4 &&
              threads.completed_handoffs==7 && threads.ready_queue==ready && !threads.pending_handoff &&
              threads.expired_delays==0 && threads.expired_vblank_waits==0 && rt.memory().load32(0x08ac96c8)==0);
        for (const auto &[id,saved]:paused) {
            const auto &t=threads.threads.at(id); const auto &before=stacks.at(id);
            std::vector<std::uint8_t> actual(before.size()); rt.memory().copy_out(t.stack_base,actual);
            check(ThreadServices::same_context(t.context,saved) && actual==before);
        }
        check_startup_objects(rt,manager,size,101,57872);
        std::cout << "Actual activation request, queued owner-specific notification, unexpired 4000us record and exact unsupported drive wait checks passed\n";
        if (drive_wait) check_umd_drive_wait(rt,activation,history,paused,stacks,manager,size,decode_start,decode_registration,decode_idle,data_start,data_pools,data_idle,bgm_start,bgm_process,bgm_idle,bgm1,background_start,background_idle,idle_resume,sound_state2,idle_delay,umd_event,umd_prohibit,disc_ctor,disc_buffer,disc_finish,disc_process,umd_delivery,dev_resume);
    }
}
}
