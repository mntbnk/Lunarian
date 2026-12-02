// One-time local ISO extraction, decryption, static recompilation, build, and launch pipeline.
#include "setup_pipeline.hpp"

#include "iso_inspect.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace ff4_launcher {
namespace {

bool file_exists(const std::filesystem::path &p) {
    if (p.empty()) return false;
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec);
}

bool dir_exists(const std::filesystem::path &p) {
    if (p.empty()) return false;
    std::error_code ec;
    return std::filesystem::is_directory(p, ec);
}

std::wstring quote_arg_w(const std::wstring &arg) {
    if (arg.empty()) return L"\"\"";
    if (arg.find_first_of(L" \t\"") == std::wstring::npos) return arg;
    std::wstring out = L"\"";
    std::size_t backslashes = 0u;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++backslashes;
        } else if (ch == L'"') {
            out.append(backslashes * 2u + 1u, L'\\');
            out.push_back(L'"');
            backslashes = 0u;
        } else {
            if (backslashes > 0u) {
                out.append(backslashes, L'\\');
                backslashes = 0u;
            }
            out.push_back(ch);
        }
    }
    if (backslashes > 0u) out.append(backslashes * 2u, L'\\');
    out.push_back(L'"');
    return out;
}

std::wstring build_cmd_w(const std::vector<std::wstring> &args) {
    std::wstring cmd;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (i > 0u) cmd.push_back(L' ');
        cmd += quote_arg_w(args[i]);
    }
    return cmd;
}

#if defined(_WIN32)
std::wstring build_env_block_with_path(const std::filesystem::path &prepend_bin) {
    if (prepend_bin.empty()) return {};
    LPWCH raw = GetEnvironmentStringsW();
    if (!raw) return {};

    std::vector<std::wstring> entries;
    const wchar_t *p = raw;
    bool updated_path = false;
    while (*p != L'\0') {
        std::wstring entry(p);
        p += entry.size() + 1u;
        if (entry.size() >= 5u && _wcsnicmp(entry.c_str(), L"PATH=", 5) == 0) {
            entry = L"PATH=" + prepend_bin.wstring() + L";" + entry.substr(5u);
            updated_path = true;
        }
        entries.push_back(std::move(entry));
    }
    FreeEnvironmentStringsW(raw);
    if (!updated_path) {
        entries.push_back(L"PATH=" + prepend_bin.wstring());
    }
    std::wstring block;
    for (const auto &e : entries) {
        block += e;
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

bool run_subprocess_sync(const std::vector<std::wstring> &args, const std::filesystem::path &cwd,
                         const std::filesystem::path &prepend_bin, std::atomic<bool> &cancel_req,
                         std::string &output_tail, DWORD &exit_code) {
    output_tail.clear();
    exit_code = 1u;
    std::wstring cmd = build_cmd_w(args);
    std::wstring env_block = build_env_block_with_path(prepend_bin);

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0u)) {
        output_tail = "Failed to create process output pipe.";
        return false;
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0u);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;
    si.hStdInput = nullptr;

    PROCESS_INFORMATION pi{};
    const DWORD flags = CREATE_NO_WINDOW | (env_block.empty() ? 0u : CREATE_UNICODE_ENVIRONMENT);
    const BOOL ok = CreateProcessW(
        nullptr, cmd.data(), nullptr, nullptr, TRUE, flags,
        env_block.empty() ? nullptr : static_cast<LPVOID>(env_block.data()),
        cwd.empty() ? nullptr : cwd.wstring().c_str(), &si, &pi);
    CloseHandle(write_pipe);
    if (!ok) {
        CloseHandle(read_pipe);
        output_tail = "Failed to launch process: " + std::filesystem::path(args.front()).string();
        return false;
    }

    std::string captured;
    char buf[1024];
    for (;;) {
        if (cancel_req.load(std::memory_order_acquire)) {
            TerminateProcess(pi.hProcess, 1u);
            break;
        }
        DWORD avail = 0u;
        if (PeekNamedPipe(read_pipe, nullptr, 0u, nullptr, &avail, nullptr) && avail > 0u) {
            DWORD got = 0u;
            if (ReadFile(read_pipe, buf, std::min<DWORD>(avail, sizeof(buf)), &got, nullptr) && got > 0u) {
                captured.append(buf, got);
                if (captured.size() > 4096u) captured.erase(0u, captured.size() - 4096u);
            }
        }
        const DWORD wait_res = WaitForSingleObject(pi.hProcess, 25u);
        if (wait_res == WAIT_OBJECT_0) {
            DWORD got = 0u;
            while (PeekNamedPipe(read_pipe, nullptr, 0u, nullptr, &avail, nullptr) && avail > 0u &&
                   ReadFile(read_pipe, buf, std::min<DWORD>(avail, sizeof(buf)), &got, nullptr) &&
                   got > 0u) {
                captured.append(buf, got);
                if (captured.size() > 4096u) captured.erase(0u, captured.size() - 4096u);
            }
            break;
        }
    }

    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(read_pipe);

    if (cancel_req.load(std::memory_order_acquire)) {
        output_tail = "Setup cancelled by user.";
        return false;
    }
    output_tail = captured;
    return exit_code == 0u;
}

