# PC/OpenData Core

**Release version: 27.04-RELEASE**

> A compact, serverless embedded database engine for reliable local data
> storage, written in C11.

PC/OpenData Core is a self-contained relational database engine designed to be
embedded in phones, tablets, applications, games, appliances, edge devices,
load balancers, and other constrained hosts. It provides transactional local
persistence without deploying or managing a database server. The engine combines
a small native footprint with durable storage, explicit transactions, dynamic
typing, generated columns, JSON, full-text search, and spatial indexing.

It is intended for local and per-instance data such as application settings,
device state, caches, indexes, queues, offline records, routing metadata, and
short-lived operational state.

## Why PC/OpenData Core?

| Capability | Description |
| --- | --- |
| **Serverless by design** | Links directly into an application or runs as a standalone shell. |
| **Durable** | Checksummed files, atomic checkpoints, WAL, and crash recovery. |
| **Transactional** | Commit, rollback, nested transactions, and savepoints. |
| **Flexible data model** | `NULL`, `INTEGER`, `REAL`, `TEXT`, `BLOB`, `JSON`, and `JSONB`. |
| **Schema controls** | Type affinity, `STRICT` tables, and generated columns. |
| **Query modules** | FTS5-style search and hierarchical R-tree range queries. |
| **Extensible** | Loadable C functions, collations, and virtual table factories. |
| **Portable** | Windows, POSIX/Azure Linux, and Emscripten/Web Worker targets. |
| **Mobile and tablet friendly** | Runs as a native library inside an application or through an Emscripten/OPFS bridge. |
| **Application-local** | Stores private process/host state without a database service, socket, or external runtime. |
| **Edge and load-balancer ready** | Supports durable per-instance configuration, routing, counters, and policy state. |
| **Developer friendly** | Modular sources plus a generated single-file amalgamation. |
| **Prepared and bulk APIs** | Reusable statements, typed bindings, and transactional batch DML. |
| **Embeddable internals** | Optional allocator, VFS, memory budget, logging, metrics, and read-only APIs. |

## Intended Deployment Models

### Phones and Tablets

Link the core into the native application layer and keep database files in the
application's private, writable storage. On mobile operating systems:

- prefer `OPENDATA_SYNC_FULL` for state that must survive process or device
  interruption;
- checkpoint at application lifecycle boundaries and while the application is
  in the background;
- set a memory budget appropriate to the device and application;
- monitor `allocated_bytes`, `wal_bytes`, and allocation failures;
- avoid external storage or paths that another process may replace;
- test real device filesystem and power-loss behavior, not only desktop builds.

Web applications can target the Emscripten/Web Worker build and bridge database
bytes between Emscripten's filesystem and OPFS. Persistence remains the host
application's responsibility; a worker should own the active database handle.

### Embedded in Applications and Devices

Embed the static library or amalgamation and call `opendata_create_ex()` to
select the host allocator, VFS, feature profile, memory ceiling, and WAL limit.
Minimal and standard profiles allow an appliance or application to omit
features that are not needed. The VFS boundary also permits nonstandard storage
media, subject to the required seek, sync, replace, and locking semantics.

### Load Balancers and Edge Services

Use one database per local service instance for routing tables, health metadata,
rate-limit state, policy snapshots, caches, and recoverable operational queues.
Multiple load-balancer instances may each own separate files, but the files are
not automatically replicated or made into a shared database.

The engine provides process-local multi-reader/single-writer synchronization
and an exclusive file lock. It does not provide distributed consensus,
networked queries, cross-node replication, or shared multi-process write
coordination. Replicate or synchronize application-level state explicitly when
necessary.

## Supported Systems

PC/OpenData Core is validated, supported, and tested across the following operating systems:

### Microsoft Windows
- **Windows 11** (64-bit)
- **Windows 10** (64-bit)
- **Windows Server 2025** (Server Core and Desktop Experience)
- **Windows Server 2022** (Server Core and Desktop Experience)
- **Windows Server 2019** (Server Core and Desktop Experience)

### Linux Distributions
- **Azure Linux 4**
- **PC/OpenLinux 4**
- **Red Hat Enterprise Linux 10**
- **Oracle Linux 10**
- **CentOS Stream 10**
- **Fedora 45**

## Feature Overview

### Transaction and Storage

