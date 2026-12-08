// Unit tests for sceUtility dialogs, savedata store, host options INI,
// R3 overlay menu, and optional gameplay boosts.
#include "hle/utility_store.hpp"
#include "platform/host_options.hpp"
#include "platform/overlay_menu.hpp"
#include "platform/sharp_scaler.hpp"
#include "qol/gameplay_boosts.hpp"

#include "psprecomp/runtime.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

void require(bool cond, const char *msg) {
    if (!cond) throw std::runtime_error(msg);
}

void test_dialog_lifecycle() {
    ff4_runner::utility::DialogLifecycle dlg;
    require(!dlg.active() && dlg.status() == ff4_runner::utility::status::kNone, "initial status not NONE");

    dlg.start();
    require(dlg.active() && dlg.poll() == ff4_runner::utility::status::kInit, "first poll expected INIT");
    require(dlg.poll() == ff4_runner::utility::status::kVisible, "second poll expected VISIBLE");
    require(dlg.poll() == ff4_runner::utility::status::kQuit, "third poll expected QUIT");
    require(dlg.poll() == ff4_runner::utility::status::kQuit, "QUIT should hold until ShutdownStart");

    require(dlg.shutdown(), "shutdown from QUIT should return true");
    require(dlg.poll() == ff4_runner::utility::status::kFinished, "poll after shutdown expected FINISHED");
    require(dlg.poll() == ff4_runner::utility::status::kNone, "poll after FINISHED expected NONE");
    require(!dlg.active(), "dialog should be inactive after NONE");

    // Abort transitions active dialog directly to QUIT
    dlg.start();
    dlg.abort();
    require(dlg.status() == ff4_runner::utility::status::kQuit, "abort did not transition to QUIT");
}

void test_savedata_store_roundtrip() {
    const auto tmp = std::filesystem::temp_directory_path() / "ff4_recomp_test_ms0";
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);

    const std::string game = "ULUS10560";
    const std::string save = "DATA00";
    const std::string file = "DATA.BIN";

    require(!ff4_runner::utility::save_exists(tmp, game, save, file), "save should not exist before write");
    require(ff4_runner::utility::save_folder_bytes(tmp, game, save) == 0u, "empty save bytes should be 0");

    ff4_runner::utility::SaveRecord rec;
    rec.data = {0x46u, 0x46u, 0x34u, 0x00u, 0xDEu, 0xADu, 0xBEu, 0xEFu};
    rec.meta.title = "FINAL FANTASY IV";
    rec.meta.savedata_title = "Cecil Lv.10";
    rec.meta.detail = "Baron Castle";
    rec.meta.parental_level = 3u;

    require(ff4_runner::utility::write_save_record(tmp, game, save, file, rec), "write_save_record failed");
    require(ff4_runner::utility::save_exists(tmp, game, save, file), "save should exist after write");
    require(ff4_runner::utility::save_folder_bytes(tmp, game, save) >= rec.data.size(), "save_folder_bytes too small");

    ff4_runner::utility::SaveRecord loaded;
    require(ff4_runner::utility::read_save_record(tmp, game, save, file, loaded), "read_save_record failed");
    require(loaded.data == rec.data, "loaded save bytes mismatch");
    require(loaded.meta.title == rec.meta.title && loaded.meta.savedata_title == rec.meta.savedata_title &&
                loaded.meta.detail == rec.meta.detail && loaded.meta.parental_level == rec.meta.parental_level,
            "loaded save metadata mismatch");

    require(ff4_runner::utility::delete_save_folder(tmp, game, save), "delete_save_folder failed");
    require(!ff4_runner::utility::save_exists(tmp, game, save, file), "save still exists after delete");

    std::filesystem::remove_all(tmp, ec);
}

