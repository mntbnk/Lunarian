#include "thread-services.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char *reason) { if (!b) throw std::runtime_error(reason); }
struct Fixture {
    ff4::ThreadServices state;
    psprecomp::Runtime rt;
    psprecomp::AllegrexContext cpu{};
    Fixture() {
        state.allow_user_workers=true; state.bind(rt); state.bind_start(rt);
        rt.memory().store32(0x08810000,0x00636261);
        cpu.pc=0x08805000; cpu.gpr[29]=0x09ff0000; cpu.gpr[28]=0x1234;
    }
    std::uint32_t create(std::uint32_t priority,std::uint32_t size,std::uint32_t attr=0) {
        cpu.gpr[4]=0x08810000; cpu.gpr[5]=0x08820000; cpu.gpr[6]=priority;
        cpu.gpr[7]=size; cpu.gpr[8]=attr; cpu.gpr[9]=0;
        rt.invoke_import("ThreadManForUser",0x446d8de6,cpu); return cpu.gpr[2];
    }
    void start(std::uint32_t id) {
        cpu.gpr[4]=id; cpu.gpr[5]=0; cpu.gpr[6]=0;
        rt.invoke_import("ThreadManForUser",0xf475845d,cpu);
    }
    void bootstrap() {
        check(create(0x20,0xa000,0x80000000)==0x100,"bootstrap create");
        start(0x100);
        check(state.ready_id==0x100 && state.activate_bootstrap(0x100),"bootstrap activation");
        check(!state.ready_id && state.ready_queue.empty() && !state.activate_bootstrap(0x100),"consumed readiness");
        cpu.pc=0x08830000; cpu.gpr[29]=state.threads.at(0x100).context.gpr[29];
    }
};
int main() {
    {
        Fixture f,other; f.bootstrap();
        const auto root_base=f.state.threads.at(0x100).stack_base;
        for (unsigned i=0;i<64;++i) f.rt.memory().store8(root_base+0x200+i,0x5a);
        check(f.create(0x6f,0x2800)==0x101,"ordinary worker create");
        const auto &worker=f.state.threads.at(0x101);
        check(!worker.ready && !worker.running && worker.attributes==0 && worker.stack_base+worker.stack_size==root_base,
            "dormant worker/stack separation");
        check(f.rt.memory().load32(worker.stack_base)==0x101 && f.rt.memory().load32(worker.stack_base+4)==0xffffffff,
            "creation-time stack fill");
        f.cpu.gpr[4]=0x101; f.cpu.gpr[5]=0; f.cpu.gpr[6]=0; f.cpu.gpr[2]=0xfeed; f.cpu.gpr[16]=0xaabbccdd;
        const auto parent=f.cpu;
        f.rt.invoke_import("ThreadManForUser",0xf475845d,f.cpu);
        check(!f.rt.stopped() && f.cpu.gpr[2]==0 && worker.ready && !worker.running &&
            f.state.threads.at(0x100).running && f.state.ready_id==0x101,"lower priority must remain queued");
        for (unsigned i=0;i<32;++i) if (i!=2) check(f.cpu.gpr[i]==parent.gpr[i],"parent registers changed");
        check(f.cpu.pc==parent.pc && worker.context.pc==worker.entry && worker.context.gpr[28]==0x1234 &&
            worker.context.gpr[26]==worker.stack_base+worker.stack_size-0x100 &&
            worker.context.gpr[29]==worker.context.gpr[26]-64 && worker.context.gpr[30]==worker.context.gpr[29] &&
            worker.context.gpr[31]==worker.context.gpr[29] && worker.context.gpr[4]==0 && worker.context.gpr[5]==0 &&
            f.rt.has_function(worker.context.gpr[31]),"worker initial context/return trap");
        check(f.rt.memory().load32(worker.context.gpr[26]+0xc0)==0x101 &&
            f.rt.memory().load32(worker.context.gpr[26]+0xc8)==worker.stack_base,"worker metadata");
        for (unsigned i=0;i<64;++i) check(f.rt.memory().load8(root_base+0x200+i)==0x5a,"parent stack corrupted");
        check(f.create(0x20,0x1000)==0x102,"equal priority worker create"); f.start(0x102);
        check(!f.rt.stopped() && f.state.ready_queue==std::deque<std::uint32_t>{0x101,0x102} &&
            f.state.ready_id==0x101,"registration order/equal priority no immediate preemption");
        f.start(0x101);
        check(f.cpu.gpr[2]==0x800201a4 && f.state.ready_queue.size()==2,"repeat start");
        check(other.state.threads.empty() && other.state.ready_queue.empty(),"runtime isolation");
    }
    {
        Fixture f; f.bootstrap(); check(f.create(0x18,0x8000)==0x101,"higher priority create");
        const auto &worker=f.state.threads.at(0x101); const auto saved_context=worker.context;
        std::vector<std::uint8_t> before(worker.stack_size),after(worker.stack_size);
        f.rt.memory().copy_out(worker.stack_base,before); f.cpu.gpr[2]=0xfeed;
        f.start(0x101); f.rt.memory().copy_out(worker.stack_base,after);
        check(f.rt.stop_reason()=="Worker start requires priority handoff" && f.cpu.gpr[2]==0xfeed &&
            !worker.ready && !worker.running && f.state.ready_queue.empty() && !f.state.ready_id &&
            before==after && worker.context.pc==saved_context.pc,"preemption must stop before mutating worker");
        check(f.state.threads.at(0x100).running,"current thread must remain running on refusal");
    }
    {
        Fixture f; f.bootstrap(); f.create(0x6f,0x2800); const auto &worker=f.state.threads.at(0x101);
        f.cpu.gpr[4]=0x101; f.cpu.gpr[5]=4; f.cpu.gpr[6]=0x08810000; f.cpu.gpr[2]=0xfeed;
        f.rt.invoke_import("ThreadManForUser",0xf475845d,f.cpu);
        check(f.rt.stopped() && f.cpu.gpr[2]==0xfeed && !worker.ready && worker.context.pc==0,"unsupported arguments");
    }
    {
        Fixture f; f.state.allow_user_workers=false; f.create(0x20,0x2800);
        check(f.rt.stopped() && f.state.threads.empty() && f.state.memory.blocks.empty(),"legacy mode stays strict");
    }
    {
        Fixture f; f.create(0x20,0x2800,0x4000);
        check(f.rt.stopped() && f.state.threads.empty() && f.state.memory.blocks.empty(),"unreviewed attributes stay unsupported");
    }
    {
        Fixture f; f.state.next_id=0x1000; const auto top=f.state.stack_top; f.cpu.gpr[2]=0xfeed;
        check(f.create(0x20,0x2800)==0xfeed && f.rt.stopped() && f.state.threads.empty() &&
            f.state.memory.blocks.empty() && f.state.stack_top==top,"thread ID capacity must release reservation");
    }
    {
        Fixture f; f.create(0x20,0xa000,0x80000000); f.start(0x100);
        f.create(0x6f,0x2800); f.start(0x101);
        check(f.rt.stop_reason()=="Ambiguous worker start scheduling state" &&
            f.state.ready_queue==std::deque<std::uint32_t>{0x100} &&
            !f.state.threads.at(0x101).ready && f.state.threads.at(0x101).context.pc==0,
            "worker start before bootstrap activation must not succeed");
    }
    std::cout << "Worker creation, ready queue, priority refusal, stack/context, isolation and preservation tests passed\n";
}
