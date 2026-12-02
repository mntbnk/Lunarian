// Unit tests for Phase D sceUtility dialog lifecycle, host-backed savedata store,
// and Phase H host options INI persistence.
#include "hle/utility_store.hpp"
#include "platform/host_options.hpp"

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
    require(defaults.scale == 2u && !defaults.fullscreen && defaults.filter == ScaleFilter::Nearest &&
                defaults.show_fps && !defaults.muted && defaults.volume == 100 && !defaults.paused &&
                defaults.speed == EmulationSpeed::Normal,
            "authentic HostOptions defaults mismatch");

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
                           "[Gameplay]\n"
                           "exp_multiplier = 4\n",
                           clamped);
    require(clamped.scale == 4u, "scale should clamp to 4");
    require(clamped.fullscreen, "fullscreen should parse true");
    require(clamped.filter == ScaleFilter::Linear, "filter should parse linear case-insensitively");
    require(!clamped.show_fps, "show_fps should parse 0");
    require(clamped.muted, "muted should parse yes");
    require(clamped.volume == 100, "volume should clamp to 100");

    // Disk save/load round-trip preserves persistent fields and leaves session fields normal
    const auto ini_path = std::filesystem::temp_directory_path() / "ff4_recomp_test_opts" / "ff4_recomp.ini";
    std::error_code ec;
    std::filesystem::remove_all(ini_path.parent_path(), ec);

    HostOptions saved{};
    saved.scale = 3u;
    saved.fullscreen = false;
    saved.filter = ScaleFilter::Linear;
    saved.show_fps = false;
    saved.muted = true;
    saved.volume = 50;
    saved.paused = true;
    saved.speed = EmulationSpeed::Fast4x;
    require(save_host_options_file(ini_path, saved), "save_host_options_file failed");

    HostOptions loaded{};
    require(load_host_options_file(ini_path, loaded), "load_host_options_file failed");
    require(loaded.scale == 3u && !loaded.fullscreen && loaded.filter == ScaleFilter::Linear &&
                !loaded.show_fps && loaded.muted && loaded.volume == 50,
            "loaded HostOptions persistent fields mismatch");
    require(!loaded.paused && loaded.speed == EmulationSpeed::Normal,
            "session-only pause/speed must not persist across launches");

    std::filesystem::remove_all(ini_path.parent_path(), ec);
}

} // namespace

int main() {
    try {
        test_dialog_lifecycle();
        test_savedata_store_roundtrip();
        test_host_options_ini_roundtrip();
        std::cout << "All Phase D/H utility, savedata, and host options unit tests passed.\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "UTILITY TEST FAILURE: " << ex.what() << "\n";
        return 1;
    }
}