- Atomic, durable save operations
- Write-ahead logging and generation-aware recovery
- Copy-on-write transaction snapshots
- Nested transactions and explicit savepoints
- Multi-reader/single-writer synchronization
- Exclusive per-process database locking
- Chunked, packed row storage for large in-memory datasets
- Versioned binary files with checksums

### SQL and Data Types

- `CREATE TABLE`, `INSERT`, `SELECT`, `UPDATE`, `DELETE`, and `VACUUM`
- Compound boolean logic in `WHERE`: `AND`, `OR`, `NOT`, and parenthesized expressions `(...)`
- Equality, inequality, and range predicates (`=`, `!=`, `<>`, `<`, `<=`, `>`, `>=`)
- Aggregate functions: `COUNT(*)`, `COUNT(col)`, `SUM(col)`, `AVG(col)`, `MIN(col)`, `MAX(col)` with optional `GROUP BY`
- Multi-table joins: `INNER JOIN` and `LEFT JOIN` with `ON table1.col1 = table2.col2`
- Query result sorting and pagination with `ORDER BY` (`ASC`/`DESC`) and `LIMIT` / `OFFSET`
- Circular ring-buffer tables (`CREATE TABLE ... MAX_ROWS = N`) for zero-overhead sensor logging
- Immutable ROM table protection (`CREATE TABLE ... IMMUTABLE`) for calibration constants
- Memory compaction and chunk capacity trimming via `VACUUM` and `opendata_vacuum()`
- Static arena allocator support (`opendata_static_arena_init`) for zero-heap / MISRA C compliance
- Flash-aware wear-leveling VFS (`opendata_flash_vfs`) for SPI Flash / eMMC longevity
- Pluggable monotonic time source hooks (`opendata_set_time_source`) without RTC requirements
- Dynamic typing with declared type affinity
- `STRICT` schema enforcement
- `STORED` and `VIRTUAL` generated columns
- INTEGER, REAL, TEXT, BLOB, JSON, and JSONB values

### JSON and JSONB

- JSON syntax validation
- JSON Path-style extraction
- JSON value modification
- Recursive and immediate-child traversal
- Tagged binary JSON encoding and decoding
- SQL functions: `json()`, `json_valid()`, `json_extract()`, `json_set()`,
  `json_each()`, `json_tree()`, and `jsonb()`

### Search and Spatial Indexing

- FTS5-style inverted index
- Tokenization and phrase matching
- BM25-like result ranking
- Hierarchical R-tree bounding-box index
- Multi-dimensional overlap and range queries

FTS queries cap tokenization at 16 terms, intersect the rarest term's postings,
and sort returned matches by a BM25-like score. Phrase checks scan normalized
document text. R-tree range searches prune disjoint bounding boxes but retain a
linear worst case; neither module promises logarithmic worst-case query time.

### Extensibility and Web

- Runtime-loadable native C modules
- Custom scalar functions, collations, and virtual tables
- Public C embedding API
- Stable extension header
- Emscripten exports for Web Workers
- OPFS-compatible browser persistence bridge workflow

## Quick Start

### 1. Build

#### Windows PowerShell

```powershell
.\tools\build.ps1
```

#### Windows Command Prompt

```bat
tools\build.bat
```

#### Linux, Azure Linux, or WSL

```sh
./tools/build.sh
```

Release executables are built under [`bin/`](bin/):

- Windows: `bin\opendatacore.exe`
- POSIX: `bin/opendatacore`

No third-party runtime package is required.

## Installation

### Windows Installation

PC/OpenData Core provides an automated installer script that places binaries and libraries into `C:\Program Files\OpenDataCore\bin` and registers the directory in the system `PATH`.

#### System-Wide Installation (Administrator)

From an elevated PowerShell prompt (Run as Administrator):

```powershell
.\install.ps1
```

Or from Windows Command Prompt (Administrator):

```bat
install.bat
```

