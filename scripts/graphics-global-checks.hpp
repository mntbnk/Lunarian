#pragma once
#include "display-framebuffer-services.hpp"
#include "controller-config-checks.hpp"
#include <cstring>
#include "graphics-pool-checks.hpp"
namespace ff4 {
struct GraphicsGlobalChecks {
    psprecomp::AllegrexContext entry,cleanup,reset,destroy,expected,resource_cpu,resource_cleanup_cpu,list_destroy_cpu;
    std::vector<std::uint8_t> entry_ram,ram,reset_ram,destroy_ram,vram;
    std::vector<unsigned> route;
    std::vector<unsigned> wanted{0x08907d5c,0x08907c88,0x08907c40,0x0891c370};
    std::vector<std::uint8_t> resource_ram,resource_cleanup_ram,list_destroy_ram;
    bool resource=false;
    ThreadServices &threads;DisplayFramebufferServices &framebuffer;
    unsigned imports=0;
    std::unique_ptr<GraphicsPoolChecks> pool;
    static void require(bool value,const char *why){if(!value)throw std::runtime_error(std::string("Graphics globals mismatch: ")+why);}
    GraphicsGlobalChecks(psprecomp::Runtime &rt,ThreadServices &scheduler,DisplayFramebufferServices &display,
        const psprecomp::AllegrexContext &cpu,const std::vector<std::uint8_t> &before):entry(cpu),entry_ram(before),ram(before),vram(rt.memory().vram_bytes()),threads(scheduler),framebuffer(display){
        auto load=[&](unsigned address){unsigned value=0;const auto at=address-psprecomp::GuestMemory::kPhysicalBase;
            require(at<=ram.size()-4,"prediction read range");std::memcpy(&value,ram.data()+at,4);return value;};
        auto word=[&](unsigned address,unsigned value){const auto at=address-psprecomp::GuestMemory::kPhysicalBase;
            require(at<=ram.size()-4,"prediction write range");std::memcpy(ram.data()+at,&value,4);};
        require(cpu.pc==0x08907d5c && !load(0x08ac9804) && !load(0x08ac97fc) && !load(0x08ac97f4) && !load(0x08ac9cb4),"actual empty prior graphics resources");
        const auto sp=cpu.gpr[29],high=load(0x08ac97e0),current=load(0x08ac97e4);
        word(sp-16,cpu.gpr[16]);word(sp-12,cpu.gpr[31]);
        cleanup=cpu;cleanup.set_gpr(29,sp-16);cleanup.set_gpr(31,0x08907d70);cleanup.pc=0x08907c88;
        for(unsigned r=16;r<=18;++r)word(sp-32+4*(r-16),cpu.gpr[r]);word(sp-20,0x08907d70);
        reset=cleanup;reset.set_gpr(4,0);for(unsigned r=16;r<=18;++r)reset.set_gpr(r,0x08ad0000);
        reset.set_gpr(29,sp-32);reset.set_gpr(31,0x08907d3c);reset.pc=0x08907c40;reset_ram=ram;
        for(const auto address:{0x08ac9800u,0x08ac9808u,0x08afe290u,0x08afe294u,0x08afe298u,0x08ac97e4u})word(address,0);
        if(high<current)word(0x08ac97e0,current);
        destroy=reset;destroy.set_gpr(4,current);destroy.set_gpr(5,0x08ad0000);destroy.set_gpr(6,0x08ad0000);destroy.set_gpr(7,unsigned(high<current));
        destroy.set_gpr(31,0x08907d44);destroy.pc=0x0891c370;destroy_ram=ram;
        word(sp-48,0x08ad0000);word(sp-44,0x08907d44);
        expected=cpu;expected.set_gpr(4,0);expected.set_gpr(5,0x08ad0000);expected.set_gpr(6,0x08ad0000);expected.set_gpr(7,unsigned(high<current));
        expected.set_gpr(29,sp-16);expected.set_gpr(31,0x08907d78);expected.pc=0x0890ef04;
        resource=rt.has_function(0x0890ef04);resource_cpu=expected;resource_ram=ram;
        if(resource){
            require(!load(0x08ac9b08),"actual empty resource list");
            wanted.insert(wanted.end(),{0x0890ef04,0x0890eed8,0x0892f690});
            const auto frame=resource_cpu.gpr[29]-32;
            for(unsigned r=16;r<=19;++r)word(frame+4*(r-16),resource_cpu.gpr[r]);word(frame+16,resource_cpu.gpr[31]);
            resource_cleanup_cpu=resource_cpu;resource_cleanup_cpu.set_gpr(29,frame);resource_cleanup_cpu.set_gpr(31,0x0890ef24);
            resource_cleanup_cpu.pc=0x0890eed8;resource_cleanup_ram=ram;
            word(frame-16,resource_cpu.gpr[16]);word(frame-12,0x0890ef24);
            list_destroy_cpu=resource_cleanup_cpu;list_destroy_cpu.set_gpr(4,0);list_destroy_cpu.set_gpr(16,0x08ad0000);
            list_destroy_cpu.set_gpr(29,frame-16);list_destroy_cpu.set_gpr(31,0x0890eef0);list_destroy_cpu.pc=0x0892f690;list_destroy_ram=ram;
            word(frame-32,0x08ad0000);word(frame-28,0x0890eef0);word(0x08ac9b08,0);
            expected=resource_cpu;expected.set_gpr(4,0x08ac9a28);expected.set_gpr(5,0x08a6b794);expected.set_gpr(6,0);
            expected.set_gpr(29,frame);expected.set_gpr(31,0x0890ef44);expected.pc=0x0890ea74;
        }
        if(rt.has_function(0x0890ea74)){require(resource,"complete pool profile");pool=std::make_unique<GraphicsPoolChecks>(rt,expected,ram);}
        if(pool && pool->allocator && pool->allocator->object){
            if(auto *phase=pool->allocator->object->command_phase()){
                phase->interrupts_enabled=[this]{return threads.can_handoff && threads.can_handoff();};
                if(phase->buffers){phase->buffers->owner=&threads;phase->buffers->display=framebuffer.mode;phase->buffers->interrupts_enabled=phase->interrupts_enabled;}
            }
        }
    }
    void observe(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu,unsigned pc){
        if(pool)pool->observe(rt,cpu,pc);
        if(std::find(wanted.begin(),wanted.end(),pc)==wanted.end())return;
        route.push_back(pc);require(route.size()<=wanted.size() && pc==wanted[route.size()-1],"original cleanup call order");
        if(pc==0x0890ef04 || pc==0x0890eed8 || pc==0x0892f690){
            const auto &prediction=pc==0x0890ef04?resource_cpu:(pc==0x0890eed8?resource_cleanup_cpu:list_destroy_cpu);
            const auto &image=pc==0x0890ef04?resource_ram:(pc==0x0890eed8?resource_cleanup_ram:list_destroy_ram);
            require(ThreadServices::same_context(cpu,prediction) && rt.memory().bytes()==image,"original resource initialization/empty-list cleanup full CPU/RAM");return;
        }
        const auto &prediction=pc==0x08907d5c?entry:(pc==0x08907c88?cleanup:(pc==0x08907c40?reset:destroy));
        const auto &image=pc==0x08907d5c?entry_ram:(pc==0x08907c88?entry_ram:(pc==0x08907c40?reset_ram:destroy_ram));
        if(pc==0x08907c88){auto frame=entry_ram;const auto base=psprecomp::GuestMemory::kPhysicalBase;
            std::memcpy(frame.data()+entry.gpr[29]-16-base,&entry.gpr[16],4);std::memcpy(frame.data()+entry.gpr[29]-12-base,&entry.gpr[31],4);
            require(ThreadServices::same_context(cpu,prediction) && rt.memory().bytes()==frame,"original outer prologue and cleanup entry CPU/RAM");
        }else require(ThreadServices::same_context(cpu,prediction) && rt.memory().bytes()==image,"original helper entry full CPU/RAM");
    }
    void post_import(psprecomp::Runtime &rt,psprecomp::AllegrexContext &cpu){if(pool && pool->post_import(rt,cpu))return;if(!route.empty())++imports;}
    void verify(psprecomp::Runtime &rt){
        require(route==wanted && !imports,"exact original route without invented service work");
        if(pool)pool->verify(rt);
        else require(rt.stop_reason()==(resource?"No recompiled function registered at 0x0890EA74":"No recompiled function registered at 0x0890EF04") &&
            ThreadServices::same_context(rt.cpu(),expected) && rt.memory().bytes()==ram && rt.memory().vram_bytes()==vram,"complete cleanup and next resource initializer CPU/RAM/VRAM");
        require(threads.virtual_us==50050 && threads.current_id()==0x109 && threads.ready_queue==std::deque<unsigned>{0x100} &&
            threads.threads.at(0x102).delay_until==66684 && framebuffer.state->current==DisplayFramebufferServices::Buffer{0x04088000,512,3} &&
            !framebuffer.state->pending && framebuffer.state->latches==1,"timers and latched buffer preserved");
        if(pool)return;
        std::cout<<"Original graphics globals followed empty-resource cleanup and reset counters/lists; ";
        if(resource)std::cout<<"original resource initializer destroyed its actual empty list and reached pool constructor0890EA74; ";
        else std::cout<<"next resource initializer0890EF04; ";
        std::cout<<"full CPU/RAM/VRAM passed; no free/allocation/GE work invented\n";
    }
};
}
