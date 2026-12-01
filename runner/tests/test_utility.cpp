// Unit tests for Phase D sceUtility dialog lifecycle and host-backed savedata store.
#include "hle/utility_store.hpp"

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

} // namespace

int main() {
    try {
        test_dialog_lifecycle();
        test_savedata_store_roundtrip();
        std::cout << "All Phase D utility/savedata unit tests passed.\n";
        return 0;
    } catch (const std::exception &ex) {
        std::cerr << "UTILITY TEST FAILURE: " << ex.what() << "\n";
        return 1;
    }
}