std::filesystem::path find_gpp_exe(const std::filesystem::path &devkit_bin) {
    if (!devkit_bin.empty() && file_exists(devkit_bin / "g++.exe")) {
        return devkit_bin / "g++.exe";
    }
    wchar_t found[MAX_PATH]{};
    if (SearchPathW(nullptr, L"g++.exe", nullptr, MAX_PATH, found, nullptr) > 0u) {
        return std::filesystem::path(found);
    }
    return {};
}
#endif

} // namespace

bool LauncherPaths::runner_ready() const {
    return file_exists(runner_exe) && file_exists(elf_path);
}

bool LauncherPaths::tools_ready(std::string *missing_out) const {
    if (!file_exists(decrypt_exe)) {
        if (missing_out) *missing_out = "Missing decrypt-prx.exe (" + decrypt_exe.string() + ")";
        return false;
    }
    if (!file_exists(psp_recomp_exe)) {
        if (missing_out) *missing_out = "Missing psp_recomp.exe (" + psp_recomp_exe.string() + ")";
        return false;
    }
#if defined(_WIN32)
    if (find_gpp_exe(devkit_bin).empty() && !file_exists(toolchain_script)) {
        if (missing_out) {
            *missing_out =
                "Build tools (g++.exe / toolchain/Setup-Toolchain.ps1) not found. Re-extract the release zip.";
        }
        return false;
    }
#endif
    if (mode == LayoutMode::PackagedRelease) {
        if (!file_exists(runtime_dir / "libff4_recomp_host.a") ||
            !file_exists(runtime_dir / "libpsprecomp_core.a")) {
            if (missing_out) *missing_out = "Missing prebuilt runtime libraries in " + runtime_dir.string();
            return false;
        }
    } else {
        if (!file_exists(cmake_exe)) {
            if (missing_out) *missing_out = "Missing cmake.exe (" + cmake_exe.string() + ")";
            return false;
        }
    }
    return true;
}

