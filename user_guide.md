# PC/OpenData Core User Guide

> User guide for **PC/OpenData Core 27.04-RELEASE**.

## Intended Use

PC/OpenData Core is intended to provide transactional local storage inside a
larger application or device. Typical targets include:

- phones and tablets;
- native desktop and mobile applications;
- kiosks, appliances, controllers, and other embedded devices;
- games and offline-first applications;
- edge services and load balancers that need durable per-instance state;
- Web Workers that use Emscripten and an OPFS persistence bridge.

Typical data includes settings, device state, caches, local indexes, offline
records, routing or policy metadata, counters, and recoverable operational
queues. It is a local embedded database, not a database server or a distributed
multi-node store. Centralized large-data workloads should use the project's
dedicated high-scale database platform.

Each open database has one file owner. Threads within a process share the
process-local reader/writer synchronization, while the lock file prevents a
second process from opening the same database for normal read/write access.
Separate load-balancer or device instances should use separate database files
and explicitly synchronize data that must be shared.

## 1. Starting the Engine

Build the native executable as described in [readme.md](readme.md), then run:

```text
bin\opendatacore.exe mydata.pod
```

Linux or WSL:

```text
./bin/opendatacore mydata.pod
```

Omit the filename to open `master.pod`. New database files are created
automatically.

The prompt is:

```text
pc-sql>
```

Statements are entered one line at a time and may end with a semicolon.

## 2. Dot Commands

| Command | Purpose |
| --- | --- |
| `.help` | Show built-in help |
| `.open <filename>` | Save the current database and open another |
| `.tables` | List defined tables and row counts |
| `.schema` | Show every table definition |
| `.schema <table>` | Show one table definition |
| `.save` | Force an atomic database checkpoint |
| `.load <library>` | Load a native extension |
| `.clear` | Clear the terminal display |
| `.exit` or `.quit` | Save and close |

The engine refuses `.save`, `.open`, or `.exit` while an explicit transaction
remains active. Commit or roll back first.

## 3. Creating Tables

### Dynamic Type Affinity

Column declarations provide affinity, but ordinary tables store the type of
each value independently.

```sql
CREATE TABLE events (id INTEGER, payload, created REAL);
```

The untyped `payload` column can receive any supported value type.

Supported storage types are:

- `NULL`
- `INTEGER`
- `REAL`
- `TEXT`
- `BLOB`
- `JSON`
- `JSONB`

### STRICT Tables

Use `STRICT` when values must match their declared column type:

```sql
CREATE TABLE users (
    id INTEGER,
    name TEXT,
    avatar BLOB,
    profile JSON
) STRICT;
```

A mismatched value produces an error.

### Generated Columns

Generated columns reference earlier columns and support one `+`, `-`, `*`, or
`/` operation with either another prior column or an integer literal.

```sql
CREATE TABLE line_items (
    quantity INTEGER,
    unit_price REAL,
    total REAL AS (quantity * unit_price) STORED,
    projected_quantity INTEGER AS (quantity + 1) VIRTUAL
) STRICT;
```

- `STORED`: calculated during insertion and persisted.
- `VIRTUAL`: recalculated during reads.
- Insert values only for non-generated columns.

## 4. Inserting Data

```sql
INSERT INTO users VALUES
    (1, 'Ada', X'89504E47', '{"role":"admin"}');
```

Literal forms:

```sql
NULL
42
-7
3.14
'text value'
X'00FF10'
```

The engine validates integer range and text/blob size limits. SQL strings use
doubled quotes for embedded quotes:

```sql
INSERT INTO users VALUES (2, 'O''Brien', X'', '{"active":true}');
```

## 5. Selecting Data

All columns:

```sql
SELECT * FROM users;
```

Selected columns:

```sql
SELECT id, name FROM users;
```

Filtering with rich boolean logic (`AND`, `OR`, `NOT`, and parenthesized expressions):

```sql
SELECT name FROM users WHERE id = 1;
SELECT * FROM users WHERE (id = 1 OR id = 2) AND NOT active = 0;
SELECT * FROM users WHERE (role = 'admin' OR role = 'staff') AND id >= 10;
```

Supported comparison operators in `WHERE`: `=`, `!=`, `<>`, `<`, `<=`, `>`, `>=`.
Supported boolean connectives: `AND`, `OR`, `NOT`, and nested parentheses `(...)`.

### Aggregations and Grouping

