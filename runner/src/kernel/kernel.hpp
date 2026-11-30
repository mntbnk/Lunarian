// Standalone FF4-Recomp cooperative PSP kernel & scheduler.
//
// Adapted in part from Yakumo's MIT-licensed MHP3rd host kernel
// (external/yakumo/profiles/mhp3rd/host/kernel/kernel.hpp, MIT License),
// tailored for FF4's 32 MiB PSP-1000 memory layout, rational 60000/1001 Hz
// VBlank cadence, VFPU thread initialization, LwMutex guest workarea state,
// and scheduled microsecond host events.
#pragma once

#include "psprecomp/allegrex_context.hpp"
#include "psprecomp/runtime.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ff4_runner {

using psprecomp::AllegrexContext;
using psprecomp::Runtime;
using SceUID = std::int32_t;

namespace error {
inline constexpr std::uint32_t kUnknownUid = 0x800200CBu;
inline constexpr std::uint32_t kIllegalArgument = 0x800200D2u;
inline constexpr std::uint32_t kIllegalAddr = 0x800200D3u;
inline constexpr std::uint32_t kIllegalMemblockType = 0x800200D8u;
inline constexpr std::uint32_t kNoMemory = 0x80020190u;
inline constexpr std::uint32_t kIllegalAttr = 0x80020191u;
inline constexpr std::uint32_t kIllegalEntry = 0x80020192u;
inline constexpr std::uint32_t kIllegalPriority = 0x80020193u;
inline constexpr std::uint32_t kIllegalStackSize = 0x80020194u;
inline constexpr std::uint32_t kIllegalMode = 0x80020195u;
inline constexpr std::uint32_t kIllegalThid = 0x80020197u;
inline constexpr std::uint32_t kUnknownThid = 0x80020198u;
inline constexpr std::uint32_t kUnknownSemid = 0x80020199u;
inline constexpr std::uint32_t kUnknownEvfid = 0x8002019Au;
inline constexpr std::uint32_t kUnknownCbid = 0x800201A1u;
inline constexpr std::uint32_t kDormant = 0x800201A2u;
inline constexpr std::uint32_t kNotDormant = 0x800201A4u;
inline constexpr std::uint32_t kCanNotWait = 0x800201A7u;
inline constexpr std::uint32_t kWaitTimeout = 0x800201A8u;
inline constexpr std::uint32_t kSemaZero = 0x800201ADu;
inline constexpr std::uint32_t kSemaOverflow = 0x800201AEu;
inline constexpr std::uint32_t kEvfCond = 0x800201AFu;
inline constexpr std::uint32_t kEvfMulti = 0x800201B0u;
inline constexpr std::uint32_t kEvfIllegalPattern = 0x800201B1u;
inline constexpr std::uint32_t kWaitDelete = 0x800201B5u;
inline constexpr std::uint32_t kIllegalMemblock = 0x800201B6u;
inline constexpr std::uint32_t kIllegalCount = 0x800201BDu;
inline constexpr std::uint32_t kUnknownVtid = 0x800201BEu;
inline constexpr std::uint32_t kMutexNotFound = 0x800201C3u;
inline constexpr std::uint32_t kMutexLocked = 0x800201C4u;
inline constexpr std::uint32_t kMutexUnlocked = 0x800201C5u;
inline constexpr std::uint32_t kMutexLockOverflow = 0x800201C6u;
inline constexpr std::uint32_t kMutexUnlockUnderflow = 0x800201C7u;
inline constexpr std::uint32_t kMutexRecursiveNotAllowed = 0x800201C8u;
inline constexpr std::uint32_t kLwMutexNotFound = 0x800201CAu;
inline constexpr std::uint32_t kLwMutexNotLocked = 0x800201CCu;
inline constexpr std::uint32_t kLwMutexOverflow = 0x800201CDu;
inline constexpr std::uint32_t kLwMutexUnderflow = 0x800201CEu;
inline constexpr std::uint32_t kLwMutexAlreadyLocked = 0x800201CFu;
} // namespace error

// Synthetic host return stubs in user RAM below the 0x08804000 load base.
inline constexpr std::uint32_t kThreadExitStub = 0x08800000u;
inline constexpr std::uint32_t kInterruptReturnStub = 0x08800004u;
inline constexpr std::uint32_t kIdleStub = 0x08800008u;
inline constexpr std::uint32_t kGuestCallReturnStub = 0x0880000Cu;

