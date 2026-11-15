#include "atrac-idle-decode.hpp"
#include "psprecomp/elf32.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
namespace psprecomp {void register_generated_functions(Runtime &);}
using Adapter=ff4::AtracBufferInterface;
constexpr unsigned entry=0x0892b55c,source=0x09000000,work=0x09800000,ring=0x09810000;
constexpr unsigned object=0x09910000,config=0x09400000,name=0x09912000,ret=0x09ffe000;
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
static void put(std::vector<std::uint8_t> &b,unsigned a,unsigned v){for(unsigned i=0;i<4;++i)b.at(a-psprecomp::GuestMemory::kPhysicalBase+i)=(v>>(8*i))&255;}
static void same_ram(const psprecomp::GuestMemory &m,const std::vector<std::uint8_t> &b,const char *why){
    if(m.bytes()==b)return;
    for(unsigned i=0;i<b.size();++i)if(m.bytes()[i]!=b[i]){std::cerr<<why<<" first mismatch 0x"<<std::hex<<i+psprecomp::GuestMemory::kPhysicalBase<<std::dec<<'\n';break;}
    throw std::runtime_error(why);
}
static void load(psprecomp::Runtime &rt,const char *path){const auto image=psprecomp::Elf32Image::from_file(path);const auto stats=image.load_and_relocate(rt.memory());check(!stats.invalid&&!stats.unsupported,"ELF relocation failed");psprecomp::register_generated_functions(rt);}
struct Defaults {unsigned frames,stride;};
static Defaults constructor_prefix(const char *path){
    psprecomp::Runtime rt;load(rt,path);auto &cpu=rt.cpu();auto &mem=rt.memory();constexpr unsigned stack=0x09fff000,frame=stack-64;
    for(unsigned r=16;r<=23;++r)cpu.set_gpr(r,0x12340000+r);
    cpu.set_fpr_bits(20,0x7fc01234);cpu.set_gpr(4,config);cpu.set_gpr(29,stack);cpu.set_gpr(31,ret);
    std::vector<std::uint8_t> poison(0x8be8,0xa5);mem.copy_in(config,poison);auto expected=mem.bytes();
    put(expected,config,512);put(expected,config+4,2048);put(expected,frame+8,0);put(expected,frame+12,cpu.fpr_bits(20));
    for(unsigned r=16;r<=23;++r)put(expected,frame+16+(r-16)*4,cpu.gpr[r]);
    put(expected,frame+48,ret);rt.run(0x0892bf90,10000);
    check(rt.stop_reason()=="No recompiled function registered at 0x089319DC"&&cpu.pc==0x089319dc&&cpu.gpr[31]==0x0892bfdc,"Constructor must stop at genuine missing allocator-manager lock");
    same_ram(mem,expected,"Constructor prefix wrote beyond defaults/real prologue");
    std::cout<<"Actual manager constructor stored grain=512/stride=2048, then stopped at untranslated manager lock; initialization not completed\n";
    return {mem.load32(config),mem.load32(config+4)};
}
static void run(const char *path,const std::vector<std::uint8_t> &input,unsigned index,Defaults defaults){
    psprecomp::Runtime rt;load(rt,path);auto &mem=rt.memory();auto &cpu=rt.cpu();
    rt.register_function(ret,[](auto &r,auto &){r.stop("Default-grain caller returned");},"probe_return");
    ff4::ThreadServices threads;threads.allow_user_workers=true;threads.allow_wait_switches=true;threads.allow_vfpu_threads=true;
    threads.can_handoff=[]{return true;};threads.has_pending_callbacks=[](auto){return false;};threads.bind(rt);threads.bind_start(rt);
    psprecomp::set_runtime_thread_identity(0,"default-grain bootstrap");
    const auto module=psprecomp::Elf32Image::from_file(path).find_module_info(mem);check(bool(module),"Module info missing");cpu.set_gpr(28,module->gp);
    const std::array<std::uint8_t,14> text{'D','e','f','a','u','l','t',' ','A','T','R','A','C',0};mem.copy_in(name,text);
    auto invoke=[&](unsigned pc,std::initializer_list<unsigned> args){unsigned r=4;for(auto v:args)cpu.set_gpr(r++,v);cpu.set_gpr(29,0x09fff000);cpu.set_gpr(31,ret);rt.run(pc,10000);check(rt.stop_reason()=="Default-grain caller returned","Thread setup failed");};
    invoke(0x08a2f7d0,{name,entry,0x20,0x4000,0x4000,0});const auto id=cpu.gpr[2];invoke(0x08a2f798,{id,0,0});check(threads.activate_bootstrap(id),"Worker activation failed");cpu=threads.threads.at(id).context;
    psprecomp::set_runtime_thread_identity(id,threads.threads.at(id).name);const auto stack=cpu.gpr[29],frame=stack-64;
    mem.copy_in(source,input);Adapter adapter(mem);check(adapter.acquire(0x1000)==0&&adapter.load_complete(mem,0,source,input.size())==0,"Track preload failed");
    mem.zero(object,0x40);mem.store32(object+0x1c,ring);mem.store32(object+0x20,index);mem.store32(object+0x28,work);
    check(defaults.frames==512&&defaults.stride==2048,"Unreviewed manager defaults");
    mem.store32(config,defaults.frames);mem.store32(config+4,defaults.stride);mem.store32(0x08aca178,config);
    std::vector<std::uint8_t> poison(4096,0xa5);mem.copy_in(ring,poison);
    psprecomp::GuestMemory reference(mem.size());reference.copy_in(psprecomp::GuestMemory::kPhysicalBase,mem.bytes());Adapter oracle(reference);
    check(oracle.acquire(0x1000)==0&&oracle.load_complete(reference,0,source,input.size())==0,"Oracle preload failed");
    ff4::AtracIdleDecode driver(threads);driver.latency=[](auto)->std::optional<std::uint64_t>{return 400;};driver.latency_identity=[]()->std::optional<std::uint64_t>{return 17;};
    threads.virtual_us=100;threads.timer_serial=5;unsigned requests=0,last_frames=0,total_output=0;
    std::vector<std::uint8_t> stream,working(8192);mem.copy_out(work,working);
    rt.register_hle("sceAtrac3plus",0x6a8c3cd5,[&](auto &r,auto &c){++requests;check(c.gpr[4]==0&&c.gpr[5]==work&&c.gpr[6]==frame&&c.gpr[7]==frame+4&&c.gpr[8]==frame+8&&c.gpr[31]==0x0892b6c8,"Native refill call frame wrong");driver.request(r,adapter,0,Adapter::output_arguments(c));});
    for(unsigned call=0;call<2;++call){
        for(unsigned r=16;r<=23;++r)cpu.set_gpr(r,0x12340000+r);
        cpu.set_gpr(30,0x1234001e);for(unsigned r=0;r<32;++r)cpu.set_fpr_bits(r,0x7fc00000+r);
        for(unsigned r=0;r<128;++r)cpu.vfpu[r]=std::bit_cast<float>(0x7fc01000u+r);
        cpu.hi=0xabcdef01;cpu.lo=0x23456789;cpu.set_gpr(4,object);cpu.set_gpr(29,stack);cpu.set_gpr(31,ret);const auto initial=cpu;
        auto base=mem.bytes();put(base,frame,0);put(base,frame+4,0);put(base,frame+8,0);
        for(unsigned r=16;r<=23;++r)put(base,frame+12+(r-16)*4,initial.gpr[r]);
        put(base,frame+44,initial.gpr[30]);put(base,frame+48,ret);
        const unsigned destination=ring+((index+call)%2)*2048,old_requests=requests;const auto old_time=threads.virtual_us;
        unsigned events=0,local_frames=0,local_finish=0,local_remain=0;rt.run(entry,10000);
        while(driver.pending()){
            check(++events<=4&&rt.stop_reason()=="ATRAC exclusive idle decode pending"&&!threads.current_id(),"Native refill stalled or lacked exclusive wait");
            const auto position=oracle.position(0);check(adapter.position(0)==position&&position>=total_output&&position-total_output<=512,"Pending stream position wrong");const unsigned copied=position-total_output;
            auto pending=base;std::copy(working.begin(),working.end(),pending.begin()+work-psprecomp::GuestMemory::kPhysicalBase);
            check(stream.size()>=std::size_t(total_output+copied)*4,"Oracle stream lacks copied prefix");
            std::copy_n(stream.begin()+total_output*4,copied*4,pending.begin()+destination-psprecomp::GuestMemory::kPhysicalBase);
            put(pending,object+0x2c,0);put(pending,object+0x30,0);put(pending,frame,local_frames);put(pending,frame+4,local_finish);put(pending,frame+8,local_remain);
            same_ram(mem,pending,"Native partial-copy/refill pending RAM mismatch");check(cpu.gpr[19]==destination+copied*4&&cpu.gpr[18]==512-copied,"Native partial-copy registers mismatch");
            reference.copy_in(psprecomp::GuestMemory::kPhysicalBase,pending);check(oracle.decode_checked(reference,0,{work,frame,frame+4,frame+8})==0,"Unexpected EOF in default-grain source");
            local_frames=reference.load32(frame);local_finish=reference.load32(frame+4);local_remain=reference.load32(frame+8);last_frames=local_frames;
            reference.copy_out(work,working);stream.insert(stream.end(),working.begin(),working.begin()+local_frames*4);
            const auto boundary=cpu;check(driver.resume()&&threads.current_id()==id,"Native refill did not resume");auto resumed=boundary;resumed.set_gpr(2,0);resumed.pc=0x0892b6c8;
            check(ff4::ThreadServices::same_context(cpu,resumed)&&adapter.position(0)==oracle.position(0),"Refill completion changed saved CPU/cursor");same_ram(mem,reference.bytes(),"Refill completion PCM/metadata mismatch");rt.run(cpu.pc,10000);
        }
        check(rt.stop_reason()=="Default-grain caller returned"&&cpu.gpr[2]==1&&cpu.gpr[29]==stack&&cpu.gpr[31]==ret,"Default-grain caller did not return active");
        check(requests-old_requests==events&&threads.virtual_us==old_time+400*events,"Refill event count/time mismatch");
        auto expected=base;std::copy(working.begin(),working.end(),expected.begin()+work-psprecomp::GuestMemory::kPhysicalBase);
        check(stream.size()>=std::size_t(total_output+512)*4,"Oracle stream shorter than produced grain");
        std::copy_n(stream.begin()+total_output*4,2048,expected.begin()+destination-psprecomp::GuestMemory::kPhysicalBase);total_output+=512;
        const auto position=oracle.position(0);check(position>=total_output&&position>=last_frames&&total_output>=position-last_frames,"Oracle residual accounting outside frame");
        put(expected,object+0x24,call+1);put(expected,object+0x2c,total_output-(position-last_frames));put(expected,object+0x30,position-total_output);
        put(expected,frame,local_frames);put(expected,frame+4,local_finish);put(expected,frame+8,local_remain);same_ram(mem,expected,"Default-grain final ring/leftover/full RAM mismatch");
        for(unsigned r=16;r<=23;++r)check(cpu.gpr[r]==initial.gpr[r],"Refill damaged callee-saved GPR");
        check(cpu.gpr[30]==initial.gpr[30]&&cpu.gpr[28]==initial.gpr[28]&&cpu.hi==0&&cpu.lo==((index+call)%2)*2048,"Refill epilogue/HI/LO mismatch");
        auto ancillary=cpu;ancillary.gpr=initial.gpr;ancillary.pc=initial.pc;ancillary.hi=initial.hi;ancillary.lo=initial.lo;check(ff4::ThreadServices::same_context(ancillary,initial),"Refill damaged FPU/VFPU state");
        std::cout<<"Native default grain index="<<index<<" call="<<call<<" decode_events="<<events<<" output_frames=512 leftover="<<position-total_output<<'\n';
    }
    check(total_output==1024&&driver.requests==requests&&driver.completions==requests,"Default-grain totals mismatch");
}
int main(int argc,char **argv){try{check(argc==3,"usage: probe-atrac-default-grain elf private-sample");const auto defaults=constructor_prefix(argv[1]);std::ifstream file(argv[2],std::ios::binary);check(bool(file),"Private sample missing");const std::vector<std::uint8_t> input((std::istreambuf_iterator<char>(file)),{});
    run(argv[1],input,0,defaults);run(argv[1],input,1,defaults);std::cout<<"Constructor defaults and native 512-frame refill/copy paths passed; full manager initialization, outer caller and actual latency remain missing\n";
}catch(const std::exception &e){std::cerr<<"ATRAC DEFAULT GRAIN FAILURE: "<<e.what()<<'\n';return 1;}}
