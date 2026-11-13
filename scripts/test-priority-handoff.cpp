#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *reason) { if (!b) throw std::runtime_error(reason); }
static bool parent_frame_live=false,child_ran=false,continuation_ran=false;
static psprecomp::AllegrexContext expected_parent;
static void native_parent(psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
    parent_frame_live=true;
    ctx.gpr[4]=0x102; ctx.gpr[5]=0; ctx.gpr[6]=0; ctx.gpr[31]=0x08830004;
    expected_parent=ctx; expected_parent.gpr[2]=0; expected_parent.pc=ctx.gpr[31];
    // Model the reviewed generated import wrapper: its native caller must
    // unwind before the scheduler can load another PSP register context.
    ctx.pc=0x08840000;
    const auto caller=psprecomp::capture_runtime_execution_context();
    rt.invoke_import("ThreadManForUser",0xf475845d,ctx);
    check(rt.stop_reason()=="Priority handoff pending" && psprecomp::runtime_thread_uid()==0x100 &&
        psprecomp::runtime_execution_context_matches(caller) && !child_ran,"switch inside native parent frame");
    parent_frame_live=false;
}
static void native_child(psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
    check(!parent_frame_live && !continuation_ran && psprecomp::runtime_thread_uid()==0x102,"unsafe child dispatch");
    check(ctx.gpr[4]==0 && ctx.gpr[5]==0 && rt.memory().load32(ctx.gpr[26]+0xc0)==0x102,"child TLS/arguments");
    child_ran=true; ctx.gpr[16]=0xdead; ctx.set_fpr_bits(0,0x7fc01234);
    ctx.vfpu[127]=std::bit_cast<float>(0x7fc05678u);
    rt.stop("synthetic child checkpoint");
}
struct Fixture {
    bool interrupts=true;
    ff4::ThreadServices threads;
    psprecomp::Runtime rt;
    Fixture() {
        threads.allow_user_workers=true; threads.allow_priority_handoff=true;
        threads.can_handoff=[this]{return interrupts;}; threads.bind(rt); threads.bind_start(rt);
        rt.memory().store32(0x08810000,0x00636261);
        auto create=[&](std::uint32_t priority,std::uint32_t size) {
            auto &cpu=rt.cpu(); cpu.gpr[4]=0x08810000; cpu.gpr[5]=0x08820000+4*(threads.next_id-0x100);
            cpu.gpr[6]=priority; cpu.gpr[7]=size; cpu.gpr[8]=0; cpu.gpr[9]=0; cpu.gpr[28]=0x1234;
            rt.invoke_import("ThreadManForUser",0x446d8de6,cpu);
        };
        create(0x20,0xa000); start(0x100);
        check(threads.activate_bootstrap(0x100),"bootstrap activation");
        psprecomp::set_runtime_thread_identity(0x100,"parent");
        create(0x6f,0x2800); start(0x101); create(0x18,0x8000);
        auto &cpu=rt.cpu(); cpu={};
        for (unsigned i=1;i<32;++i) cpu.gpr[i]=0x12340000+i;
        cpu.gpr[26]=threads.threads.at(0x100).context.gpr[26];
        cpu.gpr[29]=threads.threads.at(0x100).context.gpr[29]; cpu.gpr[28]=0x1234;
        cpu.hi=0x10203040; cpu.lo=0x50607080; cpu.fcr31=0xe00;
        for (unsigned i=0;i<32;++i) cpu.set_fpr_bits(i,0x7fc00000+i);
        for (unsigned i=0;i<128;++i) cpu.vfpu[i]=std::bit_cast<float>(0x7fc01000u+i);
        for (unsigned i=0;i<16;++i) cpu.vfpu_ctrl[i]=0x1200+i;
        rt.register_function(0x08830000,&native_parent,"synthetic_parent");
        rt.register_function(0x08830004,
            [](psprecomp::Runtime &rt,psprecomp::AllegrexContext &){continuation_ran=true; rt.stop("unexpected parent continuation");},
            "synthetic_continuation");
        rt.register_function(0x08820008,&native_child,"synthetic_child");
    }
    void start(std::uint32_t id) {
        auto &cpu=rt.cpu(); cpu.gpr[4]=id; cpu.gpr[5]=0; cpu.gpr[6]=0;
        rt.invoke_import("ThreadManForUser",0xf475845d,cpu);
    }
};
int main() {
    {
        Fixture f; const auto background=f.threads.threads.at(0x101).context;
        check(!f.threads.complete_handoff(f.rt),"handoff without request");
        f.rt.run(0x08830000,20);
        check(!parent_frame_live && !child_ran && f.threads.pending_handoff &&
            f.threads.pending_handoff->from==0x100 && f.threads.pending_handoff->to==0x102 &&
            f.threads.threads.at(0x100).running && f.threads.threads.at(0x102).ready &&
            !f.threads.threads.at(0x102).running,"deferred request state");
        check(ff4::ThreadServices::same_context(f.rt.cpu(),expected_parent) &&
            ff4::ThreadServices::same_context(f.threads.threads.at(0x100).context,expected_parent),"saved parent continuation");
        // Defensive rejection cannot change either thread; a restored checkpoint
        // can then complete. NaN FP/VFPU payloads must compare by bits.
        f.rt.cpu().set_fpr_bits(31,0x7fc0abcd);
        check(!f.threads.complete_handoff(f.rt) && f.threads.completed_handoffs==0,"modified parent rejection");
        f.rt.cpu()=expected_parent; f.interrupts=false;
        check(!f.threads.complete_handoff(f.rt) && f.threads.threads.at(0x100).running,"disabled interrupt handoff rejection");
        f.interrupts=true;
        const auto token=psprecomp::capture_runtime_execution_context();
        check(f.threads.complete_handoff(f.rt) && !f.threads.pending_handoff && f.threads.completed_handoffs==1 &&
            !psprecomp::runtime_execution_context_matches(token),"handoff/generation transition");
        check(!f.threads.threads.at(0x100).running && f.threads.threads.at(0x100).ready &&
            f.threads.threads.at(0x102).running && !f.threads.threads.at(0x102).ready &&
            f.threads.ready_queue==std::deque<std::uint32_t>{0x101,0x100},"handoff queue states");
        check(ff4::ThreadServices::same_context(f.rt.cpu(),f.threads.threads.at(0x102).context),"loaded child context");
        check(!f.threads.complete_handoff(f.rt),"handoff must be consumed once");
        f.rt.run(f.rt.cpu().pc,20);
        check(child_ran && !continuation_ran && !parent_frame_live &&
            f.rt.stop_reason()=="synthetic child checkpoint","child runs only after unwind");
        const auto &parent=f.threads.threads.at(0x100).context;
        check(parent.gpr==expected_parent.gpr && parent.pc==0x08830004 && parent.hi==expected_parent.hi &&
            parent.lo==expected_parent.lo && parent.fcr31==expected_parent.fcr31 && parent.vfpu_ctrl==expected_parent.vfpu_ctrl,
            "parent integer/control registers preserved");
        for (unsigned i=0;i<32;++i) check(parent.fpr_bits(i)==0x7fc00000+i,"parent FPR payload changed");
        for (unsigned i=0;i<128;++i)
            check(std::bit_cast<std::uint32_t>(parent.vfpu[i])==0x7fc01000u+i,"parent VFPU payload changed");
        check(ff4::ThreadServices::same_context(f.threads.threads.at(0x101).context,background),"unselected ready context changed");
    }
    {
        Fixture f; f.interrupts=false; f.rt.cpu().gpr[2]=0xfeed; f.rt.cpu().gpr[31]=0x08830004;
        f.start(0x102);
        check(f.rt.stopped() && f.rt.cpu().gpr[2]==0xfeed && !f.threads.pending_handoff &&
            !f.threads.threads.at(0x102).ready && f.threads.threads.at(0x102).context.pc==0,"IRQ-disabled start must stop before mutation");
    }
    {
        Fixture f; f.rt.cpu().gpr[2]=0xfeed; f.rt.cpu().gpr[31]=0x08830001;
        f.start(0x102);
        check(f.rt.stopped() && f.rt.cpu().gpr[2]==0xfeed && !f.threads.pending_handoff &&
            !f.threads.threads.at(0x102).ready && f.threads.threads.at(0x102).context.pc==0,"invalid continuation must stop before mutation");
    }
    std::cout << "Priority handoff unwind, continuation, queues, IRQ guards and full FP/VFPU context preservation tests passed\n";
}