// Kernel partition scratch inside GuestMemory (below user space).
inline constexpr std::uint32_t kBootArgumentAddress = 0x08100000u;
inline constexpr std::uint32_t kVTimerClockScratch = 0x08180000u;
inline constexpr std::uint32_t kInterruptStackTop = 0x08200000u;
inline constexpr std::uint32_t kVolatileMemoryBase = 0x08400000u;
inline constexpr std::uint32_t kVolatileMemorySize = 0x00400000u;

// FF4 runs on 32 MiB PSP-1000 main RAM (0x08000000..0x0A000000).
inline constexpr std::uint32_t kUserMemoryEnd = 0x0A000000u;
inline constexpr std::uint32_t kVBlankInterrupt = 30u;

enum class ThreadStatus { Dormant, Ready, Running, Waiting, Dead };

enum class WaitType {
    None,
    Delay,
    Sleep,
    Semaphore,
    EventFlag,
    Mutex,
    LwMutex,
    VBlank,
    ThreadEnd,
    UmdDrive,
    Controller,
    Host,
};

using HostWaitPoll = std::function<std::optional<std::uint32_t>(bool timed_out)>;

struct WaitState {
    WaitType type{WaitType::None};
    SceUID object{};
    std::uint32_t value{};       // requested count / bit pattern / UMD stat / sample count
    std::uint32_t mode{};        // event flag wait mode
    std::uint32_t out_address{}; // event flag pattern out / controller sample buffer
    std::uint32_t timeout_address{};
    std::optional<std::uint64_t> deadline_us;
    bool callbacks{false};       // true for *CB waits
    HostWaitPoll host_poll;
};

struct Thread {
    SceUID uid{};
    std::string name;
    std::uint32_t entry{};
    std::uint32_t priority{};
    std::uint32_t initial_priority{};
    std::uint32_t attributes{};
    std::uint32_t stack_size{};
    std::uint32_t stack_bottom{};
    std::uint32_t control_block{}; // 256-byte $k0 TCB at top of stack
    std::uint32_t gp{};
    SceUID stack_block{};
    ThreadStatus status{ThreadStatus::Dormant};
    AllegrexContext context{};
    WaitState wait{};
    std::int32_t exit_status{};
    std::uint32_t wakeup_count{};
    std::uint64_t ready_sequence{};
    bool started{false};
};

struct Semaphore {
    std::string name;
    std::uint32_t attributes{};
    std::int32_t count{};
    std::int32_t max_count{};
    std::deque<SceUID> waiters;
};

struct EventFlag {
    std::string name;
    std::uint32_t attributes{};
    std::uint32_t pattern{};
    std::deque<SceUID> waiters;
};

struct Mutex {
    std::string name;
    std::uint32_t attributes{};
    SceUID owner{};
    std::int32_t lock_count{};
    std::deque<SceUID> waiters;
};

struct LwMutex {
    std::string name;
    std::uint32_t workarea{}; // canonical guest address of 32-byte SceLwMutexWorkarea
    std::uint32_t attributes{};
    std::deque<SceUID> waiters;
};

struct Callback {
    std::string name;
    std::uint32_t function{};
    std::uint32_t argument{};
    SceUID owner{};
    std::uint32_t notify_count{};
    std::uint32_t notify_argument{};
    bool pending{};
};

struct VTimer {
    std::string name;
    bool active{};
    std::uint64_t base_us{};
    std::uint64_t accumulated_us{};
    std::uint64_t schedule_us{};
    std::uint32_t handler{};
    std::uint32_t common{};
};

struct MemoryBlock {
    std::string name;
    std::uint32_t address{};
    std::uint32_t size{};
};

struct SubInterruptHandler {
    std::uint32_t handler{};
    std::uint32_t argument{};
    bool enabled{};
};

struct InterruptCall {
    std::uint32_t function{};
    std::array<std::uint32_t, 4> arguments{};
    std::optional<std::uint32_t> gp; // defaults to module $gp if unset
    std::function<void(std::uint32_t)> on_return;
};

struct ScheduledEvent {
    std::uint64_t time_us{};
    std::uint64_t sequence{};
    std::function<void()> callback;
};