The installer:
- Places `opendatacore.exe` in `C:\Program Files\OpenDataCore\bin\`
- Places `libopendata.lib` and `libopendata.a` in `C:\Program Files\OpenDataCore\bin\`
- Installs C API headers (`opendatacore.h`, etc.) into `C:\Program Files\OpenDataCore\include\`
- Appends `C:\Program Files\OpenDataCore\bin` to the system (Machine) `PATH` environment variable and broadcasts the environment change without requiring a reboot.

#### User Profile Installation (Non-Administrator)

To install into a local user profile without requiring administrator privileges:

```powershell
.\install.ps1 -TargetDir "$env:LOCALAPPDATA\OpenDataCore\bin" -PathScope User
```

#### Windows Uninstallation

```powershell
.\uninstall.ps1
```

Or via Command Prompt:

```bat
uninstall.bat
```

### Windows Release ZIP Package

Pre-packaged release distributions (`OpenDataCore-27.04-windows-x64.zip`) are available in [`dist/`](dist/).
To install from the release archive:
1. Extract the ZIP package.
2. Right-click `install.bat` and select **Run as Administrator** (or run `.\install.ps1` in elevated PowerShell).

To regenerate the release ZIP:

```powershell
.\tools\package.ps1
```

---

### Linux / Azure Linux RPM Installation

Native RPM packages for Azure Linux 4, PC/OpenLinux 4, Red Hat Enterprise Linux 10, Oracle Linux 10, CentOS Stream 10, and Fedora 45 are available under [`dist/`](dist/) and [`Linux/RPMS/`](Linux/RPMS/).

#### Installing via Package Manager

On Azure Linux:

```bash
# Install the standalone database shell
sudo tdnf install ./dist/opendatacore-27.04-1.azl4.x86_64.rpm

# Install development headers and static library (optional)
sudo tdnf install ./dist/opendatacore-devel-27.04-1.azl4.x86_64.rpm
```

On Fedora / RHEL / Rocky / AlmaLinux:

```bash
sudo dnf install ./dist/opendatacore-27.04-1.azl4.x86_64.rpm
```

#### Building the RPM from Source

From Windows PowerShell (using Azure Linux 4 WSL):

```powershell
.\tools\build-rpm.ps1
```

From Windows Command Prompt:

```bat
tools\build-rpm.bat
```

Directly inside Azure Linux 4:

```bash
./Linux/build-rpm.sh
```

#### Linux Uninstallation

```bash
sudo tdnf remove opendatacore opendatacore-devel
```

### 2. Open a Database

```text
bin\opendatacore.exe example.pod
```

```text
./bin/opendatacore example.pod
```

If no filename is supplied, the engine opens `master.pod`.

### 3. Create and Query Data

```sql
CREATE TABLE users (
    id INTEGER,
    name TEXT,
    profile JSON
) STRICT;

INSERT INTO users VALUES
    (1, 'Ada', '{"team":"platform","active":true}');

SELECT id, name FROM users WHERE id = 1;
```

The interactive shell accepts one statement per line:

```text
pc-sql>
```

## Transaction Example

```sql
BEGIN;

SAVEPOINT before_import;
INSERT INTO users VALUES (2, 'Grace', '{"team":"compiler"}');

ROLLBACK TO SAVEPOINT before_import;
COMMIT;
```

Nested transactions and savepoints use the same transaction workspace. On
process restart, committed WAL records are recovered and uncommitted operations
are discarded.

## Generated Columns

```sql
CREATE TABLE line_items (
    quantity INTEGER,
    unit_price REAL,
    total REAL AS (quantity * unit_price) STORED,
    projected_quantity INTEGER AS (quantity + 1) VIRTUAL
) STRICT;
```

- `STORED` values are calculated during insertion and persisted.
- `VIRTUAL` values are calculated when read.
- Insert values only for non-generated columns.

## Virtual Tables

### Full-Text Search

```sql
CREATE VIRTUAL TABLE articles USING fts5(body);

INSERT INTO articles VALUES
    ('Mission critical embedded database systems');
```

### Spatial Bounding Boxes

```sql
CREATE VIRTUAL TABLE regions USING rtree(
    min_x, min_y, max_x, max_y
);

INSERT INTO regions VALUES (0, 0, 10, 10);
```

The virtual-table modules maintain derived indexes over authoritative table
data and rebuild them during recovery when necessary.

## JSON Examples

```sql
SELECT json_valid('{"ok":true}');
SELECT json_extract('{"items":[10,20]}', '$.items[1]');
SELECT json_set('{"active":false}', '$.active', 'true');
SELECT json_each('{"name":"Ada","score":10}', '$');
SELECT json_tree('{"user":{"name":"Ada"}}', '$');
SELECT jsonb('{"id":1,"active":true}');
```

## Shell Commands

| Command | Purpose |
| --- | --- |
| `.help` | Display built-in command and SQL help |
| `.open <filename>` | Save the current database and switch files |
| `.tables` | List tables and row counts |
| `.schema [table]` | Print one or all table definitions |
| `.save` | Atomically checkpoint the active database |
| `.load <library>` | Load a runtime C extension |
| `.clear` | Clear the terminal |
| `.exit` / `.quit` | Save and close |

## Embedding in C

```c
#include "opendatacore.h"

