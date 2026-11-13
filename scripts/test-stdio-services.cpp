#include "stdio-services.hpp"
#include <iostream>
#include <iterator>
static void check(bool b) { if (!b) throw std::runtime_error("stdout regression"); }
int main(int argc,char **argv) {
    ff4::StdioServices sink;
    psprecomp::Runtime rt; sink.bind(rt);
    psprecomp::AllegrexContext c{};
    rt.invoke_import("StdioForUser",0xa6bab2e9,c); check(c.gpr[2]==1);
    std::vector<std::uint8_t> bytes{'A',0,'B',10}; rt.memory().copy_in(0x08810000,bytes);
    c.gpr[4]=1; c.gpr[5]=0x08810000; c.gpr[6]=4;
    rt.invoke_import("IoFileMgrForUser",0x42ec03ac,c);
    check(c.gpr[2]==4 && sink.output==bytes && !rt.stopped());
    rt.invoke_import("IoFileMgrForUser",0x42ec03ac,c);
    check(sink.output.size()==8 && sink.output[5]==0);
    c.gpr[6]=0; c.gpr[5]=0;
    rt.invoke_import("IoFileMgrForUser",0x42ec03ac,c);
    check(c.gpr[2]==0 && sink.output.size()==8);
    c.gpr[6]=4; c.gpr[5]=0x09fffffe;
    rt.invoke_import("IoFileMgrForUser",0x42ec03ac,c);
    check(rt.stopped() && sink.output.size()==8);
    for (const auto which:{0,1,2}) {
        ff4::StdioServices isolated; psprecomp::Runtime runtime; isolated.bind(runtime);
        psprecomp::AllegrexContext cpu{};
        cpu.gpr[4]=which==0?9:1; cpu.gpr[5]=0x08810000;
        cpu.gpr[6]=which==1?0xffffffff:which==2?isolated.capture_limit+1:1;
        runtime.invoke_import("IoFileMgrForUser",0x42ec03ac,cpu);
        check(runtime.stopped() && isolated.output.empty() && isolated.writes==0);
    }
    const auto directory=std::filesystem::absolute(argv[0]).parent_path();
    const auto capture=directory/"stdio-test.out";
    sink.save(capture);
    std::ifstream in(capture,std::ios::binary);
    const std::vector<std::uint8_t> persisted((std::istreambuf_iterator<char>(in)),{});
    check(persisted==sink.output);
    bool failed=false;
    try { sink.save(directory); } catch (const std::exception &) { failed=true; }
    check(failed);
    std::cout << "Stdout binary bytes, counts, persistence, sink failure and rejected-write checks passed\n";
}
