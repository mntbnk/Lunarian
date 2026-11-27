#pragma once
#include "ge-state-list-services.hpp"
#include "thread-services.hpp"
#include "interrupt-services.hpp"
#include <cstring>
namespace ff4 {
struct GuCompletedSyncChecks {
    struct Boundary {psprecomp::AllegrexContext cpu;std::vector<std::uint8_t> ram;};
    psprecomp::AllegrexContext entry,hle,expected;
    std::vector<std::uint8_t> entry_ram,ram,vram,hle_ram;
    std::vector<Boundary> callbacks;
    std::vector<Boundary> display;unsigned display_entries=0;
    std::map<unsigned,GeStateListServices::List> retired;
    std::shared_ptr<unsigned> calls=std::make_shared<unsigned>(0);
    unsigned entries=0,imports=0,publications=0,callback_entries=0;
    bool configuring=false;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Native completed GU sync mismatch: ")+why);}
    const char *expected_stop()const{return !display.empty()?"Missing HLE import sceDisplay::0x289D82FE":(configuring?"No recompiled function registered at 0x08A0F508":"No recompiled function registered at 0x08A0F460");}
    GuCompletedSyncChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &before,
        ThreadServices &threads,InterruptServices &irq,GeStateListServices::State &ge):
        entry(cpu),hle(cpu),expected(cpu),entry_ram(before),ram(before),vram(rt.memory().vram_bytes()),retired(ge.lists){
        const auto sp=entry.gpr[29];
        auto regs=[](auto &value,std::initializer_list<std::pair<unsigned,unsigned>> pairs){for(auto [r,v]:pairs)value.set_gpr(r,v);};
        auto word=[&](unsigned address,unsigned value){const auto offset=address-psprecomp::GuestMemory::kPhysicalBase;
            require(offset<=ram.size()-4,"predicted write range");std::memcpy(ram.data()+offset,&value,4);};
        require(cpu.pc==0x08a0f49c && !cpu.gpr[4] && !cpu.gpr[5] && rt.memory().load32(0x08ab5470)==0x08a0f4c8 &&
            !ge.pending_finish && ge.delivered_finish==1 && ge.lists.at(0x35000001).completed && !ge.lists.at(0x35000001).retired,
            "actual sync mode0 and callback-completed list");
        word(sp-16,entry.gpr[31]);hle_ram=ram;
        regs(hle,{{2,0x08ab5470},{3,0x08a0f4c8},{4,0},{6,0},{7,0x08ab0000},{29,sp-16},{31,0x08a0f4d0}});hle.pc=0x08a2f680;
        regs(expected,{{2,0},{3,0x08a0f4c8},{4,4},{5,0x0891e6c8},{6,0},{7,0x08ab0000},{31,0x0891ea80}});expected.pc=0x08a0f460;
        for(auto &[id,list]:retired){(void)id;list.retired=true;}
        rt.register_hle("sceGe_user",0xb287bd61,[owned=&ge,scheduler=&threads,mask=&irq,count=calls,sp](auto &runtime,auto &context){
            if(*count || scheduler->current_id()!=0x109 || scheduler->virtual_us!=33367 || !scheduler->valid_switch_call(runtime,context) ||
                mask->in_interrupt || !mask->enabled || owned->pending_finish || context.pc!=0x08a2f680 || context.gpr[31]!=0x08a0f4d0 ||
                context.gpr[29]!=sp-16 || context.gpr[4]!=0){runtime.stop("Completed GU DrawSync caller unsupported");return;}
            unsigned result=0xffffffff;std::string error;
            if(!GeStateListServices::completed_draw_sync(*owned,context.gpr[4],
                {GeStateListServices::SyncTiming::DiagnosticSynchronousNoCharge,true,false},result,error)){runtime.stop(error);return;}
            runtime.memory().memory_barrier();++*count;context.set_gpr(2,result);
        });
        configuring=rt.has_function(0x08a0f460);
        if(configuring){
            require(!rt.memory().load32(0x08af6150) && !rt.memory().load32(0x08af6154),"actual empty user callbacks before configuration");
            callbacks.push_back({expected,ram});word(0x08af6154,0x0891e6c8);
            regs(expected,{{2,0},{3,0x08af6150},{4,1},{5,0x0891e6ec},{6,0},{7,4},{17,1},{31,0x0891ea94}});callbacks.push_back({expected,ram});
            word(0x08af6150,0x0891e6ec);const auto object=expected.gpr[16];
            word(object+0x10,0);word(object+0x14,0);word(object+0x18,0);word(object+0x1c,1);
            regs(expected,{{2,0},{3,0x08af0000},{4,1},{6,0},{7,1},{31,0x0891eaac}});expected.pc=0x08a0f508;
        }
        if(rt.has_function(0x08a0f508)){
            constexpr unsigned global=0x08af6180;
            require(configuring && rt.memory().load32(global+0x14)==0x04000000 && rt.memory().load32(global+0x30)==0x88000 &&
                rt.memory().load32(global+0x24)==3 && rt.memory().load32(global+0x28)==512 && !rt.memory().load32(global+8),"actual display buffer fields and prior enable state");
            display.push_back({expected,ram});word(sp-16,expected.gpr[16]);word(sp-12,expected.gpr[17]);word(sp-8,expected.gpr[31]);
            regs(expected,{{3,global},{4,0x04088000},{5,512},{6,3},{7,1},{8,0x88000},{16,1},{17,0x08af0000},{29,sp-16},{31,0x08a0f53c}});
            expected.pc=0x08a2f6b0;display.push_back({expected,ram});
        }
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x08a0f49c){++entries;require(ThreadServices::same_context(cpu,entry) && rt.memory().bytes()==entry_ram && rt.memory().vram_bytes()==vram,"original sync wrapper entry CPU/RAM/VRAM");}
        if(pc==0x08a2f680){++imports;require(ThreadServices::same_context(cpu,hle) && rt.memory().bytes()==hle_ram && rt.memory().vram_bytes()==vram,"original mode dispatcher and real DrawSync request CPU/RAM/VRAM");}
        if(pc==0x08a0f460 && configuring){require(callback_entries<callbacks.size(),"bounded original callback settings");const auto &boundary=callbacks[callback_entries++];
            require(ThreadServices::same_context(cpu,boundary.cpu) && rt.memory().bytes()==boundary.ram && rt.memory().vram_bytes()==vram,"original user callback configuration entry CPU/RAM/VRAM");}
        if(pc==0x08a0f508 || pc==0x08a2f6b0){require(display_entries<display.size(),"bounded original display entries");const auto &boundary=display[display_entries++];
            require(ThreadServices::same_context(cpu,boundary.cpu) && rt.memory().bytes()==boundary.ram && rt.memory().vram_bytes()==vram,"original display enable and framebuffer request CPU/RAM/VRAM");}
    }
    void post_import(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,const GeStateListServices::State &ge){
        if(cpu.pc!=0x08a2f680)return;
        ++publications;auto value=hle;value.set_gpr(2,0);
        require(ThreadServices::same_context(cpu,value) && rt.memory().bytes()==hle_ram && rt.memory().vram_bytes()==vram && ge.lists==retired,
            "real completed-list retirement and result CPU/RAM/VRAM");
    }
    void verify(psprecomp::Runtime &rt,const GeStateListServices::State &ge){
        require(entries==1 && imports==1 && publications==1 && *calls==1 && callback_entries==callbacks.size() && display_entries==display.size() && ge.lists==retired &&
            rt.stop_reason()==expected_stop() && ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,
            "complete sync/callback return CPU/RAM/VRAM and actual list retirement");
        std::cout<<"Original GU sync mode0 and real completed-list DrawSync retirement passed; "<<(!display.empty()?"original display enable reached framebuffer04088000/stride512/format3/sync1; framebuffer service unbound":(configuring?"original finish/signal user callbacks and object flags configured; next original display helper08A0F508 reached":"next original user callback helper08A0F460 reached"))<<"; exact CPU/RAM/VRAM passed\n";
    }
};
}
