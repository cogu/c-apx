# Design Proposal: Static APX Nodes and Client Library Packaging

* **Status**: Proposed (planning baseline for `c-apx` v0.5.0 and v0.6.0 handoff).
* **Backlog**: [Release v0.5.0](../Backlog.md#release-v050-static-nodes--client-library) (Items 1–3) and [Release v0.6.0](../Backlog.md#release-v060-planned-phase) (Items 1–2).
* **Affected Components**: `apx_core` (`node_data`, `node_instance`, `node_manager`, `client`, new `static_node` facade), `cutil` (`pack.h`), `example/`, `tests/`, and top-level `CMakeLists.txt`.
* **Specifications**:
  * [APX IDL v1.3](https://apx.readthedocs.io/en/latest/specifications/idl/apx_idl_13.html)
  * [APX Data Serialization Rules](https://apx.readthedocs.io/en/latest/specifications/vm/serialization_rules.html)
  * [RemoteFile v1.1](https://apx.readthedocs.io/en/latest/specifications/protocols/remotefile1_1.html)

---

## 1. Motivation and Scope

`c-apx` v0.4.0 implements **dynamic clients**, where an APX definition file is parsed at runtime into bytecode programs executed by `apx_vm_t` over generic `dtl_dv_t` values. Dynamic clients are ideal for diagnostic tools, scripting bridges, and Linux/Windows services, but compiled C applications and AUTOSAR Software Components (SWCs) need **static nodes**:

* Typed C `Read`/`Write` functions and typed receive callbacks compiled directly from an APX definition (`ApxNode_<Name>.c` / `ApxNode_<Name>.h` / `ApxNode_<Name>_Cbk.h`).
* Zero runtime dependency on the APX parser, bytecode compiler, VM, or `dtl_dv_t` dynamic values.
* Symmetric endpoint validation ("dumb pipes, smart endpoints"): the server routes raw bytes without inspecting signal values, so static endpoints must validate IDL value ranges and array/string lengths on both transmit (`Write`) and receive (`Read` / callback dispatch).
* First-class support for APX IDL v1.3, RemoteFile v1.1 (`.cin`/`.cout` port connection counts, optional pre-compressed definitions, optional ECDSA P-256 pre-signed definitions), and strict C99 without proprietary AUTOSAR header dependencies.

### Phased Ecosystem Goal (`v0.5.0` → `v0.6.0`)

| Phase | Target | Deliverable |
|:---|:---|:---|
| **Phase 1 (v0.5.0)** | `c-apx` | Hosted static-node runtime in `apx_core`, hand-written reference `ApxNode_*` examples with ASan/TSan integration tests, and clean `apx_core` CMake library install/packaging. |
| **Phase 2 (v0.5.x → v0.6.0)** | `cfile`, `py-apx`, `autosar` | Code generator in `py-apx` emitting the frozen `ApxNode_*` contract, plus AUTOSAR R22-11 SWC → APX IDL v1.3 conversion in `autosar` + `py-apx`. |
| **Phase 3 (v0.6.0)** | `c-apx` (APX-ES) | Zero-heap embedded runtime behind the same `apx/static_node.h` facade so generated `ApxNode_*.c` files compile unchanged for constrained MCU targets. |

Hand-writing reference `ApxNode_<Name>.c/.h` files in `c-apx` first—and proving them end-to-end against `apx-server` under ASan, TSan, and `clang-tidy`—freezes the C runtime contract before writing generator code in Python.

---

## 2. Decisions

| Topic | Decision |
|:---|:---|
| Error & type headers | Pure C99 (`<stdint.h>`, `<stdbool.h>`, `<stddef.h>`) and `apx_error_t` from `"apx/error.h"`. Drop `Std_Types.h` / `Platform_Types.h` from `ApxNode_*`; any AUTOSAR RTE wrapper adapts `apx_error_t` to `Std_ReturnType` separately. |
| Endpoint validation | Validate IDL limits and dynamic lengths on **both** `Write` (before mutating buffers or transmitting) and `Read` / callback dispatch (before delivering values to application code). |
| `apx_node_data_t` | Keep a single `apx_node_data_t` class in hosted `c-apx` (it is already pure byte-buffer storage with no VM dependency). Clean up `const` read-only definition handling and `parent` wiring rather than duplicating buffer/lock logic. |
| `apx_node_instance_t` | Add a static-node construction path (`apx_node_instance_new_static`) that bypasses `provide_ports[]`, `require_ports[]`, `apx_program_t`, and `require_byte_port_map`, while reusing the full RemoteFile v1.1 client lifecycle. |
| Thread safety | Eliminate v0.2's unlocked 1-byte reads and asymmetric lock/notify patterns. Generated `Read`/`Write` functions pack/unpack via stack buffers and call locked runtime helpers (`apx_static_node_read_require_data` / `apx_static_node_write_provide_data`). |
| Callback dispatch | Replace v0.2's large generated `switch (offset)` loops and giant shared `union` with a ROM-resident contiguous partition offset table (`uint16_t` / `uint32_t`, inspired by `adt_partition`) paired with a `const` per-port dispatch function-pointer table and a single shared $O(\log N)$ dispatcher in `c-apx`. |
| Callback locking | Never invoke user callbacks while holding internal `node_data` or `node_instance` locks (consistent with `c-apx` deadlock prevention rules). |
| Compressed & signed definitions | Support pre-compressed (zlib-wrapped DEFLATE) and pre-signed (ECDSA P-256) `.apx` definitions baked into ROM arrays alongside a precomputed SHA-256 of the logical text—requiring neither runtime zlib nor runtime SHA-256 on static clients. |
| IDL v1.3 v0.5.0 scope | Scalars (`c/C/s/S/l/L/q/Q/b/B/a/A`), range limits, records (`{...}`), fixed arrays (`[N]`), dynamic arrays (`[N*]`), fixed/dynamic strings, `.cin`/`.cout` port connection counts. Defer `Q[n]` queued ports until queued-port support lands in `c-apx` v0.6.0. |
| APX-ES compatibility | Generated `ApxNode_*.c` only calls a thin facade (`apx/static_node.h`) and `pack.h` over an immutable `const apx_static_node_desc_t`, allowing a zero-heap APX-ES backend to implement the same header later. |
| Library packaging | Add `APX_BUILD_APPS` / `APX_BUILD_EXAMPLES` options, install public headers, and export `apx::apx_core` via `apxConfig.cmake` so external C/C++ clients can link `apx_core` cleanly (including with `BUILD_SHARED_LIBS=OFF`). |

---

## 3. Architectural Analysis of `node_data` vs. `node_instance`

### 3.1 Why `apx_node_data_t` Fits Without Splitting

In [node_data.h](../apx_core/include/apx/node_data.h), `apx_node_data_t` is already decoupled from the dynamic stack:

* Stores raw byte buffers (`definition_data`, `provide_port_data`, `require_port_data`) and sizes.
* Stores IDL v1.3 port connection-count arrays (`provide_port_connection_count`, `require_port_connection_count`).
* Stores `checksum_type` and `checksum_data[RMF_SHA256_SIZE]`.
* Already supports caller-owned memory via `apx_node_data_buffers_t` and `is_weak_ref`.
* Has zero references to `apx_parser_t`, `apx_compiler_t`, `apx_vm_t`, `apx_program_t`, or `dtl_dv_t`.

Required cleanups in `apx_node_data_t`:

1. Support read-only (`uint8_t const *`) immutable definition data without casting away `const` or heap-copying `.rodata` blobs.
2. Wire `node_data->parent` when attached to an `apx_node_instance_t`.
3. Keep `apx_node_data_t` focused strictly on thread-safe buffer storage and snapshots; do not embed RemoteFile or callback state inside it.

### 3.2 Dynamic-Only Assumptions in `apx_node_instance_t` and `apx_node_manager_t`

The real friction for static nodes lives in [node_instance.c](../apx_core/src/node_instance.c) and [node_manager.c](../apx_core/src/node_manager.c):

1. **Port-data presence and file size**:
   * `apx_node_instance_has_provide_port_data()` and `apx_node_instance_has_require_port_data()` currently check `self->provide_port_init_data != NULL` and `self->require_port_init_data != NULL`.
   * `create_provide_port_data_file_info()` reads `self->provide_port_init_data_size`.
   * **Fix**: Derive presence and sizes from `apx_node_data_provide_port_data_size(self->node_data) > 0u` / `apx_node_data_require_port_data_size(self->node_data) > 0u` (or populate `node_data` directly for static nodes and keep consistent size accessors).
2. **Incoming `.in` write dispatch**:
   * `process_remote_write_require_port_data()` unconditionally calls `trigger_require_port_write_callbacks()`, which requires `self->require_byte_port_map != NULL` and `self->require_ports[]`.
   * **Fix**: In static mode, invoke the registered `static_handlers.on_require_data_written(arg, offset, data, size)` callback after updating `node_data` (without holding `node_data->lock`).
3. **Incoming `.cin` / `.cout` write dispatch**:
   * `process_remote_write_provide_port_count_data()` and `process_remote_write_require_port_count_data()` currently update `node_data` silently.
   * **Fix**: After updating `node_data`, optionally notify `static_handlers.on_provide_port_count_written` / `on_require_port_count_written` when registered.
4. **Definition file publication**:
   * `create_definition_file_info()` unconditionally hashes `apx_node_instance_get_definition_data(self)` with `apx_crypto_sha256()`.
   * **Fix**: If the static descriptor supplies a precomputed SHA-256 (`has_definition_sha256 == true`), use it directly. If it supplies pre-compressed bytes (`compressed_definition_data != NULL`, `uncompressed_definition_size > 0`), publish the compressed file using those bytes and metadata without requiring uncompressed text or runtime compression.
   * Preserve the existing RMFP 1.0 protocol guard in `client.c` (`validate_definition_protocol()`): reject connecting over RMFP 1.0 when any attached static or dynamic node carries a compressed definition.
5. **Eager parser/compiler allocation**:
   * `apx_node_manager_create()` always initializes `apx_parser_t`, `apx_compiler_t`, and `apx_istream_t`.
   * **Fix**: Lazily initialize the parser/compiler/istream on first dynamic build (`apx_node_manager_build_node` or server-side parsing), keeping static-only clients lightweight.

---

## 4. Proposed C Interface (`apx/static_node.h`)

Generated and hand-written `ApxNode_<Name>.c` files interact with `c-apx` exclusively through `"apx/static_node.h"`, `"apx/error.h"`, and `"pack.h"`.

### 4.1 Immutable Static Node Descriptor

```c
typedef void (apx_static_require_data_written_func_t)(
  void *arg, uint32_t offset, uint8_t const *data, apx_size_t size);

typedef void (apx_static_require_port_dispatch_func_t)(
  void *arg, uint8_t const *data, apx_size_t size);

typedef void (apx_static_port_count_written_func_t)(
  void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);

typedef struct apx_static_node_handlers_tag
{
  void *arg;
  // Option A (preferred for generated nodes): ROM-resident per-port dispatch table
  // (length: num_require_ports; NULL entries for ports without callbacks), driven by
  // the shared O(log N) partition dispatcher using desc->require_port_offsets_*.
  apx_static_require_port_dispatch_func_t * const *require_port_dispatch;
  // Option B (low-level hook): raw byte-range notification when custom dispatch is needed.
  apx_static_require_data_written_func_t *on_require_data_written;
  apx_static_port_count_written_func_t *on_provide_port_count_written;
  apx_static_port_count_written_func_t *on_require_port_count_written;
} apx_static_node_handlers_t;

typedef struct apx_static_node_desc_tag
{
  char const *name;
  int32_t major_version;
  int32_t minor_version;

  // Logical (uncompressed) definition bytes. Optional if compressed_definition_data
  // and definition_sha256 are both provided.
  uint8_t const *definition_data;
  apx_size_t definition_size;

  // Optional pre-compressed zlib-wrapped DEFLATE definition bytes.
  uint8_t const *compressed_definition_data;
  apx_size_t compressed_definition_size;
  apx_size_t uncompressed_definition_size;

  // Optional precomputed SHA-256 of the logical (uncompressed) definition bytes.
  // Required when compressed_definition_data is provided without definition_data.
  bool has_definition_sha256;
  uint8_t definition_sha256[RMF_SHA256_SIZE];

  // Optional precomputed signature over the logical (uncompressed) definition bytes.
  rmf_signature_type_t signature_type;
  uint8_t signature_data[RMF_SIGNATURE_SIZE_ECDSA_P256];

  // Initial port buffers and port counts (sizes are 0 when a direction has no ports).
  apx_size_t num_provide_ports;
  uint8_t const *provide_init_data;
  apx_size_t provide_data_size;

  apx_size_t num_require_ports;
  uint8_t const *require_init_data;
  apx_size_t require_data_size;

  // Optional ROM-resident contiguous partition of require-port byte offsets
  // (length: num_require_ports + 1, ending with require_data_size), inspired by
  // adt_u16_partition_t / adt_u32_partition_t. Set u16 when require_data_size <= 65535,
  // otherwise u32. Enables O(log N) binary-search dispatch without heap allocation.
  uint16_t const *require_port_offsets_u16;
  uint32_t const *require_port_offsets_u32;
} apx_static_node_desc_t;
```

### 4.2 Runtime Facade API

In hosted `c-apx` v0.5.0, `apx_static_node_t` can either typedef to `apx_node_instance_t` or wrap it as an opaque handle returned on creation/attachment:

```c
// Construction & client attachment
apx_node_instance_t *apx_node_instance_new_static(
  apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers);

apx_error_t apx_client_attach_static_node(
  apx_client_t *self,
  apx_static_node_desc_t const *desc,
  apx_static_node_handlers_t const *handlers,
  apx_node_instance_t **out_node);

// Thread-safe port data access used by generated ApxNode_Read_* / ApxNode_Write_*
apx_error_t apx_static_node_read_require_data(
  apx_node_instance_t const *self, apx_size_t offset, uint8_t *dest, apx_size_t size);

apx_error_t apx_static_node_write_provide_data(
  apx_node_instance_t *self, apx_size_t offset, uint8_t const *src, apx_size_t size);

// Connection state & IDL v1.3 port connection count queries
bool apx_static_node_is_connected(apx_node_instance_t const *self);
apx_port_count_t apx_static_node_get_provide_port_connection_count(
  apx_node_instance_t const *self, apx_port_id_t port_id);
apx_port_count_t apx_static_node_get_require_port_connection_count(
  apx_node_instance_t const *self, apx_port_id_t port_id);
```

#### Connection State Semantics (`apx_static_node_is_connected`)

* A static node with provide ports requires its local `.out` file to be opened by the server (`apx_file_is_open(self->provide_port_data_file)`).
* A static node with require ports requires its remote `.in` file to be synchronized (`self->require_port_data_state == APX_DATA_STATE_SYNCHRONIZED`).
* A node with only provide ports or only require ports only requires its present direction(s) to be ready; a node with neither is connected once attached and connected to an accepted session.
* Port-level connectivity in IDL v1.3 uses `apx_static_node_get_*_port_connection_count(node, port_id) > 0u`.

#### Ownership & Lifetime

* `apx_client_attach_static_node()` inserts the `apx_node_instance_t *` into `client->node_manager` (which holds the strong reference and frees it on `apx_client_destroy()`).
* If attached before `apx_client_connect_*()`, `apx_client_attach_local_nodes_to_connection()` publishes it automatically on connect, identically to dynamic nodes.
* Attaching a duplicate node name returns `APX_NODE_ALREADY_EXISTS_ERROR`.
* A single `apx_client_t` may attach multiple static nodes, or mix static and dynamic nodes.

---

## 5. Generated / Hand-Written `ApxNode_<Name>` Code Contract

### 5.1 File Set per Node

* `ApxNode_<Name>.h`: Public typed API (init/attach, connection queries, `ApxNode_Read_<Name>_<Port>`, `ApxNode_Write_<Name>_<Port>`).
* `ApxNode_<Name>.c`: Static `const apx_static_node_desc_t`, initial byte arrays, packed serialization/deserialization, range/length checks, and `.in` write dispatcher.
* `ApxNode_<Name>_Cbk.h` *(optional, emitted when require-port callbacks are configured)*: Application-implemented typed callbacks `void <Name>_<Port>_Cbk(...)` plus optional validation-error hook `void <Name>_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)`.
* `<Name>_Types.h` *(or shared types header)*: Pure C99 `typedef`s and `struct` definitions for IDL types (`uint8_t`, `int16_t`, `bool`, etc.).

### 5.2 Serialization & Validation Rules

Generated pack/unpack code must conform byte-for-byte to [APX Data Serialization Rules](https://apx.readthedocs.io/en/latest/specifications/vm/serialization_rules.html) and match `apx_vm_t` error codes:

| IDL Feature | Wire Layout | Write Validation | Read Validation |
|:---|:---|:---|:---|
| Integers `c/C/s/S/l/L/q/Q` | Packed 1/2/4/8-byte LE, two's complement for signed | Check declared `(min, max)` bounds → `APX_VALUE_RANGE_ERROR` | Check declared `(min, max)` bounds → `APX_VALUE_RANGE_ERROR` |
| Boolean `b` | 1 byte (`0x00` = `false`, `0x01` = `true`) | Normalize to `0x00` / `0x01` | `0x00` → `false`, non-zero → `true` (per `serialization_rules.md`; optional strict check if specified later) |
| Raw byte / fixed byte array `B`, `B[N]` | `1` or `N` contiguous bytes | Null pointer check (`APX_INVALID_ARGUMENT_ERROR`) | Null pointer check |
| Fixed string `a[N]` / `A[N]` | `N` bytes, zero-padded to `N` (no length prefix) | Length `> N` → `APX_VALUE_LENGTH_ERROR`; zero-fill remainder `N - L` | Copy into caller buffer (NUL-terminating if C-string API or returning length) |
| Dynamic array / string `[N*]` | `1`-byte (`N <= 255`), `2`-byte LE (`N <= 65535`), or `4`-byte LE (`N > 65535`) length prefix + `K` active elements + slot padding to `N` | `K > N` → `APX_VALUE_LENGTH_ERROR`; validate every active element `0..K-1`; zero-fill unused slot bytes `K..N-1` | Unpack `K`; if `K > N` → `APX_VALUE_LENGTH_ERROR`; validate every active element `0..K-1` |
| Records `{...}` | Fields packed in declaration order with zero alignment padding | Validate all fields recursively before committing write | Validate all fields recursively; do not deliver partial/invalid structs to callbacks |
| Fixed array `[N]` | `N` consecutive elements (each at full static maximum size) | Validate all `N` elements before committing write | Validate all `N` elements |

#### Atomic Write Pattern (TSan-Clean, No Partial Corruption)

```c
apx_error_t ApxNode_Write_Example_EngineRunningStatus(uint8_t value)
{
  if (value > 3u)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  uint8_t buf[1];
  buf[0] = value;
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_ENGINERUNNINGSTATUS, buf, sizeof(buf));
}
```

#### Atomic Read & Partition-Driven Callback Dispatch Pattern

* `ApxNode_Read_<Name>_<Port>(out_val)` copies the port's slice via `apx_static_node_read_require_data()` into a local buffer, unpacks, and validates limits/lengths before writing `*out_val`.
* **Eliminating legacy `switch (offset)` bloat**: In v0.2 (`py-apx 0.4`), generated `.in` dispatchers used a `while (offset < endOffset) { switch (offset) { ... } }` loop with a giant `union` holding every require port's C type on the stack. Nodes with dozens or hundreds of require ports produced huge switch statements, wasted stack space on every callback, and risked dropping trailing ports in batched writes whenever a non-callback port was omitted from the `switch`.
* **Const partition + function-pointer table (inspired by `adt_partition`)**:
  * Generated `ApxNode_<Name>.c` emits two compact `const` ROM arrays (zero heap, compatible with both hosted `c-apx` and future APX-ES):
    1. A contiguous boundary-offset array of length `num_require_ports + 1` (`uint16_t const` when `require_data_size <= 65535`, else `uint32_t const`), where port `i` spans `[offsets[i], offsets[i + 1])`.
    2. A `const` dispatch table `apx_static_require_port_dispatch_func_t * const m_require_port_dispatch[num_require_ports]`, with a tiny static thunk per callback port and `NULL` for ports without callbacks.
  * A single shared runtime dispatcher in `c-apx` runs one $O(\log N)$ binary search (matching `adt_u16_partition_find` / `adt_u32_partition_find`) to locate the starting `port_id` for `offset`, then walks `port_id++` while `offsets[port_id] < offset + size`:
    * Non-callback (`NULL`) ports are skipped cleanly without breaking batched multi-port writes.
    * Partial/unaligned writes overlapping a port still resolve cleanly to that port's `port_id` and can read a coherent full port slice from `node_data`.
    * Each tiny `static void dispatch_<Port>(void *arg, uint8_t const *data, apx_size_t size)` allocates **only** that port's C type on the stack, unpacks and validates it, and invokes `<Name>_<Port>_Cbk(...)` only on `APX_NO_ERROR` (or calls the optional error hook on validation failure).
  * For `.cin` / `.cout` connection-count updates, each port entry has fixed size `sizeof(apx_port_count_t)` (`2` bytes), so dispatch indexes directly by `port_id = offset / sizeof(apx_port_count_t)` in $O(1)$.

### 5.3 Port Connector Counts (`.cin` / `.cout`) and Provider Presence

A major pain point in legacy APX (`v0.2.x` / IDL `v1.2`) was that a require-port client could not tell whether a value in `.in` was merely the node's own init value echoed back by the server (no provider connected yet) or a live value supplied by an active provider. APX IDL `v1.3` solves this via server-published `.cin` (require-port connector counts) and `.cout` (provide-port connector counts).

Generated static nodes expose this as a first-class API:

* **Per-port queries**:
  * `bool ApxNode_IsConnected_<Name>_<Port>(void)` — returns `true` when the port's connection count is `> 0` (for require ports: at least one provider is connected; for provide ports: at least one receiver is connected).
  * `apx_port_count_t ApxNode_GetConnectionCount_<Name>_<Port>(void)` — returns the exact `uint16_t` count from `.cin` / `.cout`.
* **Read semantics**: `ApxNode_Read_<Name>_<Port>(out_val)` continues to succeed (`APX_NO_ERROR`) and return the init value when a require port has count `0`, preserving standard AUTOSAR init-value behavior while letting callers explicitly check `ApxNode_IsConnected_<Name>_<Port>()` whenever provider presence matters.
* **Optional connection-change callbacks** (in `ApxNode_<Name>_Cbk.h`):
  * `void <Name>_<Port>_ConnectionCount_Cbk(apx_port_count_t count)` dispatched from `on_require_port_count_written` / `on_provide_port_count_written` whenever `.cin` or `.cout` is updated.
* **Synchronization**: For IDL `v1.3` nodes, `apx_static_node_is_connected()` should document and track `.cin`/`.cout` readiness alongside `.in`/`.out` so callers do not observe a transient `0` count between `.in` opening and the initial `.cin` snapshot arriving.

### 5.4 Instance Handle vs. Singleton Wrappers

* Internally, generated `ApxNode_<Name>.c` stores the `apx_node_instance_t *` handle returned by `apx_client_attach_static_node()` (keeping module-level single-instance functions such as `ApxNode_Attach_<Name>(apx_client_t *client)` and `ApxNode_Read_<Name>_<Port>(...)` ergonomic for AUTOSAR-style components).
* Providing a clean `ApxNode_Detach_<Name>()` / reset path ensures unit tests and multi-reconnect applications can re-attach cleanly without stale pointers.
* Multi-instance struct-based wrappers (`ApxNode_<Name>_t *self`) can be offered as an optional generator mode in `py-apx` later without changing the `apx/static_node.h` runtime contract.

---

## 6. Standalone `apx_core` Library Build & CMake Packaging

Today [CMakeLists.txt](../CMakeLists.txt) always configures all `app/` executables unless `UNIT_TEST=ON`, embeds raw build-tree include paths on `apx_core`, and installs only the archive/shared library without headers or a CMake config package.

For v0.5.0:

1. **Build toggles**:
   * `APX_BUILD_APPS` (default `ON`): controls `app/apx_node`, `app/apx_control`, `app/apx_perf_test`, `app/apx_sign`, `app/apx_mon`, `app/apx_log`, and (together with `APX_BUILD_SERVER`) `app/apx_server`.
   * `APX_BUILD_EXAMPLES` (default `ON`): controls `example/*`.
   * Passing `-DAPX_BUILD_APPS=OFF -DAPX_BUILD_EXAMPLES=OFF` builds only `apx_core` (and its required internal dependencies).
2. **Header installation & target export**:
   * Update `target_include_directories(apx_core PUBLIC ...)` to use `$<BUILD_INTERFACE:...>` and `$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>`.
   * Install the public headers required by `apx_core` consumers (`apx_core/include/apx/*.h`, `cutil/include/pack.h` / `osmacro.h`, `adt/include/*`, `dtl_type/include/*`, `msocket/include/*`).
   * Export `apx::apx_core` and install `apxConfig.cmake` + `apxConfigVersion.cmake` under `${CMAKE_INSTALL_LIBDIR}/cmake/apx`.
   * Ensure both `BUILD_SHARED_LIBS=OFF` (static install) and `add_subdirectory(c-apx)` / `FetchContent` consumption work cleanly on Linux and Windows (MSVC).
   * Keep the bundled `mbedtls` / compression dependency propagation clean for static installs.

---

## 7. Verification & Acceptance Criteria (v0.5.0)

Before tagging `c-apx v0.5.0` and starting the `py-apx` generator work:

1. **Unit tests (`apx_unit` / `testsocket`)**:
   * Static node attach, connect, initial `.out` upload, live `.out` write, incoming `.in` multi-port batched write dispatch, `.cin`/`.cout` connection-count updates.
   * Pre-compressed (with precomputed SHA-256 and no raw text), pre-signed, and pre-compressed + pre-signed static definitions.
   * RMFP 1.0 rejection when attaching a pre-compressed static node.
   * Mixed client with both static and dynamic nodes on one `apx_client_t`.
   * Symmetric validation tests covering `APX_VALUE_RANGE_ERROR`, `APX_VALUE_LENGTH_ERROR`, and `APX_INVALID_ARGUMENT_ERROR` on both `Write` and `Read` / callback dispatch.
2. **Hand-written reference examples (`example/static_nodes/`)**:
   * `example/static_nodes/simple_client/`: static counterpart to `example/simple_client`.
   * Additional reference static node examples under `example/static_nodes/` covering scalars (`c/C/s/S/l/L/q/Q/b/B`), range limits, records, fixed arrays, dynamic arrays (`[N*]`), fixed/dynamic strings (`a`/`A`), `_Cbk.h`, `.cin`/`.cout`, and pre-compressed + pre-signed definitions.
3. **End-to-end integration tests (`pytest`)**:
   * Static client ↔ `apx-server` ↔ dynamic `apx-node`.
   * Static client ↔ `apx-server` ↔ static client.
   * Pre-compressed + pre-signed static node verified against `apx-server` with signature enforcement and Level 1 / Level 2 definition caching enabled.
4. **Out-of-tree library consumer check**:
   * Install `apx_core` into a temporary prefix with `-DBUILD_SHARED_LIBS=OFF -DAPX_BUILD_APPS=OFF`, configure a minimal external CMake project using `find_package(apx REQUIRED)` linking `apx::apx_core`, compile a static node against it, and run it.
5. **Full `c-apx` quality gate**:
   * Zero `clang-format` violations, zero `clang-tidy` warnings, 100% passing `clang-test`, `clang-asan`, `clang-tsan`, and `pytest -v -n auto`.

---

## 8. Future Handoff: APX-ES (`v0.6.0`)

Because generated `ApxNode_<Name>.c` depends only on `apx_static_node_desc_t`, `apx/static_node.h`, `apx/error.h`, and `pack.h`:

* In `v0.6.0`, APX-ES can provide a zero-heap, RTOS/bare-metal implementation of `apx/static_node.h` backed by caller-allocated static RAM buffers (`apx_node_data_buffers_t` or a dedicated `apx_es_node_t`) and platform critical-section hooks instead of `pthread`/`malloc`.
* The `py-apx` code generator will not need separate C serialization templates for hosted `c-apx` vs. embedded `APX-ES`—only a thin target/runtime init configuration if needed.
