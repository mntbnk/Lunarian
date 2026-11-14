// Dependency capability probe only. No game data is read or decoded.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
}
#include <iostream>
#include <stdexcept>
int main() {
    try {
        std::cout << "FFmpeg runtime=" << av_version_info() << " avcodec=" << avcodec_version()
                  << " license=" << avcodec_license() << '\n';
        unsigned missing=0;
        for(const auto id:{AV_CODEC_ID_ATRAC3,AV_CODEC_ID_ATRAC3P}) {
            const auto *decoder=avcodec_find_decoder(id);
            if(!decoder){++missing;std::cout << "Decoder unavailable=" << avcodec_get_name(id) << '\n';continue;}
            auto *context=avcodec_alloc_context3(decoder);
            if(!context)throw std::runtime_error("ATRAC context allocation failed");
            std::cout << "Decoder available=" << decoder->name << "; context allocated/freed\n";
            avcodec_free_context(&context);
        }
        std::cout << "Compiler/linker/DLL probe passed; no stream opened or PCM decoded\n";
        if(missing)std::cout << "Partial codec inventory; missing decoders remain unsupported\n";
        return missing?2:0;
    } catch(const std::exception &error) {
        std::cerr << error.what() << '\n';return 1;
    }
}