void test_host_options_ini_roundtrip() {
    using namespace ff4_runner::platform;

    HostOptions defaults{};
    require(defaults.scale == 2u && !defaults.fullscreen && defaults.filter == ScaleFilter::SharpBilinear &&
                defaults.show_fps && !defaults.muted && defaults.volume == 100 && !defaults.paused &&
                defaults.speed == EmulationSpeed::Normal && defaults.random_encounters &&
                defaults.exp_multiplier == RewardMultiplier::Normal &&
                defaults.gil_multiplier == RewardMultiplier::Normal && !defaults.has_active_boosts(),
            "authentic HostOptions defaults mismatch");

    // F3 speed cycle: Normal (1x) -> 2x -> 4x -> Normal (1x), and Uncapped -> Normal
    require(cycle_emulation_speed(EmulationSpeed::Normal) == EmulationSpeed::Fast2x, "F3 1x->2x failed");
    require(cycle_emulation_speed(EmulationSpeed::Fast2x) == EmulationSpeed::Fast4x, "F3 2x->4x failed");
    require(cycle_emulation_speed(EmulationSpeed::Fast4x) == EmulationSpeed::Normal, "F3 4x->1x failed");
    require(cycle_emulation_speed(EmulationSpeed::Uncapped) == EmulationSpeed::Normal, "F3 Uncapped->1x failed");

    // 1440p and 4K scale presets & SharpBilinear filter parsing
    std::uint32_t parsed_scale = 0u;
    require(parse_window_scale("1440p", parsed_scale) && parsed_scale == kWindowScale1440p, "parse 1440p failed");
    require(window_scale_dimensions(parsed_scale).width == 2560u &&
                window_scale_dimensions(parsed_scale).height == 1440u,
            "1440p dimensions mismatch");
    require(parse_window_scale("4K", parsed_scale) && parsed_scale == kWindowScale4K, "parse 4K failed");
    require(window_scale_dimensions(parsed_scale).width == 3840u &&
                window_scale_dimensions(parsed_scale).height == 2160u,
            "4K dimensions mismatch");
    require(parse_window_scale("3x", parsed_scale) && parsed_scale == 3u, "parse 3x failed");

    ScaleFilter parsed_filter{};
    require(parse_scale_filter("sharp", parsed_filter) && parsed_filter == ScaleFilter::SharpBilinear,
            "parse sharp filter failed");
    require(parse_scale_filter("sharp_bilinear", parsed_filter) && parsed_filter == ScaleFilter::SharpBilinear,
            "parse sharp_bilinear filter failed");
    require(step_scale_filter(ScaleFilter::Nearest, 1) == ScaleFilter::SharpBilinear &&
                step_scale_filter(ScaleFilter::SharpBilinear, 1) == ScaleFilter::Linear &&
                step_scale_filter(ScaleFilter::Linear, 1) == ScaleFilter::Nearest,
            "step_scale_filter cycle mismatch");

    // Multiplier parsing & overflow-safe scaling
    RewardMultiplier parsed{};
    require(parse_reward_multiplier("0", parsed) && parsed == RewardMultiplier::Zero, "parse 0 failed");
    require(parse_reward_multiplier("0.5x", parsed) && parsed == RewardMultiplier::Half, "parse 0.5x failed");
    require(parse_reward_multiplier("1", parsed) && parsed == RewardMultiplier::Normal, "parse 1 failed");
    require(parse_reward_multiplier("2X", parsed) && parsed == RewardMultiplier::Double, "parse 2X failed");
    require(parse_reward_multiplier("4", parsed) && parsed == RewardMultiplier::Quad, "parse 4 failed");
    require(!parse_reward_multiplier("3", parsed), "invalid multiplier 3 should fail");

    require(apply_reward_multiplier(42u, RewardMultiplier::Zero) == 0u, "0x should yield 0");
    require(apply_reward_multiplier(42u, RewardMultiplier::Half) == 21u, "0.5x of 42 should yield 21");
    require(apply_reward_multiplier(1u, RewardMultiplier::Half) == 1u, "0.5x of 1 should floor-clamp to 1");
    require(apply_reward_multiplier(42u, RewardMultiplier::Normal) == 42u, "1x should preserve exact value");
    require(apply_reward_multiplier(42u, RewardMultiplier::Double) == 84u, "2x of 42 should yield 84");
    require(apply_reward_multiplier(42u, RewardMultiplier::Quad) == 168u, "4x of 42 should yield 168");
    require(apply_reward_multiplier(8'000'000u, RewardMultiplier::Quad, 9'999'999u) == 9'999'999u,
            "4x overflow clamp failed");

    // Out-of-range clamping and resilience to comments/unknown keys
    HostOptions clamped{};
    parse_host_options_ini("# comment\n"
                           "[Display]\n"
                           "scale = 99\n"
                           "fullscreen = true\n"
                           "filter = LINEAR\n"
                           "show_fps = 0\n"
                           "future_key = ignored\n"
                           "[Audio]\n"
                           "muted = yes\n"
                           "volume = 250\n"
                           "[Boosts]\n"
                           "random_encounters = false\n"
                           "exp_multiplier = 4\n"
                           "gil_multiplier = 0.5\n",
                           clamped);
    require(clamped.scale == kWindowScale4K, "scale should clamp to 4K (6)");
    require(clamped.fullscreen, "fullscreen should parse true");
    require(clamped.filter == ScaleFilter::Linear, "filter should parse linear case-insensitively");
    require(!clamped.show_fps, "show_fps should parse 0");
    require(clamped.muted, "muted should parse yes");
    require(clamped.volume == 100, "volume should clamp to 100");
    require(!clamped.random_encounters, "random_encounters should parse false");
    require(clamped.exp_multiplier == RewardMultiplier::Quad, "exp_multiplier should parse 4");
    require(clamped.gil_multiplier == RewardMultiplier::Half, "gil_multiplier should parse 0.5");
    require(clamped.has_active_boosts(), "has_active_boosts should be true");

    // Reset to authentic PSP defaults restores everything cleanly
    clamped.reset_authentic_defaults();
    require(clamped.scale == 2u && clamped.internal_scale == 4u && !clamped.fullscreen &&
                clamped.filter == ScaleFilter::SharpBilinear &&
                clamped.show_fps && !clamped.muted && clamped.volume == 100 &&
                clamped.random_encounters && clamped.exp_multiplier == RewardMultiplier::Normal &&
                clamped.gil_multiplier == RewardMultiplier::Normal && !clamped.has_active_boosts(),
            "reset_authentic_defaults failed");

    // Internal scale parser & clamping sanity
    {
        std::uint32_t parsed = 0u;
        require(parse_internal_scale("4x", parsed) && parsed == 4u, "parse_internal_scale 4x failed");
        require(parse_internal_scale("1440p", parsed) && parsed == 5u, "parse_internal_scale 1440p failed");
        require(parse_internal_scale("4k", parsed) && parsed == 8u, "parse_internal_scale 4k failed");
        require(parse_internal_scale("native", parsed) && parsed == 1u, "parse_internal_scale native failed");
        require(!parse_internal_scale("bogus", parsed), "parse_internal_scale should reject bogus");
        require(clamp_internal_scale(6u) == 5u && clamp_internal_scale(7u) == 8u,
                "clamp_internal_scale nearest-preset snap failed");
        require(step_internal_scale(4u, 1) == 5u && step_internal_scale(8u, 1) == 1u &&
                    step_internal_scale(1u, -1) == 8u,
                "step_internal_scale failed");
    }

    // Disk save/load round-trip preserves persistent fields (including [Boosts]) and leaves session fields normal
    const auto ini_dir = std::filesystem::temp_directory_path() / "lunarian_test_opts";
    const auto ini_path = ini_dir / "lunarian.ini";
    const auto legacy_ini_path = ini_dir / "ff4_recomp.ini";
    std::error_code ec;
    std::filesystem::remove_all(ini_dir, ec);

    HostOptions saved{};
    saved.scale = kWindowScale1440p;
    saved.internal_scale = 8u;
    saved.fullscreen = false;
    saved.filter = ScaleFilter::SharpBilinear;
    saved.show_fps = false;
    saved.muted = true;
    saved.volume = 50;
    saved.random_encounters = false;
    saved.exp_multiplier = RewardMultiplier::Double;
    saved.gil_multiplier = RewardMultiplier::Quad;
    saved.paused = true;
    saved.speed = EmulationSpeed::Fast4x;
    saved.iso_path = "D:/games/ff4.iso";
    // Legacy ff4_recomp.ini fallback when lunarian.ini does not exist yet
    require(save_host_options_file(legacy_ini_path, saved), "save legacy ini failed");
    HostOptions from_legacy{};
    require(load_host_options_with_fallback(ini_path, from_legacy), "legacy fallback load failed");
    require(from_legacy.scale == kWindowScale1440p && from_legacy.exp_multiplier == RewardMultiplier::Double &&
                from_legacy.iso_path == "D:/games/ff4.iso",
            "legacy fallback values mismatch");

    require(save_host_options_file(ini_path, saved), "save_host_options_file failed");

    HostOptions loaded{};
    require(load_host_options_with_fallback(ini_path, loaded), "load_host_options_with_fallback failed");
    require(loaded.scale == kWindowScale1440p && loaded.internal_scale == 8u && !loaded.fullscreen &&
                loaded.filter == ScaleFilter::SharpBilinear &&
                !loaded.show_fps && loaded.muted && loaded.volume == 50 &&
                !loaded.random_encounters && loaded.exp_multiplier == RewardMultiplier::Double &&
                loaded.gil_multiplier == RewardMultiplier::Quad &&
                loaded.speed == EmulationSpeed::Fast4x && loaded.iso_path == "D:/games/ff4.iso",
            "loaded HostOptions persistent fields mismatch");
    require(!loaded.paused, "session-only pause must not persist across launches");
    loaded.reset_authentic_defaults();
    require(loaded.iso_path == "D:/games/ff4.iso" && !loaded.has_active_boosts(),
            "reset_authentic_defaults must preserve iso_path while clearing boosts");

    std::filesystem::remove_all(ini_dir, ec);
}

