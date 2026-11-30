#pragma once
#include "psprecomp/runtime.hpp"
#include "ge-callback-services.hpp"
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <functional>
namespace ff4 {
// Bounded state-only frontend, initial stall registration and first release.
// No drawing/transfers/general stall resume; a separate bounded dispatcher
// delivers the explicitly queued original empty-handler finish callback.
struct GeStateListServices {
    template<unsigned Size> struct Matrix {
        std::optional<unsigned> cursor;
        std::array<std::optional<std::uint32_t>,Size> bits{};
        bool operator==(const Matrix &)const=default;
    };
    struct Registers {
        std::array<std::optional<std::uint32_t>,256> commands{};
        Matrix<96> bone;Matrix<12> world,view,texture;Matrix<16> projection;
        std::uint32_t vertex=0,index=0,offset=0;
        unsigned texture_flushes=0,texture_syncs=0,empty_palette_loads=0;
        // Explicit diagnostic cold-start address policy; other unwritten
        // registers/matrix elements remain unknown rather than invented zeros.
        Registers(){commands[0x10]=0x10000000;}
        bool operator==(const Registers &)const=default;
    };
    struct StalledSubmission {
        unsigned stall,callback_id,options,stack_count,stack_address;
        bool operator==(const StalledSubmission &)const=default;
    };
    struct List {
        std::uint32_t start=0,next_pc=0;
        unsigned words=0;
        bool finish=false,completed=false,retired=false;
        std::optional<StalledSubmission> stalled{};
        bool operator==(const List &)const=default;
    };
    struct State {
        struct FinishInterrupt {
            unsigned list_id,token,finish_pc,end_pc,callback_id;
            GeCallbackServices::Descriptor descriptor;
            bool operator==(const FinishInterrupt &)const=default;
        };
        Registers registers;
        std::map<std::uint32_t,List> lists;
        std::uint32_t next_id=0x35000000;
        unsigned submissions=0,refused=0;
        unsigned stall_updates=0,delivered_finish=0;
        unsigned list_syncs=0,draw_syncs=0;
        std::shared_ptr<GeCallbackServices::State> callbacks;
        std::optional<FinishInterrupt> pending_finish;
    };
    std::shared_ptr<State> state=std::make_shared<State>();
    enum class SyncTiming { Unknown, DiagnosticSynchronousNoCharge };
    struct SyncContext {
        SyncTiming timing=SyncTiming::Unknown;
        bool dispatch_enabled=false,in_interrupt=true;
    };
    // Native profiles must validate caller/context and select an explicit
    // timing policy before binding this read-only completed-list contract.
    static bool completed_sync_result(const State &state,unsigned id,unsigned mode,
                                      const SyncContext &context,unsigned &result,std::string &error){
        auto refuse=[&](const char *why){error=why;return false;};
        if(context.timing!=SyncTiming::DiagnosticSynchronousNoCharge)return refuse("GE sync timing policy unavailable");
        if(mode>1)return refuse("GE sync mode unsupported");
        const auto found=state.lists.find(id);
        if(found==state.lists.end())return refuse("GE sync list ID unavailable");
        if(mode==0 && (!context.dispatch_enabled || context.in_interrupt))return refuse("GE sync waiting context unsupported");
        const auto &list=found->second;
        if(list.retired)return refuse("GE sync list has been retired");
        if(!list.completed || !list.finish || list.words<2)return refuse("GE sync requires processed completed list");
        result=0;error.clear();return true;
    }
    static bool completed_draw_sync(State &state,unsigned mode,const SyncContext &context,unsigned &result,std::string &error){
        auto refuse=[&](const char *why){error=why;return false;};
        if(context.timing!=SyncTiming::DiagnosticSynchronousNoCharge)return refuse("GE draw sync timing policy unavailable");
        if(mode>1)return refuse("GE draw sync mode unsupported");
        if(mode==0 && (!context.dispatch_enabled || context.in_interrupt))return refuse("GE draw sync waiting context unsupported");
        for(const auto &[id,list]:state.lists){(void)id;
            if(!list.completed || !list.finish || list.words<2)return refuse("GE draw sync requires all lists processed and complete");
        }
        if(mode==0)for(auto &[id,list]:state.lists){(void)id;list.retired=true;}
        result=0;error.clear();return true;
    }
    static bool plain_register(unsigned command){
        return command==0x12 || (command>=0x15 && command<=0x28) ||
            (command>=0x2c && command<=0x33) || (command>=0x36 && command<=0x38) ||
            (command>=0x42 && command<=0x4d) || command==0x50 || command==0x51 ||
            (command>=0x53 && command<=0x58) || (command>=0x5b && command<=0xb5) ||
            (command>=0xb8 && command<=0xc3) || (command>=0xc5 && command<=0xca) ||
            (command>=0xcd && command<=0xd0) || (command>=0xd2 && command<=0xe9) ||
            command==0xeb || command==0xec || command==0xee;
    }
    template<unsigned Size> static bool matrix_write(Matrix<Size> &matrix,Registers &registers,
                                                     unsigned command,unsigned number_command,unsigned data){
        if(command==number_command){
            matrix.cursor=data&(Size==96?0x7f:0xf);
            registers.commands[command]=(command<<24)|*matrix.cursor;return true;
        }
        if(!matrix.cursor || *matrix.cursor>=Size)return false;
        matrix.bits[*matrix.cursor]=data<<8;
        ++*matrix.cursor;
        registers.commands[number_command]=(number_command<<24)|*matrix.cursor;
        registers.commands[command]=command<<24;return true;
    }
    // Transactional diagnostic policy: unsupported/malformed lists publish no
    // partial register changes. Hardware may already have processed a prefix.
    static bool process(const psprecomp::GuestMemory &memory,unsigned start,Registers &registers,List &list,std::string &error,
                        std::optional<unsigned> exclusive_stall={}){
        auto candidate=registers;List result;result.start=start;
        auto fail=[&](const char *why){error=why;return false;};
        if(!start || (start&3))return fail("GE state list address/alignment unsupported");
        for(unsigned count=0;count<4096;++count){
            const auto address=std::uint64_t(start)+count*4;
            if(exclusive_stall && address>=*exclusive_stall)return fail("GE state list reached stall before completion");
            if(address>0xfffffffb || !memory.contains(static_cast<unsigned>(address),4))return fail("GE state list command range unsupported");
            const auto word=memory.load32(static_cast<unsigned>(address)),command=word>>24,data=word&0xffffff;
            if(result.finish && command!=0x0c)return fail("GE state list requires END immediately after FINISH");
            ++result.words;result.next_pc=static_cast<unsigned>(address)+4;
            candidate.commands[command]=word;
            if(plain_register(command))continue;
            switch(command){
            case 0:case 0xff:break;
            case 0x10:break;
            case 0x13:candidate.offset=data<<8;break;
            case 1:case 2:{
                if(!candidate.commands[0x10])return fail("GE address requires defined BASE");
                const auto value=(((((*candidate.commands[0x10])&0xf0000)<<8)|data)+candidate.offset)&0x0fffffff;
                (command==1?candidate.vertex:candidate.index)=value;break;
            }
            case 0x2a:case 0x2b:if(!matrix_write(candidate.bone,candidate,command,0x2a,data))return fail("GE bone matrix index unsupported");break;
            case 0x3a:case 0x3b:if(!matrix_write(candidate.world,candidate,command,0x3a,data))return fail("GE world matrix index unsupported");break;
            case 0x3c:case 0x3d:if(!matrix_write(candidate.view,candidate,command,0x3c,data))return fail("GE view matrix index unsupported");break;
            case 0x3e:case 0x3f:if(!matrix_write(candidate.projection,candidate,command,0x3e,data))return fail("GE projection matrix index unsupported");break;
            case 0x40:case 0x41:if(!matrix_write(candidate.texture,candidate,command,0x40,data))return fail("GE texture matrix index unsupported");break;
            case 0xc4:if(data)return fail("GE nonempty/reserved palette load unsupported");++candidate.empty_palette_loads;break;
            case 0xcb:if(data)return fail("GE texture flush payload unsupported");++candidate.texture_flushes;break;
            case 0xcc:if(data)return fail("GE texture sync payload unsupported");++candidate.texture_syncs;break;
            case 0x0f:if(data)return fail("GE nonzero FINISH token unsupported");result.finish=true;break;
            case 0x0c:
                if(data || !result.finish)return fail("GE END without supported FINISH unsupported");
                result.completed=true;registers=std::move(candidate);list=result;error.clear();return true;
            default:return fail("GE draw/control/transfer/unknown command unsupported");
            }
        }
        return fail("GE state list exceeds diagnostic command budget");
    }
    // First release only, complete state-only list ending exactly at new stall.
    // Transactional synchronous/no-charge diagnostic timing, not GPU timing.
    // A retained finish handler queues an explicit interrupt and prevents list
    // completion/native caller continuation until a separate delivery backend.
    static void bind_state_only_stall_update(psprecomp::Runtime &rt,std::shared_ptr<State> owned,
        std::shared_ptr<GeCallbackServices::State> callbacks,std::function<SyncContext()> context){
        rt.register_hle("sceGe_user",0xe0d68148,[owned,callbacks,context](auto &runtime,auto &cpu){
            auto refuse=[&](const char *why){++owned->refused;runtime.stop(why);};
            const auto policy=context?context():SyncContext{};
            if(policy.timing!=SyncTiming::DiagnosticSynchronousNoCharge || !policy.dispatch_enabled || policy.in_interrupt){
                refuse("GE stall-update timing/interrupt policy unsupported");return;
            }
            const auto found=owned->lists.find(cpu.gpr[4]);
            if(owned->pending_finish || found==owned->lists.end()){refuse("GE stall-update list/pending interrupt unavailable");return;}
            const auto &before=found->second;
            if(before.retired || before.completed || before.finish || before.words || before.next_pc!=before.start || !before.stalled ||
                before.stalled->stall!=before.start){refuse("GE stall-update first-release state unsupported");return;}
            const auto stall=cpu.gpr[5]&0x0fffffff;
            if(!cpu.gpr[5] || (cpu.gpr[5]&3) || !runtime.memory().contains(cpu.gpr[5],4) || stall<=before.start ||
                (stall-before.start)/4>4096){refuse("GE stall-update address/span unsupported");return;}
            for(const auto &[id,list]:owned->lists)if(id!=cpu.gpr[4] && !list.retired){refuse("GE stall-update queued predecessor unsupported");return;}
            const auto callback=before.stalled->callback_id;
            if(!callbacks || callback>=callbacks->slots.size() || !callbacks->slots[callback]){refuse("GE stall-update callback unavailable");return;}
            const auto descriptor=*callbacks->slots[callback];
            if(descriptor.finish && (!cpu.gpr[31] || (cpu.gpr[31]&3) || !runtime.memory().contains(cpu.gpr[31],4))){
                refuse("GE stall-update saved return unavailable");return;
            }
            auto registers=owned->registers;List processed;std::string error;
            if(!process(runtime.memory(),before.start,registers,processed,error,stall)){
                ++owned->refused;runtime.stop(error);return;
            }
            if(processed.next_pc!=stall){refuse("GE stall-update requires exact terminal boundary");return;}
            processed.stalled=before.stalled;processed.stalled->stall=stall;
            if(descriptor.finish)processed.completed=false;
            runtime.memory().memory_barrier();owned->registers=std::move(registers);found->second=processed;++owned->stall_updates;
            cpu.set_gpr(2,0);
            if(descriptor.finish){
                owned->pending_finish=typename State::FinishInterrupt{cpu.gpr[4],0,stall-8,stall-4,callback,descriptor};
                cpu.pc=cpu.gpr[31];runtime.stop("GE finish interrupt pending");
            }
        });
    }
    static void bind_list_sync(psprecomp::Runtime &rt,std::shared_ptr<State> owned,
        std::function<SyncContext(psprecomp::Runtime &,const psprecomp::AllegrexContext &)> context){
        rt.register_hle("sceGe_user",0x03444eb4,[owned,context](auto &runtime,auto &cpu){
            if(owned->pending_finish){++owned->refused;runtime.stop("GE sync pending finish interrupt unavailable");return;}
            const auto policy=context?context(runtime,cpu):SyncContext{};
            unsigned result=0xffffffff;std::string error;
            if(!completed_sync_result(*owned,cpu.gpr[4],cpu.gpr[5],policy,result,error)){
                ++owned->refused;runtime.stop(error);return;
            }
            runtime.memory().memory_barrier();++owned->list_syncs;cpu.set_gpr(2,result);
        });
    }
    static void bind_draw_sync(psprecomp::Runtime &rt,std::shared_ptr<State> owned,
        std::function<SyncContext(psprecomp::Runtime &,const psprecomp::AllegrexContext &)> context){
        rt.register_hle("sceGe_user",0xb287bd61,[owned,context](auto &runtime,auto &cpu){
            if(owned->pending_finish){++owned->refused;runtime.stop("GE draw sync pending finish interrupt unavailable");return;}
            const auto policy=context?context(runtime,cpu):SyncContext{};
            unsigned result=0xffffffff;std::string error;
            if(!completed_draw_sync(*owned,cpu.gpr[4],policy,result,error)){
                ++owned->refused;runtime.stop(error);return;
            }
            runtime.memory().memory_barrier();++owned->draw_syncs;cpu.set_gpr(2,result);
        });
    }
    static void bind_enqueue(psprecomp::Runtime &rt,std::shared_ptr<State> owned){
        rt.register_hle("sceGe_user",0xab49e76a,[owned](auto &runtime,auto &cpu){
            auto refuse=[&](const std::string &why){++owned->refused;runtime.stop(why);};
            const auto start=cpu.gpr[4],stall=cpu.gpr[5],callback=cpu.gpr[6],options=cpu.gpr[7];
            if(!stall && callback==0xffffffff && !options){
                const auto id=owned->next_id;
                if(id<0x35000000 || id>=0x35000010 || owned->lists.contains(id)){refuse("GE state list diagnostic capacity/state unsupported");return;}
                auto registers=owned->registers;List list;std::string error;
                if(!process(runtime.memory(),start,registers,list,error)){refuse(error);return;}
                runtime.memory().memory_barrier();owned->registers=std::move(registers);owned->lists.emplace(id,list);
                ++owned->next_id;++owned->submissions;cpu.set_gpr(2,id);return;
            }
            if(!owned->callbacks){refuse("GE state list stall/callback/options unsupported");return;}
            const auto physical=start&0x0fffffff;
            if(!start || !stall || ((start|stall)&3) || physical!=(stall&0x0fffffff) ||
               !runtime.memory().contains(start,4) || !runtime.memory().contains(stall,4)){
                refuse("Initially stalled GE list address/stall unsupported");return;
            }
            if(callback>=owned->callbacks->slots.size() || !owned->callbacks->slots[callback]){
                refuse("Initially stalled GE list callback unavailable");return;
            }
            if(!options || (options&3) || !runtime.memory().contains(options,16)){
                refuse("Initially stalled GE list options range unsupported");return;
            }
            const auto size=runtime.memory().load32(options),context=runtime.memory().load32(options+4);
            const auto count=runtime.memory().load32(options+8),stack=runtime.memory().load32(options+12);
            if(size!=16 || context || !count || count>32 || !stack || (stack&3) || !runtime.memory().contains(stack,count*32)){
                refuse("Initially stalled GE list context/stack options unsupported");return;
            }
            for(const auto &[id,list]:owned->lists){(void)id;
                if(!list.retired && ((list.start&0x0fffffff)==physical ||
                   (list.stalled && list.stalled->stack_address==stack))){
                    refuse("Initially stalled GE duplicate active list/stack unsupported");return;
                }
            }
            const auto id=owned->next_id;
            if(id<0x35000000 || id>=0x35000010 || owned->lists.contains(id)){
                refuse("Initially stalled GE diagnostic ID capacity/state unsupported");return;
            }
            List list;list.start=physical;list.next_pc=physical;
            list.stalled=StalledSubmission{stall&0x0fffffff,callback,options,count,stack};
            owned->lists.emplace(id,list);++owned->next_id;++owned->submissions;cpu.set_gpr(2,id);
        });
    }
    void bind(psprecomp::Runtime &rt,std::shared_ptr<GeCallbackServices::State> callbacks={}){
        if(callbacks)state->callbacks=std::move(callbacks);
        bind_enqueue(rt,state);
    }
    // Enable initially stalled list registration on the unified sceGeListEnQueue handler.
    static void bind_stalled_enqueue(psprecomp::Runtime &rt,std::shared_ptr<State> owned,
                                     std::shared_ptr<GeCallbackServices::State> callbacks){
        owned->callbacks=std::move(callbacks);
        bind_enqueue(rt,std::move(owned));
    }
};
}