int main(void)
{
    Database *db = opendata_create();
    if (!db) {
        return 1;
    }

    if (!opendata_open(db, "application.pod")) {
        opendata_destroy(db);
        return 1;
    }

    if (!opendata_execute(db,
            "CREATE TABLE events (id INTEGER, message TEXT) STRICT;")) {
        opendata_close(db);
        opendata_destroy(db);
        return 1;
    }

    bool ok = opendata_close(db);
    opendata_destroy(db);
    return ok ? 0 : 1;
}
```

Public embedding interfaces are provided by
[`include/opendatacore.h`](include/opendatacore.h).
Native extension authors should also include
[`include/opendatacore_extension.h`](include/opendatacore_extension.h).
Release, public ABI, and file-format constants have one source:
[`include/opendatacore_version.h`](include/opendatacore_version.h).

For constrained hosts, initialize `OpenDataConfig` and call
`opendata_create_ex()` to provide a custom allocator or VFS, enforce a memory
budget, disable optional feature groups, or open in read-only/immutable mode.
The API also exposes structured errors, metrics, streaming import/export,
checkpoint steps, and migration callbacks.

The public ABI is 3. Database files written by this release use format 5;
format-4 files are accepted. A writable open automatically rewrites a valid
format-4 database as format 5. Read-only and immutable opens leave the original
file unchanged.

## Project Organization

```text
include/        Public C and extension headers
src/
  core/         Shared types and utilities
  storage/      Memory, persistence, locking, and COW storage
  sql/          Lexer, parser, SQL execution, and transactions
  json/         JSON and JSONB implementation
  search/       Full-text and spatial indexes
  extensions/   Runtime extension loading
  cli/          Interactive shell and entry point
  tests/        Functional and stress tests
tools/          Build and amalgamation scripts
amalgamation/   Generated single-file distribution
bin/            Installed executables
```

Development occurs in the modules under `src/`. The single-file distribution is
generated after module changes:

```powershell
.\tools\amalgamate.ps1
```

```sh
./tools/amalgamate.sh
```

Do not edit `amalgamation/opendatacore.c` directly.

## WebAssembly

With Emscripten installed:

```powershell
.\tools\build-wasm.ps1
```

```sh
./tools/build-wasm.sh
```

The generated module targets a Web Worker environment. Database bytes can be
mirrored between Emscripten's filesystem and Origin Private File System (OPFS)
by the host application.

## Verification

Run the embedded functional and recovery suite:

```text
opendatacore --self-test
```

Run the 250,000-row persistence and load suite:

```text
opendatacore --stress-test
```

Run the complete modular and checked-in amalgamation suite with:

```powershell
.\tools\test.ps1
```

```sh
sh ./tools/test.sh
```

Build profiles:

```powershell
.\tools\build.ps1 -Profile minimal
.\tools\build.ps1 -Profile standard
.\tools\build.ps1 -Profile full
```

```sh
./tools/build.sh release minimal
./tools/build.sh release standard
./tools/build.sh release full
```

Each native build also links and verifies the public ABI test.

## Documentation

- [User Guide](user_guide.md)
- [Developer Guide](DEVELOPER.md)
- [Architecture](ARCHITECTURE.md)
- [BSD 3-Clause License](license.txt)

## Compatibility Notes

- This documentation targets PC/OpenData Core 27.04-RELEASE.
- Public C/extension ABI version: 3. The nested VFS descriptor ABI is 1.
- Current file format: 5. Format 4 is the only supported legacy reader.
- A table supports at most 64 columns; a database supports at most 256 tables.
- TEXT, BLOB, JSON, and JSONB scalar payloads are limited to 65,535 bytes.
- `OpenDataConfig.wal_limit_bytes` defaults to 256 MiB and bounds both WAL
  writes and recovery input.
- Native modules require only the C standard library and platform APIs.
- Linux and WSL builds use POSIX threads and dynamic loading.
- Emscripten is required only for the Wasm target.
- Runtime extensions are optional and do not participate in core operation.
- Current SQL and indexing capabilities are intentionally bounded for
  embedded use; see the [User Guide](user_guide.md) for limits and syntax.

## License

Copyright (C) 2026, PC/OpenSystems LLC.

PC/OpenData Core is distributed under the
[BSD 3-Clause License](license.txt).