class Kernel {
public:
    void reset();
    void install(Runtime &runtime, std::uint32_t gp, std::uint32_t image_end);
    [[nodiscard]] Runtime &runtime() noexcept { return *runtime_; }

    void set_trace(bool enabled) noexcept { trace_ = enabled; }
    [[nodiscard]] bool trace() const noexcept { return trace_; }

    // Clock & exact rational 60000/1001 Hz VBlank cadence -------------------
    [[nodiscard]] std::uint64_t now_us() const noexcept { return now_us_; }
    [[nodiscard]] std::uint64_t vblank_count() const noexcept { return vblank_count_; }
    [[nodiscard]] std::uint64_t next_vblank_us() const noexcept { return next_vblank_us_; }
    [[nodiscard]] static std::uint64_t next_vblank_deadline(std::uint64_t now) noexcept;
    void schedule_event(std::uint64_t time_us, std::function<void()> callback);
    void add_vblank_hook(std::function<void()> hook) { vblank_hooks_.push_back(std::move(hook)); }

    // Threads ---------------------------------------------------------------
    [[nodiscard]] SceUID allocate_uid() noexcept { return next_uid_++; }
    [[nodiscard]] Thread *find_thread(SceUID uid) noexcept;
    [[nodiscard]] const Thread *find_thread(SceUID uid) const noexcept;
    [[nodiscard]] Thread *current_thread() noexcept { return find_thread(current_uid_); }
    [[nodiscard]] SceUID current_uid() const noexcept { return current_uid_; }
    [[nodiscard]] const std::map<SceUID, std::unique_ptr<Thread>> &threads() const noexcept { return threads_; }

    void start_loader_thread(AllegrexContext &ctx, std::uint32_t entry);
    std::int32_t create_thread(const std::string &name, std::uint32_t entry, std::uint32_t priority,
                               std::uint32_t stack_size, std::uint32_t attributes, std::uint32_t gp);
    std::int32_t start_thread(AllegrexContext &ctx, SceUID uid, std::uint32_t argument_size,
                              std::uint32_t argument_address);
    void exit_current_thread(AllegrexContext &ctx, std::int32_t status, bool delete_thread);
    std::int32_t terminate_thread(AllegrexContext &ctx, SceUID uid, bool delete_thread);
    std::int32_t delete_thread(SceUID uid);
    std::int32_t change_priority(AllegrexContext &ctx, SceUID uid, std::uint32_t priority);

    // HLE completion & scheduling -------------------------------------------
    void finish(AllegrexContext &ctx, std::uint32_t result);
    void finish64(AllegrexContext &ctx, std::uint64_t result);
    void block(AllegrexContext &ctx, const WaitState &wait, std::uint32_t result = 0u);
    void wake(Thread &thread, std::uint32_t result);
    void delay_current(AllegrexContext &ctx, std::uint64_t microseconds, std::uint32_t result = 0u,
                       bool callbacks = false);
    void wait_host(AllegrexContext &ctx, std::optional<std::uint64_t> timeout_us, HostWaitPoll poll);

    using GuestCallReturn = std::function<void(AllegrexContext &, std::uint32_t)>;
    void call_guest(AllegrexContext &ctx, std::uint32_t function,
                    const std::array<std::uint32_t, 4> &arguments, GuestCallReturn on_return);

    void set_dispatch_enabled(bool enabled) noexcept { dispatch_enabled_ = enabled; }
    [[nodiscard]] bool dispatch_enabled() const noexcept { return dispatch_enabled_; }

    // Synchronization objects -----------------------------------------------
    std::map<SceUID, Semaphore> semaphores;
    std::map<SceUID, EventFlag> event_flags;
    std::map<SceUID, Mutex> mutexes;
    std::map<SceUID, LwMutex> lwmutexes;
    std::map<SceUID, Callback> callbacks;
    std::map<SceUID, VTimer> vtimers;