LauncherPaths detect_launcher_paths(const std::filesystem::path &exe_dir,
                                    const std::filesystem::path &ms0_override) {
    LauncherPaths p{};
    // Check PackagedRelease layout first (runtime/ + tools/ alongside launcher exe)
    if (dir_exists(exe_dir / "runtime") && file_exists(exe_dir / "tools/psp_recomp.exe")) {
        p.mode = LayoutMode::PackagedRelease;
        p.root_dir = exe_dir;
        const auto data_dir = exe_dir / "data";
        p.ms0_dir = ms0_override.empty() ? (data_dir / "ms0") : ms0_override;
        p.ini_path = p.ms0_dir / "lunarian.ini";
        p.eboot_path = data_dir / "decrypted/EBOOT.BIN";
        p.elf_path = data_dir / "decrypted/main.elf";
        p.generated_dir = data_dir / "auto-generated";
        p.obj_dir = data_dir / "obj";
        p.runner_exe = exe_dir / "lunarian_runtime.exe";
        p.decrypt_exe = exe_dir / "tools/decrypt-prx.exe";
        p.psp_recomp_exe = exe_dir / "tools/psp_recomp.exe";
        p.runtime_dir = exe_dir / "runtime";
        p.toolchain_script = exe_dir / "toolchain/Setup-Toolchain.ps1";
        if (dir_exists(exe_dir / "toolchain/w64devkit/bin")) {
            p.devkit_bin = exe_dir / "toolchain/w64devkit/bin";
        } else if (dir_exists(exe_dir / "tools/w64devkit/bin")) {
            p.devkit_bin = exe_dir / "tools/w64devkit/bin";
        }
        return p;
    }

    // Check DevRepo layout (walk up to 3 levels looking for runner/CMakeLists.txt)
    std::filesystem::path probe = exe_dir;
    for (int depth = 0; depth < 4 && !probe.empty(); ++depth) {
        if (file_exists(probe / "runner/CMakeLists.txt")) {
            p.mode = LayoutMode::DevRepo;
            p.root_dir = probe;
            p.ms0_dir = ms0_override.empty() ? (probe / "local/runner-ms0") : ms0_override;
            p.ini_path = p.ms0_dir / "lunarian.ini";
            p.eboot_path = probe / "local/input/PSP_GAME/SYSDIR/EBOOT.BIN";
            p.elf_path = probe / "local/decrypted/main.elf";
            p.generated_dir = probe / "local/auto-generated";
            p.obj_dir = probe / "build/runner";
            p.runner_exe = probe / "build/runner/lunarian_runtime.exe";
            p.decrypt_exe = probe / "build/decryptor/decrypt-prx.exe";
            p.psp_recomp_exe = probe / "build/framework/psp_recomp.exe";
            p.devkit_bin = probe / "tools/w64devkit/bin";
            p.cmake_exe = probe / "tools/cmake-3.31.6-windows-x86_64/bin/cmake.exe";
            p.runner_src = probe / "runner";
            return p;
        }
        const auto parent = probe.parent_path();
        if (parent == probe) break;
        probe = parent;
    }

    // Fallback to PackagedRelease relative to exe_dir
    p.mode = LayoutMode::PackagedRelease;
    p.root_dir = exe_dir;
    const auto data_dir = exe_dir / "data";
    p.ms0_dir = ms0_override.empty() ? (data_dir / "ms0") : ms0_override;
    p.ini_path = p.ms0_dir / "lunarian.ini";
    p.eboot_path = data_dir / "decrypted/EBOOT.BIN";
    p.elf_path = data_dir / "decrypted/main.elf";
    p.generated_dir = data_dir / "auto-generated";
    p.obj_dir = data_dir / "obj";
    p.runner_exe = exe_dir / "lunarian_runtime.exe";
    p.decrypt_exe = exe_dir / "tools/decrypt-prx.exe";
    p.psp_recomp_exe = exe_dir / "tools/psp_recomp.exe";
    p.runtime_dir = exe_dir / "runtime";
    p.toolchain_script = exe_dir / "toolchain/Setup-Toolchain.ps1";
    return p;
}

SetupPipeline::~SetupPipeline() {
    cancel();
    wait();
}

bool SetupPipeline::start(const LauncherPaths &paths, const std::filesystem::path &iso_path) {
    wait();
    cancel_req_.store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        progress_ = SetupProgress{};
        progress_.running = true;
        progress_.stage_title = "Preparing one-time setup...";
        progress_.detail = "Validating ISO and local tools";
    }
    worker_ = std::thread([this, paths, iso_path]() { run_worker(paths, iso_path); });
    return true;
}

void SetupPipeline::cancel() noexcept { cancel_req_.store(true, std::memory_order_release); }

void SetupPipeline::wait() {
    if (worker_.joinable()) worker_.join();
}

SetupProgress SetupPipeline::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return progress_;
}

void SetupPipeline::set_progress(int stage_index, int percent, std::string title,
                                 std::string detail) {
    std::lock_guard<std::mutex> lock(mutex_);
    progress_.stage_index = stage_index;
    progress_.percent = std::clamp(percent, 0, 100);
    progress_.stage_title = std::move(title);
    progress_.detail = std::move(detail);
}

