#include "umd-medium-services.hpp"
#include "thread-services.hpp"
#include "psprecomp/sha256.hpp"
#include <fstream>
#include <iostream>
static void check(bool b,const char *why) { if (!b) throw std::runtime_error(why); }
int main(int argc,char **argv) {
    if (argc!=2) return 2;
    const auto root=std::filesystem::path(argv[1]);
    const auto path=root/"synthetic-medium.iso";
    std::vector<unsigned char> data(20*2048);
    auto le=[&](unsigned p,std::uint32_t value,unsigned n) { for (unsigned i=0;i<n;++i) data[p+i]=static_cast<unsigned char>(value>>(i*8)); };
    auto be=[&](unsigned p,std::uint32_t value,unsigned n) { for (unsigned i=0;i<n;++i) data[p+i]=static_cast<unsigned char>(value>>((n-i-1)*8)); };
    constexpr unsigned p=16*2048;
    data[p]=1; std::copy_n("CD001",5,data.begin()+p+1); data[p+6]=1;
    le(p+80,20,4); be(p+84,20,4); le(p+128,2048,2); be(p+130,2048,2);
    data[p+156]=34; le(p+158,18,4); be(p+162,18,4); le(p+166,2048,4); be(p+170,2048,4); data[p+181]=2;
    auto save=[&] { std::ofstream out(path,std::ios::binary|std::ios::trunc); out.write(reinterpret_cast<char *>(data.data()),data.size()); check(bool(out),"fixture write"); };
    save(); const auto digest=psprecomp::sha256_file(path);
    {
        ff4::LockedIso image(path,digest,data.size());
        check(image.present() && image.digest()==digest && image.size()==data.size(),"streamed CNG digest matches independent framework hash");
        const auto writer=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        check(writer==INVALID_HANDLE_VALUE && GetLastError()==ERROR_SHARING_VIOLATION,"deny ordinary concurrent writer");
        const auto remover=CreateFileW(path.c_str(),DELETE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        check(remover==INVALID_HANDLE_VALUE && GetLastError()==ERROR_SHARING_VIOLATION,"deny delete/rename access");
        const auto reader=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        check(reader!=INVALID_HANDLE_VALUE,"allow independent read handle"); CloseHandle(reader);
        for (const auto input:{static_cast<const ff4::LockedIso *>(&image),static_cast<const ff4::LockedIso *>(nullptr)}) {
            psprecomp::Runtime rt; ff4::UmdMediumServices medium{input}; medium.bind(rt);
            rt.cpu().gpr[2]=0xfeed; rt.cpu().gpr[16]=0x1234; rt.cpu().set_fpr_bits(0,0x7fc12345);
            rt.memory().store32(0x08810000,0xabcdef01); auto expected=rt.cpu(); expected.gpr[2]=input?1:0;
            rt.invoke_import("sceUmdUser",0x46ebb729,rt.cpu());
            check(!rt.stopped() && ff4::ThreadServices::same_context(expected,rt.cpu()) && medium.queries==1 &&
                  rt.memory().load32(0x08810000)==0xabcdef01,"backed/explicit-empty query and CPU/RAM preservation");
            medium.queries=64; rt.cpu().gpr[2]=0xfeed;
            rt.invoke_import("sceUmdUser",0x46ebb729,rt.cpu());
            check(rt.stopped() && rt.cpu().gpr[2]==0xfeed && medium.queries==64,"query capacity refusal");
            rt.invoke_import("sceUmdUser",0xc6183d47,rt.cpu());
            check(rt.stop_reason().find("Missing HLE import")!=std::string::npos,"activation remains unbound");
        }
    }
    // Closing the reader releases the lock. Validation failures must do so too.
    for (unsigned fault=0;fault<6;++fault) {
        save(); auto expected=digest; auto size=std::uint64_t(data.size());
        if (fault==0) expected=std::string(64,'0');
        if (fault==1) size+=2048;
        if (fault==2) { data[p+1]='X'; save(); expected=psprecomp::sha256_file(path); data[p+1]='C'; }
        if (fault==3) { data[p+84]=1; save(); expected=psprecomp::sha256_file(path); data[p+84]=0; }
        if (fault==4) {
            le(p+158,21,4); be(p+162,21,4); save(); expected=psprecomp::sha256_file(path);
            le(p+158,18,4); be(p+162,18,4);
        }
        bool refused=false;
        try { ff4::LockedIso invalid(fault==5?root/"missing-input.iso":path,expected,size); }
        catch (const std::runtime_error &) { refused=true; }
        check(refused,"missing/wrong hash/size/volume/endian/root-range refusal");
        const auto writer=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        check(writer!=INVALID_HANDLE_VALUE,"validation failure releases handle"); CloseHandle(writer);
    }
    std::cout << "Streaming ISO identity/volume checks, read-only sharing, missing/changed input refusal, backed/empty medium and context/capacity tests passed\n";
}
