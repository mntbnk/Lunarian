// One-time local ISO extraction, decryption, static recompilation, build, and launch pipeline.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ff4_launcher {

enum class LayoutMode : std::uint8_t {
    PackagedRelease = 0,
    DevRepo = 1,
};

struct LauncherPaths {
    LayoutMode mode{LayoutMode::PackagedRelease};
    std::filesystem::path root_dir;
    std::filesystem::path ms0_dir;
    std::filesystem::path ini_path;
    std::filesystem::path eboot_path;
    std::filesystem::path elf_path;
    std::filesystem::path generated_dir;
    std::filesystem::path obj_dir;
    std::filesystem::path runner_exe;
    std::filesystem::path decrypt_exe;
    std::filesystem::path psp_recomp_exe;
    std::filesystem::path runtime_dir;      // packaged prebuilt libs + headers
    std::filesystem::path devkit_bin;       // managed w64devkit/bin directory
    std::filesystem::path toolchain_script; // toolchain/Setup-Toolchain.ps1 (PackagedRelease)
    std::filesystem::path cmake_exe;        // used in DevRepo mode
    std::filesystem::path runner_src;       // used in DevRepo mode

    [[nodiscard]] bool runner_ready() const;
    [[nodiscard]] bool tools_ready(std::string *missing_out = nullptr) const;
};

[[nodiscard]] LauncherPaths detect_launcher_paths(const std::filesystem::path &exe_dir,
                                                  const std::filesystem::path &ms0_override = {});

// Resolves g++.exe for the configured layout: PackagedRelease strictly requires managed
// w64devkit/bin (never falling back to system PATH), while DevRepo may fall back to PATH.
[[nodiscard]] std::filesystem::path resolve_gpp_exe(const LauncherPaths &paths);

// Smart worker count using available logical CPUs while preventing OOM on lower-RAM systems.
[[nodiscard]] unsigned compute_compile_workers(unsigned hw_threads, std::uint64_t total_ram_bytes,
                                               std::uint64_t avail_ram_bytes) noexcept;

// Checks <obj_dir>/compile_flags.stamp against `signature`.
// Returns true if the stamp already matched; otherwise clears stale *.o/*.o.tmp files,
// writes the new stamp, and returns false.
[[nodiscard]] bool check_and_update_compile_stamp(const std::filesystem::path &obj_dir,
                                                  const std::string &signature);

// Returns true if `obj_path` exists, is non-empty, and has mtime >= `src_path`.
[[nodiscard]] bool is_unit_object_up_to_date(const std::filesystem::path &src_path,
                                             const std::filesystem::path &obj_path);

// Groups generated .cpp units into deterministic, size-balanced Unity/Jumbo batches (LPT packing)
// so GCC parses headers once per batch instead of once per unit.
[[nodiscard]] std::vector<std::vector<std::filesystem::path>> plan_unity_batches(
    const std::vector<std::filesystem::path> &sources, unsigned workers);

// Writes `unity_cpp` only if its content changed (preserving mtime for safe resume), and
// returns true if `obj_path` is already newer than `unity_cpp` and every included member unit.
[[nodiscard]] bool is_unity_batch_up_to_date(const std::filesystem::path &unity_cpp,
                                             const std::vector<std::filesystem::path> &members,
                                             const std::filesystem::path &obj_path);

struct SetupProgress {
    bool running{false};
    bool finished{false};
    bool succeeded{false};
    int stage_index{0}; // 0=Tools, 1=Extract, 2=Decrypt, 3=Recompile, 4=Compile&Link
    int percent{0};     // 0..100
    std::string stage_title;
    std::string detail;
    std::string error;
};

class SetupPipeline {
public:
    SetupPipeline() = default;
    ~SetupPipeline();
    SetupPipeline(const SetupPipeline &) = delete;
    SetupPipeline &operator=(const SetupPipeline &) = delete;

    bool start(const LauncherPaths &paths, const std::filesystem::path &iso_path);
    void cancel() noexcept;
    void wait();
    [[nodiscard]] SetupProgress snapshot() const;

private:
    void set_progress(int stage_index, int percent, std::string title, std::string detail);
    void fail(std::string message);
    void run_worker(LauncherPaths paths, std::filesystem::path iso_path);

    mutable std::mutex mutex_;
    SetupProgress progress_{};
    std::atomic<bool> cancel_req_{false};
    std::thread worker_;
};

[[nodiscard]] bool launch_runner_process(const LauncherPaths &paths,
                                         const std::filesystem::path &iso_path,
                                         std::string &error_out);

} // namespace ff4_launcher
