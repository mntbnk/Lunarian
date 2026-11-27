#pragma once
#include "storage-metadata.hpp"
#include "thread-services.hpp"
#include <memory>
#include <optional>
namespace ff4 {
struct StorageMetadataServices {
    struct Record {std::string path;std::uint32_t output;StorageMetadata::Result value;};
    struct State {std::shared_ptr<StorageMetadata> backend;std::optional<Record> last;unsigned queries=0;};
    std::shared_ptr<State> state=std::make_shared<State>();
    explicit StorageMetadataServices(const std::filesystem::path &root){state->backend=std::make_shared<StorageMetadata>(root);}
    void bind(psprecomp::Runtime &rt,ThreadServices &threads,std::uint64_t duration,bool allow_idle=false){
        if(!duration)throw std::runtime_error("Metadata duration must be explicit and positive");
        rt.register_hle("IoFileMgrForUser",0xace946e8,[shared=state,&threads,duration,allow_idle](auto &runtime,auto &cpu){
            auto valid=[&](std::uint32_t p,std::size_t n){return psprecomp::GuestMemory::canonical(p)>=psprecomp::GuestMemory::kPhysicalBase && runtime.memory().contains(p,n);};
            if(shared->queries>=8192 || (cpu.gpr[5]&3) || !valid(cpu.gpr[5],88)) {runtime.stop("Storage metadata output/capacity unsupported");return;}
            std::string path;bool terminated=false;
            for(unsigned i=0;i<256;++i){
                if(!valid(cpu.gpr[4]+i,1)){runtime.stop("Storage metadata path range unsupported");return;}
                const auto c=runtime.memory().load8(cpu.gpr[4]+i);if(!c){terminated=true;break;}path.push_back(char(c));
            }
            if(!terminated){runtime.stop("Storage metadata path length unsupported");return;}
            const auto a=psprecomp::GuestMemory::canonical(cpu.gpr[4]),b=psprecomp::GuestMemory::canonical(cpu.gpr[5]);
            if(b<a+path.size()+1 && a<b+88){runtime.stop("Storage metadata path/output alias unsupported");return;}
            const bool idle=allow_idle && !threads.best_ready();
            if(!(idle?threads.can_request_idle_timed_result(runtime,cpu,duration):threads.can_request_timed_result(runtime,cpu,duration))){runtime.stop("Storage metadata timed wait unsupported");return;}
            Record record{path,cpu.gpr[5],{}};
            try{record.value=shared->backend->query(path);}
            catch(const std::exception &){runtime.stop("Storage metadata host/path unsupported");return;}
            if(!(idle?threads.request_idle_timed_result(runtime,cpu,duration,record.value.result):threads.request_timed_result(runtime,cpu,duration,record.value.result)))return;
            if(!record.value.result)runtime.memory().copy_in(record.output,record.value.fields);
            shared->last=std::move(record);++shared->queries;
        });
    }
};
}
