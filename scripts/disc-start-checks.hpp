#pragma once
#include "callback-services.hpp"
#include "thread-services.hpp"
#include <iostream>
namespace ff4 {
inline void check_disc_start(psprecomp::Runtime &rt,const CallbackServices &callbacks,
                            const psprecomp::AllegrexContext &initial,bool callback_available=false) {
    auto check=[](bool b) { if (!b) throw std::runtime_error("Native Disc start checkpoint mismatch"); };
    std::cout << "DISC START STOP: " << rt.stop_reason() << " pc=" << std::hex << rt.cpu().pc
              << " ra=" << rt.cpu().gpr[31] << " sp=" << rt.cpu().gpr[29] << '\n';
    check(rt.stop_reason()=="Missing HLE import sceUmdUser::sceUmdRegisterUMDCallBack");
    auto expected=initial;
    expected.pc=0x08a2f518; expected.gpr[31]=0x08902230; expected.gpr[29]-=32;
    expected.gpr[2]=0x3003; expected.gpr[4]=0x3003; expected.gpr[5]=0x08902140; expected.gpr[6]=0;
    check(ThreadServices::same_context(expected,rt.cpu()));
    check(rt.memory().load32(expected.gpr[29])==0x08932c04 &&
          rt.memory().load32(expected.gpr[29]+16)==initial.gpr[31] &&
          rt.memory().load32(0x08ac97b0)==0x3003 && rt.memory().load32(0x08ac97b4)==0 &&
          rt.memory().load8(0x08ac97b8)==0);
    check(callbacks.objects.size()==4 && callbacks.owned.size()==2 && callbacks.next_id==0x3004 &&
          callbacks.owned.at(0x103)==std::vector<std::uint32_t>{0x3003});
    const auto &cb=callbacks.objects.at(0x3003);
    check(cb.entry==0x08902140 && cb.owner==0x103 && cb.common_argument==0 &&
          cb.notify_count==0 && cb.notify_argument==0 && rt.has_function(cb.entry)==callback_available);
    check(cb.name==rt.memory().read_c_string(0x08a6b008,32));
    std::cout << "Actual Disc/UMD initializer, callback ownership, saved callback ID, live stack and exact missing registration checks passed\n";
}
}
