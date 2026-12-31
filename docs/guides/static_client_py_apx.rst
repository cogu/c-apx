Building Static APX Clients with ``py-apx`` and ``c-apx``
=========================================================

This end-to-end guide shows how to define an APX node in APX IDL v1.3, generate pure-C99 static
node sources with `py-apx <https://github.com/cogu/py-apx>`_ (``apx-gen``), and compile and run
your own standalone C or C++ APX client linked against ``c-apx`` (``apx::apx_core``).

Why Static APX Clients?
-----------------------

Unlike dynamic clients (which parse ``.apx`` text and compile VM bytecode at startup), static APX
clients generate all serialization, deserialization, and range/length validation directly into C99
source code at build time:

* **Compile-time type safety**: Strongly typed C functions (``ApxNode_Write_<Node>_<Port>()``,
  ``ApxNode_Read_<Node>_<Port>()``, and typed receive callbacks ``<Node>_<Port>_Cbk()``).
* **Symmetric endpoint validation**: Every write and read validates integer ranges, string lengths,
  UTF-8 encoding, and array bounds before committing or invoking callbacks.
* **No runtime parser, compiler, or VM**: Fast startup, minimal RAM footprint, and
  :math:`O(\log N)` ROM partition-table callback dispatch.
* **Native** ``.cin`` / ``.cout`` **awareness**: Built-in helpers tell your application whether a
  provider or consumer is actually connected, eliminating the classic bounce-back init-value
  ambiguity.
* **Build-time compression & signing**: ``apx-gen`` can embed pre-compressed zlib definitions,
  precomputed SHA-256 digests, and ECDSA P-256 signatures directly into ``const`` ROM arrays.

Prerequisites
-------------

1. **Install** ``c-apx`` (``apx_core`` library + ``apx-server``)
2. **Install** ``py-apx`` (Python 3.11+, ``py-apx >= 0.5.7``)

Step 1: Build and Install ``apx_core``
--------------------------------------

If you only want the client library on a developer workstation or target SDK:

.. code-block:: bash

   git clone --recursive https://github.com/cogu/c-apx.git
   cd c-apx

   cmake -S . -B build-lib -GNinja -DCMAKE_BUILD_TYPE=Release \
     -DAPX_BUILD_APPS=OFF -DAPX_BUILD_SERVER=OFF -DAPX_BUILD_EXAMPLES=OFF \
     -DCMAKE_INSTALL_PREFIX=/usr/local
   cmake --build build-lib
   sudo cmake --install build-lib

.. note::

   To also install ``apx-server``, ``apx-node``, ``apx-control``, and ``apx-sign`` for local
   testing, omit the ``-DAPX_BUILD_*=OFF`` flags:

   .. code-block:: bash

      cmake --preset clang-release -DCMAKE_INSTALL_PREFIX=/usr/local
      cmake --build --preset clang-release
      sudo cmake --install build/clang-release

On Windows (MSVC), run from an **x64 Native Tools Command Prompt** (``BUILD_SHARED_LIBS=OFF`` and
the ``miniz`` compression backend are selected automatically):

.. code-block:: powershell

   cmake -S . -B build-lib -DCMAKE_BUILD_TYPE=Release `
     -DAPX_BUILD_APPS=OFF -DAPX_BUILD_SERVER=OFF -DAPX_BUILD_EXAMPLES=OFF `
     -DCMAKE_INSTALL_PREFIX=C:\apx-sdk
   cmake --build build-lib --config Release
   cmake --install build-lib --config Release

Step 2: Install ``py-apx``
--------------------------

.. note::

   ``py-apx v0.5.x``, ``autosar v0.5.x``, and ``cfile v0.5.x`` are on the active development track
   leading toward the stable ``v0.6.0`` release and are **not** published on PyPI yet
   (``pip install py-apx`` currently installs the legacy ``v0.4.x`` release). Install them from
   GitHub instead.

Create a Python 3.11+ virtual environment and install ``cfile``, ``autosar``, and ``py-apx`` from
GitHub:

