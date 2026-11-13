#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *message) { if (!b) throw std::runtime_error(message); }
struct Fixture {
    ff4::ThreadServices threads;
    psprecomp::Runtime rt;
    static constexpr std::uint32_t source=0x08818000,entry=0x08820000;
    Fixture(std::uint32_t priority=0x21) {
        threads.allow_user_workers=true; threads.allow_start_arguments=true;
        threads.allow_priority_handoff=true; threads.can_handoff=[]{return true;};
        threads.bind(rt); threads.bind_start(rt);
        rt.memory().store32(source,0x00636261);
        create(0x20); start(0x100,0,0);
        check(threads.activate_bootstrap(0x100),"bootstrap activation");
        rt.cpu()=threads.threads.at(0x100).context;
        create(priority); rt.cpu()=threads.threads.at(0x100).context;
    }
    void create(std::uint32_t priority) {
        auto &c=rt.cpu(); c.gpr[4]=source; c.gpr[5]=entry; c.gpr[6]=priority;
        c.gpr[7]=0x1000; c.gpr[8]=0; c.gpr[9]=0;
        rt.invoke_import("ThreadManForUser",0x446d8de6,c);
    }
    void start(std::uint32_t id,std::uint32_t size,std::uint32_t pointer) {
        auto &c=rt.cpu(); c.gpr[4]=id; c.gpr[5]=size; c.gpr[6]=pointer; c.gpr[2]=0xfeed;
        rt.invoke_import("ThreadManForUser",0xf475845d,c);
    }
};
int main() {
    for (unsigned length:{1u,4u,16u,29u}) {
        Fixture f;
        for (unsigned i=0;i<length;++i) f.rt.memory().store8(f.source+i,0x40+i);
        f.start(0x101,length,f.source);
        const auto &child=f.threads.threads.at(0x101); const auto &c=child.context;
        const auto k0=child.stack_base+child.stack_size-256,aligned=(length+15)&~15u;
        check(!f.rt.stopped() && f.rt.cpu().gpr[2]==0 && child.ready && !child.running &&
              f.threads.ready_queue==std::deque<std::uint32_t>{0x101},"argument start readiness");
        check(c.gpr[4]==length && c.gpr[5]==k0-aligned && c.gpr[29]==k0-aligned-64 &&
              c.gpr[30]==c.gpr[29] && c.gpr[31]==c.gpr[29] && !(c.gpr[29]&15),"argument register/frame layout");
        for (unsigned i=0;i<length;++i) {
            check(f.rt.memory().load8(c.gpr[5]+i)==0x40+i,"argument content");
            f.rt.memory().store8(f.source+i,0xee);
            check(f.rt.memory().load8(c.gpr[5]+i)==0x40+i,"child must own an independent copy");
        }
        for (unsigned i=length;i<aligned;++i) check(f.rt.memory().load8(c.gpr[5]+i)==0xff,"alignment padding");
        check(f.rt.memory().load32(k0+0xc0)==0x101 && f.rt.memory().load32(k0+0xc8)==child.stack_base &&
              f.rt.memory().load32(child.stack_base)==0x101 && f.threads.argument_starts==1 &&
              f.threads.argument_bytes==length,"TLS/bottom metadata and counters");
        static bool executed; executed=false;
        static unsigned expected_length; expected_length=length;
        f.rt.register_function(f.entry,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
            check(ctx.gpr[4]==expected_length && rt.memory().load8(ctx.gpr[5])==0x40,"child entry arguments");
            executed=true; rt.stop("Synthetic argument consumer executed");
        },"synthetic_argument_consumer");
        f.rt.cpu()=c; f.rt.run(f.entry,1);
        check(executed && f.rt.stop_reason()=="Synthetic argument consumer executed","entry consumption");
    }
    {
        Fixture f; const auto &child=f.threads.threads.at(0x101);
        const auto alias=child.stack_base+0x200; f.rt.memory().store32(alias,0x12345678);
        f.start(0x101,4,alias);
        check(!f.rt.stopped() && f.rt.memory().load32(child.context.gpr[5])==0x12345678 &&
              f.rt.memory().load32(alias)==0xffffffff,"source snapshot before child reset");
    }
    for (unsigned refusal=0;refusal<7;++refusal) {
        Fixture f; const auto &child=f.threads.threads.at(0x101);
        std::vector<std::uint8_t> before(child.stack_size),after(child.stack_size);
        f.rt.memory().copy_out(child.stack_base,before); const auto context=child.context;
        auto size=4u,pointer=f.source;
        if (refusal==0) size=0;
        if (refusal==1) pointer=0;
        if (refusal==2) size=0x80000000;
        if (refusal==3) pointer=0x09ffffff;
        if (refusal==4) pointer=0x88818000;
        if (refusal==5) size=0x10000;
        if (refusal==6) { f.threads.allow_priority_handoff=false; f.threads.threads.at(0x101).priority=0x18; }
        f.start(0x101,size,pointer); f.rt.memory().copy_out(child.stack_base,after);
        check(f.rt.stopped() && f.rt.cpu().gpr[2]==0xfeed && before==after && !child.ready &&
              ff4::ThreadServices::same_context(child.context,context) && f.threads.ready_queue.empty() &&
              !f.threads.pending_handoff && f.threads.argument_starts==0 && f.threads.argument_bytes==0,
              "argument/preemption refusal mutated dormant state");
    }
    {
        Fixture f(0x18); static bool native_frame,consumed; native_frame=false; consumed=false;
        f.rt.register_function(0x08821000,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
            native_frame=true; ctx.gpr[31]=0x08821004;
            ctx.gpr[4]=0x101; ctx.gpr[5]=4; ctx.gpr[6]=Fixture::source;
            rt.invoke_import("ThreadManForUser",0xf475845d,ctx); native_frame=false;
        },"synthetic_argument_parent");
        f.rt.register_function(f.entry,[](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
            check(!native_frame && ctx.gpr[4]==4 && rt.memory().load32(ctx.gpr[5])==0x00636261,"handoff argument consumer");
            consumed=true; rt.stop("Argument handoff executed");
        },"synthetic_argument_handoff_child");
        f.rt.run(0x08821000,1);
        check(f.rt.stop_reason()=="Priority handoff pending" && !native_frame &&
              f.threads.complete_handoff(f.rt),"argument handoff after unwind");
        f.rt.run(f.entry,1);
        check(consumed && f.threads.threads.at(0x100).context.pc==0x08821004 &&
              f.threads.threads.at(0x100).context.gpr[2]==0,"parent continuation saved after argument copy");
    }
    std::cout << "Thread argument alignment, owned copies, alias snapshot, native entry/handoff and refusal rollback tests passed\n";
}
