# Static APX Node Examples (`example/static_nodes`)

Hand-written C99 static APX node implementations built on the `c-apx` hosted static-node runtime (`apx/static_node.h`).

Unlike dynamic APX clients (which parse `.apx` text, compile bytecode, and execute the APX VM at runtime), static nodes embed pre-computed port layouts, initial values, and typed C99 `ApxNode_Write_*` / `ApxNode_Read_*` / callback routines directly in compiled C code. They return `apx_error_t` directly, perform symmetric value/length/UTF-8 validation at the endpoints, and have no dependency on the APX parser, compiler, VM, DTL, or AUTOSAR headers.

These nodes also serve as the golden reference for future `py-apx` C99 static code generation.

## Overview of Included Nodes

| Node | Binary | Definition Format | Signing | Ports | Key Features Demonstrated |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **SimpleClient** | `static-simple-client` | Uncompressed `.rodata` text | Unsigned | 1 provide, 1 require | Minimal static counterpart to `example/simple_client`; on-change provide write; `.cin`/`.cout` connection-count awareness (ignores unprovided init bounce-back). |
| **RefProvider** | `static-ref-provider` | **Pre-compressed** zlib/DEFLATE bytes in `.rodata` (1741 -> 728 bytes; no raw `.apx` text in ROM) | **Pre-signed** (SHA-256 + ECDSA P-256) | 23 provide, 1 require | Full APX IDL v1.3 type coverage (including nested structs, records containing fixed/dynamic arrays, and fixed/dynamic arrays of records via compositional `pack_*` helpers); write-side range, length, and RFC-3629 UTF-8 validation; deterministic `padded_next` record layout; `.cout` subscription detection; optional `ConsumerAck` handshake. |
| **RefConsumer** | `static-ref-consumer` | **Uncompressed** `.rodata` text | **Pre-signed** (SHA-256 + ECDSA P-256) | 1 provide, 23 require | Mirror of `RefProvider`; O(log N) ROM partition offset dispatch mixing **21 callback ports** with **2 `NULL`/polled ports** (`OdometerKm`, `CanFrameIdBytes`); compositional `unpack_*` helpers for nested structs, records with array fields, and arrays of records; symmetric read/callback validation (`RefConsumer_OnReadError_Cbk`). |
| **DynBytes** | `static-dyn-bytes` | Uncompressed `.rodata` text | Unsigned | 3 provide, 3 require | Dynamic byte-array length-prefix widths (`B[128*]` 1-byte `uint8_t`, `B[4095*]` 2-byte LE `uint16_t` for UDS payloads, `B[68000*]` 4-byte LE `uint32_t`); 32-bit ROM partition offset table (`> 64 KiB`); `NULL` zero-filled init data; zero-copy `Rqst` -> `Rsp` callbacks. |
| **TempSensor** | `static-temp-sensor` | Uncompressed `.rodata` text | Unsigned | 1 provide, 0 require | Minimal provide-only, purely polled (`handlers == NULL`, no `_Cbk.h`) static node; `NULL` zero-filled init data; `.cout` polling before publishing. |
| **TempDisplay** | `static-temp-display` | Uncompressed `.rodata` text | Unsigned | 0 provide, 1 require | Minimal require-only, purely polled (`handlers == NULL`, `require_port_offsets_* == NULL`, no `_Cbk.h`) static node; `NULL` zero-filled init data; `.cin` + `ApxNode_Read_*` polling with range validation. |

## Directory Structure