void test_overlay_menu_navigation_and_render() {
    using namespace ff4_runner::platform;

    OverlayMenu menu;
    HostOptions opts{};
    require(!menu.is_open(), "overlay should start closed");
    menu.open(OverlayTab::Display);
    require(menu.is_open() && menu.active_tab() == OverlayTab::Display && menu.cursor() == 0u,
            "overlay open state mismatch");

    // Display tab: toggle Fullscreen, step Internal Res (4 -> 5 -> 8), Filter (Sharp -> Linear -> Nearest), Scale -> 4K
    auto res = menu.handle_input(OverlayInput::kConfirm, opts);
    require(opts.fullscreen && res.options_changed && res.persistent_changed && res.fullscreen_changed,
            "Display Fullscreen toggle failed");
    (void)menu.handle_input(OverlayInput::kDown, opts); // Internal Res
    res = menu.handle_input(OverlayInput::kRight, opts);
    require(opts.internal_scale == 5u && res.persistent_changed && res.internal_scale_changed,
            "Display internal_scale step -> 5x failed");
    res = menu.handle_input(OverlayInput::kRight, opts);
    require(opts.internal_scale == 8u && res.internal_scale_changed,
            "Display internal_scale step -> 8x failed");
    (void)menu.handle_input(OverlayInput::kDown, opts); // Filter
    res = menu.handle_input(OverlayInput::kRight, opts);
    require(opts.filter == ScaleFilter::Linear && res.persistent_changed, "Display filter step -> Linear failed");
    res = menu.handle_input(OverlayInput::kRight, opts);
    require(opts.filter == ScaleFilter::Nearest, "Display filter step -> Nearest failed");
    res = menu.handle_input(OverlayInput::kRight, opts);
    require(opts.filter == ScaleFilter::SharpBilinear, "Display filter step -> SharpBilinear failed");
    (void)menu.handle_input(OverlayInput::kDown, opts); // Window Scale (default 2 -> 3 -> 4 -> 1440p -> 4K)
    (void)menu.handle_input(OverlayInput::kRight, opts);
    (void)menu.handle_input(OverlayInput::kRight, opts);
    (void)menu.handle_input(OverlayInput::kRight, opts);
    require(opts.scale == kWindowScale1440p && !opts.fullscreen, "Display scale step -> 1440p failed");
    (void)menu.handle_input(OverlayInput::kRight, opts);
    require(opts.scale == kWindowScale4K, "Display scale step -> 4K failed");
    (void)menu.handle_input(OverlayInput::kRight, opts);
    require(opts.scale == 1u, "Display scale wrap 4K -> 1x failed");

    // Switch to Audio tab via RB, adjust volume down 10%
    res = menu.handle_input(OverlayInput::kNextTab, opts);
    require(menu.active_tab() == OverlayTab::Audio && menu.cursor() == 0u, "RB tab switch to Audio failed");
    res = menu.handle_input(OverlayInput::kLeft, opts);
    require(opts.volume == 90 && res.options_changed && res.persistent_changed, "Audio volume -10% failed");

    // Switch to Boosts tab via RB: Fast-Forward -> 2x, Random Encounters -> Off, EXP -> 2x, Gil -> 4x
    (void)menu.handle_input(OverlayInput::kNextTab, opts);
    require(menu.active_tab() == OverlayTab::Boosts, "RB tab switch to Boosts failed");
    res = menu.handle_input(OverlayInput::kRight, opts);
    require(opts.speed == EmulationSpeed::Fast2x && res.options_changed && res.persistent_changed,
            "Boosts Fast-Forward step failed");
    (void)menu.handle_input(OverlayInput::kDown, opts);
    res = menu.handle_input(OverlayInput::kConfirm, opts);
    require(!opts.random_encounters && res.persistent_changed, "Boosts Random Encounters toggle failed");
    (void)menu.handle_input(OverlayInput::kDown, opts);
    res = menu.handle_input(OverlayInput::kRight, opts);
    require(opts.exp_multiplier == RewardMultiplier::Double, "Boosts EXP step to 2x failed");
    (void)menu.handle_input(OverlayInput::kDown, opts);
    (void)menu.handle_input(OverlayInput::kRight, opts);
    res = menu.handle_input(OverlayInput::kRight, opts);
    require(opts.gil_multiplier == RewardMultiplier::Quad, "Boosts Gil step to 4x failed");

    // Render sanity over 480x272 green frame
    std::vector<std::uint32_t> fb(480u * 272u, 0xFF008000u);
    OverlayStatus st{};
    st.fps = 60.0;
    st.has_fps = true;
    render_overlay_rgba(fb, 480u, 272u, menu, opts, st);
    // Corner pixel should be dimmed (green < 0x80)
    const std::uint8_t corner_g = static_cast<std::uint8_t>((fb[0] >> 8u) & 0xFFu);
    require(corner_g < 0x60u, "overlay backdrop dimming did not apply");
    // Center pixel inside panel should be midnight blue (blue > green)
    const std::uint32_t center = fb[136u * 480u + 240u];
    const std::uint8_t center_b = static_cast<std::uint8_t>((center >> 16u) & 0xFFu);
    const std::uint8_t center_r = static_cast<std::uint8_t>(center & 0xFFu);
    require(center_b > center_r, "overlay panel midnight-blue tone missing");

    // System tab: Resume, Screenshot, Open Saves Folder, Reset Defaults, Quit
    (void)menu.handle_input(OverlayInput::kNextTab, opts);
    require(menu.active_tab() == OverlayTab::System && menu.current_item_count() == 5u,
            "RB tab switch to System failed");
    (void)menu.handle_input(OverlayInput::kDown, opts); // 1: Screenshot
    res = menu.handle_input(OverlayInput::kConfirm, opts);
    require(res.request_screenshot && menu.is_open(), "System Screenshot action failed");
    (void)menu.handle_input(OverlayInput::kDown, opts); // 2: Open Saves Folder
    res = menu.handle_input(OverlayInput::kConfirm, opts);
    require(res.request_open_saves && menu.is_open(), "System Open Saves Folder action failed");
    (void)menu.handle_input(OverlayInput::kDown, opts); // 3: Reset Defaults
    res = menu.handle_input(OverlayInput::kConfirm, opts);
    require(!opts.has_active_boosts() && opts.volume == 100 && !opts.fullscreen && res.persistent_changed,
            "System Reset Defaults failed");
    res = menu.handle_input(OverlayInput::kCancel, opts);
    require(!menu.is_open() && res.close_overlay, "Cancel should close overlay");
}

