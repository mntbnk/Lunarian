#pragma once
#include "psprecomp/guest_memory.hpp"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
}
#include <algorithm>
#include <bit>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
namespace ff4 {
// Complete bounded RIFF buffers only. PSP streaming, trimming, looping and
// sceAtrac APIs are separate work; this backend never opens a host path.
class MemoryAtracDecoder {
public:
    struct PcmFrame { int rate,channels;std::vector<float> interleaved; };
    static constexpr std::size_t max_input=32u*1024u*1024u;
    MemoryAtracDecoder()=default;
    MemoryAtracDecoder(const MemoryAtracDecoder &)=delete;
    MemoryAtracDecoder &operator=(const MemoryAtracDecoder &)=delete;
    ~MemoryAtracDecoder(){close();}
    void open(const psprecomp::GuestMemory &memory,std::uint32_t address,std::uint32_t length) {
        if(length>max_input || !memory.contains(address,length)){close();throw std::runtime_error("ATRAC guest input range unsupported");}
        std::vector<std::uint8_t> bytes(length);memory.copy_out(address,bytes);open(bytes);
    }
    void open(std::span<const std::uint8_t> input) {
        close();
        try {
            validate_riff(input);input_.assign(input.begin(),input.end());
            auto *buffer=static_cast<unsigned char *>(av_malloc(32768));
            if(!buffer)throw std::runtime_error("ATRAC IO allocation failed");
            io_=avio_alloc_context(buffer,32768,0,this,&read_bytes,nullptr,&seek_bytes);
            if(!io_){av_free(buffer);throw std::runtime_error("ATRAC IO context allocation failed");}
            format_=avformat_alloc_context();
            if(!format_)throw std::runtime_error("ATRAC format allocation failed");
            format_->pb=io_;format_->flags|=AVFMT_FLAG_CUSTOM_IO;
            const auto *wav=av_find_input_format("wav");
            if(!wav)throw std::runtime_error("WAV demuxer unavailable");
            require(avformat_open_input(&format_,nullptr,wav,nullptr),"ATRAC container open");
            require(avformat_find_stream_info(format_,nullptr),"ATRAC stream information");
            stream_=av_find_best_stream(format_,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0);
            require(stream_,"ATRAC audio stream");
            const auto *parameters=format_->streams[stream_]->codecpar;
            if(parameters->codec_id!=AV_CODEC_ID_ATRAC3P)throw std::runtime_error("Only ATRAC3+ is supported by this backend");
            const auto *decoder=avcodec_find_decoder(parameters->codec_id);
            if(!decoder)throw std::runtime_error("ATRAC3+ decoder unavailable");
            codec_=avcodec_alloc_context3(decoder);
            if(!codec_)throw std::runtime_error("ATRAC codec allocation failed");
            require(avcodec_parameters_to_context(codec_,parameters),"ATRAC codec parameters");
            codec_->thread_count=1;codec_->err_recognition=AV_EF_EXPLODE|AV_EF_CAREFUL;
            require(avcodec_open2(codec_,decoder,nullptr),"ATRAC codec open");
            if(codec_->sample_rate!=44100 || codec_->ch_layout.nb_channels<1 || codec_->ch_layout.nb_channels>2)
                throw std::runtime_error("ATRAC rate/channel configuration unsupported");
            packet_=av_packet_alloc();frame_=av_frame_alloc();
            if(!packet_ || !frame_)throw std::runtime_error("ATRAC packet/frame allocation failed");
            opened_=true;
        } catch(...) {close();throw;}
    }
    std::optional<PcmFrame> next_frame() {
        if(!opened_)throw std::runtime_error("ATRAC decoder is not open");
        if(finished_)return {};
        try {
            for(unsigned attempts=0;attempts<4096;++attempts) {
                const int received=avcodec_receive_frame(codec_,frame_);
                if(received==0){auto result=convert_frame();av_frame_unref(frame_);++frames_;return result;}
                if(received==AVERROR_EOF){
                    if(!flushed_ || !frames_)throw std::runtime_error("ATRAC decoder ended without decoded frames");
                    finished_=true;return {};
                }
                if(received!=AVERROR(EAGAIN))require(received,"ATRAC frame decode");
                if(demux_eof_) {
                    if(flushed_)throw std::runtime_error("ATRAC decoder stalled after flush");
                    require(avcodec_send_packet(codec_,nullptr),"ATRAC flush");flushed_=true;continue;
                }
                const int read=av_read_frame(format_,packet_);
                if(read==AVERROR_EOF){demux_eof_=true;continue;}
                require(read,"ATRAC packet read");
                if(packet_->stream_index!=stream_){av_packet_unref(packet_);continue;}
                if(packet_->size<=0 || (packet_->flags&AV_PKT_FLAG_CORRUPT))throw std::runtime_error("ATRAC corrupt/empty packet");
                const int sent=avcodec_send_packet(codec_,packet_);av_packet_unref(packet_);
                require(sent,"ATRAC packet decode");
            }
            throw std::runtime_error("ATRAC decode work bound exceeded");
        } catch(...) {close();throw;}
    }
    void close() noexcept {
        av_frame_free(&frame_);av_packet_free(&packet_);avcodec_free_context(&codec_);
        if(format_)avformat_close_input(&format_);
        if(io_){av_freep(&io_->buffer);avio_context_free(&io_);}
        input_.clear();position_=0;stream_=-1;frames_=0;opened_=demux_eof_=flushed_=finished_=false;
    }
private:
    std::vector<std::uint8_t> input_;
    std::size_t position_=0;
    AVIOContext *io_=nullptr;AVFormatContext *format_=nullptr;AVCodecContext *codec_=nullptr;
    AVPacket *packet_=nullptr;AVFrame *frame_=nullptr;
    int stream_=-1;std::uint64_t frames_=0;
    bool opened_=false,demux_eof_=false,flushed_=false,finished_=false;
    static void require(int result,const char *operation) {
        if(result>=0)return;
        char message[AV_ERROR_MAX_STRING_SIZE]{};av_strerror(result,message,sizeof(message));
        throw std::runtime_error(std::string(operation)+": "+message);
    }
    static std::uint32_t le32(std::span<const std::uint8_t> bytes,std::size_t at) {
        return std::uint32_t(bytes[at])|(std::uint32_t(bytes[at+1])<<8)|(std::uint32_t(bytes[at+2])<<16)|(std::uint32_t(bytes[at+3])<<24);
    }
    static void validate_riff(std::span<const std::uint8_t> bytes) {
        if(bytes.size()<12 || bytes.size()>max_input || std::memcmp(bytes.data(),"RIFF",4) ||
           std::memcmp(bytes.data()+8,"WAVE",4) || std::uint64_t(le32(bytes,4))+8!=bytes.size())
            throw std::runtime_error("ATRAC requires a complete bounded RIFF/WAVE buffer");
        bool format=false,data=false;std::size_t at=12;
        while(at+8<=bytes.size()) {
            const auto length=le32(bytes,at+4);const auto end=std::uint64_t(at)+8+length+(length&1);
            if(end>bytes.size())throw std::runtime_error("ATRAC truncated RIFF chunk");
            if(!std::memcmp(bytes.data()+at,"fmt ",4)){if(format || length<16)throw std::runtime_error("ATRAC invalid format chunk");format=true;}
            if(!std::memcmp(bytes.data()+at,"data",4)){if(data || !length)throw std::runtime_error("ATRAC invalid data chunk");data=true;}
            at=static_cast<std::size_t>(end);
        }
        if(at!=bytes.size() || !format || !data)throw std::runtime_error("ATRAC incomplete RIFF chunks");
    }
    static int read_bytes(void *opaque,std::uint8_t *out,int wanted) {
        auto &self=*static_cast<MemoryAtracDecoder *>(opaque);
        if(wanted<=0)return AVERROR(EINVAL);
        const auto count=std::min<std::size_t>(wanted,self.input_.size()-self.position_);
        if(!count)return AVERROR_EOF;
        std::memcpy(out,self.input_.data()+self.position_,count);self.position_+=count;return static_cast<int>(count);
    }
    static std::int64_t seek_bytes(void *opaque,std::int64_t offset,int mode) {
        auto &self=*static_cast<MemoryAtracDecoder *>(opaque);
        if(mode==AVSEEK_SIZE)return static_cast<std::int64_t>(self.input_.size());
        mode&=~AVSEEK_FORCE;
        std::int64_t base;
        if(mode==SEEK_SET)base=0;else if(mode==SEEK_CUR)base=self.position_;
        else if(mode==SEEK_END)base=self.input_.size();else return AVERROR(EINVAL);
        const auto remaining=static_cast<std::int64_t>(self.input_.size())-base;
        if(offset < -base || offset > remaining)return AVERROR(EINVAL);
        self.position_=static_cast<std::size_t>(base+offset);return base+offset;
    }
    PcmFrame convert_frame() {
        const int channels=frame_->ch_layout.nb_channels,samples=frame_->nb_samples;
        if(frame_->sample_rate!=44100 || channels<1 || channels>2 || samples<=0 || samples>8192 || frames_>=100000)
            throw std::runtime_error("ATRAC decoded frame configuration/work bound unsupported");
        PcmFrame result{frame_->sample_rate,channels,std::vector<float>(std::size_t(samples)*channels)};
        const auto format=static_cast<AVSampleFormat>(frame_->format);
        const bool planar=av_sample_fmt_is_planar(format);const auto packed=av_get_packed_sample_fmt(format);
        if(packed!=AV_SAMPLE_FMT_FLT && packed!=AV_SAMPLE_FMT_S16)throw std::runtime_error("ATRAC PCM sample format unsupported");
        for(int i=0;i<samples;++i)for(int ch=0;ch<channels;++ch) {
            const auto index=planar?i:i*channels+ch;const auto *data=frame_->extended_data[planar?ch:0];
            float value;
            if(packed==AV_SAMPLE_FMT_FLT)std::memcpy(&value,data+index*sizeof(float),sizeof(value));
            else {std::int16_t sample;std::memcpy(&sample,data+index*sizeof(sample),sizeof(sample));value=sample/32768.0f;}
            if(!std::isfinite(value))throw std::runtime_error("ATRAC non-finite PCM sample");
            result.interleaved[std::size_t(i)*channels+ch]=value;
        }
        return result;
    }
};
}
