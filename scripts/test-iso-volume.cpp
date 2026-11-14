#include "iso-volume.hpp"
#include <algorithm>
#include <iostream>
static void check(bool b) { if (!b) throw std::runtime_error("ISO volume test mismatch"); }
using Bytes=std::vector<std::uint8_t>;
static void dual(Bytes &b,unsigned p,unsigned value) { for (unsigned i=0;i<4;++i) {b[p+i]=value>>(8*i);b[p+4+i]=value>>(8*(3-i));} }
static unsigned record(Bytes &b,unsigned p,const std::string &name,unsigned sector,unsigned size,bool dir) {
    const unsigned length=(34+name.size())&~1u; b[p]=length; dual(b,p+2,sector); dual(b,p+10,size);
    b[p+25]=dir?2:0;b[p+28]=1;b[p+31]=1;b[p+32]=name.size();std::copy(name.begin(),name.end(),b.begin()+p+33); return length;
}
static Bytes fixture() {
    Bytes b(64*2048); const unsigned p=16*2048; b[p]=1; std::copy_n("CD001",5,b.begin()+p+1);b[p+6]=1;
    dual(b,p+80,64);b[p+129]=8;b[p+130]=8;record(b,p+156,std::string(1,0),20,2048,true);
    unsigned at=20*2048;at+=record(b,at,std::string(1,0),20,2048,true);at+=record(b,at,std::string(1,1),20,2048,true);
    at+=record(b,at,"PSP_GAME",21,2048,true);record(b,at,"UMD_DATA.BIN;1",22,10,false);
    at=21*2048;at+=record(b,at,std::string(1,0),21,2048,true);at+=record(b,at,std::string(1,1),20,2048,true);
    record(b,at,"PARAM.SFO;1",23,20,false);std::copy_n("ULUS-10560",10,b.begin()+22*2048);
    b[23*2048+1]='P';b[23*2048+2]='S';b[23*2048+3]='F';return b;
}
int main() {
    auto b=fixture(); auto reader=[&](std::uint64_t p,std::size_t n) {check(p+n<=b.size());return Bytes(b.begin()+p,b.begin()+p+n);};
    ff4::IsoVolume iso(b.size(),reader); const auto param=iso.find("PSP_GAME/PARAM.SFO");
    check(param.sector==23 && param.size==20 && !param.directory && iso.read_file(param,0,4)==Bytes({0,'P','S','F'}));
    const auto id=iso.read_file(iso.find("UMD_DATA.BIN"),0,10);check(std::string(id.begin(),id.end())=="ULUS-10560");
    for (const std::string path:{"../UMD_DATA.BIN","PSP_GAME/../PARAM.SFO","C:\\file","/PSP_GAME","PSP_GAME//PARAM.SFO","MISSING.BIN"}) {
        bool refused=false;try {iso.find(path);}catch(const std::runtime_error &) {refused=true;}check(refused);
    }
    for (unsigned fault=0;fault<6;++fault) {
        b=fixture(); switch(fault) {
            case 0:b[16*2048+84]^=1;break;
            case 1:dual(b,16*2048+158,1000);break;
            case 2:b[20*2048+68+25]=0x80;break;
            case 3:b[20*2048+68+32]=255;break;
            case 4:b[16*2048+129]=4;break;
            case 5:b[16*2048+189]=1;break;
        }
        bool refused=false;try {ff4::IsoVolume bad(b.size(),reader);bad.find("PSP_GAME/PARAM.SFO");}catch(const std::runtime_error &) {refused=true;}check(refused);
    }
    b=fixture();bool refused=false;try {iso.read_file(param,19,2);}catch(const std::runtime_error &) {refused=true;}check(refused);
    std::cout << "Bounded read-only ISO9660 lookup/read, path, endian, extent, record and unsupported-layout tests passed\n";
}
