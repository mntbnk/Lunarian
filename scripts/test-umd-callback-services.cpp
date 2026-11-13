#include "umd-callback-services.hpp"
#include "thread-services.hpp"
#include <iostream>
static void check(bool b,const char *why) { if (!b) throw std::runtime_error(why); }
int main() {
    psprecomp::Runtime rt;
    ff4::CallbackServices callbacks;
    callbacks.objects.emplace(0x3000,ff4::CallbackServices::Callback{"one",0x08810000,0x100,0x1234,2,7});
    callbacks.objects.emplace(0x3001,ff4::CallbackServices::Callback{"two",0x08820000,0x103,0,0,0});
    callbacks.owned[0x100]={0x3000}; callbacks.owned[0x103]={0x3001};
    ff4::UmdCallbackServices umd{callbacks},other{callbacks}; umd.bind(rt);
    rt.memory().store32(0x08830000,0xabcdef01);
    auto call=[&](std::uint32_t id) {
        auto &cpu=rt.cpu(); cpu.gpr[4]=id; cpu.gpr[2]=0xfeed; cpu.gpr[16]=0x1234;
        cpu.set_fpr_bits(0,0x7fc12345); auto before=cpu;
        rt.invoke_import("sceUmdUser",0xaee7404d,cpu);
        const auto result=cpu.gpr[2]; before.gpr[2]=result;
        check(ff4::ThreadServices::same_context(before,cpu) && rt.memory().load32(0x08830000)==0xabcdef01,
              "registration changed guest CPU/RAM beyond result");
        return result;
    };
    check(!rt.has_function(0x08810000) && call(0x3000)==0 && umd.drive_callback==0x3000 &&
          umd.registrations==std::vector<std::uint32_t>{0x3000},"valid untranslated callback registration");
    for (auto id:{0u,0xffffffffu,0x100u,0x4000u})
        check(call(id)==0x80010016 && umd.drive_callback==0x3000 && umd.registrations.size()==1,"unknown/wrong type refusal preserves registry");
    check(call(0x3001)==0 && call(0x3001)==0 && umd.drive_callback==0x3001 &&
          umd.registrations==std::vector<std::uint32_t>{0x3000,0x3001,0x3001},"one drive slot replaces previous registration");
    check(callbacks.objects.at(0x3000).owner==0x100 && callbacks.objects.at(0x3000).notify_count==2 &&
          callbacks.objects.at(0x3000).notify_argument==7 && callbacks.objects.at(0x3001).owner==0x103 &&
          callbacks.objects.at(0x3001).notify_count==0 && callbacks.owned.at(0x103)==std::vector<std::uint32_t>{0x3001} &&
          !other.drive_callback && other.registrations.empty(),"registration cannot transfer ownership, notify or share service state");
    umd.registrations.resize(64); check(call(0x3000)==0xfeed && rt.stopped() &&
        umd.drive_callback==0x3001 && umd.registrations.size()==64,"bounded registry trace refuses without mutation");
    // Medium query remains genuinely unbound.
    rt.invoke_import("sceUmdUser",0x46ebb729,rt.cpu());
    check(rt.stop_reason().find("Missing HLE import")!=std::string::npos,"no fake medium query");
    std::cout << "UMD callback single-slot registration, invalid IDs, ownership/notification/context isolation and capacity refusal tests passed\n";
}
