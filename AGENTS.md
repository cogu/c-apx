# Antigravity Workspace Guidelines & Context (`c-apx`)

Project context, architectural knowledge, coding conventions, and developer workflows for `c-apx`.

---

## 1. Project Overview

`c-apx` is the C reference implementation of [APX](https://github.com/cogu/apx) (AUTOSAR Port eXchange), a lightweight, low-latency streaming IPC and network middleware for automotive signals and embedded systems.

* **Current Development Track**: `v0.5.x` (`master`); current stable release is `v0.4.x`.
* **Language Standard**: Strict C99 (`set(CMAKE_C_STANDARD 99)`).
* **Role in APX Ecosystem**: Reference implementation of APX; implements both client runtimes and the only APX server daemon (`apx-server`). Other implementations (Python, C++) only implement client runtimes.
* **Specification Support**: Conforms to APX IDL v1.3 and APX VM v2.1.
* **Primary Platform**: Linux (POSIX, Clang, Ninja, UNIX domain sockets, TCP/IP).

## About versions

`c-apx` uses odd/even minor versioning:

* **Even minor versions** (`0.2.x`, `0.4.x`, `0.6.x`, `0.8.x`, ...) are **stable tracks**, updated
  only when patches are needed.
* **Odd minor versions** (`0.1.x`, `0.3.x`, `0.5.x`, `0.7.x`, `0.9.x`, ...) are **development tracks**,
  where active feature work happens leading toward the next stable release.

* `c-apx v0.5.x` is the active development track on `master` (similar to the earlier `v0.3.x` series),
  leading toward stable `v0.6.0`. Planned work is tracked in [Backlog.md](Backlog.md).
* `c-apx v0.4.x` is the current stable release and is only updated if patches are needed.
* `c-apx v0.2.9` (the `maintenance_0.2` branch) is an older stable track used in production. That
  version has many different users and we should be careful when making changes to it.

---

## 2. Repository Structure

```text
c-apx/
├── apx_core/        # Core APX protocol, IDL parser, compiler, VM, file manager, node cache
├── extension/       # Server extension architecture
│   ├── apx_socket_extension/    # TCP/IP and UNIX domain socket listeners
│   ├── apx_text_log_extension/  # Server text logging extension
│   └── apx_monitor_extension/   # Server runtime monitoring extension
├── app/             # Executable applications
│   ├── apx_server/     # APX server daemon
│   ├── apx_node/       # APX node runtime
│   ├── apx_control/    # Interactive CLI control utility
│   ├── apx_mon/        # Diagnostic and monitoring client (apx-mon)
│   └── apx_perf_test/  # Performance benchmarking tool
├── tests/           # Integration & end-to-end tests (pytest + process fixtures)
├── docs/            # Sphinx + Furo + Doxygen documentation
├── adt/             # Submodule: Abstract Data Types (arrays, hash tables, lists, strings)
├── bstr/            # Submodule: Bounded binary string utilities
├── cutil/           # Submodule: C utilities & CuTest testing framework
├── dtl_type/        # Submodule: Dynamic Type Library (dtl_sv_t, dtl_av_t, dtl_hv_t)
├── dtl_json/        # Submodule: JSON parser and serializer
├── msocket/         # Submodule: Socket abstraction layer (TCP, UNIX domain, worker threads)
├── cmake/           # CMake modules and configuration
└── CMakePresets.json # Presets for Clang, Ninja, sanitizers, and clang-tidy
```

---

## 3. Architecture & Core Concepts

1. **Remote File Protocol (RMFP)**:
   * Data exchange occurs via memory-mapped virtual files (`NodeName.apx` definition, `NodeName.out` output signals, `NodeName.in` input signals).
   * Managed by `apx_fileManager_t`, `apx_file_t`, and `apx_remotefile_t`.
2. **Bytecode Compilation & Virtual Machine (VM)**:
   * `apx_compiler_t` compiles APX type and data definitions into compact bytecode programs (`apx_program_t`).
   * `apx_vm_t` executes these bytecode programs to serialize and deserialize structured C data with zero code generation overhead.
3. **Data Types & Dynamic Structures**:
   * Standardized dynamic data containers (`dtl_sv_t`, `dtl_av_t`, `dtl_hv_t`) are used for configuration, schema inspection, and generic payload handling.
   * `adt` provides high-performance internal data structures (`adt_ary_t`, `adt_hash_t`, `adt_list_t`, `adt_rbfh_t`).
4. **Server & Extension Architecture**:
   * The APX server (`apx_server_t`) routes signal changes across connected client nodes.
   * Extensions register hooks into server lifecycles using `apx_serverExtension_t`.

---

## 4. Normative APX Specifications (`../apx`)

The official APX documentation and normative specification repository (`apx`) is checked out as a sibling directory at `../apx` relative to the `c-apx` workspace root:

Use the sibling checkout to read the specification source. When linking to APX from `c-apx` documentation, use the published [APX Documentation](https://apx.readthedocs.io/en/latest/) URLs instead of relative paths into `../apx`. For example, link to [RemoteFile v1.1 (Unreleased)](https://apx.readthedocs.io/en/latest/specifications/protocols/remotefile1_1.html), adding a section anchor when referring to a specific rule.

* **Specification Index**: `../apx/specifications/specifications.md`
* **Interface Definition Language (IDL)**: `../apx/specifications/idl/`
  * `idl.md` (Overview)
  * `apx_idl_12.md` (APX IDL v1.2)
  * `apx_idl_13.md` (APX IDL v1.3)
* **Virtual Machine & Serialization**: `../apx/specifications/vm/`
  * `vm.md` (Overview)
  * `vm2_0.md` (APX VM v2.0)
  * `vm2_1.md` (APX VM v2.1)
  * `serialization_rules.md` (Binary layout & padding rules)
* **Wire & Transport Protocols**: `../apx/specifications/protocols/`
  * `protocols.md` (Overview)
  * `numheader.md` (NumHeader16 / NumHeader32 framing)
  * `remotefile1_0.md` (RemoteFile v1.0)
  * `remotefile1_1.md` (RemoteFile v1.1, including signed files, NACK, and `FileStream`)
* **Internal Design**: [docs/design/index.rst](docs/design/index.rst) describes the current `c-apx` implementation, including component responsibilities, ownership, and invariants.

---

## 5. Mandatory Verification & Release Checks

> [!IMPORTANT]
> **ThreadSanitizer (TSan) is Mandatory**: `c-apx` is inherently multi-threaded (`msocket` background workers, mutexes, event loops). Never consider any code change complete or ready for merge without verifying both AddressSanitizer (`clang-asan`) **and** ThreadSanitizer (`clang-tsan`).

For general build instructions and platform presets, see [`README.md`](README.md).

### Release Checks (Quality Gate)

Before declaring any feature, bugfix, or refactoring complete (or preparing to merge to `master`), run the full verification matrix in order:

```bash
# 0. Code Formatting (clang-format)
git diff --name-only | grep -E '\.(c|h|cpp)$' | xargs -r clang-format --dry-run --Werror

# 1. C Unit Tests (CuTest / apx_unit)
cmake --preset clang-test && cmake --build --preset clang-test && ctest --preset clang-test

# 2. Address & Undefined Behavior Sanitizers (ASan + UBSan)
cmake --preset clang-asan && cmake --build --preset clang-asan && ctest --preset clang-asan

# 3. Thread Sanitizer (TSan) — MANDATORY (verifies zero data races & clean worker thread shutdown)
cmake --preset clang-tsan && cmake --build --preset clang-tsan && ctest --preset clang-tsan

# 4. Static Analysis (Clang-Tidy)
cmake --preset clang-tidy && cmake --build --preset clang-tidy

# 5. Integration & Multi-Process Tests (pytest)
cmake --preset clang-debug && cmake --build --preset clang-debug
pytest -v -n auto
```

All steps must pass with zero formatting violations, zero errors, zero sanitizer warnings, zero leaks, and zero data races.

---

## 6. Coding Standards & Conventions

### Code Formatting (clang-format)
* All C and C++ source and header files (`.c`, `.h`, `.cpp`) in the **top-level `c-apx` repository** must strictly adhere to the repository root [`.clang-format`](.clang-format).
* Automatically format modified top-level files using `clang-format -i <file>` or format uncommitted changes with `git clang-format`.
* Verify zero format violations using `clang-format --dry-run --Werror <files>`.

### Markdown Formatting
* Wrap prose lines in Markdown files (`.md`) to a maximum of **120 characters** per line.
* Exceptions are allowed where wrapping would break syntax or readability (for example, Markdown
  tables, fenced code blocks, and lines containing a single long URL).

### Commit Messages
* Use [Conventional Commits](https://www.conventionalcommits.org/) format:
  `<type>[(<scope>)]: <description>` (for example, `feat:`, `fix:`, `docs:`, `refactor:`,
  `test:`, `build:`, `style:`, `chore:`).
* Limit every line in commit messages (both the subject/title line and body lines) to a maximum
  of **80 characters**.

### Doxygen Documentation
* Keep Doxygen comments (`/** ... */`, `\param`, `\return`, `\note`, and member `/**< ... */`)
  up to date whenever adding or modifying functions, structs, fields, enums, typedefs, or macros
  in public headers under `apx_core/include/apx/*.h`.
* When adding new public APIs, expose them in the matching page under `docs/api/` and verify
  zero Doxygen/Sphinx warnings with `.venv/bin/sphinx-build -b html -W docs docs/_build/html`.

### C99 & Code Quality
* Write strict, portable C99.
* Always use `NULL` for null pointers; never use legacy `0` or `(type*) 0`.
* Keep headers self-contained and guarded with `#ifndef / #define / #endif`.

### Type & Struct Conventions
* **Struct Names**: All `struct` names must end with `_tag` (e.g., `struct apx_node_tag`, `struct apx_server_tag`).
* **Typedef Names**: The corresponding `typedef` for a struct must end with `_t` (e.g., `typedef struct apx_node_tag apx_node_t;`).
* **Forward Declarations in Headers**:
  * Only forward-declare the struct tag (`struct <name>_tag;`), never a forward `typedef` (e.g., do **not** write `typedef struct apx_node_tag apx_node_t;` as a forward declaration).
  * The `typedef` is defined **only** in the header or module where the struct itself is fully declared.
  * Struct members pointing to opaque or forward-declared structs in external headers should use the struct tag pointer (e.g., `struct apx_file_manager_tag *file_manager;`).
* **Usage in Source Files (`.c` / `.cpp`)**:
  * In source files where all required headers are included, **do not** use `struct <name>_tag` in the code.
  * Always use the typedef `<name>_t` instead (e.g., `apx_server_t *server`, `apx_node_t *node`, `apx_client_t *self`).

### Variable Naming Conventions
* **File-Scoped Variables (`static`)**: File-scoped variables declared using `static` must be prefixed with `m_` (e.g., `static volatile int m_running = 1;`).
* **Program-Scoped Variables (`extern`)**: Program-scoped variables intended to be accessed across compilation units using `extern` must be prefixed with `g_`.

### Callback Conventions
* **Callback Function Names**: Name callbacks with the pattern `on_<subject>_<event>` (e.g., `on_client_connected`, `on_client_disconnected`).
* **Callback Signatures**: Pass user context first (`void *arg`, `void *arg, void *socket, ...`).

### Memory Ownership & Allocation
* Structs generally follow the `_create()` / `_destroy()` (stack/struct) or `_new()` / `_delete()` (heap) lifecycle pattern.
* Code must maintain zero memory leaks.
* Use `cutil_memleak.h` / `-DLEAK_CHECK=ON` and AddressSanitizer (`clang-asan`) to verify leak-free execution.

### Concurrency & Thread Safety
* APX uses POSIX threads (`pthread`) and mutexes.
* **Deadlock Prevention Rule**: Never invoke registered user callbacks or event listeners while holding an internal mutex lock.
  * **Pattern**: Take mutex $\to$ copy listener function pointers / state snapshot into local variables $\to$ release mutex $\to$ invoke callback.

### Networking
* Use the `msocket` abstraction layer for all networking; do not invoke raw BSD socket APIs directly in application code.

---

## 7. Testing Practices

* **C Unit Tests**: Built with `cutest` (from `cutil`). Test suites live in `apx_core/test/`, `extension/*/test/`, and `app/*/test/`. Registered in `CMakeLists.txt` and built into `apx_unit`.
* **Integration Tests**: Written in Python using `pytest` under `tests/`. Uses process management fixtures in `tests/conftest.py` to test multi-process communication across `apx-server`, `apx-node`, and `apx-control`.

