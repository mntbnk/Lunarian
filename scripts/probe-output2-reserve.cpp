#include "output2-channel.hpp"
#include "manager-checks.hpp"
#include "psprecomp/elf32.hpp"
#include "thread-services.hpp"
#include "lwmutex-services.hpp"
#include "sas-core-services.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
namespace psprecomp {void register_generated_functions(Runtime &);}
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
int main(int argc,char **argv){try{
    check(argc==3,"usage: probe-output2-reserve elf private-checked-boot-ram");psprecomp::Runtime rt;
    const auto image=psprecomp::Elf32Image::from_file(argv[1]);const auto reloc=image.load_and_relocate(rt.memory());check(!reloc.invalid&&!reloc.unsupported,"ELF relocation failed");
    std::ifstream input(argv[2],std::ios::binary);check(bool(input),"Checked boot RAM missing");const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)),{});
    check(bytes.size()==rt.memory().size(),"Unexpected boot RAM size");rt.memory().copy_in(psprecomp::GuestMemory::kPhysicalBase,bytes);
    const auto heap=rt.memory().load32(0x08aca1d8),size=rt.memory().load32(heap+4);const auto partition=ff4::inspect_manager(rt,heap,size);
    check(partition.blocks.size()==101&&partition.used==57872,"Unreviewed boot heap context");
    const auto manager=rt.memory().load32(0x08aca178);
    check(std::any_of(partition.blocks.begin(),partition.blocks.end(),[&](const auto &b){return b.used&&b.header+16==manager&&b.size==0x8bf0;}),"Manager not allocated by boot");
    check(rt.memory().load32(manager)==512&&rt.memory().load32(manager+4)==2048,"Unexpected actual manager configuration");
    psprecomp::register_generated_functions(rt);auto &cpu=rt.cpu();const auto module=image.find_module_info(rt.memory());check(bool(module),"Module info missing");
    // Fresh modeled worker; captured game heap/old stacks stay reserved, not
    // reinterpreted as a restored scheduler or mutex registry.
    ff4::ThreadServices threads;threads.next_id=0x180;threads.allow_user_workers=true;threads.allow_vfpu_threads=true;
    threads.memory=ff4::UserMemory{0x08804000,0x0a000000};
    check(threads.memory.reserve(0x08804000,0x09f0a000-0x08804000,"captured ELF/game arena")&&threads.memory.reserve(0x09fac000,0x54000,"captured stacks/root"),"Captured arena reservations failed");
    constexpr unsigned name=0x09f0b000,returned=0x09ffe200;
    check(threads.memory.reserve(name,256,"SDK probe name"),"Probe name overlaps reserved memory");
    const std::array<std::uint8_t,13> text{'O','u','t','p','u','t',' ','s','e','t','u','p',0};rt.memory().copy_in(name,text);
    threads.bind(rt);threads.bind_start(rt);psprecomp::set_runtime_thread_identity(0,"output setup bootstrap");cpu.set_gpr(28,module->gp);
    rt.register_function(returned,[](auto &r,auto &){r.stop("Output setup probe returned");},"output_setup_probe_return");
    auto call=[&](unsigned pc,std::initializer_list<unsigned> args){unsigned reg=4;for(auto value:args)cpu.set_gpr(reg++,value);cpu.set_gpr(29,0x09fff000);cpu.set_gpr(31,returned);rt.run(pc,1000);check(rt.stop_reason()=="Output setup probe returned","Modeled worker setup failed");};
    call(0x08a2f7d0,{name,0x0892c4ec,0x20,0x4000,0x4000,0});const auto thread=cpu.gpr[2];call(0x08a2f798,{thread,0,0});check(threads.activate_bootstrap(thread),"Worker activation failed");
    cpu=threads.threads.at(thread).context;psprecomp::set_runtime_thread_identity(thread,threads.threads.at(thread).name);
    cpu.set_gpr(4,manager);cpu.set_gpr(16,0x12340010);cpu.set_gpr(31,returned);
    const auto initial=cpu;auto expected=rt.memory().bytes();const auto counter=rt.memory().load32(0x08aca17c),frame=initial.gpr[29]-16;
    auto put=[&](unsigned address,unsigned value){for(unsigned i=0;i<4;++i)expected[address-psprecomp::GuestMemory::kPhysicalBase+i]=(value>>(8*i))&255;};
    put(frame,initial.gpr[16]);put(frame+4,initial.gpr[31]);put(0x08aca17c,counter+1);
    ff4::Output2Channel channel(rt.memory());rt.run(0x0892c4ec,1000);
    check(rt.stop_reason()=="Missing HLE import sceAudio::0x01562BA3"&&cpu.pc==0x08a2f530&&cpu.gpr[4]==512&&cpu.gpr[31]==0x0892c514,"Native reserve request differs");
    check(rt.memory().bytes()==expected&&!channel.view().reserved,"Unbound reserve published channel or extra RAM writes");const auto boundary=cpu;
    unsigned calls=0;rt.register_hle("sceAudio",0x01562ba3,[&](auto &,auto &ctx){++calls;ctx.set_gpr(2,channel.reserve(ctx.gpr[4]));});
    rt.run(cpu.pc,1000);
    check(calls==1&&channel.view().reserved&&channel.view().queued==0&&!channel.view().wait,"Actual reservation not committed correctly");
    const auto sdk_frame=frame-32;
    put(sdk_frame,manager);put(sdk_frame+4,boundary.gpr[17]);put(sdk_frame+8,boundary.gpr[18]);put(sdk_frame+12,boundary.gpr[19]);put(sdk_frame+16,0x0892c520);
    check(rt.stop_reason()=="Missing HLE import ThreadManForUser::0x19CFF145"&&cpu.pc==0x08a2f848&&cpu.gpr[31]==0x08a1e988&&cpu.gpr[29]==sdk_frame,"SDK did not expose actual mutex creation requirement");
    check(cpu.gpr[4]==0x08af6dc8&&cpu.gpr[5]==0x08ab447c&&cpu.gpr[6]==0&&cpu.gpr[7]==0&&cpu.gpr[8]==0&&rt.memory().bytes()==expected,"SDK mutex ABI/RAM differs");
    ff4::LwMutexServices mutexes;mutexes.next_id=0x2100;mutexes.current_thread=[&]{return threads.current_id().value_or(0);};mutexes.bind(rt);
    ff4::SasCoreServices sas;sas.bind(rt);const auto create_boundary=cpu;const auto reserved_channel=channel.view();
    rt.run(cpu.pc,1000);
    for(unsigned off=0;off<32;off+=4)put(0x08af6dc8+off,off==16?0x2100:0);
    const auto sas_frame=sdk_frame-32;
    put(sas_frame,create_boundary.gpr[16]);put(sas_frame+4,512);put(sas_frame+8,20);put(sas_frame+12,0x08af0000);put(sas_frame+16,0x08a1e998);
    check(rt.stop_reason()=="SAS core guest layout unavailable"&&cpu.pc==0x08a2f340&&cpu.gpr[31]==0x08a27860&&cpu.gpr[29]==sas_frame,"SDK did not retain SAS layout gate");
    check(cpu.gpr[4]==0x08b08980&&cpu.gpr[5]==512&&cpu.gpr[6]==32&&cpu.gpr[7]==0&&cpu.gpr[8]==44100&&cpu.gpr[2]==0x80420000,"Native chained SAS arguments/result differ");
    auto sas_cpu=create_boundary;sas_cpu.pc=0x08a2f340;sas_cpu.set_gpr(2,0x80420000);sas_cpu.set_gpr(3,0x80420101);
    sas_cpu.set_gpr(4,0x08b08980);sas_cpu.set_gpr(5,512);sas_cpu.set_gpr(6,32);sas_cpu.set_gpr(7,0);sas_cpu.set_gpr(8,44100);
    sas_cpu.set_gpr(17,0x08b00000);sas_cpu.set_gpr(18,0x08b10000);sas_cpu.set_gpr(29,sas_frame);sas_cpu.set_gpr(31,0x08a27860);
    check(ff4::ThreadServices::same_context(cpu,sas_cpu),"SAS refusal changed CPU beyond native instructions");
    check(mutexes.creates==1&&mutexes.objects.size()==1&&mutexes.objects.at(0x2100).address==0x08af6dc8&&mutexes.objects.at(0x2100).attributes==0&&mutexes.objects.at(0x2100).name==rt.memory().read_c_string(0x08ab447c,128).substr(0,31),"SDK mutex registration differs");
    check(sas.state->cores.empty()&&!sas.state->layout&&rt.memory().load32(0x08af93f0)==0&&rt.memory().load32(0x08af182c)==0xffffffff&&rt.memory().bytes()==expected,"Missing SAS representation modified core, flags or unrelated RAM");
    check(channel.view()==reserved_channel&&mutexes.locks==0&&mutexes.unlocks==0,"SAS refusal altered queue or fabricated mutex use");
    check(threads.current_id()==thread&&threads.virtual_us==0&&!threads.pending_handoff&&!threads.pending_idle_delay&&!threads.pending_idle_sleep,"SDK setup fabricated scheduling/time");
    std::cout<<"Native Output2/SDK chain passed: actual manager, 512-frame reservation, real SDK mutex creation and guarded SAS layout refusal with exact full RAM\n";
    std::cout<<"Initializer did not return or set ready state; no output provider, scheduling, audio device or normal boot success claimed\n";
}catch(const std::exception &e){std::cerr<<"OUTPUT2 RESERVE FAILURE: "<<e.what()<<'\n';return 1;}}
