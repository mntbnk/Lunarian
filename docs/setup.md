# Beginner setup

## What was found

The project directory was empty, with no AGENTS.md found in it or its checked
parent directories. Git 2.54.0 and 7-Zip 26.01 ran successfully. CMake, Ninja,
MSVC (`cl`), Clang, GCC, Rust/Cargo and GitHub CLI (`gh`) were absent from PATH.
No Visual Studio installation was found through its usual directories or
`vswhere`. Python and `py` resolved to Windows app aliases, but failed to start:
that is not a verified Python installation. Node is available through Codex's
bundled runtime; this build does not depend on it.

Hardware queries through Windows CIM were denied by the execution environment.
No RAM/GPU capability claims are made from those failed queries.

## What is now available locally

- CMake 3.31.6: a tool that prepares and coordinates builds.
- w64devkit 2.5.0, including GCC/G++ 15.2.0 and Make: the compiler translates
  C/C++ source into Windows programs; Make runs the build steps.
- A built PSPRecomp analyzer/generator and a standalone PRX decryption adapter.
- A local Git repository on `main`, with the owner's supplied identity.

These tools live under this project's ignored `tools/` directory. Build scripts
add them to PATH for that PowerShell process; there is no system installation or
global Git identity change. Script execution requires PowerShell 7 (the current
environment); Windows PowerShell 5.1 is not a tested substitute.

The compiler archive hash was checked against GitHub's release-asset digest;
CMake against its upstream SHA-256 list. The pinned hashes are retained in the
dependency manifest. Downloads: [CMake](https://github.com/Kitware/CMake/releases/tag/v3.31.6),
[w64devkit](https://github.com/skeeto/w64devkit/releases/tag/v2.5.0).

Python, Rust, Ninja and GitHub CLI are not prerequisites for this selected tooling
build. No PSP SDK is needed to compile the emitted code for Windows. Ghidra plus
its Allegrex extension may become useful for correcting function discovery.
Visual Studio C++ Build Tools, Windows SDK, and a debugger will be useful if we
adapt the existing DX12 host; that profile's MSVC build has not been set up here.
Do not install Vulkan/SDL/audio dependencies until the FFIV host design is chosen.

## Git and GitHub

Git stores local history. GitHub hosts a copy online; configuring one does not
require the other. The identity supplied by the owner is configured only in this
repository. It will appear in commit metadata if those commits are later published.
No remote, GitHub login, repository creation or push has been performed.

Before publishing: inspect `git status`, review the staged diff and every tracked
path, keep private/generated directories ignored, then ask the owner for the
destination account, repository name and visibility and obtain approval. GitHub
CLI is optional; ordinary Git can push using Git Credential Manager. Do not paste
tokens into project files or logs.
