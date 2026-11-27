# PC/OpenData Core Architecture

> Architecture reference for **PC/OpenData Core 27.04-RELEASE**.

## Purpose

PC/OpenData Core is a serverless, dependency-free embedded relational engine. It
is designed for process-local applications and mission-critical deployments that
need local durability without an external database service.

## Repository Layout

```text
include/
  opendatacore.h              Public embedding API
  opendatacore_version.h      Release, ABI, and file-format source of truth
  opendatacore_extension.h    Stable runtime-extension ABI
src/
  core/                       Shared types and utility primitives
  storage/                    Chunked data, COW, persistence, locking
  sql/                        Lexer, parser, execution, transactions
  json/                       JSON, JSONB, traversal, mutation
  search/                     FTS5-style and R-tree indexes
  extensions/                 Dynamic native extension loading
  cli/                        Interactive shell and entry point
  tests/                      Embedded functional and stress tests
tools/
  build.ps1, build.bat, build.sh
  amalgamate.ps1, amalgamate.bat, amalgamate.sh
  build-wasm.ps1, build-wasm.bat, build-wasm.sh
amalgamation/
  opendatacore.c              Generated single-file distribution
bin/
  opendatacore[.exe]          Installed native executable
```

## Data Model

Each table owns schema metadata and a growable array of row-chunk pointers.
Chunks contain 256 packed, schema-specific records. Transaction snapshots use
copy-on-write chunk references, so transactions do not duplicate unchanged
data.

Each stored cell is tagged as `NULL`, `INTEGER`, `REAL`, `TEXT`, `BLOB`, `JSON`,
or `JSONB`. STRICT tables validate the value tag against column affinity.
Generated columns are either persisted (`STORED`) or evaluated from earlier
columns during reads (`VIRTUAL`).

## Persistence

Database files are checksummed, versioned, little-endian formats. Saves are
written to a temporary sibling file, synchronized, atomically replaced, and
followed by directory synchronization on POSIX systems. The runtime acquires
an exclusive process lock for each database. The writer emits format 5. Format
4 is accepted through a compatibility reader and is immediately rewritten as
format 5 during a writable open; read-only and immutable opens do not rewrite it.

Explicit transactions use copy-on-write snapshots and a durable write-ahead log
containing operations and generation numbers. Recovery:

1. validates WAL format and checksum;
2. discards uncommitted generations;
3. replays a committed WAL only when its generation is newer;
4. checkpoints and removes the WAL.

Nested transactions are implemented with automatic savepoints.

## Concurrency

The native embedding API uses a process-local reader/writer lock. Readers use
the committed snapshot. The transaction-owning thread uses the private
copy-on-write snapshot. Other threads cannot mutate an active transaction.
FTS and R-tree indexes are rebuildable derived state; the table file and WAL
remain authoritative.

## SQL and Extensions

The SQL module provides a bounded lexer, strict validation, DDL, DML, generated
columns, transaction commands, and extension-function calls. The extension API
can register scalar functions, collations, and virtual-table factories.

## Optional Native Modules

- JSON: validation, path extraction/mutation, `json_each`, and `json_tree`
- JSONB: compact tagged binary encoding and decoding
- FTS5-style search: tokenization, phrase matching, and BM25-like scoring
- R-tree: hierarchical bounding-box range search

These modules are linked into the core and do not require external libraries.
FTS queries cap input at 16 terms, walk the rarest term's posting list, and
insertion-sort the bounded output. Phrase matching performs normalized-text
substring checks on candidates. R-tree searches prune by bounding box with
fanout 16. Both can degrade to linear worst-case work for overlapping or
common-term data; their spatial/hash structures are not worst-case query-time
guarantees.

## WebAssembly

`opendatacore.c` exposes Wasm entry points when compiled with
`__EMSCRIPTEN__`. Emscripten build scripts emit `bin/opendatacore.wasm.js` and
the companion Wasm artifact. Browser persistence is expected to copy database
bytes into Emscripten's filesystem from OPFS and flush them back from a Web
Worker.

## Build Model

Normal development builds compile each `.c` module independently. The
amalgamation script concatenates the exact module sources and one internal
header into `amalgamation/opendatacore.c`. Therefore, fixes belong in modules;
the amalgamation is generated output, not a second maintained implementation.

## Embedded Reliability Layer

Version 27.04-RELEASE exposes a narrow platform boundary for constrained
deployments:

- `OpenDataConfig` selects allocator, VFS, memory limit, features, WAL size,
  and checkpoint budget.
- `OpenDataAllocator` routes engine allocations through host-provided functions.
- `OpenDataVfs` abstracts file open/read/write/seek/sync/replace/remove/lock.
- `OpenDataError` and logging callbacks provide stable failure reporting.
- Read-only and immutable open flags block mutation and checkpointing.
- Streaming import/export callbacks avoid requiring complete input buffers.
- Persisted `.idx` sidecars preserve FTS/R-tree derived state; invalid sidecars
  are safely rebuilt from authoritative table data.
- Fault points support deterministic interrupted-write and recovery tests.

The public C/config ABI is 3; a VFS descriptor has nested ABI 1. ABI 3 is
defined once with the release and file formats in
`include/opendatacore_version.h`. The 65,535-byte scalar ceiling applies to
TEXT, BLOB, JSON, and JSONB payloads; schemas are limited to 64 columns and
256 tables.

The default configuration continues to use the C library allocator and native
filesystem. Embedded applications can provide only the callbacks their target
needs.

The VFS reports random-access, file-sync, atomic-replace, process-lock, and
directory-sync capabilities. Hosts can inspect degradation rather than assume
that missing callbacks retain native durability semantics.

`OPENDATA_SYNC_FULL` is the zero/default mode and synchronizes files plus the
parent directory after replacement. `OPENDATA_SYNC_NORMAL` synchronizes files
but skips directory synchronization. `OPENDATA_SYNC_OFF` bypasses both. The
configured WAL limit defaults to 256 MiB and is enforced on both writes and
recovery. A FULL custom VFS must advertise `OPENDATA_VFS_DIRECTORY_SYNC`;
callbacks are trusted to make each operation durable when they return success.

Prepared statements store reusable SQL templates and typed values. Bulk
insert/delete APIs share one transaction and commit only after every row
succeeds. A SELECT's first step materializes its rows; each later step advances
the borrowed current-row pointers. Reset releases the result view and clears
execution state while retaining bindings. Snapshot export clones COW chunks
under a read lock, checkpoints the private database, and streams the copy after
releasing the live read lock.

Allocator callbacks are all-or-nothing: all three allocate/resize/release
functions must be supplied or the default C allocator is used. The optional
memory budget includes the tracked `Database` allocation and all engine-owned
requested byte sizes, excluding allocator bookkeeping. Errors are routed
synchronously to an optional log callback and through
`opendata_last_error()`. Callback messages and row values are borrowed.

Optional encryption hooks transform fixed host-defined pages before checkpoint
installation. Encrypted databases use a distinct `PODENC1` envelope and fail
closed when decrypt/authentication callbacks are unavailable.

Checkpoint steps advance bounded validation work before the final atomic
checkpoint, preserving the current database format while reducing interactive
work per call.

Streaming import consumes newline-delimited SQL and never assumes ownership of
the callback or context. The ordinary export function first checkpoints and
streams raw database-file bytes; snapshot export streams a private checkpoint.
Writer callbacks must consume each complete buffer, which remains engine-owned.
The caller owns input/output callback contexts and all external storage.