void SetupPipeline::fail(std::string message) {
    std::lock_guard<std::mutex> lock(mutex_);
    progress_.running = false;
    progress_.finished = true;
    progress_.succeeded = false;
    progress_.error = std::move(message);
}

void SetupPipeline::run_worker(LauncherPaths paths, std::filesystem::path iso_path) {
#if !defined(_WIN32)
    (void)paths;
    (void)iso_path;
    fail("One-time setup is only supported on Windows.");
    return;
#else
    std::string missing;
    if (!paths.tools_ready(&missing)) {
        fail(missing);
        return;
    }

    std::string tail;
    DWORD exit_code = 0u;

    // Step 1: Ensure portable build tools are available (auto-download w64devkit if needed)
    if (find_gpp_exe(paths.devkit_bin).empty()) {
        set_progress(0, 3, "Downloading portable build tools",
                     "Fetching verified portable C++ compiler (one-time)...");
        if (!run_subprocess_sync({L"powershell.exe", L"-NoProfile", L"-ExecutionPolicy", L"Bypass",
                                  L"-File", paths.toolchain_script.wstring()},
                                 paths.root_dir, {}, cancel_req_, tail, exit_code)) {
            fail("Automatic build-tool download failed (exit " + std::to_string(exit_code) + "): " + tail);
            return;
        }
        if (dir_exists(paths.root_dir / "toolchain/w64devkit/bin")) {
            paths.devkit_bin = paths.root_dir / "toolchain/w64devkit/bin";
        } else if (dir_exists(paths.root_dir / "tools/w64devkit/bin")) {
            paths.devkit_bin = paths.root_dir / "tools/w64devkit/bin";
        }
        if (find_gpp_exe(paths.devkit_bin).empty()) {
            fail("Build-tool setup finished, but g++.exe was not found in toolchain/w64devkit/bin.");
            return;
        }
    }

    // Step 2: Extract EBOOT.BIN directly from the user's ISO
    set_progress(1, 10, "Step 2/5: Extracting EBOOT.BIN", "Reading PSP_GAME/SYSDIR/EBOOT.BIN from your ISO...");
    std::string err;
    if (!extract_iso_file_to_disk(iso_path, "PSP_GAME/SYSDIR/EBOOT.BIN", paths.eboot_path, &err)) {
        fail("ISO extraction failed: " + err);
        return;
    }
    if (cancel_req_.load(std::memory_order_acquire)) {
        fail("Setup cancelled.");
        return;
    }

    // Step 3: Decrypt EBOOT.BIN -> main.elf
    set_progress(2, 16, "Step 3/5: Decrypting PSP executable", "Running decrypt-prx.exe on local EBOOT.BIN...");
    std::error_code ec;
    if (paths.elf_path.has_parent_path()) {
        std::filesystem::create_directories(paths.elf_path.parent_path(), ec);
    }
    if (!run_subprocess_sync(
            {paths.decrypt_exe.wstring(), paths.eboot_path.wstring(), paths.elf_path.wstring()},
            paths.root_dir, paths.devkit_bin, cancel_req_, tail, exit_code)) {
        fail("Decryption failed (exit " + std::to_string(exit_code) + "): " + tail);
        return;
    }

    // Step 4: Static recompilation (main.elf -> C++ units)
    set_progress(3, 22, "Step 4/5: Static recompilation", "Generating C++ translation units with psp_recomp.exe...");
    std::filesystem::create_directories(paths.generated_dir, ec);
    if (!run_subprocess_sync({paths.psp_recomp_exe.wstring(), paths.elf_path.wstring(), L"--auto",
                              paths.generated_dir.wstring(), L"0x08804000", L"0x4000"},
                             paths.root_dir, paths.devkit_bin, cancel_req_, tail, exit_code)) {
        fail("Static recompilation failed (exit " + std::to_string(exit_code) + "): " + tail);
        return;
    }

    // Step 5: Compile & Link local lunarian_runtime.exe
    if (paths.mode == LayoutMode::PackagedRelease) {
        const auto gpp = find_gpp_exe(paths.devkit_bin);
        if (gpp.empty()) {
            fail("C++ compiler (g++.exe) not found.");
            return;
        }
        std::filesystem::create_directories(paths.obj_dir, ec);

        std::vector<std::filesystem::path> sources;
        for (const auto &entry : std::filesystem::directory_iterator(paths.generated_dir, ec)) {
            if (entry.is_regular_file() && entry.path().extension() == ".cpp") {
                sources.push_back(entry.path());
            }
        }
        std::sort(sources.begin(), sources.end());
        if (sources.empty()) {
            fail("No generated C++ units found in " + paths.generated_dir.string());
            return;
        }

        const auto inc_dir = paths.runtime_dir / "include";
        std::vector<std::filesystem::path> objects(sources.size());
        std::atomic<std::size_t> next_idx{0u};
        std::atomic<std::size_t> done_cnt{0u};
        std::atomic<bool> any_failed{false};
        std::mutex err_mutex;
        std::string first_err;

        const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
        const unsigned workers = std::min(6u, hw);
        const std::size_t total = sources.size();
        set_progress(4, 24, "Step 5/5: Compiling recompiled units",
                     "Compiling 0 / " + std::to_string(total) + " units (" + std::to_string(workers) +
                         " threads)...");

        std::vector<std::thread> pool;
        pool.reserve(workers);
        for (unsigned w = 0u; w < workers; ++w) {
            pool.emplace_back([&]() {
                for (;;) {
                    if (cancel_req_.load(std::memory_order_acquire) ||
                        any_failed.load(std::memory_order_acquire)) {
                        return;
                    }
                    const std::size_t idx = next_idx.fetch_add(1u);
                    if (idx >= total) return;

                    const auto &src = sources[idx];
                    const auto obj = paths.obj_dir / (src.stem().string() + ".o");
                    objects[idx] = obj;

                    std::string local_tail;
                    DWORD local_code = 0u;
                    const bool ok = run_subprocess_sync(
                        {gpp.wstring(), L"-std=c++20", L"-O1", L"-g0",
                         L"-DPSPRECOMP_AOT_PRODUCTION_FASTPATHS",
                         L"-DPSPRECOMP_AOT_ASSUME_NO_WRITE_WATCH",
                         L"-Wno-unused-variable", L"-Wno-unused-parameter", L"-Wno-unused-label",
                         L"-I" + inc_dir.wstring(), L"-I" + paths.generated_dir.wstring(),
                         L"-c", src.wstring(), L"-o", obj.wstring()},
                        paths.root_dir, paths.devkit_bin, cancel_req_, local_tail, local_code);
                    if (!ok) {
                        any_failed.store(true, std::memory_order_release);
                        std::lock_guard<std::mutex> lock(err_mutex);
                        if (first_err.empty()) {
                            first_err = "Compile failed for " + src.filename().string() + ": " + local_tail;
                        }
                        return;
                    }
                    const std::size_t done = done_cnt.fetch_add(1u) + 1u;
                    const int pct = 24 + static_cast<int>((done * 68u) / total);
                    set_progress(4, pct, "Step 5/5: Compiling recompiled units",
                                 "Compiled " + std::to_string(done) + " / " + std::to_string(total) +
                                     " units...");
                }
            });
        }
        for (auto &t : pool) t.join();
        if (any_failed.load(std::memory_order_acquire)) {
            fail(first_err.empty() ? "Compilation failed." : first_err);
            return;
        }
        if (cancel_req_.load(std::memory_order_acquire)) {
            fail("Setup cancelled.");
            return;
        }

        // Write linker response file so we never exceed Windows command-line length limits.
        set_progress(4, 94, "Step 5/5: Linking lunarian_runtime.exe", "Linking with prebuilt runtime libraries...");
        const auto rsp_path = paths.obj_dir / "link_args.rsp";
        {
            std::ofstream rsp(rsp_path, std::ios::binary | std::ios::trunc);
            auto emit = [&](const std::filesystem::path &item) {
                std::string s = item.generic_string();
                rsp << "\"" << s << "\"\n";
            };
            const auto entry_obj = paths.runtime_dir / "runner_entry_stub.o";
            if (file_exists(entry_obj)) emit(entry_obj);
            for (const auto &obj : objects) emit(obj);
            emit(paths.runtime_dir / "libff4_recomp_host.a");
            emit(paths.runtime_dir / "libff4_recomp_gpu.a");
            emit(paths.runtime_dir / "libff4_recomp_audio.a");
            emit(paths.runtime_dir / "libff4_recomp_movie.a");
            emit(paths.runtime_dir / "libat3_standalone.a");
            emit(paths.runtime_dir / "libpsprecomp_core.a");
        }
        if (!run_subprocess_sync(
                {gpp.wstring(), L"-O2", L"-o", paths.runner_exe.wstring(),
                 L"@" + rsp_path.wstring(), L"-Wl,--stack,67108864", L"-luser32", L"-lgdi32",
                 L"-lshell32", L"-lwinmm", L"-lmfplat", L"-lole32"},
                paths.root_dir, paths.devkit_bin, cancel_req_, tail, exit_code)) {
            fail("Link failed (exit " + std::to_string(exit_code) + "): " + tail);
            return;
        }
    } else {
        // DevRepo mode: configure + build via CMake
        set_progress(4, 30, "Step 5/5: Configuring build", "Running CMake configure...");
        if (!run_subprocess_sync({paths.cmake_exe.wstring(), L"-S", paths.runner_src.wstring(), L"-B",
                                  paths.obj_dir.wstring(), L"-G", L"MinGW Makefiles",
                                  L"-DCMAKE_BUILD_TYPE=Release",
                                  L"-DFF4_GENERATED_DIR=" + paths.generated_dir.wstring(),
                                  L"-DFF4_GENERATED_OPT_LEVEL=1"},
                                 paths.root_dir, paths.devkit_bin, cancel_req_, tail, exit_code)) {
            fail("CMake configure failed: " + tail);
            return;
        }
        const unsigned jobs = std::min(6u, std::max(1u, std::thread::hardware_concurrency()));
        set_progress(4, 55, "Step 5/5: Building lunarian_runtime.exe",
                     "Compiling and linking runtime (" + std::to_string(jobs) + " threads)...");
        if (!run_subprocess_sync({paths.cmake_exe.wstring(), L"--build", paths.obj_dir.wstring(),
                                  L"--target", L"lunarian_runtime", L"--parallel", std::to_wstring(jobs)},
                                 paths.root_dir, paths.devkit_bin, cancel_req_, tail, exit_code)) {
            fail("Runtime build failed: " + tail);
            return;
        }
    }

    if (!file_exists(paths.runner_exe)) {
        fail("Build completed, but lunarian_runtime.exe was not produced.");
        return;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        progress_.stage_index = 5;
        progress_.percent = 100;
        progress_.stage_title = "Setup complete!";
        progress_.detail = "Launching Final Fantasy IV...";
        progress_.running = false;
        progress_.finished = true;
        progress_.succeeded = true;
    }
#endif
}

bool launch_runner_process(const LauncherPaths &paths, const std::filesystem::path &iso_path,
                           std::string &error_out) {
#if !defined(_WIN32)
    (void)paths;
    (void)iso_path;
    error_out = "Launching ff4_recomp.exe is only supported on Windows.";
    return false;
#else
    if (!file_exists(paths.runner_exe)) {
        error_out = "lunarian_runtime.exe not found.";
        return false;
    }
    if (!file_exists(paths.elf_path)) {
        error_out = "Decrypted main.elf not found.";
        return false;
    }
    std::vector<std::wstring> args = {
        paths.runner_exe.wstring(),
        L"--elf",  paths.elf_path.wstring(),
        L"--iso",  iso_path.wstring(),
        L"--ms0",  paths.ms0_dir.wstring(),
        L"--window",
        L"--pace",
    };
    std::wstring cmd = build_cmd_w(args);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        paths.root_dir.wstring().c_str(), &si, &pi)) {
        error_out = "CreateProcessW failed for " + paths.runner_exe.string();
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
#endif
}

} // namespace ff4_launcher
