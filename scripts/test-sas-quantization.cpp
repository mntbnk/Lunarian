#include "sas-pcm-mixer.hpp"
#include "psprecomp/runtime.hpp"
#include <iostream>
using M=ff4::SasPcmMixer;
static constexpr unsigned src=0x08820000,out=0x08830000;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static auto at(const psprecomp::GuestMemory &m,unsigned frame,unsigned plane=0){return std::bit_cast<std::int16_t>(m.load16(out+(plane*64+frame)*2));}
// Independent division/remainder oracle, with no arithmetic-shift formula.
static std::int64_t nearest_up(std::int64_t value,std::int64_t divisor){
    auto quotient=value/divisor;const auto remainder=value%divisor;
    if(remainder>=divisor/2)++quotient;
    if(remainder < -divisor/2)--quotient;
    return quotient;
}
static std::int64_t floor_div(std::int64_t value,std::int64_t divisor){
    return value/divisor-(value<0 && value%divisor!=0?1:0);
}
static auto envelopes(unsigned height){return std::vector<std::uint32_t>(32*64,height);}
int main(){try{
    psprecomp::Runtime rt;auto &m=rt.memory();
    struct Golden {int sample;unsigned height;int gain;int expected;};
    const Golden golden[]{
        {1,M::envelope_max/2,4096,1},{-1,M::envelope_max/2,4096,0},
        {3,M::envelope_max/2,2048,1},{-3,M::envelope_max/2,2048,-1},
        {32767,16383,4096,0},{32767,16384,4096,1},
        {-32768,16384,4096,-1},{32767,M::envelope_max/2,1,4},
        {-32767,M::envelope_max/2,1,-4},{-1,M::envelope_max,2048,-1},
        {32767,M::envelope_max,4096,32767},{-32768,M::envelope_max,4096,-32768},
        {32767,M::envelope_max,-4096,-32767},{-32768,M::envelope_max,-4096,32767},
        {32767,0,4096,0},{-32768,0,-4096,0},
    };
    for(const auto &g:golden){
        m.store16(src,std::bit_cast<std::uint16_t>(static_cast<std::int16_t>(g.sample)));
        M mix;mix.configure(m,0,src,1,0);mix.volume(0,{g.gain,g.gain,g.gain,g.gain});mix.start(0);
        mix.render(m,{out,64,M::Layout::raw_four_planes},envelopes(g.height));
        for(unsigned plane=0;plane<4;++plane)for(unsigned frame=0;frame<64;++frame)
            check(at(m,frame,plane)==g.expected,"hand-calculated quantization boundary/tie/gain/clipping vector");
    }
    const std::array<int,14> samples{-32768,-32767,-16385,-3,-2,-1,0,1,2,3,16383,16384,32766,32767};
    const std::array<unsigned,21> heights{0,1,16383,16384,16385,32767,32768,49151,49152,49153,
        M::envelope_max/4-1,M::envelope_max/4,M::envelope_max/4+1,
        M::envelope_max/2-16385,M::envelope_max/2-16384,M::envelope_max/2-1,
        M::envelope_max/2,M::envelope_max/2+1,M::envelope_max-16385,M::envelope_max-16384,M::envelope_max};
    for(unsigned i=0;i<64;++i)m.store16(src+i*2,std::bit_cast<std::uint16_t>(static_cast<std::int16_t>(samples[i%samples.size()])));
    M sweep;sweep.configure(m,0,src,64,0);sweep.start(0);
    for(auto height:heights)for(int gain:{-4096,-4095,-2048,-1,0,1,2048,4095,4096}){
        sweep.volume(0,{gain,-gain,gain,-gain});sweep.render(m,{out,64,M::Layout::raw_four_planes},envelopes(height));
        for(unsigned frame=0;frame<64;++frame)for(unsigned plane=0;plane<4;++plane){
            const auto envelope=nearest_up(height,32768);
            const auto sample=nearest_up(samples[frame%samples.size()]*envelope,32768);
            const auto expected=std::clamp<std::int64_t>(floor_div(sample*(plane%2?-gain:gain),4096),-32768,32767);
            check(at(m,frame,plane)==expected,"division/remainder oracle across signed samples, quantization boundaries and gains");
        }
    }
    {
        m.store16(src,1);M mix;
        for(unsigned voice=0;voice<2;++voice){mix.configure(m,voice,src,1,0);mix.volume(voice,{2048,-2048,2048,-2048});mix.start(voice);}
        mix.render(m,{out,64,M::Layout::raw_four_planes},envelopes(M::envelope_max));
        for(unsigned frame=0;frame<64;++frame)
            check(at(m,frame,0)==0 && at(m,frame,1)==-2 && at(m,frame,2)==1 && at(m,frame,3)==-1,
                "dry channels quantize per voice while signed send fractions accumulate before output scaling");
    }
    {
        m.store16(src,32767);M mix;
        for(unsigned voice=0;voice<32;++voice){mix.configure(m,voice,src,1,0);mix.volume(voice,{4096,-4096,4096,-4096});mix.start(voice);}
        mix.render(m,{out,64,M::Layout::raw_four_planes},envelopes(M::envelope_max));
        for(unsigned frame=0;frame<64;++frame)for(unsigned plane=0;plane<4;++plane)
            check(at(m,frame,plane)==(plane%2?-32768:32767),"32-voice dry and deferred-send accumulation clips without intermediate overflow");
    }
    {
        m.store16(src,3);M mix;mix.configure(m,0,src,1,0);
        mix.envelope(0,{{ff4::SasEnvelope::Curve::increase,M::envelope_max/2},
            {ff4::SasEnvelope::Curve::decrease,0},{ff4::SasEnvelope::Curve::decrease,0},
            {ff4::SasEnvelope::Curve::direct,0},0});
        mix.volume(0,{2048,2048,0,0});mix.start(0);mix.render_enveloped(m,{out,64});
        check(std::bit_cast<std::int16_t>(m.load16(out+33*4))==1,"owned envelope render uses staged rounded gain path too");
        auto e=envelopes(M::envelope_max);e.back()=M::envelope_max+1;
        M explicit_mix;explicit_mix.configure(m,0,src,1,0);explicit_mix.start(0);
        const auto before=explicit_mix;const auto bytes=m.bytes();const std::vector<std::uint8_t> saved(bytes.begin(),bytes.end());
        bool refused=false;try{explicit_mix.render(m,{out,64},e);}catch(const std::runtime_error &){refused=true;}
        check(refused && explicit_mix==before && std::equal(saved.begin(),saved.end(),m.bytes().begin()),"late invalid height preserves full mixer and RAM");
    }
    std::cout<<"SAS quantization tests passed: signed ties, Q30/Q15 boundaries, separate sample/gain stages, fractional send sums, 32-voice clipping and owned path\n";
}catch(const std::exception &e){std::cerr<<"QUANTIZATION TEST FAILURE: "<<e.what()<<'\n';return 1;}}