```text
example/static_nodes/
├── simple_client/
│   ├── SimpleClient.apx          # Minimal 2-port APX IDL v1.3 definition
│   ├── include/                  # Generated-style public API, types, and callback headers
│   └── src/
│       ├── ApxNode_SimpleClient.c
│       └── main.c                # Standalone client executable (static-simple-client)
├── reference_nodes/
│   ├── RefProvider.apx           # 24-port provider APX IDL v1.3 definition
│   ├── RefConsumer.apx           # 24-port mirror consumer APX IDL v1.3 definition
│   ├── include/                  # Shared RefNodes_Types.h plus per-node API & callback headers
│   └── src/
│       ├── ApxNode_RefProvider.c # Pre-compressed + pre-signed provider static node
│       ├── ApxNode_RefConsumer.c # Uncompressed + pre-signed consumer static node
│       ├── provider_main.c       # Standalone provider executable (static-ref-provider)
│       └── consumer_main.c       # Standalone consumer executable (static-ref-consumer)
├── dynamic_bytes/
│   ├── DynBytes.apx              # 6-port dynamic byte-array APX IDL v1.3 definition
│   ├── include/                  # Capacity constants, public API, and zero-copy callbacks
│   └── src/
│       ├── ApxNode_DynBytes.c    # 1-, 2-, and 4-byte length prefixes + 32-bit offset table
│       └── main.c                # Standalone echo executable (static-dyn-bytes)
├── one_way_polled/
│   ├── TempSensor.apx            # 1-port provide-only APX IDL v1.3 definition
│   ├── TempDisplay.apx           # 1-port require-only APX IDL v1.3 definition
│   ├── include/                  # Polled-only public API headers (no _Cbk.h)
│   └── src/
│       ├── ApxNode_TempSensor.c  # Provide-only static node (handlers == NULL)
│       ├── ApxNode_TempDisplay.c # Require-only static node (handlers == NULL)
│       ├── sensor_main.c         # Standalone sensor executable (static-temp-sensor)
│       └── display_main.c        # Standalone display executable (static-temp-display)
└── test/
    ├── testsuite_reference_static_nodes.c  # C unit tests for SimpleClient/RefProvider/RefConsumer
    ├── testsuite_dyn_bytes_static_node.c   # C unit tests for DynBytes (1/2/4-byte prefixes)
    └── testsuite_one_way_static_nodes.c    # C unit tests for TempSensor/TempDisplay (handlers == NULL)
```

## Reference Node Details (`RefProvider` & `RefConsumer`)

Together, `RefProvider` and `RefConsumer` form a bidirectional pair that exercises the full v0.5.0 static node feature set:

- **APX IDL v1.3 Type Matrix (23 data ports + `ConsumerAck`)**:
  - Bounded signed and unsigned scalars: `c` (`int8_t`), `C` with value table (`uint8_t`), `s` (`int16_t`), `S` (`uint16_t`), `l` (`int32_t`), `L` (`uint32_t`), `q` (`int64_t`), `Q` (`uint64_t`).
  - Booleans and raw bytes: `b` (`bool`), `B` (`uint8_t`), fixed byte array `B[4]`, dynamic byte array `B[8*]`.
  - Strings: fixed ASCII `a[8]`, fixed UTF-8 `A[12]`, dynamic ASCII `a[10*]`, dynamic UTF-8 `A[16*]`.
  - Numeric arrays: fixed `S(0,5000)[4]`, dynamic `s(-500,500)[6*]`.
  - Record with dynamic string field: `DiagEvent_t` (`{"Code"S(0,9999)"Label"A[8*]"Severity"C(0,3)"Active"b}`) using deterministic `padded_next` field offsets.
  - Nested record (struct inside struct): `VehiclePosition_t` (`{"Coord"T["Coord2D_t"]"Heading"S(0,3599)}`) containing `Coord2D_t` (`{"X"s(-1000,1000)"Y"s(-1000,1000)}`), demonstrating compositional per-type `pack_*` / `unpack_*` helpers with single-level `->` field access and inner-to-outer range validation.
  - Record containing fixed & dynamic array fields: `SensorFrame_t` (`{"Header"B[4]"Readings"s(-500,500)[3]"Payload"T["PayloadBlob_t"]"Seq"C}`), exercising wrapper-struct dynamic fields (`PayloadBlob_t`) inside records and deterministic `padded_next` offset for `Seq` after a non-string dynamic field.
  - Fixed array of records (`RECORD[N]`): `WaypointList_t` (`T["Coord2D_t"][4]`), looping compositional `pack_Coord2D_t` / `unpack_Coord2D_t`.
  - Dynamic array of records (`RECORD[N*]`): `DiagLog_t` (`T["DiagEvent_t"][4*]`), looping compositional `pack_DiagEvent_t` / `unpack_DiagEvent_t` at uniform 13-byte `padded_next` stride.
- **Definition Storage & Signatures**:
  - `RefProvider` stores only the zlib-compressed definition bytes (`m_compressed_definition`) alongside its precomputed SHA-256 digest and ECDSA P-256 signature (signed with `tests/certs/client_key.pem` via `apx-sign`), demonstrating how ROM-constrained targets avoid embedding uncompressed IDL text.
  - `RefConsumer` embeds the plain uncompressed definition string (`m_definition_text`) alongside its precomputed SHA-256 digest and ECDSA P-256 signature, demonstrating uncompressed signed registration.