.. code-block:: bash

   python3 -m venv .venv
   # Linux / macOS:
   source .venv/bin/activate
   # Windows (PowerShell):
   # .venv\Scripts\Activate.ps1

   pip install "cfile @ git+https://github.com/cogu/cfile.git@v0.5.4"
   pip install "autosar @ git+https://github.com/cogu/autosar.git@v0.5.16"
   pip install "py-apx @ git+https://github.com/cogu/py-apx.git@v0.5.7"

   # Optional: required only for build-time ECDSA P-256 signing (--sign-key)
   pip install cryptography

*(If you prefer local checkouts, clone each repository at the matching tag and run
``pip install .`` in order: ``cfile``, ``autosar``, then ``py-apx``.)*

Verify that the ``py-apx`` CLI tools are available:

.. code-block:: bash

   apx-gen --version
   apx-size --version
   apx-transform --version

Step 3: Author an APX IDL v1.3 Node Definition
----------------------------------------------

Create a new project directory for your client:

.. code-block:: text

   my_vehicle_monitor/
   ├── CMakeLists.txt
   ├── apx/
   │   └── VehicleMonitor.apx
   ├── generated/        # populated by apx-gen
   └── src/
       └── main.c

Create ``apx/VehicleMonitor.apx``:

.. code-block:: text

   APX/1.3
   N"VehicleMonitor"
   T"VehicleSpeed_t"S(0,300)
   T"StatusText_t"A[32*]
   P"OverspeedWarning"b:=false
   P"StatusText"T["StatusText_t"]:=""
   R"VehicleSpeed"T["VehicleSpeed_t"]:=0

You can inspect the exact virtual-file sizes with ``apx-size`` before generating any code:

.. code-block:: bash

   apx-size apx/VehicleMonitor.apx

Example output:

.. code-block:: text

   VehicleMonitor.apx

   Definition
     Uncompressed(.apx):  175 bytes
     Compressed(.apx):    125 bytes (71%)

   Data
     Input(.in):            2 bytes
     Output(.out):         34 bytes

   Port count
     Input(.cin):           2 bytes (1 port)
     Output(.cout):         4 bytes (2 ports)

Step 4: Generate Static C Sources with ``apx-gen``
--------------------------------------------------

Run ``apx-gen`` to generate the node's C99 headers and implementation:

.. code-block:: bash

   apx-gen \
     --include-dir generated/include \
     --src-dir generated/src \
     --all-callbacks \
     apx/VehicleMonitor.apx

This creates four pure-C99 files (with ``extern "C"`` guards for C++ consumers):

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Generated File
     - Purpose
   * - ``generated/include/VehicleMonitor_Types.h``
     - Typedefs (``VehicleSpeed_t``), range constants, and string/record/array helper types.
   * - ``generated/include/ApxNode_VehicleMonitor.h``
     - Public node lifecycle (``ApxNode_Attach_VehicleMonitor`` / ``Detach``), ``.cin``/``.cout``
       queries, and typed ``Write`` / ``Read`` functions.
   * - ``generated/include/ApxNode_VehicleMonitor_Cbk.h``
     - Application callback prototypes that your code implements when callbacks are enabled.
   * - ``generated/src/ApxNode_VehicleMonitor.c``
     - Immutable ``apx_static_node_desc_t`` ROM descriptor, pack/unpack + validation routines, and
       :math:`O(\log N)` partition callback dispatcher.

Useful ``apx-gen`` Options
~~~~~~~~~~~~~~~~~~~~~~~~~~

* ``--all-callbacks`` vs. ``--callbacks config.json``: Enable callbacks for every port or choose
  per-port callbacks (omitting both creates a purely polled node with ``handlers == NULL``).
* ``--connection-count-api {per_port,node_wide,both,none}``: Select per-port helpers
  (``ApxNode_IsConnected_<Node>_<Port>()``), port-ID indexed queries, both, or none.
* ``--dyn-bytes-style {struct,pointer}``: Choose struct wrapper vs. ``(data, length)`` pointer API
  for top-level ``B[N*]`` dynamic byte arrays.
