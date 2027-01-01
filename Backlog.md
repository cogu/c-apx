# c-apx Backlog

> [!NOTE]
> Current implementation designs are maintained under [Internal Design](docs/design/index.rst).

---

# Release v0.5.0 (Static APX Nodes)

The focus of v0.5.0 is adding hosted static APX node support to `apx_core` and validating the pure-C99 contract with hand-written reference `ApxNode_*` implementations.

See [Static APX Nodes and Client Library Packaging](design/static_nodes_spec.md) for the full design proposal.

## 1. Implement Hosted Static Node Runtime Support in `apx_core` (Completed)

* **Status:** Completed. Implemented `const` definition buffer borrowing, parent linkage, and connection-count clearing in `apx_core/src/node_data.c`; added `apx_core/include/apx/static_node.h` and `apx_core/src/static_node.c` (`apx_static_node_desc_t`, `apx_static_node_handlers_t`, $O(\log N)$ partition binary search, and read/write/connection/count facade helpers); added static-node mode, precomputed digest/compressed/signed definition publication, and lock-free `.in`/`.cin`/`.cout` dispatch in `apx_core/src/node_instance.c`; added lazy parser/compiler/stream initialization in `apx_core/src/node_manager.c` and `apx_client_attach_static_node()` in `apx_core/src/client.c`; and verified with C unit and concurrency tests (`testsuite_static_node.c`, `testsuite_node_data.c`) across `clang-test`, `clang-test-miniz`, `clang-tidy`, `clang-asan`, and `clang-tsan`.
* **Design Proposal**: [design/static_nodes_spec.md](design/static_nodes_spec.md#3-architectural-analysis-of-node_data-vs-node_instance)
* Clean up `apx_node_data_t` (`apx_core/include/apx/node_data.h`, `apx_core/src/node_data.c`) to support `const` read-only definition buffers cleanly and wire `node_data->parent`.
* Add a static-node construction path (`apx_node_instance_new_static`) and thin runtime facade (`apx/static_node.h`) backed by an immutable `const apx_static_node_desc_t` and `apx_static_node_handlers_t`:
  * No runtime dependency on parser, compiler, VM, bytecode programs, `apx_port_instance_t[]`, or `require_byte_port_map`.
  * Derive provide/require file presence and sizes from `node_data` rather than dynamic `*_port_init_data` buffers.
  * Support precomputed SHA-256 digests, pre-compressed zlib-wrapped DEFLATE definitions (with `uncompressed_definition_size`), and pre-signed ECDSA P-256 definitions directly in ROM arrays without requiring runtime zlib or SHA-256.
  * Dispatch incoming `.in` data writes (and optional `.cin`/`.cout` connection-count updates) without holding internal locks, including a shared $O(\log N)$ ROM-resident partition + function-pointer table dispatcher (inspired by `adt_partition`) to replace v0.2's large generated `switch (offset)` loops.
  * Provide thread-safe `apx_static_node_read_require_data()`, `apx_static_node_write_provide_data()`, `apx_static_node_is_connected()`, and per-port connection-count query helpers.
* Lazily initialize `parser` / `compiler` / `istream` in `apx_node_manager_t` and expose `apx_client_attach_static_node()` on `apx_client_t` (supporting multiple static nodes and mixed static + dynamic nodes on one client).
* Add `apx_unit` (`testsocket`) coverage for plain, compressed, signed, `.cin`/`.cout`, RMFP 1.0 compression rejection, and mixed static/dynamic clients.

## 2. Hand-Written Reference Static Nodes & End-to-End Verification (Completed)

* **Status:** Completed. Added pure-C99 golden reference static nodes under `example/static_nodes/`: `example/static_nodes/simple_client/` (`ApxNode_SimpleClient` + `static-simple-client`), `example/static_nodes/reference_nodes/` (`ApxNode_RefProvider` with pre-compressed/no-raw-text + pre-signed ECDSA P-256 ROM definition, `ApxNode_RefConsumer` with $O(\log N)$ partition dispatch mixing 18 callback ports and 2 polled ports, nested record `Coord2D_t` inside `VehiclePosition_t` using compositional `pack_*`/`unpack_*` helpers, `RefNodes_Types.h`, `static-ref-provider`, and `static-ref-consumer`), and `example/static_nodes/dynamic_bytes/` (`ApxNode_DynBytes` + `static-dyn-bytes` demonstrating 1-, 2-, and 4-byte dynamic byte-array length prefixes `B[128*]`, `B[4095*]`, `B[68000*]` and 32-bit ROM partition offsets), all enforcing symmetric endpoint validation (`APX_VALUE_RANGE_ERROR`, `APX_VALUE_LENGTH_ERROR`, `APX_VALUE_CONVERSION_ERROR`, `APX_BUFFER_BOUNDARY_ERROR`, `APX_INVALID_ARGUMENT_ERROR`); refactored shared helpers into `adt` (`adt_utf8`), `bstr` (`bstr_strlen`), and `cutil` (`pack.h` typed macros); added C unit & VM wire-parity tests (`testsuite_reference_static_nodes.c`, `testsuite_dyn_bytes_static_node.c`) and multi-process `pytest` tests (`tests/test_static_nodes.py`); and fixed pre-existing bugs uncovered along the way (`active_connections` TSan race in `apx_monitor_extension`, recursive nested-record flattening in `apx_core/src/data_element.c` + `port.c`, and >64 KiB `FileStream` chunk sizing in `log_streamer.c`).
* **Design Proposal**: [design/static_nodes_spec.md](design/static_nodes_spec.md#5-generated--hand-written-apxnode_name-code-contract)
* Establish the pure-C99 + `apx_error_t` generated-node contract (zero dependency on AUTOSAR `Std_Types.h` / `Platform_Types.h`) before automating code generation in `py-apx`:
  * Create `example/static_nodes/` to organize hand-written static node examples, starting with `example/static_nodes/simple_client/` as a static counterpart to `example/simple_client/`.
  * Add comprehensive hand-written reference static node examples under `example/static_nodes/` covering the v0.5.0 APX IDL v1.3 subset: scalars (`c/C/s/S/l/L/q/Q/b/B`), range limits, records (`{...}`), fixed arrays (`[N]`), dynamic arrays (`[N*]`), fixed/dynamic strings (`a`/`A`), receive callbacks (`_Cbk.h`), `.cin`/`.cout` connection counts, and pre-compressed + pre-signed definitions.
  * Enforce symmetric endpoint validation ("dumb pipes, smart endpoints") on both `Write` and `Read` / callback dispatch (`APX_VALUE_RANGE_ERROR`, `APX_VALUE_LENGTH_ERROR`, `APX_INVALID_ARGUMENT_ERROR`).
  * Exercise the `adt_partition`-inspired const offset table + per-port function-pointer dispatch table so batched multi-port writes and nodes with many require-port callbacks scale cleanly without giant `switch` statements or shared stack `union` bloat.
* Add `pytest` end-to-end tests exercising static ↔ dynamic and static ↔ static communication through `apx-server` (including signature enforcement and Level 1/2 cache hits) under ASan and TSan.
* Freeze the verified hand-written `ApxNode_*.c/.h` files as golden references for `py-apx` code generation.

## 3. Boolean Literal Initializers (`=true` / `=false`) & Strict Boolean Type Validation (Completed)

* **Status:** Completed. Added lowercase `false`/`true` boolean literal parsing with strict identifier-boundary checks in `apx_core/src/attribute_parser.c`, rejected `DTL_SV_BOOL` for non-boolean types in `apx_core/src/data_element.c` (`apx_data_element_derive_proper_init_value`) and `apx_core/src/serializer.c` (`state_read_scalar_value_internal`, `serializer_pack_string`, `state_determine_array_length_from_value`), and verified across `testsuite_attribute_parser.c`, `testsuite_node_manager_client.c`, `testsuite_vm_pack.c`, and `tests/test_boolean_literals.py` (including scalar, array, child/grandchild nested records, and `apx-control`/`apx-node` JSON `true`/`false`).

Align `c-apx` with the updated APX IDL v1.3 specification for lowercase JSON-compatible boolean initializers (`=false`, `=true`) across scalar, array, and nested composite types, and verify JSON boolean handling end-to-end in `apx-node` and `apx-control`.

* **IDL Attribute Parser (`apx_core/src/attribute_parser.c`)**:
  * Extend `apx_attribute_parser_parse_scalar()` to recognize lowercase `false` and `true` (with strict token-boundary checks so identifiers such as `true1` or `True` fail with `APX_PARSE_ERROR`) and store them as `DTL_SV_BOOL` via `dtl_sv_set_bool()`.
  * Works recursively inside `{...}` initializer lists for boolean arrays (`b[n]`), records, and nested records (child and grandchild boolean fields).
* **Type-Strict Validation (`apx_core/src/data_element.c`, `apx_core/src/serializer.c`)**:
  * Note: `dtl_sv_to_i32/u32/i64/u64/char()` currently coerce `DTL_SV_BOOL` into `0`/`1`, so explicit type guards are required to enforce the IDL v1.3 rule that `false`/`true` are rejected on non-boolean types.
  * In `apx_data_element_derive_proper_init_value()`, reject `DTL_SV_BOOL` (`APX_VALUE_TYPE_ERROR`) whenever `type_code != APX_TYPE_CODE_BOOL` (covering scalars, arrays, records, and nested records), while continuing to allow `0` and `1` for `b`.
  * In `state_read_scalar_value_internal()` (`apx_core/src/serializer.c`), reject `DTL_SV_BOOL` for integer types (`UINT8`..`INT64`) so runtime JSON payloads such as `{"IntPort": true}` sent to `apx-node` fail cleanly instead of coercing to `1`.
* **Unit & Integration Tests**:
  * Add `apx_unit` tests (`testsuite_attribute_parser.c`, `testsuite_data_element.c`, `testsuite_node_manager_client.c`, `testsuite_vm_pack.c`) covering `=true`/`=false` for scalar `b`, `b[n]`, records with boolean children, nested records with boolean grandchildren, and rejection on non-boolean types and invalid casing/suffixes.
  * Add `pytest` tests verifying `apx-node` startup with `:=true`/`:=false` (including nested composite initializers), `apx-control <port> true|false` CLI updates on scalar boolean ports, and rejection of JSON `true`/`false` writes to integer ports.

---

# Release v0.5.1 (Client API Ergonomics, Reconnect & Standalone Client Library)

The focus of v0.5.1 is verifying real `py-apx`-generated static nodes against `apx_core`,
improving the client C/C++ developer experience (unified connect, wait/reconnect, typed dynamic
port helpers, `.cin`/`.cout` queries & callbacks, and `extern "C"` headers), and making `apx_core`
cleanly buildable and installable as a standalone C/C++ client library.

## 1. End-to-End Verification of `py-apx` & AUTOSAR R22-11 Generated Static Nodes (Completed)

* **Status:** Completed. Verified all 6 reference static nodes (`SimpleClient`, `RefProvider`,
  `RefConsumer`, `DynBytes`, `TempSensor`, `TempDisplay`) plus fresh Stage 2 nodes (an AUTOSAR
  R22-11 `DoorLockCtrl` SWC imported via `apx.import_autosar_swc()` and `StructPacketNode` using
  `--dyn-bytes-style struct`, `--connection-count-api none`, and 3-level nested `=true`/`=false`
  initializers) generated by `py-apx 0.5.6` (`apx-gen`, `apx-transform`, `apx-size`) against real
  `libapx_core.so` and `apx-server` (including `--compress`, `--sha256`, `--sign-key` ECDSA P-256
  signing, Level 2 `.apxc` caching, and Linux FIFO control) with 0 warnings under `clang-tidy` and
  0 errors/leaks/races under `clang-debug`, `clang-asan`, and `clang-tsan`. Fixed a dead-store
  warning in `example/static_nodes/dynamic_bytes/src/main.c`.
* Compile and link `ApxNode_*.c/.h` and type headers generated by `py-apx` (`apx-gen`) directly
  against `apx_core` (with strict C99 compiler flags and `clang-tidy`).
* Exercise generated static nodes end-to-end against `apx-server` (static ↔ static and
  static ↔ dynamic `apx-node`) under both AddressSanitizer (`clang-asan`) and ThreadSanitizer
  (`clang-tsan`).
* Verify parity across scalars, range limits, records, nested records, fixed/dynamic arrays,
  strings, `.cin`/`.cout` port connection counts, boolean literal initializers (`true`/`false`),
  AUTOSAR R22-11 SWC imports, and pre-compressed / pre-signed definitions.

## 2. Client API Ergonomics, Reconnect & C++ Compatibility (Completed)

* **Status:** Completed. Added `apx_core/include/apx/apx.h` umbrella header and `extern "C"` guards across public
  client headers; added unified `apx_client_connect()` / `apx_client_connect_tls_endpoint()` with
  `apx_client_tls_config_t`; added `apx_client_is_connected()`, `apx_client_wait_connected()`, and optional automatic
  reconnect (`apx_client_reconnect_config_t` with 500 ms initial / 10 s max exponential backoff, jitter, 5 s connect
  timeout, `reconnecting` listener callback, and immediate disconnect/delete cancellation); added typed dynamic port
  read/write helpers (`bool`, `i8`..`u64`, `cstr`, `bytes`), `apx_client_get_port_connection_count()`, dynamic
  `provide_port_count_change` / `require_port_count_change` callbacks with disconnect-to-0 cleanup, and
  `apx_client_build_node_from_file()` (with optional adjacent `.sig` loading); simplified all client examples under
  `example/`; and verified with `testsuite_client.c`, `tests/test_client_reconnect.py` (including C++17 compile/link),
  `clang-format`, `clang-test`, `clang-asan`, `clang-tsan`, `clang-tidy`, and `pytest`.

Improve `apx_core`'s public client API before packaging it as a standalone C/C++ client library:

* **Unified Endpoint Connection (`apx_client_connect()`)**:
  * Add `apx_client_connect(apx_client_t *self, const char *endpoint)` (plus a TLS endpoint helper
    and public TLS config wrapper so callers don't need to include `msocket.h` or `adt_str.h`) that
    parses UNIX socket paths, `host[:port]` (default TCP port `5000`), `localhost`, and
    `vsock://cid:port` endpoints.
  * Simplify `example/simple_client`, `example/static_nodes/*`, and `app/apx_node` to use it.
* **Connection State & Blocking Wait (`apx_client_is_connected()`, `apx_client_wait_connected()`)**:
  * Add thread-safe `apx_client_is_connected(apx_client_t const *self)` and timed
    `apx_client_wait_connected(apx_client_t *self, uint32_t timeout_ms)` so clients no longer need
    custom mutex/sleep polling loops to wait for the server handshake.
* **Reconnect Support (Manual & Optional Auto-Reconnect)**:
  * Ensure calling `apx_client_disconnect()` followed by `apx_client_connect*()` on the same
    `apx_client_t` cleanly re-publishes all attached static and dynamic nodes and resets `.cin`/
    `.cout` counts without leaks or races.
  * Add optional automatic reconnect (configurable retry/backoff policy, mirroring the Rust APX
    client) with clean cancellation on `apx_client_disconnect()` / `apx_client_delete()`, verified
    under ASan and TSan.
* **C++ Compatibility (`extern "C"`) & Self-Sufficient Umbrella Header**:
  * Add `#ifdef __cplusplus extern "C" { #endif` guards across all public installed client headers
    (`apx/client.h`, `apx/event_listener.h`, `apx/error.h`, `apx/types.h`, `apx/util.h`, etc.).
  * Provide a clean self-sufficient entry header (e.g. `apx/apx.h` and/or making `apx/client.h`
    self-sufficient) so static and dynamic client authors don't have to pull in internal headers
    like `msocket.h` or `osmacro.h`.
* **Typed Scalar/String/Byte Read & Write Helpers for Dynamic Ports**:
  * Implement typed convenience helpers on `apx_client_t` (`bool`, `i8`/`u8`/`i16`/`u16`/`i32`/
    `u32`/`i64`/`u64`, `cstr`, `bytes`) so dynamic C clients don't need manual `dtl_sv_t`
    allocation/reference-counting boilerplate for common signal types.
* **Dynamic Port Connection-Count Queries & Event Listener Callbacks**:
  * Add `apx_client_get_port_connection_count()` and extend `apx_client_event_listener_t` with
    dynamic-node `.cout`/`.cin` connection-count change callbacks (dispatched without holding
    internal mutexes), giving dynamic clients parity with static nodes and unblocking v0.5.2
    `apx-node --ndjson`.
* **Load `.apx` Node Definitions Directly from File (`apx_client_build_node_from_file()`)**:
  * Add a convenience helper to read and build a dynamic node (with optional adjacent `.sig`
    signature loading) directly from a `.apx` file path.
* **Verification**:
  * Add `apx_unit` and multi-process `pytest` tests covering unified connect, wait-connected,
    manual & automatic reconnect (server restart while client stays alive), typed dynamic
    read/write, dynamic port-count callbacks, file loading, and C++ compilation under ASan/TSan.

## 3. Standalone `apx_core` Library Build & CMake Package Install (Completed)

* **Status:** Completed. Added `APX_BUILD_APPS`, `APX_BUILD_EXAMPLES`, and `APX_INSTALL` CMake options (defaulting
  to `ON` when top-level and `OFF` when consumed as a subproject, alongside `APX_BUILD_SERVER`); marked internal
  submodules `EXCLUDE_FROM_ALL` and skipped `extension/` unless `APX_BUILD_SERVER` or `UNIT_TEST` is enabled;
  defined `apx::apx_core` alias and converted include directories to `$<BUILD_INTERFACE:...>` /
  `$<INSTALL_INTERFACE:...>` with headers cleanly scoped under `${CMAKE_INSTALL_INCLUDEDIR}/apx/` and
  `${CMAKE_INSTALL_INCLUDEDIR}/apx/deps/`; exported `apxConfig.cmake`, `apxConfigVersion.cmake`
  (`SameMinorVersion`), `apxTargets.cmake`, and `apx_core.pc` (isolating bundled static `mbedtls`/`miniz` archives
  under `${CMAKE_INSTALL_LIBDIR}/apx/` for static installs and embedding them privately for shared installs); added
  `_DEFAULT_SOURCE` on Linux for strict `-std=c99` consumers; documented usage in `README.md` and `cmake/README.md`;
  and added out-of-tree C/C++17 CMake, `pkg-config`, and `add_subdirectory` verification in
  `tests/test_cmake_package.py`.
* **Design Proposal**: [design/static_nodes_spec.md](design/static_nodes_spec.md#6-standalone-apx_core-library-build--cmake-packaging)
* Add `APX_BUILD_APPS` (default `ON`) and `APX_BUILD_EXAMPLES` (default `ON`) CMake options so
  consumers can build only `apx_core`.
* Convert `apx_core` public include directories to `$<BUILD_INTERFACE:...>` /
  `$<INSTALL_INTERFACE:...>` and install public client headers.
* Export `apx::apx_core` and install `apxConfig.cmake` / `apxConfigVersion.cmake` supporting both
  static installs (`BUILD_SHARED_LIBS=OFF`) and `add_subdirectory` / `FetchContent` integration on
  Linux and Windows (MSVC).
* Verify with out-of-tree C and C++ CMake consumer builds compiling and linking static and dynamic
  clients against an installed `apx_core`.

---

# Release v0.5.2 (`apx-node` NDJSON Output, Port Counts & Auto-Reconnect)

The focus of v0.5.2 is adding a strict machine-readable NDJSON output mode, `.cin`/`.cout` connector
count events, JSON byte-array support, and optional auto-reconnect to `apx-node`.

## 1. Strict NDJSON Output Mode, Port Connector Count Events & Auto-Reconnect in `apx-node` (Completed)

* **Status:** Completed. Added `DTL_SV_BYTEARRAY` JSON array serialization (`[0..255]`) in the
  `dtl_json` submodule (`feature/byte-array-support`); added `DTL_DV_ARRAY` integer-array packing
  for fixed (`B[N]`) and dynamic (`B[N*]`) byte arrays in `apx_core/src/serializer.c` with unit
  tests in `apx_core/test/testsuite_vm_serializer.c`; added `--ndjson`, `--reconnect`,
  `--reconnect-initial-ms`, and `--reconnect-max-ms` to `app/apx_node/` with strict `stdout`/`stderr`
  separation, mutex-serialized single-line JSON output (`connected`, `disconnected`, `reconnecting`,
  `error`, `signal`, and APX/1.3 `port_count` events), and deadlock-free client teardown; added
  multi-process integration tests in `tests/test_apx_node_ndjson_output.py`; and updated
  `docs/apps/apx_node.rst`.

Add a `--ndjson` CLI option to `apx-node` (`app/apx_node/`) that switches `stdout` into a strict, line-delimited JSON event stream for `pytest` harnesses and machine-readable tooling, while keeping default human-readable output unchanged when `--ndjson` is omitted.

* **Strict `stdout` / `stderr` separation (`--ndjson`)**:
  * Every line written to `stdout` must be a complete single-line JSON object terminated by `\n`, immediately flushed (`fflush(stdout)`), and serialized under an output mutex so background receiver and JSON control threads never interleave partial lines.
  * Suppress human-readable startup/progress banners (`Initializing APX connection...`, `Parsing...`, `Starting JSON message server...`) from `stdout`.
  * Route CLI/file diagnostics, parser errors/warnings, and JSON control write failures (`app/apx_node/src/json_server_connection.c`) to `stderr`.
* **NDJSON Event Schema (lowercase `snake_case`, consistent with `apx-mon --json` and `apx-log --json`)**:
  * **Lifecycle & server error events**:
    ```json
    {"event":"connected"}
    {"event":"disconnected"}
    {"event":"error","node":"Sensor","code":70,"message":"Signature verification failure"}
    ```
    (`"node"` is omitted when the server error is not node-scoped.)
  * **Require-port signal updates** (preserving native JSON types for scalars, strings, arrays, and records, and keeping the existing `.cin` guard that suppresses unprovided `count == 0` initial bounce-back values):
    ```json
    {"event":"signal","node":"Display","port":"VehicleSpeed","value":256}
    ```
  * **Port connector count updates (`.cin` / `.cout`)**:
    ```json
    {"event":"port_count","node":"Display","port":"VehicleSpeed","direction":"require","count":1}
    {"event":"port_count","node":"Sensor","port":"VehicleSpeed","direction":"provide","count":1}
    ```
* **Delta-from-Zero `.cin` / `.cout` Emission Semantics**:
  * Track each port's last-reported connector count starting from `0`.
  * On initial `.cin` / `.cout` synchronization, emit `"port_count"` immediately for any port already having `count > 0` while leaving unconnected (`0 -> 0`) ports quiet.
  * On subsequent `.cin` / `.cout` updates, emit one `"port_count"` record per port whose count changed from its previously reported value (including `1 -> 0` when the last peer disconnects).
  * On disconnect from `apx-server`, reset tracked counts to `0` (emitting `"count": 0` for any port previously `> 0` before `{"event":"disconnected"}`) so reconnects report `0 -> count` transitions accurately.
* **Dynamic Client Port-Count Listener Support in `apx_core`**:
  * Wire `apx-node --ndjson` into the dynamic-node `.cout`/`.cin` connection-count listener added in
    v0.5.1 Item 2.
  * Add `DTL_SV_BYTEARRAY` serialization support in `dtl_json_writer` (and byte-array JSON input
    handling in `apx_core/src/serializer.c`) so `B[N]`/`B[N*]` ports emit valid JSON in `--ndjson`
    mode instead of empty values.
* **Verification & Docs**:
  * Add `apx_unit` tests for dynamic client `.cin` / `.cout` event listener callbacks and `pytest` tests verifying strict `json.loads()` line-by-line parsing, lifecycle events, multi-node `"node"` disambiguation, and `0 -> 1 -> 2 -> 1 -> 0` `.cin` / `.cout` transitions under ASan and TSan.
  * Document `--ndjson` and its event schema in `apx-node --help` and `docs/`.

---

# Release v0.5.3 (Public C API Doxygen Documentation)

The focus of v0.5.3 is adding complete Doxygen doc comments across the public `apx_core` C headers
so Sphinx + Breathe renders full descriptions, parameters, return values, and thread-safety notes
on `c-apx.readthedocs.io`.

## 1. Document Public C API Headers with Doxygen (`docs/api/`) (Completed)

* **Status:** Completed. Added structured Doxygen documentation (`/** ... */` with `\param`,
  `\return`, `\note`, field comments, and `@defgroup apx_error_codes`) across all 17 public
  `apx_core/include/apx/*.h` headers (`apx.h`, `client.h`, `static_node.h`, `event_listener.h`,
  `server.h`, `server_extension.h`, `connection_base.h`, `node.h`, `node_instance.h`,
  `port_instance.h`, `file_manager.h`, `vm.h`, `compiler.h`, `compress.h`, `types.h`, `error.h`,
  `util.h`); updated `docs/Doxyfile` (`DOT_GRAPH_MAX_NODES = 100`, `WARN_IF_DOC_ERROR = YES`) and
  `docs/api/*.rst` to render struct members, listener/extension tables, runtime node/port
  accessors, server configuration/security/cache APIs, and standardized error code constants; and
  verified zero Doxygen warnings (including strict `WARN_IF_UNDOCUMENTED = YES` across all 17
  public headers) and zero Sphinx `-W` warnings.

* **Public Header Coverage (`apx_core/include/apx/*.h`)**:
  * Add structured Doxygen comments (`/** ... */` with `@brief`, `@param`, `@return`, and
    thread-safety / ownership notes) to all public functions, structs, fields, enums, and typedefs
    exposed in `docs/api/`:
    * Client & static-node APIs (`client.h`, `static_node.h`, `event_listener.h`, `apx.h`).
    * Server & extension APIs (`server.h`, `server_extension.h`, `connection_base.h`).
    * Core data & runtime APIs (`node.h`, `node_instance.h`, `port_instance.h`, `file_manager.h`,
      `vm.h`, `compiler.h`, `compress.h`, `types.h`, `error.h`, `util.h`).
* **Doxygen & Breathe Hygiene (`docs/Doxyfile`, `docs/api/*.rst`)**:
  * Enable `WARN_IF_UNDOCUMENTED = YES` (or scoped checks for public API headers) and fix any
    remaining Doxygen/Breathe warnings (including increasing `DOT_GRAPH_MAX_NODES` if needed).
  * Verify `sphinx-build -b html -W docs docs/_build/html` succeeds with zero warnings and inspect
    rendered API pages to confirm descriptions, parameter lists, and return codes display cleanly.

---

# Release v0.5.4 (APX-ES Core Foundation)

The focus of v0.5.4 is building the zero-heap embedded foundation for APX-ES (`apx_es/`),
completing Phases 0–2 of [design/apx_es_spec.md](design/apx_es_spec.md).

## 1. Zero-Heap Submodule Prep, `legacy/autosar` Removal & `apx_es` Core (`rmf_codec`, `file_map`, `file_manager`) (Completed)

* **Status:** Completed. Added `BSTR_NO_HEAP` zero-heap mode in `bstr` (`bstr/CMakeLists.txt`,
  `bstr/include/bstr.h`, `bstr/src/bstr.c`, `bstr/test/testsuite_bstr.c`, `bstr/docs/bstr.rst`);
  added zero-heap circular byte ring buffer `adt_byte_ringbuf_t` with context-aware lock hooks and
  atomic `*_nolock` batch API in `adt` (`adt/include/adt_byte_ringbuf.h`, `adt/src/adt_byte_ringbuf.c`,
  `adt/test/adt/testsuite_adt_byte_ringbuf.c`, `adt/docs/adt_byte_ringbuf.rst`); removed obsolete
  `legacy/autosar/`; scaffolded standalone zero-heap `apx_es` (`APX_BUILD_ES`, `apx::apx_es`,
  `cmake/check_zero_heap.cmake`); implemented `cfg.h`, `platform.h`, `transport.h`, zero-heap RMFP
  1.0/1.1 `rmf_codec`, `file`, APX/1.3 `file_map`, and cooperative `file_manager` (`adt_rbfs_t`,
  `more_bit` TX fragmentation across 16/32/64/1024-byte MTUs, RX reassembly, `NACK`, reconnect
  resets); and verified with `apx_es_unit`, bidirectional `apx_es_parity_unit` against `apx_core`,
  `apx_es_zero_heap_check` (`nm -u libapx_es.a`), ASan/UBSan, TSan, `clang-tidy`, `pytest`, and
  Sphinx `-W`.
* **Design Proposal**: [design/apx_es_spec.md](design/apx_es_spec.md)
* **Submodule Zero-Heap Support**:
  * In `bstr`: guard `adt_str.h` and heap-allocating helpers behind `#ifndef BSTR_NO_HEAP` so
    `bstr_strlen` and `bstr_find_byte` build heap-free.
  * In `adt`: add a zero-heap circular byte stream buffer (modernized C99 successor to
    `ipc_manager`'s `streambuf2.h`, compiled under `ADT_NO_HEAP_MEM=1`) with `read`/`write`/
    `peek`/`read_avail`/`write_avail` and optional lock hooks for both `apx_es` and `bifrost-ipc`.
* **Repository Hygiene & Scaffold**:
  * Remove obsolete `legacy/autosar/` (superseded by pure-C99 `autosar`/`py-apx` output and Amber OS).
  * Create top-level `apx_es/` with `CMakeLists.txt` (`APX_BUILD_ES` option, compiled with
    `-DADT_NO_HEAP_MEM=1 -DBSTR_NO_HEAP=1`).
* **Zero-Heap RMFP 1.0/1.1 Wire Codec, File Map & Cooperative File Manager**:
  * Implement `rmf_codec` (`PUBLISH_FILE`, `PUBLISH_SIGNED_FILE`, `PUBLISH_COMPRESSED_FILE`,
    `PUBLISH_SIGNED_COMPRESSED_FILE`, `REVOKE_FILE`, `OPEN_FILE`, `CLOSE_FILE`, `ACK`, `NACK`,
    16/32-bit address + `more_bit`) with zero `adt_str_t` / heap allocations.
  * Implement `file` and fixed-capacity `file_map` covering all APX/1.3 regions (`.out`/`.in`,
    `.apx`, `.cout`/`.cin`, user).
  * Implement cooperative `file_manager` backed by `adt_rbfs_t`, incremental TX fragmentation
    (`more_bit`), RX reassembly, reconnect file reset, and structured `apx_error_t` error handling.
* **Verification**:
  * Add `apx_es_unit` (CuTest) with `mock_transport` (16/32/64/1024-byte MTUs) and byte-for-byte
    wire parity tests against `apx_core`'s `remotefile.c`.
  * Add automated `nm -u libapx_es.a` zero-heap symbol gate (asserting zero `malloc`, `calloc`,
    `realloc`, `free`, `strdup`, `pthread_*`, or `printf` symbols).

---

# Release v0.5.5 (APX-ES Static Nodes, `NumHeader16`, Live Interop & ARM Cross-Compile)

The focus of v0.5.5 is wiring `apx_es` into the `apx/static_node.h` contract, enabling
`NumHeader16` on `apx-server`, verifying live multi-process interop and ARM Cortex-M builds,
and publishing the RTOS / AUTOSAR OS integrator guide (Phases 3–4 of
[design/apx_es_spec.md](design/apx_es_spec.md)).

## 1. Implement `NumHeader16` (`Message-Size: 16`) Framing Support on Server & Client (Completed)

* **Status:** Completed. Removed the `APX_NOT_IMPLEMENTED_ERROR` rejection for `Message-Size: 16`
  and `NumHeader-Format: 16` in `apx_core/src/server_connection.c`; wired negotiated
  `num_header_size` (`2` vs. `4` bytes) across server and hosted client RX/TX paths
  (`connection_interface.c`, `server_connection.c`, `client_connection.c`,
  `socket_server_connection.c`, `tls_server_connection.c`, `socket_client_connection.c`,
  `server_test_connection.c`, `client_test_connection.c`); and added multi-byte (>127 B)
  `NumHeader16` unit and live integration coverage.
* Remove the current `APX_NOT_IMPLEMENTED_ERROR` rejection of `Message-Size: 16` /
  `NumHeader-Format: 16` greeting negotiation so `apx-server` natively serves `apx_es` clients
  (which default to `NumHeader16`).
* Dispatch server message reception and transmit paths according to the negotiated
  `num_header_size` (`2` vs. `4` bytes) in `apx_core/src/server_connection.c` instead of
  unconditionally calling `numheader_decode32()`.
* Add unit and integration tests exercising multi-byte (>127 byte) `NumHeader16` payloads
  end-to-end.

## 2. APX-ES Static Node Runtime, Dual-Mode Client, Live Interop & ARM Cross-Compile (Completed)

* **Status:** Completed. Implemented zero-heap `apx_es_node_t` (`apx_es/include/apx_es/node.h`,
  `apx_es/src/node.c`), dual-mode `apx_es_client_t` (`apx_es/include/apx_es/client.h`,
  `apx_es/src/client.c`), and `apx_es/include/facade/apx/static_node.h` compiling unmodified
  golden static nodes (`SimpleClient`, `TempSensor`, `TempDisplay`, `RefProvider`, `RefConsumer`)
  against `libapx_es.a` with zero heap (`apx_es_zero_heap_check`); added reference ports under
  `apx_es/port/` (`host_posix/`, `autosar_os/`, `baremetal/`), live multi-process `pytest`
  interop (`tests/test_apx_es.py`), standalone `apx_es/CMakeLists.txt` +
  `cmake/arm-none-eabi-toolchain.cmake` (note: ARM binary cross-compile verification requires
  installing `arm-none-eabi-gcc`), and integrator documentation (`docs/guides/apx_es.rst`); and
  retired `legacy/apx_es/` (removing `legacy/`).
* **Static Node & Dual-Mode Client (`apx_es/node.c`, `apx_es/client.c`, `facade/apx/static_node.h`)**:
  * Implement zero-heap `apx/static_node.h` facade with caller-bound static RAM storage and
    inline 5-file containers (`.apx`, `.out`, `.in`, `.cout`, `.cin`), compiling existing
    `example/static_nodes/` golden nodes (`SimpleClient`, `TempSensor`, `TempDisplay`,
    `RefProvider`, `RefConsumer`) unmodified.
  * Support both message-framed ingress (`apx_es_client_on_message()` for `bifrost-ipc`) and
    byte-stream ingress (`apx_es_client_on_rx_bytes()` with `NumHeader16` default / `NumHeader32`
    optional), plus two-phase AUTOSAR init (`InitBuffers` -> `Init` -> `Open` -> `Run`).
  * Add `apx_es/port/host_posix/`, `apx_es/port/autosar_os/` (Option 1 interrupt disable &
    Option 2 task-preemption lock templates), and `apx_es/port/baremetal/`.
* **Verification, Docs & Legacy Retirement**:
  * Add live multi-process `pytest` tests (`tests/test_apx_es.py`) running `apx_es` static nodes
    against `apx-server` and `apx-node --ndjson` (including pre-compressed + pre-signed nodes,
    Level 2 `.apxc` cache, `.cin`/`.cout`, server restarts, and 32-byte tiny-MTU stress) under
    `clang-asan` and `clang-tsan`.
  * Add `cmake/arm-none-eabi-toolchain.cmake` and verify Cortex-M0+ (`Arduino Zero`) and
    Cortex-M3 (`Arduino Due`) cross-compilation + Flash/RAM footprint reporting.
  * Document the complete APX-ES RTOS / AUTOSAR OS / IPC integrator guide in `docs/`.
  * Retire `legacy/apx_es/` (removing `legacy/`).

---

# Release v0.6.0 (Stable Release & Deferred Protocol Work)

The main focus of v0.6.0 is hardware/AUTOSAR OS validation of APX-ES (via `bifrost-ipc`,
Arduino Zero/Due + Segger J-Link + Raspberry Pi SPI, and Vector MICROSAR OS) along with deferred
specification conformance and protocol work.

## 1. APX-ES Hardware & AUTOSAR OS Validation (Phase 5)

* Validate `apx_es` with `bifrost-ipc` over multiplexed SPI between Raspberry Pi (`apx-server`)
  and Arduino Zero/Due (Cortex-M0+/M3 flashed via Segger J-Link).
* Validate the `apx_es/port/autosar_os/` integration template against Vector MICROSAR OS and fold
  any fixes or API refinements into `c-apx` (via `v0.5.6` if needed) prior to stable `v0.6.0`.

## 2. Implement Support for Unequal Dynamic-Array Capacities in Matching and Routing

* Implement IDL v1.3 capacity-aware dynamic-array matching (`B[n*]` -> `B[m*]` allowed when `m >= n`, rejected when `m < n`) rather than erasing capacities to `[*]` in normalized signatures (`apx_core/src/data_element.c`, `apx_core/src/port_signature_map.c`, `apx_core/src/port_signature_map_entry.c`).
* Update initial and live port routing (`apx_core/src/node_instance.c`) to translate across different maximum capacities, length-prefix widths (including capacities crossing the 255/256 boundary), and maximum-slot layouts (including nested records).
* Add unit and integration tests covering equal, oversized-receiver (valid), and undersized-receiver (rejected at matching) dynamic arrays.

## 3. Implement End-to-End Support for Queued Ports (`Q[n]`)

* Remove the current `APX_NOT_IMPLEMENTED_ERROR` rejection of definitions declaring queued ports, including when restoring compiled definitions from cache, once end-to-end queued port execution is implemented and tested.
* Implement VM serialization/deserialization queue handling (`apx_core/src/vm.c`, `apx_core/src/serializer.c`, `apx_core/src/deserializer.c`), proper queue initialization (`apx_core/src/node_manager.c`), and queued provide/require port routing (`apx_core/src/node_instance.c`) in conformance with APX IDL v1.3 and VM serialization rules.
* Add comprehensive unit and multi-node integration tests covering queue capacity limits, wrap/full behavior, initialization, and routing.

## 4. Implement `FileRevoke` File Unmapping and Node Teardown Lifecycle

* Implement full `FileRevoke` handling in `apx_core/src/file_manager.c` to unmap revoked remote files cleanly from the file map instead of leaving mappings behind (`APX_FILE_CREATE_ERROR` on re-publication).
* Implement safe node instance teardown, routing disconnection, and listener lifetime cleanup when a remote `.apx` or `.out` file is revoked.
* Add unit and integration tests covering `FileRevoke` followed by re-publication of the same file/address and active peer cleanup.

---

# Release v0.8.0 (Future Phase)

## 1. Event Stream Playback Engine (`apx-log replay`)

* Planned for the v0.7.x development phase as companion tooling for GUI log viewers and analyzers. The current [event logging design](docs/design/logging.rst) describes the capture format, not playback.
* **Playback Functionality:**
  * Connects to the operational APX endpoint (port `5000` / standard UNIX socket) as a standard multi-node client.
  * Processes the `.apxlog` snapshot through `SNAPSHOT_END`, reconstructs node definitions and data files, and applies include/exclude filters before publishing simulated nodes through the normal APX file APIs.
  * Replays recorded `.out` signal writes for selected nodes; recorded `.in` values are observations, not provider inputs. Ignores lifecycle events belonging only to excluded nodes.
  * Uses monotonic `timestamp_ns` timing deltas, with sequence order breaking timestamp ties:
    `target = playback_start + (event_time - first_replayed_time) / rate`
  * Reports `EVENTS_DROPPED`, unexplained sequence gaps, missing definitions, and writes to unknown files; does not present an incomplete capture as lossless.
  * Playback controls:
    * `--rate <float>`: Time scaling (e.g. `1.0` real-time, `2.0` 2x speed, `0.5` half speed).
    * `--loop`: Loop playback indefinitely.
    * `--exclude-node <name>` / `--include-nodes <names>`: Node filtering to simulate surrounding vehicle bus nodes while running real ECU node under test.
    * Consider an interactive single-step mode for inspecting individual events or time steps.

## 2. Shared Library Symbol Visibility and Windows DLL Export

Control symbol visibility in `libapx_core` shared library builds and enable Windows DLL support.

* **API Export Macro (`APX_API` / `DLL_PUBLIC`):**
  * Establish a standard export/import macro header (e.g. finalizing `DLL_PUBLIC` in `apx/types.h` or creating `apx/export.h`).
  * Linux/GCC/Clang: `__attribute__((visibility("default")))` when building the shared library.
  * Windows/MSVC: `__declspec(dllexport)` when compiling `apx_core` as a DLL, and `__declspec(dllimport)` when consumed by external applications/tests.
  * Set `DLL_LOCAL` to `__attribute__((visibility("hidden")))`.
* **Annotate Public Header APIs:**
  * Decorate all public API functions in `apx_core/include/apx/*.h` with the export macro.
  * Keep internal symbols (including bundled submodule functions from `adt`, `cutil`, `dtl_type`, `dtl_json`, and `msocket`) hidden within the shared library.
* **CMake Configuration:**
  * Uncomment `target_compile_options(apx_core PRIVATE -fvisibility=hidden)` in `CMakeLists.txt` for ELF/Linux builds.
  * Enable Windows DLL builds (`BUILD_SHARED_LIBS=ON`) once MSVC export definitions are in place.