Standard aggregate functions are supported with optional `GROUP BY`:

```sql
-- Global aggregations across all rows
SELECT COUNT(*), MIN(id), MAX(id), AVG(id), SUM(id) FROM users;

-- Grouped aggregations
SELECT role, COUNT(*), MAX(id) FROM users GROUP BY role;
SELECT department, COUNT(*), AVG(salary) FROM employees GROUP BY department;
```

Supported aggregate functions: `COUNT(*)`, `COUNT(col)`, `SUM(col)`, `AVG(col)`, `MIN(col)`, `MAX(col)`.

### Multi-Table Joins

Join tables with `INNER JOIN` or `LEFT JOIN` (with `ON table1.col1 = table2.col2`):

```sql
-- Inner join
SELECT users.id, users.name, roles.title
FROM users INNER JOIN roles ON users.id = roles.user_id;

-- Left join (null rows generated for unmatched left rows)
SELECT users.name, orders.amount
FROM users LEFT JOIN orders ON users.id = orders.user_id
WHERE users.active = 1;
```

Sorting and pagination:

```sql
SELECT id, name FROM users ORDER BY id DESC;
SELECT id, name FROM users ORDER BY id ASC LIMIT 10 OFFSET 20;
```

## 6. Updating Data

Update column values for matching rows:

```sql
UPDATE users SET name = 'Ada Lovelace' WHERE id = 1;
UPDATE users SET role = 'lead', active = 1 WHERE id > 5 AND role != 'admin';
```

In `STRICT` tables, updated values are validated against declared column affinities. `STORED` generated columns are automatically recalculated when dependencies are updated.

## 7. Deleting Data

Delete matching rows:

```sql
DELETE FROM users WHERE id = 1;
DELETE FROM users WHERE id > 100 AND role = 'guest';
```

Delete all rows:

```sql
DELETE FROM users;
```

## 8. Compaction and VACUUM

In memory-constrained embedded environments, table chunks can be compacted and unused memory capacity returned to the host allocator:

```sql
VACUUM;
```

Or via the public C embedding API:

```c
opendata_vacuum(db);
```

## 9. Embedded Systems Features

### Static Arena Allocator (Zero-Heap Mode)
For MISRA C or safety-critical firmware where dynamic system heap allocations (`malloc`/`free`) are prohibited:

```c
uint8_t buffer[65536];
OpenDataStaticArena arena;
opendata_static_arena_init(&arena, buffer, sizeof(buffer));

OpenDataConfig config;
opendata_config_init(&config);
config.allocator = opendata_static_allocator(&arena);
Database *db = opendata_create_ex(&config);
```

### Monotonic Custom Time Source (No RTC Dependency)
Microcontrollers without a battery-backed RTC can provide monotonic tick callbacks (e.g. `SysTick_GetTick()`):

```c
uint64_t my_ticks(void *ctx) {
    return (uint64_t)get_hardware_milliseconds();
}

opendata_set_time_source(db, my_ticks, NULL);
```

### Flash-Aware Wear-Leveling VFS Profile
Buffers physical writes into block-aligned chunks to minimize SPI Flash / eMMC write amplification:

```c
OpenDataConfig config;
opendata_config_init(&config);
config.vfs = opendata_flash_vfs(4096);
Database *db = opendata_create_ex(&config);
```

### Circular Ring-Buffer Tables (`MAX_ROWS`)
Telemetry and sensor event logs can specify a fixed row ceiling; oldest rows are automatically overwritten in $O(1)$ time without tombstone bloat or manual `DELETE`:

```sql
CREATE TABLE sensor_readings (
    timestamp INTEGER,
    temperature REAL,
    voltage REAL
) MAX_ROWS = 10000;
```

### Immutable ROM Tables
Protect factory calibration tables, firmware constants, and read-only lookup datasets from accidental modification:

```sql
CREATE TABLE calibration_data (
    sensor_id INTEGER,
    coefficient REAL
) IMMUTABLE;
```

### Power-Loss & Brownout Resilience
The generation-aware WAL and atomic file replacement layer automatically detect and discard torn writes caused by sudden power cuts or battery brownouts without corrupting the existing database.


## 9. Transactions

Start a transaction:

```sql
BEGIN;
-- or
BEGIN TRANSACTION;
```

Commit:

```sql
COMMIT;
```

Roll back:

```sql
ROLLBACK;
```

