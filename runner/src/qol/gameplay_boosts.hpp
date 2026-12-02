// Pixel Remaster-style optional gameplay boosts for FF4-Recomp (ULUS10560).
// Covers all 3 games in the collection (FF4, -Interlude-, THE AFTER YEARS).
// Authentic PSP defaults (random_encounters=true, exp_multiplier=1x, gil_multiplier=1x)
// perform zero guest RAM or register mutations.
#pragma once

#include "platform/host_options.hpp"
#include "psprecomp/runtime.hpp"

#include <cstdint>

namespace ff4_runner::qol {

// Verified ULUS10560 v1.00 cross-unit entry points:
// - FF4 & -Interlude- step random encounter roll (recomp_unit_0050)
inline constexpr std::uint32_t kFf4RandomEncounterPc = 0x088CF760u;
// - THE AFTER YEARS encounter check (recomp_unit_0036); only normal step checks
//   pass a1 == 0, a2 == 0 from caller ra == 0x088A0BD0u (scripted/forced battles differ).
inline constexpr std::uint32_t kTayRandomEncounterPc = 0x088948B8u;
inline constexpr std::uint32_t kTayRandomEncounterCallerRa = 0x088A0BD0u;
// - Shared post-battle victory entry (recomp_unit_0016) called once at state 0
//   from ra == 0x088782A4u right before EXP (ctx+6424) & Gil (ctx+6428) are displayed/awarded.
inline constexpr std::uint32_t kBattleVictoryHookPc = 0x08844FF4u;
inline constexpr std::uint32_t kBattleVictoryCallerRa = 0x088782A4u;
inline constexpr std::uint32_t kBattleExpOffset = 6424u;
inline constexpr std::uint32_t kBattleGilOffset = 6428u;
inline constexpr std::uint32_t kMaxBattleReward = 9'999'999u;

struct GameplayBoostConfig {
    bool random_encounters{true};
    platform::RewardMultiplier exp_multiplier{platform::RewardMultiplier::Normal};
    platform::RewardMultiplier gil_multiplier{platform::RewardMultiplier::Normal};

    [[nodiscard]] bool any_active() const noexcept {
        return !random_encounters || exp_multiplier != platform::RewardMultiplier::Normal ||
               gil_multiplier != platform::RewardMultiplier::Normal;
    }
};

struct GameplayBoostStats {
    std::uint64_t suppressed_encounters{};
    std::uint64_t scaled_battles{};
};

void set_gameplay_boosts(const GameplayBoostConfig &cfg) noexcept;
void set_gameplay_boosts_from_options(const platform::HostOptions &opts) noexcept;
[[nodiscard]] GameplayBoostConfig gameplay_boosts() noexcept;
[[nodiscard]] GameplayBoostStats gameplay_boost_stats() noexcept;
void reset_gameplay_boost_stats() noexcept;

// Installs host function hooks for FF4/-Interlude-/TAY random encounters and battle rewards.
// Passes original recompiled unit functions so unit tests can inject mock functions.
void install_gameplay_boost_hooks(psprecomp::Runtime &runtime,
                                  psprecomp::Runtime::RecompiledFunction orig_ff4_encounter,
                                  psprecomp::Runtime::RecompiledFunction orig_tay_encounter,
                                  psprecomp::Runtime::RecompiledFunction orig_battle_victory);

// Direct handler entry points (exposed for deterministic unit testing).
void handle_ff4_random_encounter(psprecomp::Runtime &runtime, psprecomp::AllegrexContext &ctx,
                                 psprecomp::Runtime::RecompiledFunction orig);
void handle_tay_random_encounter(psprecomp::Runtime &runtime, psprecomp::AllegrexContext &ctx,
                                 psprecomp::Runtime::RecompiledFunction orig);
void handle_battle_victory_rewards(psprecomp::Runtime &runtime, psprecomp::AllegrexContext &ctx,
                                   psprecomp::Runtime::RecompiledFunction orig);

} // namespace ff4_runner::qol