- **Mixed Callback & Polled Dispatch (`RefConsumer`)**:
  - `RefConsumer` supplies a contiguous ROM offset table (`m_require_port_offsets`) and a per-port dispatch table (`m_require_port_dispatch`) with 21 typed callbacks and 2 `NULL` entries (`OdometerKm` and `CanFrameIdBytes`).
  - `consumer_main.c` receives the 21 callback ports reactively, reads the 2 polled ports via `ApxNode_Read_RefConsumer_OdometerKm()` and `ApxNode_Read_RefConsumer_CanFrameIdBytes()`, and writes `ConsumerAck` back to `RefProvider`.
- **Symmetric Endpoint Validation**:
  - Both write functions (`RefProvider`) and unpack/read/callback paths (`RefConsumer`) enforce scalar limits (`APX_VALUE_RANGE_ERROR`), dynamic/string lengths (`APX_VALUE_LENGTH_ERROR`), and RFC-3629 UTF-8 validity (`APX_VALUE_CONVERSION_ERROR`).
  - If invalid wire bytes arrive on a require port, `RefConsumer` invokes `RefConsumer_OnReadError_Cbk(port_id, error_code)` instead of delivering corrupt data to the port callback.

## Building

All example executables are built automatically with `Debug` and `Release` builds (and are excluded from `cmake --install`):

```bash
cmake --preset clang-debug && cmake --build --preset clang-debug
```

Binaries are created at:

- `build/clang-debug/example/static_nodes/simple_client/static-simple-client`
- `build/clang-debug/example/static_nodes/reference_nodes/static-ref-provider`
- `build/clang-debug/example/static_nodes/reference_nodes/static-ref-consumer`
- `build/clang-debug/example/static_nodes/dynamic_bytes/static-dyn-bytes`
- `build/clang-debug/example/static_nodes/one_way_polled/static-temp-sensor`
- `build/clang-debug/example/static_nodes/one_way_polled/static-temp-display`

## Running

### Minimal Client (`static-simple-client`)

1. Start `apx-server`:

   ```bash
   ./build/clang-debug/app/apx_server/apx-server example/config/server.json
   ```

2. Start `static-simple-client` (defaults to `/tmp/apx.socket` on Linux or `127.0.0.1:5000` on Windows):

   ```bash
   ./build/clang-debug/example/static_nodes/simple_client/static-simple-client
   ```

3. Connect a sender (e.g., `example/nodes/unsigned_sender.apx`) and send `VehicleSpeed` updates with `apx-control` just like `example/simple_client`.

### Reference Provider & Consumer (`static-ref-provider` + `static-ref-consumer`)

1. Start `apx-server` (use a server config with `tests/certs/ca_cert.pem` if testing strict signature verification, or the default `example/config/server.json`):

   ```bash
   ./build/clang-debug/app/apx_server/apx-server example/config/server.json
   ```

2. Start the consumer in one terminal:

   ```bash
   ./build/clang-debug/example/static_nodes/reference_nodes/static-ref-consumer -c /tmp/apx.socket
   ```

3. Start the provider in another terminal (`--wait-ack` publishes the full 23-port test vector once the consumer subscribes and exits after receiving `ConsumerAck`):

   ```bash
   ./build/clang-debug/example/static_nodes/reference_nodes/static-ref-provider -c /tmp/apx.socket --wait-ack
   ```

## Automated Tests

- **C Unit Tests (`apx_unit`)**: `example/static_nodes/test/testsuite_reference_static_nodes.c`, `example/static_nodes/test/testsuite_dyn_bytes_static_node.c`, and `example/static_nodes/test/testsuite_one_way_static_nodes.c` test symmetric validation error codes, 16-bit and 32-bit partition dispatch, 1-/2-/4-byte dynamic array length prefixes, `handlers == NULL` one-way polled nodes, and byte-for-byte wire parity between static C99 serialization and the dynamic APX VM.
- **End-to-End Integration Tests (`pytest`)**: `tests/test_static_nodes.py` exercises `static-simple-client`, `static-ref-provider`, `static-ref-consumer`, `static-dyn-bytes`, `static-temp-sensor`, and `static-temp-display` against `apx-server` (including strict ECDSA signature verification, compressed definition upload, Level 2 binary cache reuse, one-way polled routing, and bidirectional static <-> dynamic interop with `apx-node`).
