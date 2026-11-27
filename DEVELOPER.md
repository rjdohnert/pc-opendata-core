# Developer Guide

> Development guide for **PC/OpenData Core 27.04-RELEASE**.

## Requirements

Native builds require a C11 compiler.

- Windows: Clang or a compatible compiler accepting the build flags
- Linux/Azure Linux WSL: C11 compiler with POSIX threads
- Wasm: Emscripten

No third-party engine or package dependency is required.

## Build and Install

Windows PowerShell:

```powershell
.\tools\build.ps1
.\bin\opendatacore.exe --self-test
```

Windows Command Prompt:

```bat
tools\build.bat
bin\opendatacore.exe --self-test
```

CMake (Cross-Platform):

```sh
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

POSIX shell or WSL:

```sh
./tools/build.sh
sh ./tools/test.sh
```

The complete Azure Linux 4 WSL command from Windows PowerShell is:

```powershell
wsl.exe -d AzureLinux-4 -- bash -lc 'cd /mnt/e/Github/pc-opendata-core && CC=gcc ./tools/build.sh debug full && CC=gcc sh ./tools/test.sh'
```

Inside Azure Linux 4, run the same steps as:

```sh
CC=gcc ./tools/build.sh debug full && CC=gcc sh ./tools/test.sh
```

For Clang, replace `CC=gcc` with `CC=clang`. Package installation and a
working `gcc`, `ar`, pthread, and `libdl` development environment are required.

Debug output can be requested with `-Configuration debug`, `%build.bat debug`,
or `./tools/build.sh debug`.

### Windows Installation

Install the binaries and libraries to `C:\Program Files\OpenDataCore\bin` and add to the system `PATH`:

```powershell
# Run from an elevated PowerShell prompt (Run as Administrator)
.\installer\install.ps1
```

Or via Command Prompt:

```bat
installer\install.bat
```

To install into a user-scoped directory without requiring administrator privileges:

```powershell
.\installer\install.ps1 -TargetDir "$env:LOCALAPPDATA\OpenDataCore\bin" -PathScope User
```

To uninstall:

```powershell
.\installer\uninstall.ps1
```

### Create Release ZIP

Generate the packaged release distribution:

```powershell
.\tools\package.ps1
```

This compiles release binaries, calculates SHA256 checksums, and creates `dist\OpenDataCore-27.04-windows-x64.zip` (also accessible as `OpenDataCore-27.04-windows-x64.zip` in root).

### Linux RPM Packaging (Azure Linux 4)

To build native Linux RPM packages using Azure Linux 4 in WSL:

Windows PowerShell:

```powershell
.\tools\build-rpm.ps1
```

Windows Command Prompt:

```bat
tools\build-rpm.bat
```

Inside Azure Linux 4:

```bash
./Linux/build-rpm.sh
```

Packages generated in `dist/` and `Linux/RPMS/`:
- `opendatacore-27.04-1.azl4.x86_64.rpm` (CLI binary, docs, license)
- `opendatacore-devel-27.04-1.azl4.x86_64.rpm` (C headers, static library)
- `opendatacore-27.04-1.azl4.src.rpm` (Source RPM)

## Making Changes

Always modify the responsible source module:

| Concern | Location |
| --- | --- |
| Value/string/schema helpers | `src/core/` |
| Durability and storage | `src/storage/` |
| SQL, parser, transactions | `src/sql/` |
| JSON/JSONB | `src/json/` |
| Full-text and spatial indexes | `src/search/` |
| Loadable extension ABI | `src/extensions/` and `include/` |
| Interactive behavior | `src/cli/` |
| Regression tests | `src/tests/` |

Do not edit `amalgamation/opendatacore.c` directly.

## Regenerate the Amalgamation

After changing a module:

```powershell
.\tools\amalgamate.ps1
```

or:

```sh
./tools/amalgamate.sh
```

Batch users can run `tools\amalgamate.bat`.

Verify both outputs:

```powershell
.\tools\build.ps1
clang -std=c11 -Wall -Wextra -Wpedantic -Werror amalgamation\opendatacore.c -o bin\opendatacore-amalgamated.exe
```

On POSIX:

```sh
./tools/build.sh
cc -D_POSIX_C_SOURCE=200809L -std=c11 -pthread \
  amalgamation/opendatacore.c -o bin/opendatacore-amalgamated -ldl