int g_mock_ff4_enc_calls = 0;
int g_mock_tay_enc_calls = 0;
int g_mock_victory_calls = 0;

void mock_ff4_enc(psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
    ++g_mock_ff4_enc_calls;
    ctx.gpr[2] = 1u; // Simulate triggered encounter
    ctx.pc = ctx.gpr[31];
}

void mock_tay_enc(psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
    ++g_mock_tay_enc_calls;
    ctx.gpr[2] = 1u;
    ctx.pc = ctx.gpr[31];
}

void mock_victory(psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
    ++g_mock_victory_calls;
    ctx.pc = ctx.gpr[31];
}

void test_gameplay_boost_hooks() {
    using namespace ff4_runner::platform;
    using namespace ff4_runner::qol;

    psprecomp::Runtime rt;
    g_mock_ff4_enc_calls = 0;
    g_mock_tay_enc_calls = 0;
    g_mock_victory_calls = 0;
    reset_gameplay_boost_stats();

    // Authentic defaults: zero RAM/register mutation, all original functions run normally.
    set_gameplay_boosts(GameplayBoostConfig{true, RewardMultiplier::Normal, RewardMultiplier::Normal});
    constexpr std::uint32_t kBattleCtx = 0x08900000u;
    rt.memory().store32(kBattleCtx + kBattleExpOffset, 42u);
    rt.memory().store32(kBattleCtx + kBattleGilOffset, 20u);

    psprecomp::AllegrexContext ctx{};
    ctx.gpr[31] = 0x088CF999u;
    handle_ff4_random_encounter(rt, ctx, &mock_ff4_enc);
    require(g_mock_ff4_enc_calls == 1 && ctx.gpr[2] == 1u, "authentic FF4 encounter must pass through");

    ctx = {};
    ctx.gpr[4] = kBattleCtx;
    ctx.gpr[31] = kBattleVictoryCallerRa;
    handle_battle_victory_rewards(rt, ctx, &mock_victory);
    require(g_mock_victory_calls == 1 && rt.memory().load32(kBattleCtx + kBattleExpOffset) == 42u &&
                rt.memory().load32(kBattleCtx + kBattleGilOffset) == 20u &&
                gameplay_boost_stats().scaled_battles == 0u,
            "authentic battle victory must not mutate EXP/Gil");

    // No random encounters: FF4 suppressed; TAY step suppressed; TAY scripted/forced preserved!
    set_gameplay_boosts(GameplayBoostConfig{false, RewardMultiplier::Quad, RewardMultiplier::Double});

    ctx = {};
    ctx.gpr[2] = 0xDEADu;
    ctx.gpr[31] = 0x088D1234u;
    handle_ff4_random_encounter(rt, ctx, &mock_ff4_enc);
    require(g_mock_ff4_enc_calls == 1 && ctx.gpr[2] == 0u && ctx.pc == 0x088D1234u,
            "FF4 random encounter should be suppressed cleanly");

    // TAY normal step encounter (a1=0, a2=0, ra=0x088A0BD0) -> suppressed
    ctx = {};
    ctx.gpr[5] = 0u;
    ctx.gpr[6] = 0u;
    ctx.gpr[31] = kTayRandomEncounterCallerRa;
    handle_tay_random_encounter(rt, ctx, &mock_tay_enc);
    require(g_mock_tay_enc_calls == 0 && ctx.gpr[2] == 0u && ctx.pc == kTayRandomEncounterCallerRa,
            "TAY step random encounter should be suppressed");

    // TAY scripted event battle (a1 != 0) -> MUST NOT be suppressed
    ctx = {};
    ctx.gpr[5] = 0x12u;
    ctx.gpr[6] = 0u;
    ctx.gpr[31] = 0x08899999u;
    handle_tay_random_encounter(rt, ctx, &mock_tay_enc);
    require(g_mock_tay_enc_calls == 1 && ctx.gpr[2] == 1u, "TAY scripted battle must pass through");

    // TAY forced encounter (a2 = 1) -> MUST NOT be suppressed
    ctx = {};
    ctx.gpr[5] = 0u;
    ctx.gpr[6] = 1u;
    ctx.gpr[31] = 0x088A1111u;
    handle_tay_random_encounter(rt, ctx, &mock_tay_enc);
    require(g_mock_tay_enc_calls == 2 && ctx.gpr[2] == 1u, "TAY forced battle must pass through");

    // Victory hook with 4x EXP and 2x Gil (42 -> 168 EXP, 20 -> 40 Gil)
    ctx = {};
    ctx.gpr[4] = kBattleCtx;
    ctx.gpr[31] = kBattleVictoryCallerRa;
    handle_battle_victory_rewards(rt, ctx, &mock_victory);
    require(rt.memory().load32(kBattleCtx + kBattleExpOffset) == 168u &&
                rt.memory().load32(kBattleCtx + kBattleGilOffset) == 40u &&
                gameplay_boost_stats().scaled_battles == 1u,
            "4x EXP / 2x Gil scaling mismatch");

    // Defeat/escape caller (ra != 0x088782A4) must NOT scale rewards again
    ctx = {};
    ctx.gpr[4] = kBattleCtx;
    ctx.gpr[31] = 0x08879574u;
    handle_battle_victory_rewards(rt, ctx, &mock_victory);
    require(rt.memory().load32(kBattleCtx + kBattleExpOffset) == 168u &&
                rt.memory().load32(kBattleCtx + kBattleGilOffset) == 40u &&
                gameplay_boost_stats().scaled_battles == 1u,
            "non-victory caller must not scale rewards");

    // 0x EXP & overflow-clamped 4x Gil
    set_gameplay_boosts(GameplayBoostConfig{true, RewardMultiplier::Zero, RewardMultiplier::Quad});
    rt.memory().store32(kBattleCtx + kBattleExpOffset, 500u);
    rt.memory().store32(kBattleCtx + kBattleGilOffset, 5'000'000u);
    ctx = {};
    ctx.gpr[4] = kBattleCtx;
    ctx.gpr[31] = kBattleVictoryCallerRa;
    handle_battle_victory_rewards(rt, ctx, &mock_victory);
    require(rt.memory().load32(kBattleCtx + kBattleExpOffset) == 0u &&
                rt.memory().load32(kBattleCtx + kBattleGilOffset) == kMaxBattleReward,
            "0x EXP / clamped 4x Gil scaling mismatch");

    // Restore authentic defaults so no test state leaks
    set_gameplay_boosts(GameplayBoostConfig{});
}

