// Pixel Remaster-style optional gameplay boosts implementation.
#include "qol/gameplay_boosts.hpp"

#include <atomic>
#include <iostream>

namespace ff4_runner::qol {
namespace {

std::atomic<bool> g_random_encounters{true};
std::atomic<std::uint8_t> g_exp_mult{static_cast<std::uint8_t>(platform::RewardMultiplier::Normal)};
std::atomic<std::uint8_t> g_gil_mult{static_cast<std::uint8_t>(platform::RewardMultiplier::Normal)};

std::atomic<std::uint64_t> g_suppressed_encounters{0u};
std::atomic<std::uint64_t> g_scaled_battles{0u};

psprecomp::Runtime::RecompiledFunction g_orig_ff4_encounter{nullptr};
psprecomp::Runtime::RecompiledFunction g_orig_tay_encounter{nullptr};
psprecomp::Runtime::RecompiledFunction g_orig_battle_victory{nullptr};

void ff4_random_encounter_hook(psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
    handle_ff4_random_encounter(rt, ctx, g_orig_ff4_encounter);
}

void tay_random_encounter_hook(psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
    handle_tay_random_encounter(rt, ctx, g_orig_tay_encounter);
}

void battle_victory_hook(psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
    handle_battle_victory_rewards(rt, ctx, g_orig_battle_victory);
}

} // namespace

void set_gameplay_boosts(const GameplayBoostConfig &cfg) noexcept {
    g_random_encounters.store(cfg.random_encounters, std::memory_order_release);
    g_exp_mult.store(static_cast<std::uint8_t>(cfg.exp_multiplier), std::memory_order_release);
    g_gil_mult.store(static_cast<std::uint8_t>(cfg.gil_multiplier), std::memory_order_release);
}

void set_gameplay_boosts_from_options(const platform::HostOptions &opts) noexcept {
    set_gameplay_boosts(GameplayBoostConfig{
        opts.random_encounters,
        opts.exp_multiplier,
        opts.gil_multiplier,
    });
}

GameplayBoostConfig gameplay_boosts() noexcept {
    return GameplayBoostConfig{
        g_random_encounters.load(std::memory_order_acquire),
        static_cast<platform::RewardMultiplier>(g_exp_mult.load(std::memory_order_acquire)),
        static_cast<platform::RewardMultiplier>(g_gil_mult.load(std::memory_order_acquire)),
    };
}

GameplayBoostStats gameplay_boost_stats() noexcept {
    return GameplayBoostStats{
        g_suppressed_encounters.load(std::memory_order_relaxed),
        g_scaled_battles.load(std::memory_order_relaxed),
    };
}

void reset_gameplay_boost_stats() noexcept {
    g_suppressed_encounters.store(0u, std::memory_order_relaxed);
    g_scaled_battles.store(0u, std::memory_order_relaxed);
}

void handle_ff4_random_encounter(psprecomp::Runtime &runtime, psprecomp::AllegrexContext &ctx,
                                 psprecomp::Runtime::RecompiledFunction orig) {
    if (!g_random_encounters.load(std::memory_order_acquire)) {
        g_suppressed_encounters.fetch_add(1u, std::memory_order_relaxed);
        ctx.gpr[2] = 0u;
        ctx.pc = ctx.gpr[31];
        return;
    }
    if (orig != nullptr) {
        orig(runtime, ctx);
    }
}

void handle_tay_random_encounter(psprecomp::Runtime &runtime, psprecomp::AllegrexContext &ctx,
                                 psprecomp::Runtime::RecompiledFunction orig) {
    // Only suppress normal field step rolls (a1 == 0, a2 == 0, caller ra == 0x088A0BD0).
    // Scripted event battles (a1 != 0) and forced encounters (a2 != 0) always pass through.
    if (!g_random_encounters.load(std::memory_order_acquire) && ctx.gpr[5] == 0u && ctx.gpr[6] == 0u &&
        ctx.gpr[31] == kTayRandomEncounterCallerRa) {
        g_suppressed_encounters.fetch_add(1u, std::memory_order_relaxed);
        ctx.gpr[2] = 0u;
        ctx.pc = ctx.gpr[31];
        return;
    }
    if (orig != nullptr) {
        orig(runtime, ctx);
    }
}

void handle_battle_victory_rewards(psprecomp::Runtime &runtime, psprecomp::AllegrexContext &ctx,
                                   psprecomp::Runtime::RecompiledFunction orig) {
    const auto exp_mult =
        static_cast<platform::RewardMultiplier>(g_exp_mult.load(std::memory_order_acquire));
    const auto gil_mult =
        static_cast<platform::RewardMultiplier>(g_gil_mult.load(std::memory_order_acquire));

    if (ctx.gpr[31] == kBattleVictoryCallerRa &&
        (exp_mult != platform::RewardMultiplier::Normal ||
         gil_mult != platform::RewardMultiplier::Normal)) {
        const std::uint32_t battle_ctx = ctx.gpr[4];
        auto &mem = runtime.memory();
        if (battle_ctx != 0u && mem.contains(battle_ctx + kBattleExpOffset, 8u)) {
            const std::uint32_t orig_exp = mem.load32(battle_ctx + kBattleExpOffset);
            const std::uint32_t orig_gil = mem.load32(battle_ctx + kBattleGilOffset);
            std::uint32_t new_exp = orig_exp;
            std::uint32_t new_gil = orig_gil;
            if (exp_mult != platform::RewardMultiplier::Normal) {
                new_exp = platform::apply_reward_multiplier(orig_exp, exp_mult, kMaxBattleReward);
                mem.store32(battle_ctx + kBattleExpOffset, new_exp);
            }
            if (gil_mult != platform::RewardMultiplier::Normal) {
                new_gil = platform::apply_reward_multiplier(orig_gil, gil_mult, kMaxBattleReward);
                mem.store32(battle_ctx + kBattleGilOffset, new_gil);
            }
            g_scaled_battles.fetch_add(1u, std::memory_order_relaxed);
            std::cout << "[boost] battle victory: EXP " << orig_exp << " -> " << new_exp << " ("
                      << platform::reward_multiplier_label(exp_mult) << "), Gil " << orig_gil
                      << " -> " << new_gil << " (" << platform::reward_multiplier_label(gil_mult)
                      << ")\n";
        }
    }

    if (orig != nullptr) {
        orig(runtime, ctx);
    }
}

void install_gameplay_boost_hooks(psprecomp::Runtime &runtime,
                                  psprecomp::Runtime::RecompiledFunction orig_ff4_encounter,
                                  psprecomp::Runtime::RecompiledFunction orig_tay_encounter,
                                  psprecomp::Runtime::RecompiledFunction orig_battle_victory) {
    g_orig_ff4_encounter = orig_ff4_encounter;
    g_orig_tay_encounter = orig_tay_encounter;
    g_orig_battle_victory = orig_battle_victory;

    if (orig_ff4_encounter != nullptr) {
        runtime.register_function(kFf4RandomEncounterPc, &ff4_random_encounter_hook,
                                  "ff4_qol::ff4_random_encounter");
    }
    if (orig_tay_encounter != nullptr) {
        runtime.register_function(kTayRandomEncounterPc, &tay_random_encounter_hook,
                                  "ff4_qol::tay_random_encounter");
    }
    if (orig_battle_victory != nullptr) {
        runtime.register_function(kBattleVictoryHookPc, &battle_victory_hook,
                                  "ff4_qol::battle_victory_rewards");
    }
}

} // namespace ff4_runner::qol
