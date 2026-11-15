#include "atrac-buffer-interface.hpp"
#include "thread-services.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
static void check(bool value,const char *why){if(!value)throw std::runtime_error(why);}
using Adapter=ff4::AtracBufferInterface;
int main(int argc,char **argv){try{
    check(argc==2,"Supply private ATRAC3+ sample");std::ifstream file(argv[1],std::ios::binary);check(bool(file),"Private input missing");
    std::vector<std::uint8_t> input((std::istreambuf_iterator<char>(file)),{});
    constexpr unsigned source=0x08840000,pcm=0x09800000,counts=0x09900000;
    psprecomp::Runtime rt;auto &memory=rt.memory();auto &cpu=rt.cpu();memory.copy_in(source,input);
    for(unsigned r=1;r<32;++r){cpu.set_gpr(r,0x12340000+r);cpu.set_fpr_bits(r,0x7fc00000+r);}
    for(unsigned r=0;r<128;++r)cpu.vfpu[r]=std::bit_cast<float>(0x7fc01000u+r);
    cpu.hi=0xabcdef01;cpu.lo=0x23456789;
    cpu.set_gpr(5,pcm);cpu.set_gpr(6,counts);cpu.set_gpr(7,counts+4);cpu.set_gpr(8,counts+8);
    const auto cpu_before=cpu;const auto output=Adapter::output_arguments(cpu);
    check(output.pcm==pcm&&output.samples==counts&&output.finished==counts+4&&output.remaining==counts+8,"EABI register argument extraction wrong");
    Adapter adapter(memory);
    check(adapter.acquire(0)==Adapter::invalid_codec,"Unknown codec result wrong");
    bool refused=false;try{adapter.acquire(0x1001);}catch(const std::runtime_error &){refused=true;}check(refused,"Missing ATRAC3 must stop explicitly");
    check(adapter.acquire(0x1000)==0&&adapter.acquire(0x1000)==1&&adapter.acquire(0x1000)==Adapter::no_id,"Two-slot allocation/exhaustion wrong");
    const std::array<unsigned,1> query_out{counts};
    check(adapter.query(memory,0,Adapter::Query::next_samples,query_out)==Adapter::no_data,"New slot must have no data");
    check(adapter.decode_checked(memory,7,{0,0,0,0})==Adapter::bad_id&&adapter.decode_checked(memory,0,{0,0,0,0})==Adapter::no_data,"Invalid/no-data validation order wrong");
    check(adapter.release(7)==Adapter::bad_id&&adapter.release(1)==0&&adapter.release(1)==Adapter::bad_id&&adapter.acquire(0x1000)==1,"Release/recycle wrong");
    const auto empty_before=memory.bytes();refused=false;
    try{adapter.load_complete(memory,1,source,12);}catch(const std::runtime_error &){refused=true;}
    check(refused&&memory.bytes()==empty_before&&adapter.query(memory,1,Adapter::Query::next_samples,query_out)==Adapter::no_data,"Failed first load published empty/fake data");
    check(adapter.load_complete(memory,0,source,input.size())==0&&adapter.load_complete(memory,1,source,input.size())==0,"Real complete-buffer loading failed");
    ff4::BufferedAtracTrack oracle;oracle.open(input);const auto info=oracle.info();
    auto rejects=[&](auto action){const auto before=memory.bytes();const auto position=adapter.position(0),other=adapter.position(1);const auto loops=adapter.loops_remaining(0);bool threw=false;
        try{action();}catch(const std::runtime_error &){threw=true;}
        check(threw&&memory.bytes()==before&&adapter.position(0)==position&&adapter.position(1)==other&&adapter.loops_remaining(0)==loops&&ff4::ThreadServices::same_context(cpu,cpu_before),"Refusal changed CPU/RAM/decoder state");
    };
    const unsigned end=psprecomp::GuestMemory::kPhysicalBase+memory.size();
    for(auto bad:std::array<Adapter::Outputs,10>{{{pcm+1,counts,counts+4,counts+8},{pcm,counts+1,counts+4,counts+8},{pcm,counts,0x04000000,counts+8},{pcm,counts,counts+4,0},{end-4096,counts,counts+4,counts+8},{pcm,counts,counts+4,end-2},{pcm,pcm|0x40000000,counts+4,counts+8},{pcm,counts,counts,counts+8},{source,counts,counts+4,counts+8},{pcm,counts,counts+4,source|0x40000000}}})
        rejects([&]{adapter.decode_checked(memory,0,bad);});
    rejects([&]{adapter.load_complete(memory,0,0xfffffff0,input.size());});
    rejects([&]{adapter.load_complete(memory,0,source,0);});
    psprecomp::GuestMemory foreign;const auto foreign_before=foreign.bytes();
    rejects([&]{adapter.decode_checked(foreign,0,output);});
    rejects([&]{adapter.query(foreign,0,Adapter::Query::next_samples,query_out);});
    rejects([&]{adapter.load_complete(foreign,0,source,input.size());});
    check(foreign.bytes()==foreign_before,"Foreign guest memory was changed");
    if(info.loop)rejects([&]{adapter.set_loops(0,-2);});
    const std::array<unsigned,3> sound_out{counts,counts+4,counts+8};
    const std::array<unsigned,3> bad_out{counts,counts+4,counts|0x40000000};
    rejects([&]{adapter.query(memory,0,Adapter::Query::sound_samples,bad_out);});
    const std::array<unsigned,3> source_out{counts,counts+4,source|0x40000000};
    rejects([&]{adapter.query(memory,0,Adapter::Query::sound_samples,source_out);});
    auto query=[&](Adapter::Query kind,std::span<const unsigned> addresses,std::span<const unsigned> values){auto expected=memory.bytes();
        for(unsigned i=0;i<values.size();++i)for(unsigned b=0;b<4;++b)expected[psprecomp::GuestMemory::canonical(addresses[i])-psprecomp::GuestMemory::kPhysicalBase+b]=(values[i]>>(8*b))&255;
        check(adapter.query(memory,0,kind,addresses)==0&&memory.bytes()==expected&&adapter.position(0)==0,"Read-only query result/write set wrong");
    };
    const std::array<unsigned,3> sound{info.sample_count-1,info.loop?info.loop->start:0xffffffffu,info.loop?info.loop->end:0xffffffffu};query(Adapter::Query::sound_samples,sound_out,sound);
    const std::array<unsigned,1> next{oracle.next_frames()},channels{2},remaining{0xffffffff};
    query(Adapter::Query::next_samples,query_out,next);query(Adapter::Query::output_channels,query_out,channels);query(Adapter::Query::remaining_frames,query_out,remaining);
    check(adapter.query(memory,0,Adapter::Query::second_buffer_needed,{})==0,"Resident source must not need second buffer");
    if(!info.loop)check(adapter.set_loops(0,-1)==Adapter::no_loop,"Loopless source must return documented no-loop result");
    else check(adapter.set_loops(0,1)==0&&adapter.set_loops(0,0)==0,"Loop control failed");
    const std::array<float,7> numeric{-2,-1,-0.5f,0,0.5f,1,2};const std::array<int,7> integer{-32767,-32767,-16383,0,16383,32767,32767};
    for(unsigned i=0;i<numeric.size();++i)check(Adapter::sample_s16(numeric[i])==integer[i],"Signed conversion/saturation checkpoint wrong");
    for(float bad:{std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){refused=false;try{Adapter::sample_s16(bad);}catch(const std::runtime_error &){refused=true;}check(refused,"Nonfinite conversion accepted");}
    std::array<float,4096> floats{};std::uint64_t total=0;unsigned calls=0;
    while(oracle.next_frames()){
        std::vector<std::uint8_t> before;if(calls==0)before=memory.bytes();
        std::vector<std::uint8_t> old_pcm(8192);memory.copy_out(pcm,old_pcm);
        const auto expected_render=oracle.render(floats);check(adapter.decode_checked(memory,0,output)==0,"Checked decode failed");
        auto expected_pcm=old_pcm;
        for(unsigned i=0;i<expected_render.frames*2;++i){const auto v=static_cast<std::int16_t>(std::trunc(std::clamp(floats[i],-1.0f,1.0f)*32767.0f));const auto word=static_cast<std::uint16_t>(v);expected_pcm[i*2]=word&255;expected_pcm[i*2+1]=word>>8;}
        std::vector<std::uint8_t> actual_pcm(8192);memory.copy_out(pcm,actual_pcm);
        check(actual_pcm==expected_pcm&&memory.load32(counts)==expected_render.frames&&memory.load32(counts+4)==unsigned(expected_render.finished)&&memory.load32(counts+8)==0xffffffff,"PCM packing, untouched tail or count/finish/remain wrong");
        if(calls==0){auto expected=before;std::copy(expected_pcm.begin(),expected_pcm.end(),expected.begin()+pcm-psprecomp::GuestMemory::kPhysicalBase);
            for(auto [address,value]:std::array<std::pair<unsigned,unsigned>,3>{{{counts,expected_render.frames},{counts+4,unsigned(expected_render.finished)},{counts+8,0xffffffff}}})for(unsigned b=0;b<4;++b)expected[address-psprecomp::GuestMemory::kPhysicalBase+b]=(value>>(8*b))&255;
            check(memory.bytes()==expected,"Successful transfer wrote outside exact output set");
            auto corrupt=input;corrupt[0]=0;memory.copy_in(source,corrupt);rejects([&]{adapter.load_complete(memory,0,source,input.size());});memory.copy_in(source,input);
        }
        total+=expected_render.frames;++calls;check(adapter.position(1)==0,"Second decoder advanced with first");
    }
    check(total==info.sample_count&&adapter.position(0)==info.sample_count,"Playable sample count wrong");
    memory.store32(counts+8,0x12345678);auto expected=memory.bytes();
    for(unsigned b=0;b<4;++b){expected[counts-psprecomp::GuestMemory::kPhysicalBase+b]=0;expected[counts+4-psprecomp::GuestMemory::kPhysicalBase+b]=b==0?1:0;}
    check(adapter.decode_checked(memory,0,output)==Adapter::all_decoded&&memory.bytes()==expected,"EOF error write set/remaining preservation wrong");
    const auto pos=adapter.position(0);check(adapter.decode_checked(memory,1,{pcm|0x40000000,counts|0x40000000,(counts+4)|0x40000000,(counts+8)|0x40000000})==0&&adapter.position(0)==pos&&adapter.position(1)>0,"Valid uncached aliases/independent slots failed");
    if(info.loop){
        check(adapter.set_loops(1,1)==0,"Peer loop enable failed");bool wrapped=false;
        for(unsigned n=0;n<info.sample_count/2048+4;++n){const auto previous=adapter.position(1);check(adapter.decode_checked(memory,1,output)==0,"Looping peer decode failed");
            if(adapter.position(1)<previous){wrapped=true;break;}}
        check(wrapped&&adapter.position(1)==info.loop->start&&adapter.loops_remaining(1)==0&&adapter.position(0)==pos,"Transfer forks lost loop/cursor ownership");
    }
    check(adapter.release(0)==0&&adapter.acquire(0x1000)==0&&adapter.query(memory,0,Adapter::Query::next_samples,query_out)==Adapter::no_data,"Recycled ID retained previous source");
    check(ff4::ThreadServices::same_context(cpu,cpu_before),"Direct helper changed CPU bits");
    std::cout<<"ATRAC buffer interface passed: two IDs, documented lifecycle errors, queries, "<<calls<<" signed-PCM transfers / "<<total<<" frames, exact outputs/EOF, aliases and refusal preservation\n";
    std::cout<<"SetData/DecodeData imports remain unbound: direct host tests do not supply PSP scheduling, module availability or playback\n";
}catch(const std::exception &e){std::cerr<<"ATRAC INTERFACE FAILURE: "<<e.what()<<'\n';return 1;}}
