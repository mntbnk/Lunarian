#include "storage-metadata-services.hpp"
#include <fstream>
#include <iostream>
static void check(bool b,const char *why){if(!b)throw std::runtime_error(why);}
struct Fixture {
    psprecomp::Runtime rt;ff4::ThreadServices threads;ff4::StorageMetadataServices service;
    bool callbacks=false,interrupts=true;
    Fixture(const char *root,const std::string &path):service(root){
        threads.allow_wait_switches=true;threads.allow_priority_handoff=true;threads.allow_multiple_timers=true;
        threads.can_handoff=[this]{return interrupts;};threads.has_pending_callbacks=[this](auto){return callbacks;};
        for(unsigned i=0;i<2;++i){
            ff4::DormantThread t{i?"worker":"metadata",0x08820000+i*0x1000,i?0x20u:0x10u,0,0,0x09e00000+i*0x1000,0x1000};
            t.started=true;t.running=!i;t.ready=bool(i);t.context.pc=t.entry;t.context.gpr[31]=t.entry+4;t.context.gpr[29]=t.stack_base+0xf00;
            threads.threads.emplace(0x100+i,t);
        }
        threads.ready_queue={0x101};threads.ready_id=0x101;rt.cpu()=threads.threads.at(0x100).context;
        for(unsigned i=0;i<=path.size();++i)rt.memory().store8(0x08810000+i,i==path.size()?0:std::uint8_t(path[i]));
        for(unsigned i=0;i<88;++i)rt.memory().store8(0x08810200+i,0xa5);
        rt.cpu().gpr[4]=0x08810000;rt.cpu().gpr[5]=0x08810200;rt.cpu().gpr[2]=0xfeed;rt.cpu().set_fpr_bits(2,0x7fc01234);
        service.bind(rt,threads,1000);
        rt.register_function(0x08821000,[](auto &rt,auto &cpu){cpu.pc=cpu.gpr[31];rt.stop("Virtual clock boundary");},"metadata_worker_fixture");
    }
    void call(){rt.invoke_import("IoFileMgrForUser",0xace946e8,rt.cpu());}
    void idle(bool enabled=true){
        threads.ready_queue.clear();threads.ready_id.reset();threads.threads.at(0x101).ready=false;
        threads.allow_idle_delay=true;service.bind(rt,threads,1000,enabled);
    }
    void success(std::uint32_t result){
        auto expected=rt.cpu();expected.set_gpr(2,result);expected.pc=expected.gpr[31];
        const auto bytes=rt.memory().bytes();std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        call();check(rt.stop_reason()=="Thread wait switch pending" && service.state->queries==1 && service.state->last->value.result==result,"metadata timed request");
        if(!result)std::copy(service.state->last->value.fields.begin(),service.state->last->value.fields.end(),ram.begin()+0x810200);
        check(ff4::ThreadServices::same_context(rt.cpu(),expected) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()),"exact metadata CPU/RAM/private preservation");
    }
    void refusal(){
        const auto before=rt.cpu();const auto bytes=rt.memory().bytes();const std::vector<std::uint8_t> ram(bytes.begin(),bytes.end());
        call();check(rt.stopped() && rt.stop_reason()!="Thread wait switch pending" && !service.state->queries && !service.state->last &&
              ff4::ThreadServices::same_context(rt.cpu(),before) && std::equal(ram.begin(),ram.end(),rt.memory().bytes().begin()) &&
              !threads.pending_handoff && !threads.pending_idle_delay && !threads.delays,"metadata refusal publication");
    }
};
int main(int argc,char **argv){try{
    if(argc!=2)return 2;const std::filesystem::path root=argv[1];
    {std::ofstream out(root/"data.bin",std::ios::binary|std::ios::trunc);out<<"fixture";check(bool(out),"fixture creation");}
    {
        ff4::StorageMetadata::Handle file(CreateFileW((root/"data.bin").c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr));
        SYSTEMTIME local{2020,2,0,29,12,34,56,123},utc_sys{};FILETIME utc{};
        check(file.value!=INVALID_HANDLE_VALUE && TzSpecificLocalTimeToSystemTime(nullptr,&local,&utc_sys) && SystemTimeToFileTime(&utc_sys,&utc),"timestamp fixture conversion");
        ULARGE_INTEGER ticks{};ticks.LowPart=utc.dwLowDateTime;ticks.HighPart=utc.dwHighDateTime;ticks.QuadPart+=4560;
        utc.dwLowDateTime=ticks.LowPart;utc.dwHighDateTime=ticks.HighPart;
        check(SetFileTime(file.value,&utc,&utc,&utc),"timestamp fixture assignment");
    }
    {
        Fixture f(argv[1],"ms0:/data.bin");f.success(0);
        check(f.rt.memory().load32(0x08810200)==0x21ff && f.rt.memory().load32(0x08810204)==0x20 &&
              f.rt.memory().load32(0x08810208)==7 && f.rt.memory().load32(0x0881020c)==0,"file type/mode/64-bit size");
        for(unsigned offset:{16u,32u,48u}){
            const auto p=0x08810200+offset;
            check(f.rt.memory().load16(p)==2020 && f.rt.memory().load16(p+2)==2 && f.rt.memory().load16(p+4)==29 &&
                  f.rt.memory().load16(p+6)==12 && f.rt.memory().load16(p+8)==34 && f.rt.memory().load16(p+10)==56 &&
                  f.rt.memory().load32(p+12)==123456,"real creation/access/modification timestamps and microseconds");
        }
        check(f.threads.pending_handoff->deadline==1000 && f.threads.complete_handoff(f.rt),"staged handoff");
        f.rt.run(f.rt.cpu().pc,1);
        check(f.threads.advance_time_at_boundary(f.rt,999) && !f.threads.pending_handoff,"metadata early resume");
        check(f.threads.advance_time_at_boundary(f.rt,1) && f.threads.complete_handoff(f.rt) && f.threads.current_id()==0x100 && f.rt.cpu().gpr[2]==0,"metadata deadline resume");
    }
    {
        Fixture f(argv[1],"ms0:/missing-parent/not-here.bin");f.success(ff4::StorageMetadata::missing);
        check(f.threads.complete_handoff(f.rt),"missing-file wait handoff");f.rt.run(f.rt.cpu().pc,1);
        check(f.threads.advance_time_at_boundary(f.rt,1000) && f.threads.complete_handoff(f.rt) &&
              f.rt.cpu().gpr[2]==ff4::StorageMetadata::missing,"missing-file delayed result bits");
    }
    {Fixture f(argv[1],"ms0:/folder");f.success(0);check((f.rt.memory().load32(0x08810200)&0xf000)==0x1000 && f.rt.memory().load32(0x08810208)==0,"directory metadata");}
    for(bool missing:{false,true}){
        Fixture f(argv[1],missing?"ms0:/not-here.bin":"ms0:/data.bin");f.idle();
        auto expected=f.rt.cpu();expected.set_gpr(2,missing?ff4::StorageMetadata::missing:0);expected.pc=expected.gpr[31];
        auto ram=f.rt.memory().bytes();const auto vram=f.rt.memory().vram_bytes();f.call();
        check(f.rt.stop_reason()=="Idle delay pending" && f.service.state->queries==1 &&
            f.threads.pending_idle_delay && f.threads.pending_idle_delay->deadline==1000 && !f.threads.virtual_us &&
            ff4::ThreadServices::same_context(f.rt.cpu(),expected),"idle real metadata staged without time jump");
        if(!missing)std::copy(f.service.state->last->value.fields.begin(),f.service.state->last->value.fields.end(),ram.begin()+0x810200);
        check(f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"idle exact metadata RAM/VRAM");
        check(!f.threads.resume_idle_at_next_timer(f.rt,999) && f.threads.pending_idle_delay && !f.threads.virtual_us,"external event guards metadata timer");
        auto event=f.threads.resume_idle_at_next_timer(f.rt);
        check(event && event->to==0x100 && f.threads.virtual_us==1000 && !f.threads.pending_idle_delay &&
            ff4::ThreadServices::same_context(f.rt.cpu(),expected) && f.rt.memory().bytes()==ram && f.rt.memory().vram_bytes()==vram,"idle metadata actual saved return resumes");
    }
    {
        Fixture f(argv[1],"ms0:/data.bin");f.idle();auto &peer=f.threads.threads.at(0x101);
        peer.delay_until=500;peer.timer_order=1;f.threads.timer_serial=1;f.call();
        const auto event=f.threads.resume_idle_at_next_timer(f.rt);
        check(event && event->to==0x101 && f.threads.virtual_us==500 && f.threads.threads.at(0x100).delay_until==1000 &&
            ff4::ThreadServices::same_context(f.rt.cpu(),peer.context),"earlier real timer wins over metadata return");
    }
    for(unsigned i=0;i<7;++i){Fixture f(argv[1],"ms0:/data.bin");f.idle(i!=0);
        if(i==1)f.threads.allow_idle_delay=false;
        if(i==2)f.interrupts=false;
        if(i==3)f.callbacks=true;
        if(i==4)f.rt.cpu().gpr[31]=0;
        if(i==5){f.threads.threads.at(0x101).delay_until=500;f.threads.threads.at(0x101).timer_order=0;}
        if(i==6)f.threads.virtual_us=UINT64_MAX-500;
        f.refusal();
    }
    for(const std::string path:{"ms0:/../outside","ms0:/folder/../../outside","ms0:/CON.txt","ms0:/data.bin:stream","ms0:/folder\\outside",
                                "ms0:/folder//file","ms0:/folder/trailing.","ms0:/folder/","disc0:/file","ms0:/","ms0:/escape/outside.bin","ms0:/data.bin/child",
                                "ms0:/NUL .txt","ms0:/CONIN$","ms0:/CONOUT$"}){
        Fixture f(argv[1],path);f.refusal();
    }
    for(unsigned i=0;i<5;++i){
        Fixture f(argv[1],"ms0:/data.bin");
        if(i==0)f.rt.cpu().gpr[5]=0x09ffffc0;
        if(i==1)f.rt.cpu().gpr[5]=0x48810000;
        if(i==2)f.rt.cpu().gpr[5]=0x04000000;
        if(i==3)f.callbacks=true;
        if(i==4)f.interrupts=false;
        f.refusal();
    }
    const auto file=root/"data.bin";const auto attrs=GetFileAttributesW(file.c_str());
    check(attrs!=INVALID_FILE_ATTRIBUTES && SetFileAttributesW(file.c_str(),attrs|FILE_ATTRIBUTE_READONLY),"readonly fixture attribute");
    try{Fixture f(argv[1],"ms0:/data.bin");f.success(0);check(f.rt.memory().load32(0x08810200)==0x216d && f.rt.memory().load32(0x08810204)==0x21,"FAT readonly projection");}
    catch(...){SetFileAttributesW(file.c_str(),attrs);throw;}check(SetFileAttributesW(file.c_str(),attrs),"restore fixture attribute");
    std::cout<<"Real file/directory/missing/readonly metadata, exact timestamps/private bytes, ready/idle result resumes, earlier timer ordering and 27 refusal cases passed\n";
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
