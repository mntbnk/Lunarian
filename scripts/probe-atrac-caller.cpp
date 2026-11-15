#include "atrac-idle-decode.hpp"
#include "psprecomp/elf32.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
namespace psprecomp {void register_generated_functions(Runtime &);}
using Adapter=ff4::AtracBufferInterface;
constexpr unsigned entry=0x0892b55c,source=0x09000000,work=0x09800000,ring=0x09810000;
constexpr unsigned object=0x09910000,config=0x09911000,name=0x09912000,temporary=0x09900000,ret=0x09ffe000;
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
static void put(std::vector<std::uint8_t> &ram,unsigned address,unsigned value){for(unsigned i=0;i<4;++i)ram.at(address-psprecomp::GuestMemory::kPhysicalBase+i)=(value>>(8*i))&255;}
static void same_ram(const psprecomp::GuestMemory &memory,const std::vector<std::uint8_t> &expected,const char *why){
    const auto &actual=memory.bytes();if(actual==expected)return;
    for(unsigned i=0;i<actual.size();++i)if(actual[i]!=expected[i]){std::cerr<<why<<" first difference at 0x"<<std::hex<<(i+psprecomp::GuestMemory::kPhysicalBase)<<" actual="<<unsigned(actual[i])<<" expected="<<unsigned(expected[i])<<std::dec<<'\n';break;}
    throw std::runtime_error(why);
}
static void run_case(const char *elf_path,const std::vector<std::uint8_t> &input,unsigned ring_index,bool eof){
    psprecomp::Runtime rt;auto &mem=rt.memory();auto &cpu=rt.cpu();
    const auto elf=psprecomp::Elf32Image::from_file(elf_path);const auto relocated=elf.load_and_relocate(mem);check(!relocated.invalid&&!relocated.unsupported,"ELF relocation failed");
    psprecomp::register_generated_functions(rt);rt.register_function(ret,[](auto &runtime,auto &){runtime.stop("Native ATRAC caller returned");},"probe_return");
    ff4::ThreadServices threads;threads.allow_user_workers=true;threads.allow_wait_switches=true;threads.allow_vfpu_threads=true;
    threads.can_handoff=[]{return true;};threads.has_pending_callbacks=[](auto){return false;};threads.bind(rt);threads.bind_start(rt);
    psprecomp::set_runtime_thread_identity(0,"caller probe bootstrap");
    const auto module=elf.find_module_info(mem);check(bool(module),"Missing module metadata");cpu.set_gpr(28,module->gp);
    const std::array<std::uint8_t,13> text{'A','T','R','A','C',' ','c','a','l','l','e','r',0};mem.copy_in(name,text);
    auto invoke=[&](unsigned pc,std::initializer_list<unsigned> args){unsigned r=4;for(auto value:args)cpu.set_gpr(r++,value);cpu.set_gpr(29,0x09fff000);cpu.set_gpr(31,ret);rt.run(pc,10000);check(rt.stop_reason()=="Native ATRAC caller returned","Thread model setup failed");};
    invoke(0x08a2f7d0,{name,entry,0x20,0x4000,0x4000,0});const auto id=cpu.gpr[2];invoke(0x08a2f798,{id,0,0});check(threads.activate_bootstrap(id),"Thread activation failed");
    cpu=threads.threads.at(id).context;psprecomp::set_runtime_thread_identity(id,threads.threads.at(id).name);const auto stack=cpu.gpr[29],frame=stack-64;
    mem.copy_in(source,input);Adapter adapter(mem);check(adapter.acquire(0x1000)==0&&adapter.load_complete(mem,0,source,input.size())==0,"Track preload failed");
    if(eof)while(adapter.next_frames(0))check(adapter.decode_checked(mem,0,{work,temporary,temporary+4,temporary+8})==0,"EOF setup failed");
    mem.zero(object,0x40);mem.store32(object+0x1c,ring);mem.store32(object+0x20,ring_index);mem.store32(object+0x28,work);mem.store32(object+0x38,0);
    mem.store32(config,64);mem.store32(config+4,256);mem.store32(0x08aca178,config);
    std::array<std::uint8_t,512> poison;poison.fill(0xa5);mem.copy_in(ring,poison);
    ff4::AtracIdleDecode driver(threads);driver.latency=[](auto)->std::optional<std::uint64_t>{return 400;};driver.latency_identity=[]()->std::optional<std::uint64_t>{return 17;};
    threads.virtual_us=100;threads.timer_serial=5;unsigned decodes=0;
    rt.register_hle("sceAtrac3plus",0x6a8c3cd5,[&](auto &runtime,auto &context){
        ++decodes;check(context.gpr[4]==0&&context.gpr[5]==work&&context.gpr[6]==frame&&context.gpr[7]==frame+4&&context.gpr[8]==frame+8&&context.gpr[31]==0x0892b6c8,"Actual caller decode argument/return frame mismatch");
        driver.request(runtime,adapter,context.gpr[4],Adapter::output_arguments(context));
    });
    const unsigned calls=eof?1:3;
    for(unsigned call=0;call<calls;++call){
        for(unsigned r=16;r<=23;++r)cpu.set_gpr(r,0x12340000+r);
        cpu.set_gpr(30,0x1234001e);
        for(unsigned r=0;r<32;++r)cpu.set_fpr_bits(r,0x7fc00000+r);
        for(unsigned r=0;r<128;++r)cpu.vfpu[r]=std::bit_cast<float>(0x7fc01000u+r);
        cpu.hi=0xabcdef01;cpu.lo=0x23456789;cpu.set_gpr(4,object);cpu.set_gpr(29,stack);cpu.set_gpr(31,ret);
        const auto initial=cpu;const auto previous_cursor=mem.load32(object+0x2c),previous_available=mem.load32(object+0x30),budget=mem.load32(object+0x24);
        const auto old_position=adapter.position(0),old_decodes=decodes;const auto old_time=threads.virtual_us;
        auto expected=mem.bytes();put(expected,frame,0);put(expected,frame+4,0);put(expected,frame+8,0);
        for(unsigned r=16;r<=23;++r)put(expected,frame+12+(r-16)*4,initial.gpr[r]);
        put(expected,frame+44,initial.gpr[30]);put(expected,frame+48,ret);
        rt.run(entry,10000);
        if(call==0){
            check(rt.stop_reason()=="ATRAC exclusive idle decode pending"&&driver.pending()&&decodes==old_decodes+1&&!threads.current_id()&&adapter.position(0)==old_position&&threads.virtual_us==old_time,"Native caller did not freeze at real decode import");
            same_ram(mem,expected,"Native caller pending RAM/stack mismatch");
            psprecomp::GuestMemory oracle_ram(mem.size());oracle_ram.copy_in(psprecomp::GuestMemory::kPhysicalBase,expected);Adapter oracle(oracle_ram);
            check(oracle.acquire(0x1000)==0&&oracle.load_complete(oracle_ram,0,source,input.size())==0,"Oracle preload failed");
            if(eof){while(oracle.next_frames(0))check(oracle.decode_checked(oracle_ram,0,{work,temporary,temporary+4,temporary+8})==0,"Oracle EOF drain failed");oracle_ram.copy_in(psprecomp::GuestMemory::kPhysicalBase,expected);}
            const auto result=oracle.decode_checked(oracle_ram,0,{work,frame,frame+4,frame+8});expected=oracle_ram.bytes();const auto boundary=cpu;
            check(driver.resume()&&threads.current_id()==id&&threads.virtual_us==old_time+400&&cpu.pc==0x0892b6c8,"Native caller event resume failed");
            auto resumed=boundary;resumed.set_gpr(2,result);resumed.pc=0x0892b6c8;check(ff4::ThreadServices::same_context(cpu,resumed)&&adapter.position(0)==oracle.position(0),"Resume damaged saved CPU/cursor");
            same_ram(mem,expected,"Native caller completed PCM/metadata mismatch");rt.run(cpu.pc,10000);
        }else check(!driver.pending()&&decodes==old_decodes&&adapter.position(0)==old_position&&threads.virtual_us==old_time,"Cached/budget branch unexpectedly decoded or waited");
        check(rt.stop_reason()=="Native ATRAC caller returned"&&cpu.gpr[2]==unsigned(!eof)&&cpu.gpr[29]==stack&&cpu.gpr[31]==ret,"Real native caller epilogue/result failed");
        if(budget<2){
            const unsigned index=(ring_index+budget)%2,destination=ring+index*256;
            if(eof){std::fill_n(expected.begin()+destination-psprecomp::GuestMemory::kPhysicalBase,256,0);put(expected,object+0x2c,0);put(expected,object+0x30,0);}
            else{
                const unsigned cursor=call==0?0:previous_cursor,available=call==0?mem.load32(frame):previous_available;
                check(available>=64,"Test source first chunk too small");
                std::copy_n(expected.begin()+work+cursor*4-psprecomp::GuestMemory::kPhysicalBase,256,expected.begin()+destination-psprecomp::GuestMemory::kPhysicalBase);
                put(expected,object+0x2c,cursor+64);put(expected,object+0x30,available-64);
            }
            put(expected,object+0x24,budget+1);check(cpu.hi==0&&cpu.lo==index*256,"Actual signed multiply HI/LO mismatch");
        }else check(cpu.hi==initial.hi&&cpu.lo==initial.lo,"Budget skip unexpectedly multiplied");
        same_ram(mem,expected,"Native caller copy/accounting/epilogue RAM mismatch");
        for(unsigned r=16;r<=23;++r)check(cpu.gpr[r]==initial.gpr[r],"Native callee-saved GPR damaged");
        check(cpu.gpr[30]==initial.gpr[30]&&cpu.gpr[28]==initial.gpr[28],"Native frame/GP damaged");
        auto ancillary=cpu;ancillary.gpr=initial.gpr;ancillary.pc=initial.pc;ancillary.hi=initial.hi;ancillary.lo=initial.lo;check(ff4::ThreadServices::same_context(ancillary,initial),"Native caller damaged FPU/VFPU state");
    }
    if(!eof&&ring_index==0){
        // A direct access to opaque firmware-owned SAS bytes must still trap,
        // even though these units are now reached through an ATRAC caller.
        std::array<std::uint8_t,3616> opaque;opaque.fill(0x5a);mem.copy_in(0x08b08980,opaque);mem.store32(0x08aca178,0x08b08980);mem.store32(object+0x24,0);
        cpu.set_gpr(4,object);cpu.set_gpr(29,stack);cpu.set_gpr(31,ret);auto expected=mem.bytes();
        put(expected,frame,0);put(expected,frame+4,0);put(expected,frame+8,0);
        for(unsigned r=16;r<=23;++r)put(expected,frame+12+(r-16)*4,cpu.gpr[r]);
        put(expected,frame+44,cpu.gpr[30]);put(expected,frame+48,ret);const auto position=adapter.position(0),old_decodes=decodes;const auto time=threads.virtual_us;
        bool trapped=false;try{rt.run(entry,10000);}catch(const std::runtime_error &e){trapped=std::string(e.what())=="Direct AOT read from opaque SAS core";}
        check(trapped&&!driver.pending()&&adapter.position(0)==position&&decodes==old_decodes&&threads.virtual_us==time,"Native opaque-memory guard failed or started decode");same_ram(mem,expected,"Opaque guard changed RAM beyond real prologue");
        rt.stop("Native opaque-memory guard test ended");
    }
    std::cout<<"Actual AOT ATRAC caller passed ring_index="<<ring_index<<" eof="<<eof<<": exact pending/completed RAM, real wait/PCM, native copy/fill/accounting and restored epilogues\n";
}
int main(int argc,char **argv){try{check(argc==3,"usage: probe-atrac-caller elf private-sample");std::ifstream file(argv[2],std::ios::binary);check(bool(file),"Private sample missing");const std::vector<std::uint8_t> input((std::istreambuf_iterator<char>(file)),{});
    run_case(argv[1],input,0,false);run_case(argv[1],input,1,false);run_case(argv[1],input,0,true);
    std::cout<<"Manager/config/track setup and 400us delay are explicit fixtures. Outer caller/normal game reachability and real timing remain unproved\n";
}catch(const std::exception &e){std::cerr<<"ATRAC CALLER FAILURE: "<<e.what()<<'\n';return 1;}}