Transactions use a copy-on-write working view. Reads from the owning thread see
transactional changes; other threads continue to see the committed snapshot.

### Savepoints

```sql
BEGIN;
INSERT INTO users VALUES (10, 'Test', X'', '{}');

SAVEPOINT before_optional_work;
INSERT INTO users VALUES (11, 'Temporary', X'', '{}');

ROLLBACK TO SAVEPOINT before_optional_work;
RELEASE SAVEPOINT before_optional_work;
COMMIT;
```

### Nested Transactions

Nested `BEGIN` operations create automatic savepoint boundaries:

```sql
BEGIN;
INSERT INTO users VALUES (20, 'Outer', X'', '{}');

BEGIN;
INSERT INTO users VALUES (21, 'Inner', X'', '{}');
ROLLBACK;

COMMIT;
```

The row from the inner transaction is discarded; the outer row is committed.

## 8. JSON

JSON columns should contain valid JSON text:

```sql
CREATE TABLE documents (
    id INTEGER,
    document JSON
) STRICT;

INSERT INTO documents VALUES
    (1, '{"title":"Guide","tags":["c","embedded"]}');
```

### JSON Functions

Validate:

```sql
SELECT json_valid('{"ok":true}');
```

Extract a path:

```sql
SELECT json_extract('{"items":[10,20]}', '$.items[1]');
```

Modify an existing path:

```sql
SELECT json_set('{"active":false}', '$.active', 'true');
```

Traverse immediate children:

```sql
SELECT json_each('{"name":"Ada","score":10}', '$');
```

Traverse recursively:

```sql
SELECT json_tree('{"user":{"name":"Ada"}}', '$');
```

JSON paths use `$` followed by object keys and array indexes:

```text
$.profile.name
$.items[0].id
```

Encode JSONB:

```sql
SELECT jsonb('{"id":1,"active":true}');
```

JSONB is represented as a binary tagged value for compact processing and
storage.

## 9. Full-Text Search

Create an FTS5-style virtual table:

```sql
CREATE VIRTUAL TABLE articles USING fts5(body);
```

Insert searchable content:

```sql
INSERT INTO articles VALUES ('Mission critical embedded database');
INSERT INTO articles VALUES ('Geospatial mission planning');
```

The internal FTS implementation tokenizes alphanumeric words and maintains
derived term-frequency data. A query uses at most 16 terms, intersects the
posting list of its rarest term, computes BM25-like scores, and insertion-sorts
the output. Quoted phrases additionally scan normalized document text. Exact
phrase support therefore has a linear candidate-document worst case; result
capacity and query term count are bounded, but query time is not guaranteed to
be sublinear.

## 10. Spatial R-tree Queries

Create an R-tree virtual table:

```sql
CREATE VIRTUAL TABLE regions USING rtree(
    min_x, min_y, max_x, max_y
);
```

Insert bounding boxes:

```sql
INSERT INTO regions VALUES (0, 0, 10, 10);
INSERT INTO regions VALUES (20, 20, 30, 30);
```

The internal R-tree range implementation follows intersecting bounding-box
branches, with fanout 16. Spatial pruning normally avoids unrelated subtrees,
but overlapping boxes can force traversal of every node, so worst-case range
queries are linear in the number of rows/nodes.

## 11. Runtime Extensions

Load a shared library:

```text
.load path/to/extension.dll
```

Linux:

```text
.load ./extension.so
```

An extension must export `opendata_extension_init` and use the API in
`opendatacore_extension.h`. Extensions may register scalar functions,
collations, and virtual-table factories.

Call a registered scalar function through SQL:

```sql
SELECT function_name(1, 'argument');
```

## 12. Durability and Recovery

Successful mutations are checkpointed atomically. Explicit transactions also
write an ordered WAL before commit. On reopening:

- invalid database files are rejected by checksum validation;
- uncommitted WAL content is discarded;
- committed operations are replayed when not already checkpointed;
- stale WAL content is removed after recovery.

Do not edit `.pod`, `.wal`, or `.lock` files manually.

### v4 compatibility

The current writer emits file format 5. Format 4 is accepted as a legacy read
format. On a normal writable open, a valid v4 file is checkpointed as format 5
immediately. Read-only and immutable opens can read v4 data but do not rewrite
it. Corrupt or unsupported versions are rejected; opening a v4 file is not a
schema-migration callback.

## 13. Limits

Current engine constants include:

- 256 tables per database
- 64 columns per table
- 16,777,216 rows per table
- 65,535-byte maximum payload for each TEXT, BLOB, JSON, or JSONB scalar
- 1 GiB maximum persisted database file
- 256 MiB default maximum WAL file; `OpenDataConfig.wal_limit_bytes` may lower it
- 64-byte identifiers
- 4,095-byte prepared/interactive SQL text limit (excluding the terminator)

Prepared statements allow at most 64 `?` parameters. Integer values use signed
32-bit storage; bulk and prepared double values must still satisfy their
destination STRICT affinity. The 1 GiB database and WAL limits are persisted
size safeguards, not memory reservations.

## 14. Troubleshooting

### Database is already open

Another process holds the database lock. Close the other process before
reopening the file.

### Database is corrupt or unsupported

The file failed signature, structure, version, or checksum validation. Restore
from a known-good backup or recover the associated committed WAL file.

### Type error in a STRICT table

Supply a literal matching the declared type. `1` is `INTEGER`, `1.0` is
`REAL`, quoted content is `TEXT`, and `X'00FF'` is `BLOB`.

### Generated column error

Generated expressions may reference only earlier columns. Ensure the expression
uses supported arithmetic and the resulting type matches a STRICT declaration.

### Extension failed to load

Confirm the path, architecture, shared-library ABI, exported initialization
symbol, and extension dependency availability.

## 15. Diagnostics

Run the embedded validation suites:

```powershell
.\bin\opendatacore.exe --version
.\bin\opendatacore.exe --self-test
.\bin\opendatacore.exe --stress-test
.\tools\test.ps1
```

```sh
./bin/opendatacore --version
./bin/opendatacore --self-test
./bin/opendatacore --stress-test
sh ./tools/test.sh
```

## 16. Embedded Host Configuration

Applications embedding version 27.04-RELEASE can initialize an `OpenDataConfig`
and call `opendata_create_ex()` instead of `opendata_create()`. The accepted
public C ABI is 3. The VFS descriptor has its own nested ABI version, 1.
Authoritative release and compatibility definitions are in
`include/opendatacore_version.h`.

The configuration can provide:

- a custom allocator;
- a custom file/VFS implementation;
- a hard memory budget;
- enabled feature groups;
- WAL and checkpoint limits;
- read-only or immutable open behavior.

A zero `memory_budget_bytes` means unlimited. A nonzero value must cover the
tracked `Database` object as well as engine-owned allocations. The custom
allocator is selected only if allocate, resize, and release are all non-NULL;
otherwise the C allocator remains in use. The engine asks the allocator for
exact requested sizes and accounts those sizes, so allocator overhead is not
included. A failure leaves existing allocations intact and reports
`OPENDATA_ERROR_OUT_OF_MEMORY`.

`opendata_last_error()` returns the last structured `OpenDataError`. Install a
log callback with `opendata_set_log_callback()` to receive synchronous error
notifications as `(context, level, error, message)`. The context and callback
must remain valid for the database lifetime; the message pointer is borrowed
and must not be retained.

Useful host APIs include:

```c
opendata_last_error(db);
opendata_error_name(error);
opendata_metrics(db, &metrics);
opendata_checkpoint_step(db, row_budget, &progress);
opendata_index_step(db, work_budget, &completed);
opendata_import_stream(db, read_callback, context);
opendata_export_stream(db, write_callback, context);
```

These callbacks should remain non-NULL and valid for the duration of the
operation. A host-provided VFS should make sync operations durable before
returning success.

`OPENDATA_SYNC_FULL` is the default: checkpoint and WAL files are synchronized,
and directory durability is required when installation replaces a file.
`OPENDATA_SYNC_NORMAL` synchronizes files but skips parent-directory sync.
`OPENDATA_SYNC_OFF` suppresses both. FULL therefore requires VFS capability
`OPENDATA_VFS_DIRECTORY_SYNC`; NORMAL and FULL both require honest file-sync
behavior. OFF can improve throughput but does not provide crash-durability
guarantees.

Prepared statements use one-based `?` parameters:

```c
OpenDataStatement *statement =
    opendata_prepare(db, "INSERT INTO events VALUES (?, ?);");
opendata_bind_integer(statement, 1, 100);
opendata_bind_text(statement, 2, "ready");
opendata_step(statement);
opendata_finalize(statement);
```