```

`tools/amalgamate.ps1` and `tools/amalgamate.sh` intentionally emit identical
LF-terminated bytes. Verify that property by generating a temporary project-local
copy with each script and comparing it with
`Compare-Object (Get-Content -Raw ...)` or `cmp`.

The authoritative release, public ABI (3), current file format (5), and
supported legacy format (4) constants live in
`include/opendatacore_version.h`. C code includes that file through
`opendatacore.h`; amalgamation scripts parse the same source. Do not duplicate
these values in build logic.

## Tests

Run:

```text
opendatacore --self-test
opendatacore --stress-test
abi-test
fault_test
format_recovery_test
concurrency_test
```

`tools/test.sh` and `tools/test.ps1` run the complete modular test set plus the
checked-in amalgamation self-test. Focused binaries respectively verify the
public ABI, VFS/allocator failures and budgets, format corruption/recovery, and
thread/process locking. `--self-test` covers core SQL, JSON/JSONB, STRICT tables,
generated columns, extensions, FTS, and R-tree behavior.
`--stress-test` persists and reopens a 250,000-row dataset.

Exercise every native build profile and both optimization modes with:

```powershell
.\tools\build.ps1 -Configuration debug -Profile full
.\tools\test.ps1
.\tools\build.ps1 -Configuration release -Profile full
.\tools\test.ps1
.\tools\build.ps1 -Configuration release -Profile minimal
.\tools\test.ps1
```

```sh
./tools/build.sh debug full && sh ./tools/test.sh
./tools/build.sh release full && sh ./tools/test.sh
./tools/build.sh release minimal && sh ./tools/test.sh
```

ASan/UBSan on a POSIX host:

```sh
CC=clang CFLAGS='-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined' \
  LDFLAGS='-fsanitize=address,undefined' ./tools/build.sh debug
CC=clang CFLAGS='-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined' \
  LDFLAGS='-fsanitize=address,undefined' sh ./tools/test.sh
```

## Extension ABI

Extensions use `include/opendatacore_extension.h`. The shared object or DLL
must export:

```c
OPENDATA_EXTENSION_EXPORT bool opendata_extension_init(
    Database *database,
    const OpenDataExtensionApi *api,
    bool (**shutdown)(void));
```

Extensions must register only through the supplied API and return `false`
without mutating database-owned state when initialization fails.

## Wasm

With Emscripten installed:

```powershell
.\tools\build-wasm.ps1
```

or:

```sh
./tools/build-wasm.sh
```

The generated module targets a Web Worker environment and uses Emscripten's
filesystem. OPFS synchronization should be performed outside the core C API.

## Embedded Configuration

Applications can initialize an `OpenDataConfig` and use
`opendata_create_ex()` to select:

- a custom allocator;
- a custom VFS;
- read-only or immutable behavior;
- enabled feature groups;
- memory, WAL, and checkpoint limits;
- fault points used by recovery tests.

Public error codes are available through `opendata_last_error()`. Applications
may install a structured log callback without redirecting global stdout/stderr.
The callback receives the database's context, a level, the stable
`OpenDataError`, and a message; the callback and context must remain valid while
the database exists. Calls occur synchronously and the message is borrowed.

`memory_budget_bytes == 0` disables the limit. A nonzero budget includes the
tracked `Database` allocation, so it must be at least `sizeof(Database)`.
Every engine-owned allocation, resize, and release is routed through the custom
allocator only when allocate, resize, and release are all supplied; otherwise
the C allocator is used. Metrics account the requested byte sizes, including
failed-resize preservation, rather than allocator overhead.

Streaming import/export callbacks and `opendata_migrate()` avoid requiring an
application to hold complete database or statement streams in memory.

Synchronization modes deliberately trade durability for latency:
`OPENDATA_SYNC_FULL` (the default) syncs files and requires directory
durability; `OPENDATA_SYNC_NORMAL` syncs files but skips parent-directory sync;
`OPENDATA_SYNC_OFF` requests neither. A custom VFS must advertise directory
sync for FULL mode and must make its callbacks durable when they report
success. FULL/NORMAL apply to checkpoint and WAL writes; OFF is not a recovery
guarantee.

## Build Profiles and ABI Verification

The build scripts accept `minimal`, `standard`, and `full` profiles. The selected
profile sets the engine's default enabled-feature mask. Every native build links
the public header ABI test against the generated static library. ABI 3 is the
accepted `OpenDataConfig` contract; earlier `struct_size`/ABI combinations are
rejected rather than partially initialized. A custom VFS descriptor uses its
own ABI 1.

```powershell
.\tools\build.ps1 -Configuration release -Profile minimal
```

```sh
./tools/build.sh release minimal
```

## Invariants

- Never bypass checksummed storage or WAL writes.
- Preserve value tags through memory and serialization.
- Rebuild derived indexes after load or compaction.
- Release COW chunk references exactly once.
- Keep public ABI changes synchronized with extension headers.
- Regenerate the amalgamation before releasing.

File format 5 is emitted on every new checkpoint. Format 4 is accepted by the
reader; a writable open migrates it immediately by checkpointing format 5, while
read-only/immutable opens use the loaded image without rewriting it.

The native build installs both the executable and a static library:

```text
bin/libopendata.lib
bin/libopendata.a
```

Release integrity manifests can be generated with:

```powershell
.\tools\checksums.ps1
```

```sh
./tools/checksums.sh
```