    void release_semaphore_waiters(SceUID uid);
    void release_event_flag_waiters(SceUID uid);
    void release_mutex_waiters(SceUID uid);
    void release_lwmutex_waiters(SceUID uid);
    void release_umd_waiters(std::uint32_t current_drive_stat);
    void wake_controller_waiters(const std::function<bool(Thread &)> &deliver_sample);
    void cancel_waiters(std::deque<SceUID> &waiters, std::uint32_t result);
    [[nodiscard]] static bool event_flag_matches(std::uint32_t pattern, std::uint32_t bits,
                                                 std::uint32_t mode) noexcept;
    [[nodiscard]] std::uint64_t vtimer_value(const VTimer &timer) const noexcept;

    // Memory blocks ---------------------------------------------------------
    // type: 0 low, 1 high, 2 at address, 3 low aligned, 4 high aligned.
    std::int32_t allocate_block(const std::string &name, std::uint32_t type, std::uint32_t size,
                                std::uint32_t address_or_alignment);
    std::int32_t free_block(SceUID uid);
    [[nodiscard]] const MemoryBlock *find_block(SceUID uid) const;
    [[nodiscard]] std::uint32_t free_memory() const noexcept;
    [[nodiscard]] std::uint32_t max_free_block() const noexcept;

    // Interrupts & callbacks ------------------------------------------------
    std::map<std::uint32_t, std::map<std::uint32_t, SubInterruptHandler>> sub_interrupts;
    void queue_interrupt(InterruptCall call);
    void notify_callback(SceUID callback, std::uint32_t argument);
    bool deliver_callbacks();
    bool deliver_callbacks_for(SceUID owner_uid);
    [[nodiscard]] bool interrupts_enabled() const noexcept { return interrupts_enabled_; }
    void set_interrupts_enabled(bool enabled) noexcept { interrupts_enabled_ = enabled; }
    [[nodiscard]] bool in_interrupt() const noexcept { return interrupt_active_; }
    void on_vblank();

    [[nodiscard]] std::string describe_threads() const;
    void on_starvation(AllegrexContext &ctx);

    // Synthetic guest stubs -------------------------------------------------
    void thread_exit_stub(AllegrexContext &ctx);
    void interrupt_return_stub(AllegrexContext &ctx);
    void idle_stub(AllegrexContext &ctx);
    void guest_call_return_stub(AllegrexContext &ctx);

private:
    struct FreeRange {
        std::uint32_t address{};
        std::uint32_t size{};
    };

    static void initialize_vfpu_state(AllegrexContext &ctx) noexcept;
    std::uint32_t prepare_thread_stack(Thread &thread);
    void make_ready(Thread &thread);
    void save_current(const AllegrexContext &ctx, ThreadStatus status);
    void switch_to(AllegrexContext &ctx, Thread &thread);
    void schedule(AllegrexContext &ctx);
    [[nodiscard]] Thread *best_ready_thread() noexcept;
    void advance_clock(std::uint64_t target_us);
    [[nodiscard]] std::optional<std::uint64_t> next_event_us() const;
    void process_timers();
    bool begin_pending_interrupt(AllegrexContext &ctx);
    void finish_wait_timeout(Thread &thread);
    void remove_waiter(Thread &thread);

    Runtime *runtime_{};
    std::uint32_t gp_{};
    AllegrexContext pristine_context_{};
    bool trace_{false};
    std::uint64_t idle_vblanks_{};
    SceUID next_uid_{0x100};
    SceUID current_uid_{};
    std::uint64_t next_ready_sequence_{1u};
    std::map<SceUID, std::unique_ptr<Thread>> threads_;
    std::uint64_t now_us_{};
    std::uint64_t next_vblank_us_{};
    std::uint64_t vblank_count_{};
    bool dispatch_enabled_{true};
    bool interrupts_enabled_{true};

    std::map<SceUID, MemoryBlock> blocks_;
    std::vector<FreeRange> free_ranges_;

    struct GuestCall {
        std::uint32_t return_address{};
        GuestCallReturn on_return;
    };
    std::map<SceUID, std::vector<GuestCall>> guest_calls_;

    std::uint64_t next_event_sequence_{1u};
    std::vector<ScheduledEvent> scheduled_events_;
    std::vector<std::function<void()>> vblank_hooks_;
    std::deque<InterruptCall> pending_interrupts_;
    bool interrupt_active_{};
    bool interrupted_idle_{};
    AllegrexContext interrupted_context_{};
    std::function<void(std::uint32_t)> interrupt_on_return_;
};

[[nodiscard]] Kernel &kernel();

} // namespace ff4_runner