* ``--types-header Shared_Types.h``: Emit shared type definitions across multiple ``.apx`` files.
* ``--compress --sha256 --sign-key key.pem``: Embed pre-compressed, pre-hashed, and ECDSA P-256
  signed node definitions directly in ROM (see `Production Hardening: Compression & Signing`_).

Step 5: Implement Callbacks and ``src/main.c``
----------------------------------------------

Write ``src/main.c`` to attach ``VehicleMonitor``, configure automatic reconnect, connect via
``apx_client_connect()``, and implement the callbacks declared in
``ApxNode_VehicleMonitor_Cbk.h``:

.. code-block:: c

   #include "ApxNode_VehicleMonitor.h"
   #include "ApxNode_VehicleMonitor_Cbk.h"
   #include "apx/apx.h"
   #include "osmacro.h"
   #include <signal.h>
   #include <stdbool.h>
   #include <stdio.h>
   #include <string.h>

   static volatile sig_atomic_t m_stop = 0;

   static void on_signal(int signum)
   {
       (void)signum;
       m_stop = 1;
   }

   static void on_client_connected(void *arg, apx_client_connection_t *conn)
   {
       (void)arg;
       (void)conn;
       printf("[VehicleMonitor] Connected to APX server\n");
   }

   static void on_client_disconnected(void *arg, apx_client_connection_t *conn)
   {
       (void)arg;
       (void)conn;
       printf("[VehicleMonitor] Disconnected from APX server\n");
   }

   static void on_client_reconnecting(void *arg, uint32_t attempt, uint32_t delay_ms)
   {
       (void)arg;
       printf("[VehicleMonitor] Reconnecting (attempt=%u, delay=%u ms)\n",
              (unsigned int)attempt, (unsigned int)delay_ms);
   }

   /* Application callbacks declared in ApxNode_VehicleMonitor_Cbk.h */

   void VehicleMonitor_VehicleSpeed_Cbk(VehicleSpeed_t speed)
   {
       /* Ignore bounce-back init value when no provider is connected (.cin == 0) */
       if (!ApxNode_IsConnected_VehicleMonitor_VehicleSpeed())
       {
           return;
       }

       bool const overspeed = (speed > 120u);
       (void)ApxNode_Write_VehicleMonitor_OverspeedWarning(overspeed);
       (void)ApxNode_Write_VehicleMonitor_StatusText(overspeed ? "OVERSPEED" : "OK");
       printf("[VehicleMonitor] VehicleSpeed=%u -> OverspeedWarning=%s\n",
              (unsigned int)speed, overspeed ? "true" : "false");
   }

   void VehicleMonitor_OverspeedWarning_ConnectionCount_Cbk(apx_port_count_t count)
   {
       printf("[VehicleMonitor] OverspeedWarning consumers = %u\n", (unsigned int)count);
   }

   void VehicleMonitor_StatusText_ConnectionCount_Cbk(apx_port_count_t count)
   {
       printf("[VehicleMonitor] StatusText consumers = %u\n", (unsigned int)count);
   }

   void VehicleMonitor_VehicleSpeed_ConnectionCount_Cbk(apx_port_count_t count)
   {
       printf("[VehicleMonitor] VehicleSpeed providers = %u\n", (unsigned int)count);
   }

   void VehicleMonitor_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
   {
       fprintf(stderr, "[VehicleMonitor] Validation error on port %u: %s\n",
               (unsigned int)port_id, apx_strerror(error));
   }

   int main(int argc, char **argv)
   {
       char const *endpoint = (argc > 1) ? argv[1] : "/tmp/apx.socket";

       setvbuf(stdout, NULL, _IOLBF, 0);
       signal(SIGINT, on_signal);
       signal(SIGTERM, on_signal);

       apx_client_t *client = apx_client_new();
       if (client == NULL)
       {
           fprintf(stderr, "Failed to allocate apx_client_t\n");
           return 1;
       }

       /* Enable automatic reconnect (500 ms -> 10 s exponential backoff) */
       apx_client_reconnect_config_t reconnect_cfg;
       apx_client_reconnect_config_init(&reconnect_cfg);
       apx_client_set_reconnect_config(client, &reconnect_cfg);

       apx_client_event_listener_t listener;
       memset(&listener, 0, sizeof(listener));
       listener.connected = on_client_connected;
       listener.disconnected = on_client_disconnected;
       listener.reconnecting = on_client_reconnecting;
       apx_client_register_event_listener(client, &listener);

       apx_error_t rc = ApxNode_Attach_VehicleMonitor(client);
       if (rc != APX_NO_ERROR)
       {
           fprintf(stderr, "Failed to attach VehicleMonitor: %s\n", apx_strerror(rc));
           apx_client_delete(client);
           return 1;
       }

       rc = apx_client_connect(client, endpoint);
       if (rc != APX_NO_ERROR)
       {
           fprintf(stderr, "Failed to connect to '%s': %s\n", endpoint, apx_strerror(rc));
           ApxNode_Detach_VehicleMonitor();
           apx_client_delete(client);
           return 1;
       }

       while (!m_stop)
       {
           SLEEP(50);
       }

       apx_client_disconnect(client);
       ApxNode_Detach_VehicleMonitor();
       apx_client_delete(client);
       return 0;
   }

