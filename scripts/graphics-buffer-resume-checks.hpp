#pragma once
#include "controller-config-checks.hpp"
#include "display-mode-services.hpp"
#include <cstring>
namespace ff4 {
struct GraphicsBufferResumeChecks {
    struct Boundary {psprecomp::AllegrexContext cpu;std::vector<std::uint8_t> ram;};
    std::vector<Boundary> boundaries;unsigned seen=0,results=0;bool active=false,pending=false;
    psprecomp::AllegrexContext expected;std::vector<std::uint8_t> ram,vram;
    ThreadServices *owner=nullptr;std::shared_ptr<DisplayModeServices::State> display;std::function<bool()> interrupts_enabled;
    unsigned initial_requests=0,initial_completions=0,initial_refused=0;
    bool peer_wait=false;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Buffer resume mismatch: ")+why);}
    GraphicsBufferResumeChecks(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &before,const std::vector<std::uint8_t> &image):expected(before),ram(image),vram(rt.memory().vram_bytes()){
        auto load=[&](unsigned address){unsigned bits=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction read range");std::memcpy(&bits,ram.data()+at,4);return bits;};
        auto word=[&](unsigned address,unsigned bits){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;require(at<=ram.size()-4,"prediction write range");std::memcpy(ram.data()+at,&bits,4);};
        auto save=[&](unsigned pc){expected.pc=pc;boundaries.push_back({expected,ram});};
        constexpr unsigned global=0x08af6180,record=global+0x4c+4*0xfc;
        const auto original=before;const auto pointer=before.gpr[4];
        require(before.pc==0x08a0f450 && before.gpr[31]==0x08907e48 && load(global+0x48)==record &&
            !load(0x08af66c0) && !load(0x08af66c4) && load(global+0x34)==0x110000 && load(global+0x38)==512 &&
            load(global+0x3c)==480 && load(global+0x40)==272,"actual context4, absent overrides and retained depth/display settings");
        save(0x08a0f450);word(record+8,pointer);expected.set_gpr(3,0x08af0000);expected.set_gpr(5,record);
        expected.set_gpr(4,load(0x08ac9ce4));expected.set_gpr(31,0x08907e54);save(0x0891e7e4);
        const auto outer=original.gpr[29]-16,inner=outer-16;word(outer,0x08907e54);
        expected.set_gpr(4,3);expected.set_gpr(5,0);expected.set_gpr(6,512);expected.set_gpr(29,outer);expected.set_gpr(31,0x0891e7fc);save(0x08a0f0f0);
        for(unsigned i=0;i<3;++i)word(inner+4*i,original.gpr[16+i]);word(inner+12,0x0891e7fc);
        word(pointer,0xd2000003);word(pointer+4,0x9d000200);word(pointer+8,0x9c000000);word(record+8,pointer+12);
        for(unsigned i=0;i<5;++i){const auto context=global+0x4c+i*0xfc;word(context+0x9c,3);word(context+0xa0,480);word(context+0xa4,272);}
        word(global+0x24,3);word(global+0x2c,0);word(global+0x28,512);
        // Depth offset/stride were already explicitly configured, so the
        // automatic depth calculation (and MULT/HI/LO write) is not taken.
        for(const auto [r,bits]:{std::pair{2u,0x9d000000u},{3u,0x9c000000u},{4u,480u},{5u,272u},{6u,0x88000u},{7u,512u},{8u,512u},{9u,272u},
            {10u,480u},{11u,0x110000u},{12u,record},{13u,0x9d000000u},{14u,0u},{15u,pointer},{24u,0xd2000003u},{25u,0u},{31u,0x0891e814u}})expected.set_gpr(r,bits);
        save(0x08a0f578);
        word(inner,original.gpr[16]);word(inner+4,0x0891e814);
        expected.set_gpr(16,global);expected.set_gpr(2,480);expected.set_gpr(3,272);expected.set_gpr(4,3);expected.set_gpr(5,480);expected.set_gpr(6,272);
        expected.set_gpr(7,0x88000);expected.set_gpr(8,512);expected.set_gpr(10,0x88000);expected.set_gpr(29,inner);expected.set_gpr(31,0x08a0f5b0);save(0x08a0ef4c);
        const auto display_frame=inner-32;for(unsigned i=0;i<6;++i)word(display_frame+4*i,expected.gpr[16+i]);word(display_frame+24,0x08a0f5b0);
        word(global+0x3c,480);word(global+0x40,272);word(global+0x30,0x88000);word(global+0x24,3);word(global+0x28,512);
        expected.set_gpr(2,0);expected.set_gpr(3,512);expected.set_gpr(4,0);expected.set_gpr(5,480);expected.set_gpr(6,272);
        expected.set_gpr(16,global);expected.set_gpr(17,512);expected.set_gpr(18,480);expected.set_gpr(19,272);expected.set_gpr(20,0x88000);expected.set_gpr(21,3);
        expected.set_gpr(29,display_frame);expected.set_gpr(31,0x08a0efc4);save(0x08a2f6a0);
#ifdef FF4_DISPLAY_MODE_PEER_PROBE
        peer_wait=true;expected.set_gpr(2,0);expected.pc=expected.gpr[31];
#endif
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pc==0x08a0f450){active=true;require(owner && display && interrupts_enabled && interrupts_enabled() &&
            display->mode==DisplayModeServices::Mode{0,480,272} && !display->pending,"actual enabled worker and retained LCD state");
            initial_requests=display->requests;initial_completions=display->completions;initial_refused=display->refused;}
        if(!active)return;
        if(pc!=0x08a0f450 && pc!=0x0891e7e4 && pc!=0x08a0f0f0 && pc!=0x08a0f578 && pc!=0x08a0ef4c && pc!=0x08a2f6a0)return;
        if(seen<boundaries.size() && (!ThreadServices::same_context(cpu,boundaries[seen].cpu) || rt.memory().bytes()!=boundaries[seen].ram)){
            const auto &wanted=boundaries[seen];std::cerr<<"Buffer boundary "<<std::dec<<seen<<" pc="<<std::hex<<pc<<" expected="<<wanted.cpu.pc<<"\n";
            for(unsigned r=0;r<32;++r){if(cpu.gpr[r]!=wanted.cpu.gpr[r])std::cerr<<"gpr"<<std::dec<<r<<std::hex<<" got="<<cpu.gpr[r]<<" expected="<<wanted.cpu.gpr[r]<<"\n";if(cpu.fpr_bits(r)!=wanted.cpu.fpr_bits(r))std::cerr<<"fpr"<<std::dec<<r<<std::hex<<" got="<<cpu.fpr_bits(r)<<" expected="<<wanted.cpu.fpr_bits(r)<<"\n";}
            unsigned differences=0;for(unsigned at=0;at<ram.size() && differences<12;++at)if(rt.memory().bytes()[at]!=wanted.ram[at]){std::cerr<<"RAM "<<std::hex<<psprecomp::GuestMemory::kPhysicalBase+at<<" got="<<unsigned(rt.memory().bytes()[at])<<" expected="<<unsigned(wanted.ram[at])<<"\n";++differences;}
        }
        require(seen<boundaries.size() && pc==boundaries[seen].cpu.pc && ThreadServices::same_context(cpu,boundaries[seen].cpu) &&
            rt.memory().bytes()==boundaries[seen].ram && rt.memory().vram_bytes()==vram,"original setter/configuration/display entry order and full CPU/RAM/VRAM");++seen;
        if(pc==0x08a2f6a0){require(!pending && owner->virtual_us==50050 && owner->current_id()==0x109 && owner->ready_queue==std::deque<unsigned>{0x100} && owner->ready_id==0x100,"actual ready Main peer at repeated display request");pending=true;}
    }
    void post_import(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu){
        require(active && pending && !results && ThreadServices::same_context(cpu,expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram &&
            display->mode==DisplayModeServices::Mode{0,480,272} && display->completions==initial_completions && !owner->pending_idle_delay && interrupts_enabled(),"actual stopping display result full CPU/RAM/VRAM and retained mode");
        if(peer_wait){
            require(rt.stop_reason()=="Thread wait switch pending" && display->requests==initial_requests+1 && display->refused==initial_refused &&
                display->pending==DisplayModeServices::Wait{0x109,0x08a0efc4,66734} && owner->pending_handoff && owner->pending_handoff->from==0x109 && owner->pending_handoff->to==0x100 &&
                owner->pending_handoff->wait==ThreadServices::WaitKind::delay && !owner->pending_handoff->resource && owner->pending_handoff->deadline==66734 &&
                owner->virtual_us==50050 && owner->current_id()==0x109 && owner->ready_queue==std::deque<unsigned>{0x100} && !owner->threads.at(0x109).delay_until &&
                ThreadServices::same_context(owner->threads.at(0x109).context,expected),"actual ready-peer wait staged with exact saved owner/deadline, no switch/time advance/completion");
        }else require(rt.stop_reason()=="Display mode vblank scheduling unavailable" && display->requests==initial_requests && display->refused==initial_refused+1 &&
            !display->pending && !owner->pending_handoff,"idle-only service atomic ready-peer refusal");
        pending=false;++results;
    }
    void verify(psprecomp::Runtime &rt){
        // Stopping HLE calls deliberately skip Runtime's post-import hook.
        // Validate their final result only after the native frames unwind.
        if(pending && !results && seen==boundaries.size())post_import(rt,rt.cpu());
        require(seen==boundaries.size() && results==1 && !pending && rt.stop_reason()==(peer_wait?"Thread wait switch pending":"Display mode vblank scheduling unavailable") &&
            ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"original cursor/draw/display prefix and real unsupported scheduling boundary");
        std::cout<<"Original cursor setter committed context4 position; original draw-buffer setup wrote three more RAM commands, retained depth110000/stride512 and entered display configuration; ";
        if(peer_wait)std::cout<<"repeated LCD mode request staged real wait until66734 and pending Main handoff at50050; no early switch/time advance/completion; ";
        else std::cout<<"repeated LCD mode request correctly refused by idle-only service with Main ready; ";
        std::cout<<"full CPU/RAM/VRAM passed, no pixels\n";
    }
};
}