void test_sharp_bilinear_scaler() {
    using namespace ff4_runner::platform;

    // 1. At exact integer scale (2x), SharpBilinear must be bit-identical to Nearest (zero blur!).
    const std::uint32_t sw = 4u, sh = 4u;
    std::vector<std::uint32_t> src(sw * sh, 0xFF000000u);
    for (std::uint32_t y = 0u; y < sh; ++y) {
        for (std::uint32_t x = 0u; x < sw; ++x) {
            src[y * sw + x] = ((x + y) & 1u) ? 0xFFFFFFFFu : 0xFF000000u;
        }
    }
    SharpBilinearScaler scaler;
    std::vector<std::uint32_t> out_sharp(8u * 8u, 0u);
    std::vector<std::uint32_t> out_nearest(8u * 8u, 0u);
    scaler.scale(src.data(), sw, sh, out_sharp.data(), 8u, 8u, 8u, ScaleFilter::SharpBilinear);
    scaler.scale(src.data(), sw, sh, out_nearest.data(), 8u, 8u, 8u, ScaleFilter::Nearest);
    require(out_sharp == out_nearest, "SharpBilinear at exact 2x integer scale must match Nearest bit-for-bit");

    // 2. At non-integer scale (2x1 black|white step -> 7x1), interiors stay crisp (pure 0x00 and 0xFF)
    //    and ONLY the single boundary pixel at x=3 blends cleanly to ~0x80!
    std::vector<std::uint32_t> step_src = {0xFF000000u, 0xFFFFFFFFu};
    std::vector<std::uint32_t> step_out(7u, 0u);
    scaler.scale(step_src.data(), 2u, 1u, step_out.data(), 7u, 1u, 7u, ScaleFilter::SharpBilinear);
    require(step_out[0] == 0xFF000000u && step_out[1] == 0xFF000000u && step_out[2] == 0xFF000000u,
            "SharpBilinear left texel interior must stay pure black");
    const std::uint32_t mid_ch = step_out[3] & 0xFFu;
    require(mid_ch >= 120u && mid_ch <= 136u, "SharpBilinear boundary pixel should anti-alias smoothly near 50%");
    require(step_out[4] == 0xFFFFFFFFu && step_out[5] == 0xFFFFFFFFu && step_out[6] == 0xFFFFFFFFu,
            "SharpBilinear right texel interior must stay pure white");
}

} // namespace

int main() {
    try {
        test_dialog_lifecycle();
        test_savedata_store_roundtrip();
        test_host_options_ini_roundtrip();
        test_overlay_menu_navigation_and_render();
        test_sharp_bilinear_scaler();
        test_gameplay_boost_hooks();
        std::cout << "All utility, savedata, overlay, and gameplay boost unit tests passed.\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "UTILITY TEST FAILURE: " << ex.what() << "\n";
        return 1;
    }
}