.. tip::

   Because both ``apx/apx.h`` and ``apx-gen``-generated headers wrap declarations in
   ``extern "C"``, you can compile ``main.cpp`` as C++17 while keeping ``ApxNode_VehicleMonitor.c``
   compiled as C99 — just declare the callback implementations in ``main.cpp`` with
   ``extern "C"``.

Step 6: Create ``CMakeLists.txt``
---------------------------------

Link your application against the installed ``apx::apx_core`` package:

.. code-block:: cmake

   cmake_minimum_required(VERSION 3.28)
   project(my_vehicle_monitor LANGUAGES C)

   set(CMAKE_C_STANDARD 99)
   set(CMAKE_C_STANDARD_REQUIRED ON)

   find_package(apx 0.5 REQUIRED)

   add_executable(vehicle-monitor
       src/main.c
       generated/src/ApxNode_VehicleMonitor.c
   )
   target_include_directories(vehicle-monitor PRIVATE
       generated/include
   )
   target_link_libraries(vehicle-monitor PRIVATE
       apx::apx_core
   )

Optional: Auto-Regenerate on ``.apx`` Changes
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

To keep generated sources automatically synchronized during builds, invoke ``apx-gen`` via
``add_custom_command()``:

.. code-block:: cmake

   find_program(APX_GEN_EXECUTABLE apx-gen REQUIRED)

   set(APX_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
   set(APX_GEN_SRC "${APX_GEN_DIR}/src/ApxNode_VehicleMonitor.c")
   set(APX_GEN_HDRS
       "${APX_GEN_DIR}/include/VehicleMonitor_Types.h"
       "${APX_GEN_DIR}/include/ApxNode_VehicleMonitor.h"
       "${APX_GEN_DIR}/include/ApxNode_VehicleMonitor_Cbk.h"
   )

   add_custom_command(
       OUTPUT "${APX_GEN_SRC}" ${APX_GEN_HDRS}
       COMMAND "${APX_GEN_EXECUTABLE}"
           --include-dir "${APX_GEN_DIR}/include"
           --src-dir "${APX_GEN_DIR}/src"
           --all-callbacks
           "${CMAKE_CURRENT_SOURCE_DIR}/apx/VehicleMonitor.apx"
       DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/apx/VehicleMonitor.apx"
       COMMENT "Generating static APX node VehicleMonitor"
       VERBATIM
   )

Alternative: ``pkg-config`` One-Liner (Linux)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   cc -std=c99 -Igenerated/include \
     src/main.c generated/src/ApxNode_VehicleMonitor.c \
     $(pkg-config --cflags --libs apx_core) \
     -o vehicle-monitor

Step 7: Build and Run End-to-End
--------------------------------

Build the out-of-tree project (pass ``-DCMAKE_PREFIX_PATH=<prefix>`` if you installed ``apx_core``
to a non-standard prefix):

.. code-block:: bash

   cmake -S . -B build -GNinja -DCMAKE_BUILD_TYPE=Release
   cmake --build build

Test live communication against ``apx-server``:

.. code-block:: bash

   # Terminal 1: start apx-server (no config file needed; listens on UNIX socket + TCP 5000)
   apx-server --socket-config '{"unix-file": "/tmp/apx.socket", "tcp-port": 5000}'

   # Terminal 2: start your static client (or connect over TCP: ./build/vehicle-monitor localhost:5000)
   ./build/vehicle-monitor /tmp/apx.socket

   # Terminal 3: run a matching dynamic sender node and drive VehicleSpeed
   cat <<'EOF' > SpeedSender.apx
   APX/1.3
   N"SpeedSender"
   P"VehicleSpeed"S(0,300):=0
   R"OverspeedWarning"b:=false
   R"StatusText"A[32*]:=""
   EOF
   apx-node SpeedSender.apx

   # Terminal 4: update signals via apx-control
   apx-control VehicleSpeed 80     # OverspeedWarning=false, StatusText="OK"
   apx-control VehicleSpeed 140    # OverspeedWarning=true,  StatusText="OVERSPEED"
   apx-control VehicleSpeed 400    # Out of range (0..300) -> rejected by endpoint validation

Try stopping and restarting ``apx-server`` in Terminal 1: ``vehicle-monitor`` logs its disconnect,
drops ``.cin``/``.cout`` counts to ``0``, retries with exponential backoff, and resumes signal
routing automatically once the server comes back online.

Production Hardening: Compression & Signing
-------------------------------------------

For production deployments where ``apx-server`` enforces ``"require-signed-nodes": true`` and
Level 2 binary definition caching (``.apxc``), you can compress, hash, and sign static nodes at
build time so no private key or runtime zlib/SHA-256 work is needed on the client:

.. code-block:: bash

   # 1. Generate an ECDSA P-256 keypair once
   apx-sign keygen -o keys/client

   # 2. Generate a pre-compressed, pre-signed static node
   apx-gen \
     --include-dir generated/include \
     --src-dir generated/src \
     --all-callbacks \
     --compress --sha256 --sign-key keys/client.key \
     apx/VehicleMonitor.apx

Configure ``apx-server`` with ``keys/client.pub`` in ``trusted-keys`` (see
:doc:`../apps/apx_server`). ``apx-server`` verifies the embedded ECDSA P-256 signature on first
connection and caches the compiled node in Level 2 (``.apxc``) for fast reconnects.

Importing AUTOSAR R23-11 Software Components
--------------------------------------------

``py-apx`` also integrates with the ``autosar`` Python package to convert AUTOSAR R23-11 software
components (SWCs) directly into APX IDL v1.3 nodes, which then feed into the exact same
``apx-gen`` and ``apx::apx_core`` build flow:

.. code-block:: python

   import apx
   from apx.generator import CallbackConfig, GeneratorConfig, NodeGenerator

   node = apx.import_autosar_swc(workspace, swc.ref())
   cfg = GeneratorConfig(
       include_dir="generated/include",
       src_dir="generated/src",
       callbacks=CallbackConfig.all(),
   )
   NodeGenerator(cfg).generate(node)

Reference Examples in ``c-apx``
-------------------------------

The ``c-apx`` repository includes six complete, tested reference static node examples under
``example/static_nodes/`` demonstrating every APX IDL v1.3 feature:

* ``example/static_nodes/simple_client/``: Minimal bidirectional client with ``.cin``/``.cout``
  and ``--reconnect``.
* ``example/static_nodes/reference_nodes/``: ``RefProvider`` (pre-compressed, ECDSA P-256 signed)
  and ``RefConsumer`` covering all integer widths, booleans, Latin-1/UTF-8 fixed & dynamic strings,
  fixed & dynamic arrays, nested records, arrays of records, and mixed callback + polled ports.
* ``example/static_nodes/dynamic_bytes/``: 1-byte (``B[128*]``), 2-byte (``B[4095*]``), and
  4-byte (``B[68000*]``) dynamic byte-array length prefixes.
* ``example/static_nodes/one_way_polled/``: Provide-only (``TempSensor``) and require-only
  (``TempDisplay``) purely polled nodes (``handlers == NULL``).