For a SELECT, the first `opendata_step()` materializes all matching rows and
returns `OPENDATA_STEP_ROW`; subsequent steps advance the current row. Column
accessors and pointers are valid only while that row is current, until another
step, `opendata_reset()`, or `opendata_finalize()`. `opendata_column_text()`
does not add a terminator or transfer ownership, so use the companion length.
`opendata_column_blob()` and its byte count follow the same borrowed-lifetime
rule. JSON is returned as text through `opendata_column_text()`. A mutation
returns `OPENDATA_STEP_DONE`; prepared statements cannot execute inside an
explicit transaction.

`opendata_insert_many()` and `opendata_delete_many()` perform an entire batch in
one transaction.

Streaming APIs do not transfer ownership of callbacks or their contexts:
the engine borrows them only for the call, and the caller owns the context.
Import reads newline-delimited SQL statements; a read callback must return no
more than the supplied capacity and use zero to signal EOF. The engine copies
only its fixed input buffer and executes each completed statement.
`opendata_export_stream()` checkpoints the database and streams raw format-5
file bytes. A write callback must consume the entire supplied length and may
not retain the buffer; a short write fails with an I/O error.
`opendata_export_snapshot()` captures a consistent COW view under a read lock,
then checkpoint/streams that private copy without holding the live writer lock.
Its temporary database and index files are engine-owned and removed on return.

For encrypted deployments, provide matching encrypt/decrypt callbacks and an
optional authenticate callback in `OpenDataConfig`. Encrypted databases fail
closed if the required callback is missing or verification fails.

## 17. Mobile, Tablet, and Device Guidance

### File Placement

Keep the `.pod` file and its associated `.wal`, `.idx`, `.tmp`, and `.lock`
files together in private application storage. The directory must support:

- file creation, deletion, seek, read, and write;
- atomic replacement of a temporary file;
- exclusive process locking;
- file synchronization;
- directory synchronization for `OPENDATA_SYNC_FULL`.

Do not place an active database on removable, shared, or externally managed
storage unless the host guarantees that behavior throughout the database
lifetime.

### Durability and Battery Tradeoffs

`OPENDATA_SYNC_FULL` is the recommended default for durable application and
device state. It synchronizes database/WAL writes and requires durable file
replacement. `OPENDATA_SYNC_NORMAL` reduces durability work by skipping
parent-directory synchronization, while `OPENDATA_SYNC_OFF` does not provide
crash-durability guarantees. Choose a weaker mode only for rebuildable caches or
data that the application can tolerate losing.

Batch writes where practical, set `checkpoint_budget_rows` for bounded
background work, and call `opendata_checkpoint()` at safe lifecycle points.
Frequent full checkpoints increase flash activity and battery use; infrequent
checkpoints can increase WAL size and recovery time. Measure the workload on
the target device.

### Memory and CPU

Set `memory_budget_bytes` before opening the database. Include space for:

- the `Database` object;
- packed row chunks;
- copy-on-write transaction snapshots;
- prepared statement result sets;
- FTS or R-tree derived indexes;
- temporary checkpoint and cryptography buffers.

Keep explicit transactions short. A long-running writer transaction retains a
COW view and may temporarily increase memory and storage activity. Dispose of
statements and close databases promptly when no longer needed.

### Phone and Tablet Lifecycle

A mobile host should checkpoint or close the database when the operating
system requests suspension, before terminating background work, and before an
upgrade that may replace the native application. Avoid using a database handle
from a callback after the application has invalidated its host storage, VFS,
allocator, or logging callback.

For Web targets, a dedicated worker should own the database handle. Mirror the
database, WAL, and index artifacts between the Emscripten filesystem and OPFS as
one controlled lifecycle operation; OPFS is not accessed directly by the core.

## 18. Load-Balancer and Edge-Service Guidance

A service may use PC/OpenData Core for local routing rules, health state,
per-instance counters, policy snapshots, caches, and durable queues. Keep one
writer actor per database and let other application threads use the engine's
reader/writer synchronization.

Every service replica must use its own file. The engine does not provide:

- replication or conflict resolution;
- distributed transactions or consensus;
- remote client/server query access;
- cross-node locking;
- automatic failover of database state.

If configuration or state must be identical across load-balancer nodes,
distribute it through the host platform and apply it transactionally to each
local database. For shared authoritative data, use the dedicated large-data
database or another networked data service.

For development and contribution workflows, see [DEVELOPER.md](DEVELOPER.md).
