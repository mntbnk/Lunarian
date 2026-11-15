#include "psprecomp/elf32.hpp"
#include "psprecomp/guest_memory.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

static void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
int main(int argc,char **argv){try{
    require(argc==3,"usage: inspect-boot-script decrypted-elf private-output");
    const auto elf=psprecomp::Elf32Image::from_file(argv[1]);psprecomp::GuestMemory memory;
    const auto stats=elf.load_and_relocate(memory);require(!stats.invalid&&!stats.unsupported,"ELF relocation failed");
    constexpr unsigned catalog=0x08ab5e40;
    require(memory.load32(catalog)==1,"Unexpected built-in script catalog count");
    std::string name;for(unsigned i=0;i<60;++i){auto c=memory.load8(catalog+8+i);if(!c)break;name+=char(c);}
    require(name=="program/boot.lzs","Unexpected first script name");
    // Loader 0892308C uses catalog + count*64 for the first payload;
    // the first entry word is NOT added as an offset on this path.
    const unsigned source=catalog+64,size=memory.load32(source),compressed_size=memory.load32(catalog+4);
    require(size>0&&size<=1024*1024,"Unexpected decompressed boot size");
    require(compressed_size>=4&&compressed_size<=1024*1024,"Unexpected compressed boot extent");
    std::array<unsigned char,4096> ring{};std::array<bool,4096> initialized{};
    for(unsigned i=0;i<0xfee;++i)initialized[i]=true;
    unsigned cursor=source+4,write=0xfee,flags=0;
    std::vector<unsigned char> output;output.reserve(size);
    auto next=[&](){require(cursor<source+compressed_size,"Compressed catalog extent exceeded");return memory.load8(cursor++);};
    auto emit=[&](unsigned char byte){require(output.size()<size,"Backreference exceeds declared output size");output.push_back(byte);ring[write]=byte;initialized[write]=true;write=(write+1)&4095;};
    // Mirrors the reviewed flag/ring format of 088F858C for analysis only.
    // No runtime service or replacement for the native game decoder is installed.
    while(output.size()<size){
        if(!(flags&256))flags=next()|0xff00;
        if(flags&1)emit(next());
        else{unsigned lo=next(),hi=next(),offset=lo|((hi&0xf0)<<4),length=(hi&15)+3;
            for(unsigned i=0;i<length;++i){unsigned at=(offset+i)&4095;require(initialized[at],"Decoder touched uninitialized ring bytes");emit(ring[at]);}}
        flags>>=1;
    }
    require(cursor==source+compressed_size,"Compressed catalog extent not consumed exactly");
    require(output.size()>=16&&std::string(output.begin(),output.begin()+8)==std::string("BULLETS\1",8),"Unexpected decoded script signature");
    std::ofstream file(argv[2],std::ios::binary);require(bool(file),"Cannot create private output");
    file.write(reinterpret_cast<const char*>(output.data()),output.size());require(bool(file),"Private output write failed");
    std::cout<<"catalog_name="<<name<<" source=0x"<<std::hex<<source<<std::dec<<" decoded_bytes="<<size<<" compressed_bytes="<<cursor-source<<'\n';
    auto half=[&](unsigned at){require(at+2<=output.size(),"Header/record exceeds decoded data");return unsigned(output[at])|(unsigned(output[at+1])<<8);};
    auto word=[&](unsigned at){return half(at)|(half(at+2)<<16);};
    const unsigned count=half(8),base=16+2*count;
    require(count>0&&count<=256&&base<=size,"Unexpected command header");
    std::cout<<"records="<<count<<" variables="<<half(10)<<" flags="<<half(12)<<" extra="<<half(14)<<'\n';
    for(unsigned record=0;record<count;++record){
        unsigned at=base+half(16+2*record),end=record+1<count?base+half(18+2*record):size;
        require(at<=end&&end<=size,"Invalid record extent");
        while(at<end){unsigned command=word(at),length=(command>>8)&255;require(length>=4&&at+length<=end,"Invalid command extent");
            std::cout<<"record="<<record<<" offset="<<at<<" opcode=0x"<<std::hex<<(command&255)<<" word=0x"<<command<<std::dec<<" length="<<length;
            if((command&255)==0x80&&length==8)std::cout<<" clock_argument="<<word(at+4);
            std::cout<<'\n';at+=length;
        }
    }
}catch(const std::exception &e){std::cerr<<"BOOT SCRIPT AUDIT FAILURE: "<<e.what()<<'\n';return 1;}}
