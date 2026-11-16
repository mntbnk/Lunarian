#include "utility-module-services.hpp"
#include "thread-services.hpp"
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct FixtureBackend:ff4::UtilityModuleBackend {
    unsigned calls=0;bool ready=true,throws=false,throws_unknown=false;
    bool initialize()override{++calls;if(throws)throw std::runtime_error("fixture failure");if(throws_unknown)throw 7;return ready;}
};
struct Fixture {
    psprecomp::Runtime rt;ff4::UtilityModuleServices modules;
    explicit Fixture(ff4::UtilityModuleServices::CompletionMode mode=ff4::UtilityModuleServices::CompletionMode::synchronous_fixture):modules(mode){
        for(unsigned i=1;i<32;++i){rt.cpu().gpr[i]=0x12340000+i;rt.cpu().set_fpr_bits(i,0x7fc00000+i);}
        rt.cpu().pc=0x08810000;
        rt.register_function(0x08810000,[](auto &rt,auto &cpu){
            rt.invoke_import("sceUtility",0x2a2b3de0,cpu);if(!rt.stopped())rt.stop("Module fixture call returned");
        },"module_fixture");modules.bind(rt);
    }
    psprecomp::AllegrexContext call(std::uint32_t id){rt.cpu().gpr[4]=id;const auto before=rt.cpu();rt.run(0x08810000,10);return before;}
    void success(std::uint32_t id,std::uint32_t result){
        auto expected=call(id);expected.set_gpr(2,result);
        check(rt.stop_reason()=="Module fixture call returned" && ff4::ThreadServices::same_context(rt.cpu(),expected),"module result/caller-state preservation");
    }
    void refusal(std::uint32_t id,const std::string &reason){
        const auto ram=rt.memory().bytes();const std::vector<std::uint8_t> bytes(ram.begin(),ram.end());
        const auto before=call(id);
        check(rt.stop_reason()==reason && ff4::ThreadServices::same_context(rt.cpu(),before) &&
              std::equal(bytes.begin(),bytes.end(),rt.memory().bytes().begin()),"unsupported load must preserve full CPU/RAM");
    }
};
int main(){
    {
        Fixture f(ff4::UtilityModuleServices::CompletionMode::unavailable);
        f.modules.enable_avcodec_load_state();
        f.refusal(0x300,"Utility module load timing unavailable: 0x00000300");
        check(f.modules.state->loaded.empty() && f.modules.state->backends.empty() && !f.modules.state->loads,
              "load-state opt-in cannot bypass timing");
    }
    {
        Fixture f(ff4::UtilityModuleServices::CompletionMode::unavailable);
        f.refusal(0x300,"Utility module backend unavailable: 0x00000300");
        auto backend=std::make_shared<FixtureBackend>();
        f.modules.provide(0x300,backend);f.modules.provide(0x301,backend);f.modules.provide(0x302,backend);
        f.refusal(0x300,"Utility module load timing unavailable: 0x00000300");
        f.refusal(0x301,"Utility module load timing unavailable: 0x00000301");
        f.refusal(0x302,"Utility module dependency unavailable: 0x00000300");
        check(!backend->calls && f.modules.state->loaded.empty() && !f.modules.state->loads && !f.modules.state->duplicates,
              "normal mode cannot initialize or complete a module without timing");
        // Synthetic pre-existing state checks that the duplicate/dependency
        // paths cannot bypass the normal-mode timing refusal either.
        f.modules.state->loaded.insert(0x300);
        f.refusal(0x300,"Utility module load timing unavailable: 0x00000300");
        f.refusal(0x302,"Utility module load timing unavailable: 0x00000302");
        check(!backend->calls && !f.modules.state->duplicates && f.modules.state->loaded==std::set<std::uint32_t>{0x300},
              "timing refusal preserves existing module state");
    }
    {
        Fixture f;f.refusal(0x300,"Utility module backend unavailable: 0x00000300");
        check(f.modules.state->loaded.empty() && f.modules.state->unavailable==1,"unavailable is not loaded");
        f.refusal(0x303,"Utility module ID unsupported: 0x00000303");
        f.refusal(0xffffffff,"Utility module ID unsupported: 0xFFFFFFFF");
        auto common=std::make_shared<FixtureBackend>();auto sas=std::make_shared<FixtureBackend>();auto atrac=std::make_shared<FixtureBackend>();
        f.modules.provide(0x300,common);f.modules.provide(0x301,sas);f.modules.provide(0x302,atrac);
        f.refusal(0x302,"Utility module dependency unavailable: 0x00000300");
        check(!atrac->calls,"dependency refusal must not prepare child");
        f.success(0x300,0);f.success(0x300,0x80111102);
        f.success(0x301,0);f.success(0x302,0);f.success(0x302,0x80111102);
        check(common->calls==1 && sas->calls==1 && atrac->calls==1 && f.modules.state->loads==3 &&
              f.modules.state->duplicates==2 && f.modules.state->loaded==std::set<std::uint32_t>{0x300,0x301,0x302},"loaded state and duplicate contract");
        f.modules.state->attempts=8192;f.refusal(0x300,"Utility module attempt capacity exceeded");
        check(f.modules.state->loads==3 && f.modules.state->attempts==8192,"capacity refusal cannot change loaded state");
    }
    {
        Fixture f;auto backend=std::make_shared<FixtureBackend>();backend->ready=false;f.modules.provide(0x300,backend);
        f.refusal(0x300,"Utility module backend initialization failed: 0x00000300");
        backend->throws=true;f.refusal(0x300,"Utility module backend initialization threw: 0x00000300");
        backend->throws=false;backend->throws_unknown=true;
        f.refusal(0x300,"Utility module backend initialization threw an unknown exception: 0x00000300");
        check(f.modules.state->loaded.empty() && f.modules.state->failures==3,"failed preparations are not loaded");
        backend->throws_unknown=false;backend->ready=true;f.success(0x300,0);
        check(backend->calls==4 && f.modules.state->loads==1,"retry after real preparation failure");
        bool rejected=false;try{f.modules.provide(0x300,backend);}catch(const std::runtime_error &){rejected=true;}
        check(rejected,"cannot replace registered backend");
    }
    {
        Fixture f;std::weak_ptr<FixtureBackend> weak;
        {ff4::UtilityModuleServices temporary(ff4::UtilityModuleServices::CompletionMode::synchronous_fixture);auto provider=std::make_shared<FixtureBackend>();weak=provider;
         temporary.provide(0x300,provider);temporary.bind(f.rt);}
        check(!weak.expired(),"runtime must own backend after facade destruction");f.success(0x300,0);f.success(0x300,0x80111102);
    }
    std::cout << "Synthetic provider load/duplicate/dependency/failure/retry/lifetime and full CPU/RAM refusal checks passed\n";
    std::cout << "Fixture providers are not installed in the game host\n";
    std::cout << "Normal completion refuses missing timing, including duplicate and dependency-satisfied paths, before provider initialization\n";
}
