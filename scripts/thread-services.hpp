#pragma once
#include "psprecomp/runtime.hpp"
#include "user-memory.hpp"
#include "vfpu-thread-state.hpp"
#include <map>
#include <optional>
#include <vector>
#include <deque>
#include <set>

namespace ff4 {
struct DormantThread {
    std::string name;
    std::uint32_t entry, priority, attributes, gp, stack_base, stack_size;
    bool ready=false;
    bool running=false;
    psprecomp::AllegrexContext context{};
    std::optional<std::uint32_t> waiting_semaphore{};
    bool sleeping=false;
    std::uint32_t wakeup_count=0;
    std::optional<std::uint64_t> delay_until{};
    bool vblank_wait=false;
    std::uint64_t timer_order=0;
    bool started=false;
    std::optional<std::uint32_t> waiting_umd{};
    bool waiting_controller=false;
};
// Diagnostic reservation only, disjoint from the loaded ELF and root stack.
// Bootstrap activation, worker readiness and optional deferred StartThread
// priority handoff, plus bounded semaphore/sleep/controller waits. No general timing or
// exit lifecycle is implemented.
struct ThreadServices {
    std::map<std::uint32_t,DormantThread> threads;
    std::uint32_t next_id=0x100, stack_top=0x09f00000;
    static constexpr std::uint32_t stack_floor=0x09e00000;
    UserMemory memory{stack_floor,0x09f00000};
    std::optional<std::uint32_t> ready_id;
    std::deque<std::uint32_t> ready_queue;
    bool allow_user_workers=false;
    bool allow_priority_handoff=false;
    bool allow_wait_switches=false;
    bool allow_start_arguments=false;
    bool allow_multiple_timers=false;
    bool allow_idle_sleep=false;
    bool allow_idle_delay=false;
    bool allow_idle_controller=false;
    bool allow_idle_semaphore=false;
    bool allow_idle_vblank=false;
    bool allow_vfpu_threads=false;
    unsigned argument_starts=0;
    std::uint64_t argument_bytes=0;
    std::function<bool()> can_handoff;
    std::function<bool(std::uint32_t)> has_pending_callbacks;
    enum class WaitKind { none,semaphore,sleep,delay,vblank,umd,controller };
    struct Handoff { std::uint32_t from,to; WaitKind wait=WaitKind::none; std::uint32_t resource=0; std::uint64_t deadline=0; };
    std::optional<Handoff> pending_handoff;
    std::optional<std::uint32_t> pending_idle_sleep;
    struct IdleDelay { std::uint32_t from; std::uint64_t deadline,order; bool vblank=false; };
    std::optional<IdleDelay> pending_idle_delay;
    std::optional<std::uint32_t> pending_idle_controller;
    struct IdleSemaphore {std::uint32_t from,resource;bool operator==(const IdleSemaphore &)const=default;};
    std::optional<IdleSemaphore> pending_idle_semaphore;
    unsigned idle_resumes=0;
    unsigned completed_handoffs=0;
    unsigned completed_wait_switches=0;
    unsigned wake_calls=0,resumed_sleepers=0,credited_wakes=0,consumed_wakes=0;
    std::uint64_t virtual_us=0;
    unsigned delays=0,expired_delays=0;
    unsigned vblank_waits=0,expired_vblank_waits=0;
    std::uint64_t timer_serial=0;
    std::vector<std::uint32_t> exit_status_queries;
    void bind_exit_status(psprecomp::Runtime &runtime) {
        runtime.register_hle("ThreadManForUser",0x3b183e26,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto id=ctx.gpr[4]; const auto found=threads.find(id);
                std::uint32_t result=0x80020198; // unknown thread, no implicit self alias
                if (found!=threads.end()) {
                    const auto &t=found->second;
                    const unsigned active=unsigned(t.ready)+unsigned(t.running)+unsigned(t.sleeping)+
                        unsigned(t.waiting_semaphore.has_value())+unsigned(t.delay_until.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.waiting_controller);
                    if (active>1 || (t.vblank_wait && !t.delay_until) || (active && !t.started)) {
                        rt.stop("Unsupported exit-status inconsistent thread state"); return;
                    }
                    if (!active && t.started) {
                        rt.stop("Thread exit-status lifecycle unimplemented"); return;
                    }
                    result=active?0x800201a4:0x800201a2;
                }
                if (exit_status_queries.size()>=4096) { rt.stop("Diagnostic exit-status query capacity exhausted"); return; }
                exit_status_queries.push_back(id); ctx.set_gpr(2,result);
            });
    }
    std::optional<std::uint32_t> current_id() const {
        std::optional<std::uint32_t> result;
        for (const auto &[id,t]:threads) if (t.running) {
            if (result || t.ready || t.sleeping || t.waiting_semaphore || t.delay_until || t.waiting_umd || t.waiting_controller) return {};
            result=id;
        }
        return result;
    }
    std::optional<std::uint32_t> best_ready() const {
        std::optional<std::uint32_t> result;
        for (const auto id:ready_queue) {
            const auto t=threads.find(id);
            if (t==threads.end() || !t->second.ready || t->second.running || t->second.sleeping || t->second.waiting_semaphore || t->second.delay_until || t->second.waiting_umd || t->second.waiting_controller)
                return {};
            if (!result || t->second.priority<threads.at(*result).priority) result=id;
        }
        return result;
    }
    bool has_pending_transition() const {
        return pending_handoff.has_value() || pending_idle_sleep.has_value() ||
               pending_idle_delay.has_value() || pending_idle_controller.has_value() ||
               pending_idle_semaphore.has_value();
    }
    static bool same_thread(const DormantThread &a,const DormantThread &b) {
        return a.name==b.name && a.entry==b.entry && a.priority==b.priority &&
               a.attributes==b.attributes && a.gp==b.gp &&
               a.stack_base==b.stack_base && a.stack_size==b.stack_size &&
               a.ready==b.ready && a.running==b.running &&
               same_context(a.context,b.context) &&
               a.waiting_semaphore==b.waiting_semaphore && a.sleeping==b.sleeping &&
               a.wakeup_count==b.wakeup_count && a.delay_until==b.delay_until &&
               a.vblank_wait==b.vblank_wait && a.timer_order==b.timer_order &&
               a.started==b.started && a.waiting_umd==b.waiting_umd &&
               a.waiting_controller==b.waiting_controller;
    }
    bool valid_switch_call(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &ctx) const {
        return !has_pending_transition() && can_handoff && can_handoff() && ctx.gpr[31] &&
            !(ctx.gpr[31]&3) && rt.memory().contains(ctx.gpr[31],4);
    }
    bool request_wait(psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx,WaitKind kind,std::uint32_t resource=0) {
        const auto from=current_id(),to=best_ready();
        if(kind==WaitKind::semaphore && resource && !to && can_request_idle_semaphore(rt,ctx)){
            ctx.set_gpr(2,0);ctx.pc=ctx.gpr[31];threads.at(*from).context=ctx;
            pending_idle_semaphore=IdleSemaphore{*from,resource};rt.stop("Idle semaphore wait pending");return true;
        }
        if(kind==WaitKind::controller && !resource && allow_idle_controller && from && !to &&
           ready_queue.empty() && !ready_id && can_request_controller_wait(rt,ctx)){
            ctx.set_gpr(2,0);ctx.pc=ctx.gpr[31];threads.at(*from).context=ctx;
            pending_idle_controller=*from;rt.stop("Idle controller read pending");return true;
        }
        if (allow_idle_sleep && kind==WaitKind::sleep && allow_wait_switches && from && !to &&
            ready_queue.empty() && !ready_id && valid_switch_call(rt,ctx)) {
            ctx.set_gpr(2,0); ctx.pc=ctx.gpr[31]; threads.at(*from).context=ctx;
            pending_idle_sleep=*from; rt.stop("Idle sleep pending"); return true;
        }
        if (!allow_wait_switches || !from || !to || kind==WaitKind::none || !valid_switch_call(rt,ctx) ||
            threads.at(*from).sleeping || threads.at(*from).waiting_semaphore || threads.at(*from).delay_until || threads.at(*from).waiting_umd || threads.at(*from).waiting_controller) {
            rt.stop("Unsupported wait scheduling state/idle/interrupts"); return false;
        }
        ctx.set_gpr(2,0); ctx.pc=ctx.gpr[31];
        threads.at(*from).context=ctx;
        pending_handoff=Handoff{*from,*to,kind,resource};
        rt.stop("Thread wait switch pending"); return true;
    }
    bool wake_semaphore_waiter(psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx,
                               std::uint32_t id,std::uint32_t semaphore) {
        const auto from=current_id(); const auto found=threads.find(id);
        if (!allow_wait_switches || !from || has_pending_transition() || found==threads.end() ||
            found->second.running || found->second.ready || found->second.sleeping || found->second.delay_until || found->second.waiting_umd || found->second.waiting_controller ||
            found->second.waiting_semaphore!=semaphore ||
            std::find(ready_queue.begin(),ready_queue.end(),id)!=ready_queue.end()) {
            rt.stop("Unsupported semaphore wake scheduling state"); return false;
        }
        auto selected=id;
        if (!ready_queue.empty()) {
            const auto best=best_ready();
            if (!best) { rt.stop("Invalid ready queue on semaphore wake"); return false; }
            if (threads.at(*best).priority<=found->second.priority) selected=*best;
        }
        const bool preempt=threads.at(selected).priority<threads.at(*from).priority;
        if (preempt && (!allow_priority_handoff || !valid_switch_call(rt,ctx))) {
            rt.stop("Unsupported semaphore wake priority/interrupt state"); return false;
        }
        found->second.waiting_semaphore.reset(); found->second.ready=true;
        ready_queue.push_back(id); ready_id=ready_queue.front();
        ctx.set_gpr(2,0);
        if (preempt) {
            ctx.pc=ctx.gpr[31]; threads.at(*from).context=ctx;
            pending_handoff=Handoff{*from,selected}; rt.stop("Priority handoff pending");
        }
        return true;
    }
    void bind_sleep(psprecomp::Runtime &runtime) {
        runtime.register_hle("Kernel_Library",0x293b45b8,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto id=current_id();
                if (!id) { rt.stop("GetThreadId requires one running thread"); return; }
                ctx.set_gpr(2,*id);
            });
        runtime.register_hle("ThreadManForUser",0x82826f70,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto id=current_id();
                if (!id || !has_pending_callbacks) { rt.stop("SleepThreadCB requires known thread/callback state"); return; }
                if (has_pending_callbacks(*id)) { rt.stop("SleepThreadCB callback delivery unimplemented"); return; }
                auto &count=threads.at(*id).wakeup_count;
                if (count) { --count; ++consumed_wakes; ctx.set_gpr(2,0); return; }
                request_wait(rt,ctx,WaitKind::sleep);
            });
    }
    void bind_wakeup(psprecomp::Runtime &runtime) {
        runtime.register_hle("ThreadManForUser",0xd59ead2f,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto from=current_id(); const auto id=ctx.gpr[4];
                if (!from || has_pending_transition()) { rt.stop("WakeupThread requires known scheduling state"); return; }
                if (id==*from) { ctx.set_gpr(2,0x80020197); return; }
                const auto found=threads.find(id);
                if (found==threads.end()) { ctx.set_gpr(2,0x80020198); return; }
                auto &target=found->second;
                if (!target.sleeping) {
                    // Only the observed live ready-thread contract is enabled.
                    if (!target.ready || target.running || target.waiting_semaphore || target.delay_until || target.waiting_umd || target.waiting_controller ||
                        std::count(ready_queue.begin(),ready_queue.end(),id)!=1) {
                        rt.stop("Unsupported wake credit target state"); return;
                    }
                    if (target.wakeup_count==0x7fffffff) { rt.stop("Diagnostic wake credit capacity exhausted"); return; }
                    ++target.wakeup_count; ++credited_wakes; ++wake_calls; ctx.set_gpr(2,0); return;
                }
                if (!allow_wait_switches || target.running || target.ready || target.waiting_semaphore || target.delay_until || target.waiting_umd || target.waiting_controller ||
                    target.wakeup_count || std::find(ready_queue.begin(),ready_queue.end(),id)!=ready_queue.end() ||
                    !has_pending_callbacks || has_pending_callbacks(id)) {
                    rt.stop("Unsupported sleeping wake target/callback state"); return;
                }
                auto selected=id;
                if (!ready_queue.empty()) {
                    const auto best=best_ready();
                    if (!best) { rt.stop("Invalid ready queue on thread wake"); return; }
                    if (threads.at(*best).priority<=target.priority) selected=*best;
                }
                const bool preempt=threads.at(selected).priority<threads.at(*from).priority;
                if (preempt && (!allow_priority_handoff || !valid_switch_call(rt,ctx))) {
                    rt.stop("Unsupported thread wake priority/interrupt state"); return;
                }
                target.sleeping=false; target.ready=true; ready_queue.push_back(id); ready_id=ready_queue.front();
                ++resumed_sleepers; ++wake_calls; ctx.set_gpr(2,0);
                if (preempt) {
                    ctx.pc=ctx.gpr[31]; threads.at(*from).context=ctx;
                    pending_handoff=Handoff{*from,selected}; rt.stop("Priority handoff pending");
                }
            });
    }
    static bool same_context(const psprecomp::AllegrexContext &a,const psprecomp::AllegrexContext &b) {
        if (a.gpr!=b.gpr || a.pc!=b.pc || a.hi!=b.hi || a.lo!=b.lo ||
            a.fcr31!=b.fcr31 || a.vfpu_ctrl!=b.vfpu_ctrl) return false;
        for (unsigned i=0;i<32;++i) if (a.fpr_bits(i)!=b.fpr_bits(i)) return false;
        for (unsigned i=0;i<128;++i)
            if (std::bit_cast<std::uint32_t>(a.vfpu[i])!=std::bit_cast<std::uint32_t>(b.vfpu[i])) return false;
        return true;
    }
    // A timed HLE result is distinct from DelayThread: exact supplied duration,
    // arbitrary result bits, and no use of the guest's argument registers.
    // This bounded path requires another ready thread; idle completion remains
    // the responsibility of the existing idle/event engine.
    bool can_request_timed_result(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &ctx,std::uint64_t duration) const {
        const auto from=current_id(),to=best_ready();
        if (!allow_wait_switches || !from || !to || *from==*to || !duration ||
            virtual_us>UINT64_MAX-duration || timer_serial==UINT64_MAX ||
            !valid_switch_call(rt,ctx) || !has_pending_callbacks || has_pending_callbacks(*from) ||
            !threads.at(*from).started || !threads.at(*to).started ||
            ready_queue.empty() || ready_id!=ready_queue.front()) return false;
        std::set<std::uint32_t> queued;
        for (const auto id:ready_queue) if (!queued.insert(id).second) return false;
        std::set<std::uint64_t> orders;
        for (const auto &[id,t]:threads) {
            const unsigned active=unsigned(t.running)+unsigned(t.ready)+unsigned(t.sleeping)+
                unsigned(t.waiting_semaphore.has_value())+unsigned(t.delay_until.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.waiting_controller);
            if (active>1 || (active && !t.started) || (t.vblank_wait && !t.delay_until) ||
                t.ready!=queued.contains(id)) return false;
            if (t.delay_until && (!allow_multiple_timers || *t.delay_until<=virtual_us ||
                !t.timer_order || t.timer_order>timer_serial || !orders.insert(t.timer_order).second)) return false;
        }
        return true;
    }
    // Ready-peer and idle-reader controller waits consume no timer or timer_serial.
    bool can_request_controller_wait(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &ctx) const {
        const auto from=current_id(),to=best_ready();
        if(to){
            if (!allow_wait_switches || !from || *from==*to ||
                !valid_switch_call(rt,ctx) || !has_pending_callbacks || has_pending_callbacks(*from) ||
                !threads.at(*from).started || !threads.at(*to).started ||
                ready_queue.empty() || ready_id!=ready_queue.front()) return false;
            std::set<std::uint32_t> queued;
            for (const auto id:ready_queue) if (!queued.insert(id).second) return false;
            unsigned timers=0; std::set<std::uint64_t> orders;
            for (const auto &[id,t]:threads) {
                const unsigned active=unsigned(t.running)+unsigned(t.ready)+unsigned(t.sleeping)+
                    unsigned(t.waiting_semaphore.has_value())+unsigned(t.delay_until.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.waiting_controller);
                if (active>1 || (active && !t.started) || (t.vblank_wait && !t.delay_until) ||
                    t.ready!=queued.contains(id)) return false;
                if (t.delay_until && (*t.delay_until<=virtual_us || !t.timer_order || t.timer_order>timer_serial ||
                    !orders.insert(t.timer_order).second || (++timers>1 && !allow_multiple_timers))) return false;
            }
            return true;
        }
        if(!allow_idle_controller || !allow_wait_switches || !from || !ready_queue.empty() || ready_id ||
           !valid_switch_call(rt,ctx) || !threads.at(*from).started || !has_pending_callbacks)return false;
        unsigned timers=0;std::set<std::uint64_t> orders;
        for(const auto &[id,t]:threads){
            const unsigned active=unsigned(t.running)+unsigned(t.ready)+unsigned(t.sleeping)+unsigned(t.waiting_controller)+
                unsigned(t.waiting_semaphore.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.delay_until.has_value());
            if(active>1 || (active && !t.started) || t.ready || t.waiting_controller ||
               (t.running && id!=*from) || (t.vblank_wait && !t.delay_until) || has_pending_callbacks(id))return false;
            if(t.delay_until && (*t.delay_until<=virtual_us || !t.timer_order || t.timer_order>timer_serial ||
               !orders.insert(t.timer_order).second || (++timers>1 && !allow_multiple_timers)))return false;
        }
        return true;
    }
    // Exact-duration HLE result for a last running thread. This stages only;
    // the existing idle engine must arbitrate earlier timers/external events.
    bool can_request_idle_timed_result(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &ctx,std::uint64_t duration)const{
        const auto from=current_id();
        if(!allow_idle_delay || !allow_wait_switches || !from || !duration || virtual_us>UINT64_MAX-duration ||
           timer_serial==UINT64_MAX || !ready_queue.empty() || ready_id || !valid_switch_call(rt,ctx) ||
           !has_pending_callbacks || !threads.at(*from).started)return false;
        unsigned timers=0;std::set<std::uint64_t> orders;
        for(const auto &[id,t]:threads){
            const unsigned active=unsigned(t.running)+unsigned(t.ready)+unsigned(t.sleeping)+unsigned(t.waiting_controller)+
                unsigned(t.waiting_semaphore.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.delay_until.has_value());
            if(active>1 || (active && !t.started) || t.ready || (t.running && id!=*from) ||
               (t.vblank_wait && !t.delay_until) || has_pending_callbacks(id))return false;
            if(t.delay_until && (*t.delay_until<=virtual_us || !t.timer_order || t.timer_order>timer_serial ||
               !orders.insert(t.timer_order).second || (++timers>1 && !allow_multiple_timers)))return false;
        }
        return true;
    }
    bool request_idle_timed_result(psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx,std::uint64_t duration,std::uint32_t result){
        if(!can_request_idle_timed_result(rt,ctx,duration)){rt.stop("Idle timed HLE result scheduling unavailable");return false;}
        const auto from=*current_id();ctx.set_gpr(2,result);ctx.pc=ctx.gpr[31];threads.at(from).context=ctx;
        pending_idle_delay=IdleDelay{from,virtual_us+duration,timer_serial+1};rt.stop("Idle delay pending");return true;
    }
    bool can_request_idle_semaphore(psprecomp::Runtime &rt,const psprecomp::AllegrexContext &ctx)const{
        const auto from=current_id();
        if(!allow_idle_semaphore || !allow_wait_switches || !from || !ready_queue.empty() || ready_id ||
           !valid_switch_call(rt,ctx) || !has_pending_callbacks || !threads.at(*from).started)return false;
        unsigned timers=0;std::set<std::uint64_t> orders;
        for(const auto &[id,t]:threads){
            const unsigned active=unsigned(t.running)+unsigned(t.ready)+unsigned(t.sleeping)+unsigned(t.waiting_controller)+
                unsigned(t.waiting_semaphore.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.delay_until.has_value());
            if(active>1 || (active && !t.started) || t.ready || (t.running && id!=*from) ||
               (t.vblank_wait && !t.delay_until) || has_pending_callbacks(id))return false;
            if(t.delay_until && (*t.delay_until<=virtual_us || !t.timer_order || t.timer_order>timer_serial ||
               !orders.insert(t.timer_order).second || (++timers>1 && !allow_multiple_timers)))return false;
        }
        return true;
    }
    bool request_timed_result(psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx,
                              std::uint64_t duration,std::uint32_t result) {
        if (!can_request_timed_result(rt,ctx,duration)) {
            rt.stop("Timed HLE result scheduling unavailable"); return false;
        }
        const auto from=*current_id();
        if (!request_wait(rt,ctx,WaitKind::delay)) return false;
        ctx.set_gpr(2,result); threads.at(from).context=ctx;
        pending_handoff->deadline=virtual_us+duration; ++delays;
        return true;
    }
    // Diagnostic virtual time, no automatic CPU accounting or idle engine.
    // Multiple deadlines are opt-in. Unknown stops never advance the clock.
    void bind_delay(psprecomp::Runtime &runtime) {
        runtime.register_hle("ThreadManForUser",0x68da9e36,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto id=current_id(),best=best_ready(); const auto usec=ctx.gpr[4];
                if (!id || (!best && !allow_idle_delay) || !has_pending_callbacks || has_pending_callbacks(*id) || usec<2) {
                    rt.stop("Unsupported timed wait callback/short-delay/idle state"); return;
                }
                for (const auto &[uid,t]:threads) if (t.delay_until && !allow_multiple_timers) {
                    rt.stop("Multiple outstanding timed waits unimplemented"); return;
                }
                const std::uint64_t duration=usec<200?210ull:static_cast<std::uint64_t>(usec)+10;
                if (virtual_us>UINT64_MAX-duration || timer_serial==UINT64_MAX) { rt.stop("Virtual delay deadline overflow"); return; }
                if (!best && allow_idle_delay && allow_wait_switches && ready_queue.empty() && !ready_id && valid_switch_call(rt,ctx)) {
                    ctx.set_gpr(2,0); ctx.pc=ctx.gpr[31]; threads.at(*id).context=ctx;
                    pending_idle_delay=IdleDelay{*id,virtual_us+duration,timer_serial+1};
                    rt.stop("Idle delay pending"); return;
                }
                if (!request_wait(rt,ctx,WaitKind::delay)) return;
                pending_handoff->deadline=virtual_us+duration; ++delays;
            });
    }
    static std::optional<std::uint64_t> next_vblank_deadline(std::uint64_t now) {
        // Exact 60000/1001 Hz diagnostic cadence, rounded up to microseconds.
        // Virtual phase starts at zero; this is not a GPU/framebuffer model.
        const auto frame=(now/50050)*3+(now%50050)*3/50050+1;
        const auto remainder=((frame%3)*50050+2)/3;
        if (frame/3>(UINT64_MAX-remainder)/50050) return {};
        return (frame/3)*50050+remainder;
    }
    void bind_vblank(psprecomp::Runtime &runtime) {
        runtime.register_hle("sceDisplay",0x46f186c3,
            [this](psprecomp::Runtime &rt,psprecomp::AllegrexContext &ctx) {
                const auto id=current_id();
                const auto deadline=next_vblank_deadline(virtual_us);
                if (!id || !has_pending_callbacks || has_pending_callbacks(*id) || !deadline || timer_serial==UINT64_MAX) {
                    rt.stop("Unsupported vblank callback/deadline state"); return;
                }
                if(!best_ready() && allow_idle_vblank){
                    const auto duration=*deadline-virtual_us;
                    if(!request_idle_timed_result(rt,ctx,duration,0))return;
                    pending_idle_delay->vblank=true;rt.stop("Idle vblank wait pending");return;
                }
                for (const auto &[uid,t]:threads) if (t.delay_until && !allow_multiple_timers) {
                    rt.stop("Multiple outstanding timed waits unimplemented"); return;
                }
                if (!request_wait(rt,ctx,WaitKind::vblank)) return;
                pending_handoff->deadline=*deadline; ++vblank_waits;
            });
    }
    // Only after Runtime::run has returned from an explicit diagnostic boundary.
    bool advance_time_at_boundary(psprecomp::Runtime &rt,std::uint64_t elapsed) {
        const auto from=current_id();
        if (!rt.stopped() || rt.stop_reason()!="Virtual clock boundary" || pending_handoff || pending_idle_sleep || pending_idle_delay || pending_idle_controller || pending_idle_semaphore || !from ||
            !can_handoff || !can_handoff() || virtual_us>UINT64_MAX-elapsed) return false;
        std::vector<std::uint32_t> due; unsigned outstanding=0;
        for (const auto &[id,t]:threads) if (t.delay_until) {
            if ((++outstanding>1 && !allow_multiple_timers) || t.ready || t.running || t.sleeping || t.waiting_semaphore || t.waiting_umd || t.waiting_controller ||
                std::find(ready_queue.begin(),ready_queue.end(),id)!=ready_queue.end()) return false;
            if (*t.delay_until<=virtual_us+elapsed) due.push_back(id);
        }
        std::sort(due.begin(),due.end(),[&](auto a,auto b) {
            const auto &x=threads.at(a),&y=threads.at(b);
            return std::pair{*x.delay_until,x.timer_order}<std::pair{*y.delay_until,y.timer_order};
        });
        std::optional<std::uint32_t> selected;
        for (const auto id:due) {
            if (!has_pending_callbacks || has_pending_callbacks(id)) return false;
            if (!selected || threads.at(id).priority<threads.at(*selected).priority) selected=id;
        }
        if (selected) {
            if (!ready_queue.empty()) {
                const auto best=best_ready(); if (!best) return false;
                if (threads.at(*best).priority<=threads.at(*selected).priority) selected=best;
            }
        }
        const bool preempt=selected && threads.at(*selected).priority<threads.at(*from).priority;
        if (preempt && (!allow_priority_handoff || !rt.cpu().pc || (rt.cpu().pc&3) || !rt.memory().contains(rt.cpu().pc,4))) return false;
        virtual_us+=elapsed;
        for (const auto id:due) {
            auto &t=threads.at(id); t.delay_until.reset(); t.ready=true;
            if (t.vblank_wait) ++expired_vblank_waits; else ++expired_delays;
            t.vblank_wait=false; t.timer_order=0;
            ready_queue.push_back(id); ready_id=ready_queue.front();
        }
        if (preempt) {
            threads.at(*from).context=rt.cpu(); pending_handoff=Handoff{*from,*selected};
            rt.stop("Priority handoff pending");
        }
        return true;
    }
    // After native guest frames unwind only. External events at or before the
    // next thread timer must be handled by their own backend, never skipped.
    std::optional<Handoff> resume_idle_at_next_timer(psprecomp::Runtime &rt,
        std::optional<std::uint64_t> external_deadline={},
        const std::function<bool(std::uint64_t)> &before_commit={}) {
        const auto from=current_id();
        const bool delay=pending_idle_delay.has_value();
        const bool vblank=delay && pending_idle_delay->vblank;
        const bool controller=pending_idle_controller.has_value();
        const bool semaphore=pending_idle_semaphore.has_value();
        if (unsigned(delay)+unsigned(controller)+unsigned(semaphore)+unsigned(pending_idle_sleep.has_value())!=1 ||
            (delay?(!allow_idle_delay || (vblank && !allow_idle_vblank)):(controller?!allow_idle_controller:(semaphore?!allow_idle_semaphore:!allow_idle_sleep))) ||
            (controller && before_commit) || !allow_wait_switches || !from ||
            *from!=(delay?pending_idle_delay->from:(controller?*pending_idle_controller:(semaphore?pending_idle_semaphore->from:*pending_idle_sleep))) ||
            (semaphore && !pending_idle_semaphore->resource) ||
            !rt.stopped() || rt.stop_reason()!=(delay?(vblank?"Idle vblank wait pending":"Idle delay pending"):(controller?"Idle controller read pending":(semaphore?"Idle semaphore wait pending":"Idle sleep pending"))) || pending_handoff ||
            !ready_queue.empty() || ready_id || !can_handoff || !can_handoff() ||
            !has_pending_callbacks || has_pending_callbacks(*from) ||
            !same_context(rt.cpu(),threads.at(*from).context)) return {};
        std::optional<std::uint64_t> next;
        unsigned outstanding=0; std::set<std::uint64_t> orders;
        if (delay) {
            if (pending_idle_delay->deadline<=virtual_us || timer_serial==UINT64_MAX || pending_idle_delay->order!=timer_serial+1) return {};
            if(vblank && next_vblank_deadline(virtual_us)!=pending_idle_delay->deadline)return {};
            next=pending_idle_delay->deadline; orders.insert(pending_idle_delay->order); ++outstanding;
        }
        for (const auto &[id,t]:threads) {
            const unsigned active=unsigned(t.running)+unsigned(t.ready)+unsigned(t.sleeping)+
                unsigned(t.waiting_semaphore.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.waiting_controller)+unsigned(t.delay_until.has_value());
            if (t.ready || active>1 || (t.running && id!=*from) || (t.vblank_wait && !t.delay_until)) return {};
            if((controller || semaphore || vblank) && ((active && !t.started) || ((controller || semaphore) && t.waiting_controller) || has_pending_callbacks(id) ||
                (t.delay_until && t.timer_order>timer_serial)))return {};
            if (t.delay_until) {
                if ((++outstanding>1 && !allow_multiple_timers) || *t.delay_until<=virtual_us ||
                    !t.timer_order || !orders.insert(t.timer_order).second) return {};
                if (!next || *t.delay_until<*next) next=*t.delay_until;
            }
        }
        if (!next || (external_deadline && *external_deadline<=*next)) return {};
        std::vector<std::uint32_t> due;
        for (const auto &[id,t]:threads) if (t.delay_until==next) {
            if (has_pending_callbacks(id)) return {};
            due.push_back(id);
        }
        if (delay && pending_idle_delay->deadline==*next) due.push_back(*from);
        auto order=[&](auto id) { return delay && id==*from?pending_idle_delay->order:threads.at(id).timer_order; };
        std::sort(due.begin(),due.end(),[&](auto a,auto b) { return order(a)<order(b); });
        auto selected=due.front();
        for (const auto id:due) if (threads.at(id).priority<threads.at(selected).priority) selected=id;
        const auto pc=threads.at(selected).context.pc;
        if (!pc || (pc&3) || !rt.memory().contains(pc,4)) return {};
        // Serialized external event at the selected time, after all validation.
        // Callback must not change scheduler/CPU/RAM and must be atomic on false.
        if (before_commit && !before_commit(*next)) return {};
        // Commit park, expiry and selection after the validated external event.
        const auto deadline=delay?pending_idle_delay->deadline:0;
        const auto semaphore_id=semaphore?pending_idle_semaphore->resource:0;
        auto &parent=threads.at(*from); parent.running=false;
        if (delay) {
            parent.delay_until=deadline; parent.timer_order=++timer_serial;parent.vblank_wait=vblank;
            if(vblank)++vblank_waits;else ++delays;
        } else if(controller)parent.waiting_controller=true;
        else if(semaphore)parent.waiting_semaphore=semaphore_id;
        else parent.sleeping=true;
        virtual_us=*next;
        for (const auto id:due) {
            auto &t=threads.at(id); t.delay_until.reset(); t.ready=true;
            if (t.vblank_wait) ++expired_vblank_waits; else ++expired_delays;
            t.vblank_wait=false; t.timer_order=0; ready_queue.push_back(id);
        }
        ready_queue.erase(std::find(ready_queue.begin(),ready_queue.end(),selected));
        if (ready_queue.empty()) ready_id.reset(); else ready_id=ready_queue.front();
        auto &child=threads.at(selected); child.ready=false; child.running=true;
        rt.cpu()=child.context;
        psprecomp::set_runtime_thread_identity(static_cast<std::int32_t>(selected),child.name);
        pending_idle_sleep.reset(); pending_idle_delay.reset(); pending_idle_controller.reset();pending_idle_semaphore.reset(); ++idle_resumes;
        if (*from!=selected) { ++completed_handoffs; ++completed_wait_switches; }
        return Handoff{*from,selected,delay?(vblank?WaitKind::vblank:WaitKind::delay):(controller?WaitKind::controller:(semaphore?WaitKind::semaphore:WaitKind::sleep)),semaphore_id,deadline};
    }
    // Observed external UMD event while a last-thread delay is staged. No CB wait.
    std::optional<Handoff> resume_idle_at_umd_event(psprecomp::Runtime &rt,std::uint64_t at) {
        const auto from=current_id();
        if (!allow_idle_delay || !allow_wait_switches || !from || !pending_idle_delay || pending_idle_sleep || pending_idle_controller || pending_idle_semaphore || pending_handoff ||
            pending_idle_delay->from!=*from || !rt.stopped() || rt.stop_reason()!="Idle delay pending" ||
            !can_handoff || !can_handoff() || !has_pending_callbacks || has_pending_callbacks(*from) ||
            !ready_queue.empty() || ready_id || !same_context(rt.cpu(),threads.at(*from).context) ||
            at<=virtual_us || pending_idle_delay->deadline<=at || timer_serial==UINT64_MAX ||
            pending_idle_delay->order!=timer_serial+1) return {};
        std::vector<std::uint32_t> waiters; std::set<std::uint64_t> orders;
        orders.insert(pending_idle_delay->order);
        for (const auto &[id,t]:threads) {
            const unsigned active=unsigned(t.running)+unsigned(t.ready)+unsigned(t.sleeping)+
                unsigned(t.waiting_semaphore.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.waiting_controller)+unsigned(t.delay_until.has_value());
            if (t.ready || active>1 || (t.running && id!=*from) || (t.vblank_wait && !t.delay_until)) return {};
            if (t.delay_until && (*t.delay_until<=at || !t.timer_order || !orders.insert(t.timer_order).second)) return {};
            if (t.waiting_umd) {
                if (*t.waiting_umd!=0x20 || !t.started || t.context.gpr[2]!=0) return {};
                waiters.push_back(id);
            }
        }
        if (waiters.size()!=1 || !allow_multiple_timers) return {};
        const auto to=waiters.front(),pc=threads.at(to).context.pc;
        if (!pc || (pc&3) || !rt.memory().contains(pc,4)) return {};
        const auto deadline=pending_idle_delay->deadline;
        auto &parent=threads.at(*from); parent.running=false; parent.delay_until=deadline;
        parent.timer_order=++timer_serial; ++delays; virtual_us=at;
        auto &child=threads.at(to); child.waiting_umd.reset(); child.running=true;
        rt.cpu()=child.context; psprecomp::set_runtime_thread_identity(static_cast<std::int32_t>(to),child.name);
        pending_idle_delay.reset(); ++idle_resumes; ++completed_handoffs; ++completed_wait_switches;
        return Handoff{*from,to,WaitKind::delay,0,deadline};
    }
    bool can_resume_idle_controller(psprecomp::Runtime &rt,std::uint32_t id) const {
        const auto owner=current_id();const auto target=threads.find(id);
        if(!owner || id==*owner || target==threads.end() || !allow_idle_delay || !allow_wait_switches ||
           !pending_idle_delay || pending_idle_delay->from!=*owner || pending_idle_sleep || pending_idle_controller || pending_idle_semaphore || pending_handoff ||
           !rt.stopped() || rt.stop_reason()!="Idle delay pending" || !ready_queue.empty() || ready_id ||
           !can_handoff || !can_handoff() || !has_pending_callbacks || !threads.at(*owner).started ||
           !same_context(rt.cpu(),threads.at(*owner).context) || pending_idle_delay->deadline<=virtual_us ||
           timer_serial==UINT64_MAX || pending_idle_delay->order!=timer_serial+1 ||
           !target->second.waiting_controller || !target->second.started || !target->second.context.pc ||
           (target->second.context.pc&3) || !rt.memory().contains(target->second.context.pc,4))return false;
        unsigned timers=1;std::set<std::uint64_t> orders{pending_idle_delay->order};
        for(const auto &[uid,t]:threads){
            const unsigned active=unsigned(t.running)+unsigned(t.ready)+unsigned(t.sleeping)+unsigned(t.waiting_controller)+
                unsigned(t.waiting_semaphore.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.delay_until.has_value());
            if(active>1 || (active && !t.started) || t.ready || (t.running && uid!=*owner) ||
               (t.vblank_wait && !t.delay_until) || has_pending_callbacks(uid))return false;
            if(t.delay_until && (*t.delay_until<=virtual_us || !t.timer_order || t.timer_order>timer_serial ||
               !orders.insert(t.timer_order).second || (++timers>1 && !allow_multiple_timers)))return false;
        }
        return true;
    }
    // After native unwind only: a delivered controller record wakes its reader
    // while the last running thread's DelayThread request is staged.
    std::optional<Handoff> resume_idle_controller(psprecomp::Runtime &rt,std::uint32_t id,std::uint32_t result){
        if(!can_resume_idle_controller(rt,id))return {};
        const auto from=*current_id();const auto deadline=pending_idle_delay->deadline;
        auto &parent=threads.at(from);parent.running=false;parent.delay_until=deadline;parent.timer_order=++timer_serial;
        auto &child=threads.at(id);child.waiting_controller=false;child.running=true;child.context.set_gpr(2,result);
        rt.cpu()=child.context;psprecomp::set_runtime_thread_identity(static_cast<std::int32_t>(id),child.name);
        pending_idle_delay.reset();++delays;++idle_resumes;++completed_handoffs;++completed_wait_switches;
        return Handoff{from,id,WaitKind::delay,0,deadline};
    }
    // One controller reader and all timers expiring at its sample event share
    // one ready-queue/priority decision. Reader-first is explicit tie policy.
    // Publication callback runs only after all checks; it must be atomic on
    // false and cannot change scheduler/CPU state. Call after native unwind.
    std::optional<Handoff> resume_idle_at_controller_event(psprecomp::Runtime &rt,std::uint32_t reader,std::uint64_t at,
        const std::function<bool()> &publish,std::optional<std::uint64_t> other_event={}){
        const auto owner=current_id();const auto target=threads.find(reader);
        const bool idle_reader=pending_idle_controller.has_value();
        if(!owner || target==threads.end() || !publish || !allow_wait_switches || pending_idle_sleep || pending_idle_semaphore || pending_handoff ||
           !rt.stopped() || !ready_queue.empty() || ready_id ||
           !can_handoff || !can_handoff() || !has_pending_callbacks || !threads.at(*owner).started ||
           !same_context(rt.cpu(),threads.at(*owner).context) || at<=virtual_us ||
           (other_event && *other_event<=at) || !target->second.started)return {};
        if(idle_reader){
            if(!allow_idle_controller || pending_idle_delay || *pending_idle_controller!=reader || reader!=*owner ||
               rt.stop_reason()!="Idle controller read pending" || target->second.waiting_controller)return {};
        }else if(!allow_idle_delay || reader==*owner || !pending_idle_delay || pending_idle_delay->from!=*owner ||
                 rt.stop_reason()!="Idle delay pending" || pending_idle_delay->deadline<at || timer_serial==UINT64_MAX ||
                 pending_idle_delay->order!=timer_serial+1 || !target->second.waiting_controller)return {};
        unsigned timers=idle_reader?0:1;std::set<std::uint64_t> orders;
        if(!idle_reader)orders.insert(pending_idle_delay->order);
        std::vector<std::uint32_t> due;
        for(const auto &[id,t]:threads){
            const unsigned active=unsigned(t.running)+unsigned(t.ready)+unsigned(t.sleeping)+unsigned(t.waiting_controller)+
                unsigned(t.waiting_semaphore.has_value())+unsigned(t.waiting_umd.has_value())+unsigned(t.delay_until.has_value());
            if(active>1 || (active && !t.started) || t.ready || (t.running && id!=*owner) ||
               (t.waiting_controller && id!=reader) || (t.vblank_wait && !t.delay_until) || has_pending_callbacks(id))return {};
            if(t.delay_until){
                if(*t.delay_until<at || !t.timer_order || t.timer_order>timer_serial ||
                   !orders.insert(t.timer_order).second || (++timers>1 && !allow_multiple_timers))return {};
                if(*t.delay_until==at)due.push_back(id);
            }
        }
        if(!idle_reader && pending_idle_delay->deadline==at)due.push_back(*owner);
        auto order=[&](auto id){return !idle_reader && id==*owner?pending_idle_delay->order:threads.at(id).timer_order;};
        std::sort(due.begin(),due.end(),[&](auto a,auto b){return order(a)<order(b);});
        auto selected=reader;
        for(const auto id:due)if(threads.at(id).priority<threads.at(selected).priority)selected=id;
        for(const auto id:due){const auto pc=threads.at(id).context.pc;if(!pc || (pc&3) || !rt.memory().contains(pc,4))return {};}
        const auto pc=target->second.context.pc;if(!pc || (pc&3) || !rt.memory().contains(pc,4))return {};
        if(!publish())return {};
        const auto from=*owner;const auto deadline=idle_reader?0:pending_idle_delay->deadline;
        auto &parent=threads.at(from);parent.running=false;
        if(!idle_reader){parent.delay_until=deadline;parent.timer_order=++timer_serial;++delays;}
        auto &waiting=threads.at(reader);waiting.waiting_controller=false;waiting.ready=true;waiting.context.set_gpr(2,1);
        ready_queue.push_back(reader);virtual_us=at;
        for(const auto id:due){auto &t=threads.at(id);t.delay_until.reset();t.ready=true;
            if(t.vblank_wait)++expired_vblank_waits;else ++expired_delays;
            t.vblank_wait=false;t.timer_order=0;ready_queue.push_back(id);
        }
        ready_queue.erase(std::find(ready_queue.begin(),ready_queue.end(),selected));
        if(ready_queue.empty())ready_id.reset();else ready_id=ready_queue.front();
        auto &child=threads.at(selected);child.ready=false;child.running=true;rt.cpu()=child.context;
        psprecomp::set_runtime_thread_identity(static_cast<std::int32_t>(selected),child.name);
        pending_idle_delay.reset();pending_idle_controller.reset();++idle_resumes;
        if(from!=selected){++completed_handoffs;++completed_wait_switches;}
        return Handoff{from,selected,idle_reader?WaitKind::controller:WaitKind::delay,0,deadline};
    }
    // Only call AFTER Runtime::run returns and all native guest frames unwind.
    // Handles validated priority and blocking transitions, not general yields.
    bool complete_handoff(psprecomp::Runtime &rt) {
        if (pending_idle_sleep || pending_idle_delay || pending_idle_controller || pending_idle_semaphore || !pending_handoff || !rt.stopped() ||
            rt.stop_reason()!=(pending_handoff->wait==WaitKind::none?"Priority handoff pending":"Thread wait switch pending") ||
            !can_handoff || !can_handoff()) return false;
        const auto [from,to,wait,resource,deadline]=*pending_handoff;
        const auto parent=threads.find(from),child=threads.find(to);
        if (parent==threads.end() || child==threads.end() || !parent->second.running || parent->second.ready ||
            parent->second.sleeping || parent->second.waiting_semaphore || parent->second.delay_until || parent->second.waiting_umd || parent->second.waiting_controller ||
            child->second.running || !child->second.ready || child->second.sleeping || child->second.waiting_semaphore || child->second.delay_until || child->second.waiting_umd || child->second.waiting_controller ||
            ((wait==WaitKind::delay || wait==WaitKind::vblank) && deadline<=virtual_us) ||
            (wait==WaitKind::umd && (resource!=0x20 || deadline!=0)) ||
            (wait==WaitKind::controller && (resource!=0 || deadline!=0)) ||
            (wait==WaitKind::none && child->second.priority>=parent->second.priority) ||
            !same_context(rt.cpu(),parent->second.context) ||
            std::count(ready_queue.begin(),ready_queue.end(),to)!=1 ||
            std::find(ready_queue.begin(),ready_queue.end(),from)!=ready_queue.end()) return false;
        for (const auto &[id,t]:threads) {
            if (t.running && id!=from) return false;
            if (t.ready && t.priority<child->second.priority) return false;
        }
        ready_queue.erase(std::find(ready_queue.begin(),ready_queue.end(),to));
        if (wait==WaitKind::none) ready_queue.push_back(from);
        parent->second.running=false; parent->second.ready=wait==WaitKind::none;
        if (wait==WaitKind::semaphore) parent->second.waiting_semaphore=resource;
        if (wait==WaitKind::umd) parent->second.waiting_umd=resource;
        if (wait==WaitKind::controller) parent->second.waiting_controller=true;
        if (wait==WaitKind::sleep) parent->second.sleeping=true;
        if (wait==WaitKind::delay || wait==WaitKind::vblank) {
            parent->second.delay_until=deadline; parent->second.vblank_wait=wait==WaitKind::vblank;
            parent->second.timer_order=++timer_serial;
        }
        child->second.ready=false; child->second.running=true;
        if (ready_queue.empty()) ready_id.reset(); else ready_id=ready_queue.front();
        rt.cpu()=child->second.context;
        psprecomp::set_runtime_thread_identity(static_cast<std::int32_t>(to),child->second.name);
        pending_handoff.reset(); ++completed_handoffs;
        if (wait!=WaitKind::none) ++completed_wait_switches;
        return true;
    }
    // Call only once native frames from the bootstrap root have unwound.
    bool activate_bootstrap(std::uint32_t id) {
        const auto found=threads.find(id);
        if (found==threads.end() || !found->second.ready || found->second.running || found->second.waiting_umd || found->second.waiting_controller ||
            ready_queue.size()!=1 || ready_queue.front()!=id || ready_id!=id) return false;
        for (const auto &[uid,t]:threads) if (t.running) return false;
        ready_queue.pop_front(); ready_id.reset();
        found->second.ready=false; found->second.running=true;
        return true;
    }
    std::uint32_t prepare_stack(psprecomp::Runtime &rt,const DormantThread &t,std::uint32_t id) {
        std::vector<std::uint8_t> fill(t.stack_size,0xff);
        rt.memory().copy_in(t.stack_base,fill);
        const auto k0=t.stack_base+t.stack_size-0x100;
        rt.memory().zero(k0,0x100);
        rt.memory().store32(k0+0xc0,id);
        rt.memory().store32(k0+0xc8,t.stack_base);
        rt.memory().store32(k0+0xf8,0xffffffff);
        rt.memory().store32(k0+0xfc,0xffffffff);
        rt.memory().store32(t.stack_base,id);
        return k0;
    }
    void bind_start(psprecomp::Runtime &runtime) {
        runtime.register_hle("ThreadManForUser",0xf475845d,
            [this](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
                if(pending_idle_controller){rt.stop("Unconsumed controller idle wait");return;}
                if(pending_idle_semaphore){rt.stop("Unconsumed semaphore idle wait");return;}
                if (pending_idle_sleep || pending_idle_delay) { rt.stop("Unconsumed idle wait"); return; }
                if (pending_handoff) { rt.stop("Unconsumed priority handoff"); return; }
                const auto id=ctx.gpr[4];
                auto found=threads.find(id);
                if (found==threads.end()) { rt.stop("Unsupported start of unknown thread"); return; }
                auto &t=found->second;
                if (t.ready || t.running || t.sleeping || t.waiting_semaphore || t.delay_until || t.waiting_umd || t.waiting_controller) { ctx.set_gpr(2,0x800201a4); return; }
                if (!allow_user_workers && (ctx.gpr[5] || ctx.gpr[6] || ready_id || t.priority<0x20)) {
                    rt.stop("Unsupported bootstrap thread start/preemption"); return;
                }
                std::optional<std::uint32_t> preempted;
                const auto arg_size=ctx.gpr[5],arg_source=ctx.gpr[6];
                const auto aligned_args=(static_cast<std::uint64_t>(arg_size)+15)&~15ull;
                if (allow_user_workers) {
                    if (arg_size || arg_source) {
                        if (!allow_start_arguments) { rt.stop("Unsupported worker start arguments"); return; }
                        if (!arg_size || !arg_source || arg_size>0x7fffffff || (arg_source&0x80000000) ||
                            static_cast<std::uint64_t>(arg_source)+arg_size>0x100000000ull ||
                            !rt.memory().contains(arg_source,arg_size)) {
                            rt.stop("Unsupported thread argument source/size"); return;
                        }
                        // Preserve the TLS block, 64-byte entry frame and bottom metadata.
                        if (aligned_args+0x150>t.stack_size) {
                            rt.stop("Thread arguments exceed reserved stack capacity"); return;
                        }
                    }
                    unsigned running=0;
                    std::uint32_t priority=0x20; // explicit root bootstrap priority
                    std::optional<std::uint32_t> caller;
                    for (const auto &[uid,other]:threads) if (other.running) { ++running; priority=other.priority; caller=uid; }
                    if (running>1 || (!running && !ready_queue.empty())) {
                        rt.stop("Ambiguous worker start scheduling state"); return;
                    }
                    if (t.priority<priority) {
                        if (!allow_priority_handoff) { rt.stop("Worker start requires priority handoff"); return; }
                        if (!caller || !can_handoff || !can_handoff() || !ctx.gpr[31] ||
                            (ctx.gpr[31]&3) || !rt.memory().contains(ctx.gpr[31],4)) {
                            rt.stop("Unsupported priority handoff context/interrupt state"); return;
                        }
                        preempted=caller;
                    }
                }
                // Snapshot before resetting the child stack, including an aliased source.
                std::vector<std::uint8_t> arguments(arg_size);
                if (arg_size) rt.memory().copy_out(arg_source,arguments);
                const auto k0=prepare_stack(rt,t,id);
                auto &child=t.context;
                child={}; child.pc=t.entry;
                if (t.attributes&0x4000) initialize_vfpu_thread(child);
                t.wakeup_count=0;
                child.gpr[26]=k0; child.gpr[28]=t.gp;
                const auto argument_base=k0-static_cast<std::uint32_t>(aligned_args);
                if (arg_size) {
                    rt.memory().copy_in(argument_base,arguments);
                    child.gpr[4]=arg_size; child.gpr[5]=argument_base;
                    ++argument_starts; argument_bytes+=arg_size;
                }
                child.gpr[29]=argument_base-64; child.gpr[30]=child.gpr[29];
                child.gpr[31]=child.gpr[29]; child.fcr31=0xe00;
                // An explicit host return trampoline; not guest code or fallback.
                rt.memory().store32(child.gpr[31],0x0000000c);
                rt.register_function(child.gpr[31],
                    [](psprecomp::Runtime &runtime,psprecomp::AllegrexContext &) {
                        runtime.stop("Thread returned: exit lifecycle unimplemented");
                    },"thread_return");
                t.started=true; t.ready=true; ready_queue.push_back(id); ready_id=ready_queue.front(); ctx.set_gpr(2,0);
                if (preempted) {
                    // Finish the syscall in the PARENT context. No live native
                    // caller is allowed to resume after loading the child.
                    ctx.pc=ctx.gpr[31];
                    threads.at(*preempted).context=ctx;
                    pending_handoff=Handoff{*preempted,id};
                    rt.stop("Priority handoff pending");
                }
            });
    }
    void bind(psprecomp::Runtime &runtime) {
        runtime.register_hle("ThreadManForUser",0x446d8de6,
            [this](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
                const auto name=ctx.gpr[4], entry=ctx.gpr[5], priority=ctx.gpr[6];
                const auto size=ctx.gpr[7], attributes=ctx.gpr[8], options=ctx.gpr[9];
                // Restrict the modeled contract explicitly instead of pretending
                // to implement options, kernel threads or alternate stack modes.
                if ((attributes!=0x80000000 && !(allow_user_workers &&
                     (attributes==0 || (allow_vfpu_threads && attributes==0x4000)))) || options!=0) {
                    rt.stop("Unsupported thread creation attributes/options"); return;
                }
                if (size<0x200) { ctx.set_gpr(2,0x80020194); return; }
                if (priority<8 || priority>0x77) { ctx.set_gpr(2,0x80020193); return; }
                if (entry && !rt.memory().contains(entry,4)) { ctx.set_gpr(2,0x800200d3); return; }
                if (!name || !rt.memory().contains(name,1)) {
                    rt.stop("Unsupported invalid thread name pointer"); return;
                }
                const auto thread_name=rt.memory().read_c_string(name,32);
                const std::uint64_t aligned=(static_cast<std::uint64_t>(size)+0xff)&~0xffull;
                if (aligned>0xffffffff) { ctx.set_gpr(2,0x80020190); return; }
                const auto allocation=memory.allocate(size,256,true,"thread/"+thread_name);
                if (!allocation) { ctx.set_gpr(2,0x80020190); return; }
                const auto base=*allocation;
                if (!rt.memory().contains(base,static_cast<std::size_t>(aligned))) {
                    memory.release(base);
                    rt.stop("Thread stack reservation outside modeled RAM"); return;
                }
                const auto id=next_id;
                if (id>=0x1000) {
                    memory.release(base); rt.stop("Diagnostic thread ID capacity exhausted"); return;
                }
                threads.emplace(id,DormantThread{thread_name,entry,priority,attributes,
                    ctx.gpr[28],base,static_cast<std::uint32_t>(aligned)});
                if (allow_user_workers) prepare_stack(rt,threads.at(id),id);
                ++next_id; stack_top=base;
                ctx.set_gpr(2,id);
            });
    }
};
}
