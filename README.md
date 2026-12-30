# APX for C

This is the C implementation of [APX](https://apx.readthedocs.io).

Online documentation and API reference: **[c-apx.readthedocs.io](https://c-apx.readthedocs.io/)**

## v0.2.x (Stable)

All maintenance work for v0.2 is done on the [maintenance_0.2](https://github.com/cogu/c-apx/tree/maintenance_0.2) branch.
Latest release is [v0.2.9](https://github.com/cogu/c-apx/releases/tag/v0.2.9).

## v0.4.x (Stable)

`v0.4.x` is the current stable release of the rewritten implementation
(latest release: [v0.4.0](https://github.com/cogu/c-apx/releases/tag/v0.4.0))
and is only updated if patches are needed.

## v0.5.x (Development)

`v0.5.x` is the current development track on `master`, leading toward stable `v0.6.0`.
`v0.5.0` added hosted static APX node support to `apx_core`, reference pure-C99 static node
examples (`example/static_nodes/`), and APX IDL v1.3 boolean literal initializers (`true`/`false`).
`v0.5.1` adds unified client connect (`apx_client_connect()`), automatic reconnect, typed dynamic
port helpers, C++17 `extern "C"` headers (`apx/apx.h`), and standalone `apx_core` CMake /
`pkg-config` packaging. See the [backlog](Backlog.md) for planned work.

### APX Core Features

Based on APX IDL v1.3 and APX VM v2.1. Remaining conformance work is tracked in the [backlog](Backlog.md).

- Parser
- Bytecode compiler
- Virtual Machine
- Client

### APX Server Base Features

Reference implementation of the [APX server](https://c-apx.readthedocs.io/en/latest/apps/apx_server.html). It is highly configurable using a single JSON file.

**Optional features:**

- **Node definition caching**: A disk-backed Level 1 (`.apx` text) hit can skip definition transfer on reconnect; a Level 2 (`.apxc` compiled) hit can also skip parsing and compilation.
- **Compressed node definitions**: Dynamic clients can opt in to compressed definition transfer, with or without signatures.
- **Cryptographically signed APX node verification** (NIST P-256 with SHA-256):
  - Use the tool [`apx-sign`](https://c-apx.readthedocs.io/en/latest/apps/apx_sign.html) to create keys and sign your APX nodes.

### APX Server Extensions

Socket support, logging, and more are enabled in the APX server by adding compile-time extensions.
See the [Server Extensions documentation](https://c-apx.readthedocs.io/en/latest/extensions/index.html) for the full extension catalog, default settings, and configuration details.

## Dynamic vs. Static Clients

### Static Clients (hosted runtime supported)

Hosted static APX nodes are supported in `apx_core` via `apx/static_node.h` (see
`example/static_nodes/` for hand-written pure-C99 reference nodes covering scalars, records,
arrays, strings, `.cin`/`.cout` connection counts, and pre-compressed/pre-signed definitions).
Automated C code generation in [py-apx](https://github.com/cogu/py-apx) and a zero-heap APX-ES
runtime for small embedded targets are planned for v0.6.0.

### Dynamic Clients (supported)

Dynamic clients parse an APX definition file at runtime and build small bytecode programs (in-memory) which then execute through a virtual machine (VM). This method has more flexibility since it doesn't require C code to be generated or compiled as an intermediate step.
Dynamic clients are best used on Windows and Linux systems.

## Building with CMake

`c-apx` provides CMake support for both Windows (MSVC) and Linux (GCC and Clang).

### Build Targets and Modes

- **Applications**: Standard builds compile the core library (`apx_core`), enabled extensions, and the executable applications in `app/`:
  - [`apx-server`](https://c-apx.readthedocs.io/en/latest/apps/apx_server.html): The APX server daemon.
  - [`apx-node`](https://c-apx.readthedocs.io/en/latest/apps/apx_node.html): APX node application.
  - [`apx-control`](https://c-apx.readthedocs.io/en/latest/apps/apx_control.html): APX control application.
  - [`apx-mon`](https://c-apx.readthedocs.io/en/latest/apps/apx_mon.html): Interactive diagnostic and monitoring client.
  - [`apx-log`](https://c-apx.readthedocs.io/en/latest/apps/apx_log.html): Event stream recording and inspection utility.
  - [`apx-perf-test`](https://c-apx.readthedocs.io/en/latest/apps/apx_perf_test.html): Dedicated APX performance test.
  - [`apx-sign`](https://c-apx.readthedocs.io/en/latest/apps/apx_sign.html): Utility for signing APX nodes using ECDSA.

  Applications can be built in either `Debug` or `Release` configuration.

- **Unit Tests**: A dedicated unit test suite target `apx_unit` is available.
  - Enabled by setting `-DUNIT_TEST=ON` at CMake configure time.
  - Built specifically via `--target apx_unit` and executed with `ctest`.

### Linux CMake Presets (Clang + Ninja)

The presets use `cmake/clang-toolchain.cmake` to auto-detect Clang (`clang-22`, `clang-21`, or `clang`) and the matching `clang-tidy` version. Pass `-DAPX_CLANG_VERSION=21` (or `22`) to pin a specific major version.

```bash
# Run unit tests
cmake --preset clang-test && cmake --build --preset clang-test && ctest --preset clang-test

# Pin a specific Clang version (for example: Clang 21)
cmake --preset clang-test -DAPX_CLANG_VERSION=21

# Address and Undefined Behavior Sanitizers (ASan + UBSan)
# Note: This preset requires a preconfigured pytest virtual environment
cmake --preset clang-asan && cmake --build --preset clang-asan && ctest -V --preset clang-asan

# Thread Sanitizer (TSan)
# Note: This preset requires a preconfigured pytest virtual environment
cmake --preset clang-tsan && cmake --build --preset clang-tsan && ctest -V --preset clang-tsan

# Static Analysis
cmake --preset clang-tidy && cmake --build --preset clang-tidy

# Debug build
cmake --preset clang-debug && cmake --build --preset clang-debug

# Release build
cmake --preset clang-release && cmake --build --preset clang-release
```

### Installing on Linux

Libraries default to static archives (`BUILD_SHARED_LIBS=OFF`) for self-contained binaries
(pass `-DBUILD_SHARED_LIBS=ON` if you prefer shared `.so` libraries):

```bash
cmake --preset clang-release -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build --preset clang-release
sudo cmake --install build/clang-release

# Check installed version
apx-server --version
```

### Using `apx_core` as a Standalone C/C++ Client Library

To build and install only `apx_core` (without server, CLI apps, or examples):

```bash
cmake -S . -B build-lib -GNinja -DCMAKE_BUILD_TYPE=Release \
  -DAPX_BUILD_APPS=OFF -DAPX_BUILD_SERVER=OFF -DAPX_BUILD_EXAMPLES=OFF \
  -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build build-lib
sudo cmake --install build-lib
```

Then consume `apx::apx_core` from an external C or C++ CMake project:

```cmake
find_package(apx 0.5 REQUIRED)
add_executable(my_client main.c)
target_link_libraries(my_client PRIVATE apx::apx_core)
```

Or embed `c-apx` directly via `add_subdirectory` / `FetchContent` (server, apps, examples, and
install rules default to `OFF` when consumed as a subproject):

```cmake
add_subdirectory(third_party/c-apx)
target_link_libraries(my_client PRIVATE apx::apx_core)
```

For non-CMake Linux builds, `apx_core.pc` is installed under `${CMAKE_INSTALL_LIBDIR}/pkgconfig`:

```bash
cc -std=c99 main.c $(pkg-config --cflags --libs apx_core) -o my_client
```

### Windows CMake Presets (Visual Studio 2026)

Run these commands from an **x64 Native Tools Command Prompt** for Visual Studio.

```powershell
# Unit test build
cmake --preset msvc-test
cmake --build --preset msvc-test
ctest --preset msvc-test

# Debug build
cmake --preset msvc-debug
cmake --build --preset msvc-debug

# Release build
cmake --preset msvc-release
cmake --build --preset msvc-release

# Static analysis
cmake --preset msvc-analyze
cmake --build --preset msvc-analyze
```

### Manual CMake Workflow with Linux and GCC

```bash
cmake -S . -B build-test -GNinja -DUNIT_TEST=ON
cmake --build build-test
ctest --test-dir build-test --output-on-failure
```

### Running pytests (Linux Only)

See [tests/README.md](tests/README.md) for virtual environment setup.

Requires either `clang-debug` or `clang-release` presets to have been prebuilt.

```bash
pytest -v -n auto
```
