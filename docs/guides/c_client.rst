Writing an APX Client in C and C++
==================================

This guide walks through creating a dynamic APX client application in C99 or C++17 using
``apx_client_t`` from ``apx_core``. A dynamic APX client parses one or more APX IDL node
definitions at runtime, compiles them into compact bytecode programs executed by the APX Virtual
Machine, and exchanges signals with an :doc:`../apps/apx_server` daemon.

.. tip::

   Want compile-time typed C APIs with zero runtime parser/VM overhead (including AUTOSAR R23-11
   SWC workflows)? See :doc:`static_client_py_apx`.

Installing & Linking ``apx_core``
---------------------------------

You can consume ``apx_core`` as an installed standalone library, via ``add_subdirectory()`` /
``FetchContent``, or via ``pkg-config``.

Standalone Library Install
~~~~~~~~~~~~~~~~~~~~~~~~~~

Build and install only ``apx_core`` (static libraries by default; pass ``-DBUILD_SHARED_LIBS=ON``
on Linux for ``.so`` libraries):

.. code-block:: bash

   cmake -S . -B build-lib -GNinja -DCMAKE_BUILD_TYPE=Release \
     -DAPX_BUILD_APPS=OFF -DAPX_BUILD_SERVER=OFF -DAPX_BUILD_EXAMPLES=OFF \
     -DCMAKE_INSTALL_PREFIX=/usr/local
   cmake --build build-lib
   sudo cmake --install build-lib

CMake Consumer (``find_package`` or ``add_subdirectory``)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

All public client headers include ``extern "C"`` guards, so both C99 and C++17 targets link the
same ``apx::apx_core`` target:

.. code-block:: cmake

   cmake_minimum_required(VERSION 3.28)
   project(my_apx_client LANGUAGES C) # or CXX
   set(CMAKE_C_STANDARD 99)

   find_package(apx 0.5 REQUIRED)
   # Alternatively, embed c-apx directly:
   # add_subdirectory(third_party/c-apx)

   add_executable(my_client main.c)
   target_link_libraries(my_client PRIVATE apx::apx_core)

Non-CMake Linux Builds (``pkg-config``)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   cc -std=c99 main.c $(pkg-config --cflags --libs apx_core) -o my_client

Overview of Client Workflow
---------------------------

An APX client typically follows this lifecycle:

1. **Instantiate the client**: Allocate an ``apx_client_t`` via ``apx_client_new()``.
2. **Optional auto-reconnect**: Configure ``apx_client_reconnect_config_t`` if the client should
   automatically reconnect across server restarts.
3. **Register event listeners**: Attach callbacks for connection lifecycle, reconnect attempts,
   incoming require-port writes, ``.cin``/``.cout`` port connection counts, and server errors.
4. **Build or attach nodes**: Load APX IDL definitions from memory (``apx_client_build_node()``),
   from disk (``apx_client_build_node_from_file()``), or attach compiled static nodes
   (``apx_client_attach_static_node()``).
5. **Connect to server**: Call ``apx_client_connect()`` (or ``apx_client_connect_tls_endpoint()``)
   and optionally block until ready with ``apx_client_wait_connected()``.
6. **Exchange signals**: Read and write signals using the typed helpers (``bool``, integers,
   C-strings, byte arrays) or ``dtl_dv_t`` containers for composite records and arrays.
7. **Disconnect and cleanup**: Call ``apx_client_disconnect()`` and ``apx_client_delete()``.

Step-by-Step Implementation
---------------------------

1. Including Headers & Creating the Client
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Include the self-sufficient umbrella header ``apx/apx.h``:

.. code-block:: c

   #include "apx/apx.h"
   #include <stdio.h>
   #include <string.h>

   apx_client_t *client = apx_client_new();
   if (client == NULL)
   {
       /* Handle allocation failure */
   }

2. Implementing Event Listeners
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Client applications receive asynchronous notifications via ``apx_client_event_listener_t``:

.. list-table::
   :header-rows: 1
   :widths: 26 36 38

   * - Callback
     - Signature
     - Trigger Condition
   * - ``connected``
     - ``void (*)(void *arg, apx_client_connection_t *conn)``
     - Transport connected and APX greeting handshake accepted.
   * - ``disconnected``
     - ``void (*)(void *arg, apx_client_connection_t *conn)``
     - Server connection closed or lost (all ``.cin``/``.cout`` counts reset to ``0`` first).
   * - ``reconnecting``
     - ``void (*)(void *arg, uint32_t attempt, uint32_t delay_ms)``
     - Auto-reconnect is enabled and scheduling retry ``attempt`` after ``delay_ms``.
   * - ``require_port_write``
     - ``void (*)(void *arg, apx_port_instance_t *port, uint8_t const *data, apx_size_t size)``
     - Server routed updated signal data to a require-port on a dynamic node.
   * - ``provide_port_count_change``
     - ``void (*)(void *arg, apx_port_instance_t *port, apx_port_count_t count)``
     - Number of connected consumers (``.cout``) changed on a dynamic provide-port.
   * - ``require_port_count_change``
     - ``void (*)(void *arg, apx_port_instance_t *port, apx_port_count_t count)``
     - Number of connected providers (``.cin``) changed on a dynamic require-port.
   * - ``error_notify``
     - ``void (*)(void *arg, apx_client_connection_t *conn, apx_error_t error_code, char const *name)``
     - Server NACK, signature verification failure, or protocol error occurred.

Register the listener table with the client:

.. code-block:: c

   static void on_client_connected(void *arg, apx_client_connection_t *conn)
   {
       (void)arg;
       (void)conn;
       printf("[CLIENT] Connected to APX server\n");
   }

   static void on_client_disconnected(void *arg, apx_client_connection_t *conn)
   {
       (void)arg;
       (void)conn;
       printf("[CLIENT] Disconnected from APX server\n");
   }

   static void on_client_reconnecting(void *arg, uint32_t attempt, uint32_t delay_ms)
   {
       (void)arg;
       printf("[CLIENT] Reconnecting (attempt=%u, delay=%u ms)\n",
              (unsigned int)attempt, (unsigned int)delay_ms);
   }

   static void on_require_port_count_change(void *arg, apx_port_instance_t *port, apx_port_count_t count)
   {
       (void)arg;
       printf("[CLIENT] Providers for '%s' = %u\n",
              apx_port_instance_get_name(port), (unsigned int)count);
   }

   apx_client_event_listener_t listener;
   memset(&listener, 0, sizeof(listener));
   listener.arg = &app_ctx;
   listener.connected = on_client_connected;
   listener.disconnected = on_client_disconnected;
   listener.reconnecting = on_client_reconnecting;
   listener.require_port_write = on_require_port_write;
   listener.require_port_count_change = on_require_port_count_change;

   apx_client_register_event_listener(client, &listener);

.. note::

   Callbacks execute on internal worker threads without internal client locks held, so calling
   ``apx_client_read_port_data_*()``, ``apx_client_write_port_data_*()``, or
   ``apx_client_get_port_connection_count()`` from inside a callback is deadlock-free. Avoid long
   blocking operations inside callbacks.

3. Building Dynamic Nodes (Inline String or ``.apx`` File)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Build a node directly from an inline APX IDL v1.3 string:

.. code-block:: c

   char const *node_def =
       "APX/1.3\n"
       "N\"SimpleClient\"\n"
       "P\"IsVehicleMoving\"b:=false\n"
       "R\"VehicleSpeed\"S:=0\n";

   apx_error_t rc = apx_client_build_node(client, node_def);
   if (rc != APX_NO_ERROR)
   {
       fprintf(stderr, "Parse error on line %d: %s\n",
               (int)apx_client_get_error_line(client), apx_strerror(rc));
       apx_client_delete(client);
       return 1;
   }

Or load an ``.apx`` file from disk with ``apx_client_build_node_from_file()``. If an adjacent
64-byte ECDSA P-256 signature file exists (``<path>.sig`` or ``<stem>.sig``), it is attached
automatically:

.. code-block:: c

   apx_error_t rc = apx_client_build_node_from_file(client, "nodes/VehicleNode.apx");

Optional Definition Compression
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

Definition transfer is uncompressed by default. To enable zlib/miniz compression for subsequently
built nodes (requires RMFP 1.1):

.. code-block:: c

   #include "apx/compress.h"

   apx_error_t rc = apx_client_set_definition_compression(
       client, true, APX_COMPRESSION_DEFAULT_LEVEL);

The compression level may be ``APX_COMPRESSION_DEFAULT_LEVEL`` (``-1``, default level 6) or any
integer from ``0`` through ``9``. Signal data and initial-value buffers are never compressed.

4. Connecting, Waiting & Automatic Reconnect
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Unified Endpoint Connection
^^^^^^^^^^^^^^^^^^^^^^^^^^^

``apx_client_connect()`` automatically parses the transport from a single endpoint string:

* **UNIX domain socket** (Linux): ``"/tmp/apx.socket"``
* **IPv4 / hostname**: ``"127.0.0.1:5000"``, ``"localhost:5000"``, or ``"apx.local"`` (default TCP port ``5000``)
* **IPv6**: ``"[::1]:5000"`` or ``"::1"``
* **Linux VSOCK**: ``"vsock://2:5000"`` or ``"vsock://local:5000"`` (default VSOCK port ``5000``)

.. code-block:: c

   apx_error_t rc = apx_client_connect(client, "/tmp/apx.socket");
   if (rc != APX_NO_ERROR)
   {
       fprintf(stderr, "Connect failed: %s\n", apx_strerror(rc));
   }

For TLS / mTLS connections, use ``apx_client_connect_tls_endpoint()`` (default TLS port ``5020``):

.. code-block:: c

   apx_client_tls_config_t tls_cfg;
   memset(&tls_cfg, 0, sizeof(tls_cfg));
   tls_cfg.ca_file = "/etc/apx/ca.pem";
   tls_cfg.cert_file = "/etc/apx/client.pem";   /* optional (mTLS) */
   tls_cfg.key_file = "/etc/apx/client.key";    /* optional (mTLS) */
   tls_cfg.verify_peer = true;

   apx_error_t rc = apx_client_connect_tls_endpoint(client, "apx.example.com:5020", &tls_cfg);

Connection State & Blocking Wait
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

Query or wait for the active handshake without writing custom sleep/mutex loops:

.. code-block:: c

   if (apx_client_wait_connected(client, 3000u))
   {
       printf("Handshake complete (connected=%d)\n", apx_client_is_connected(client) ? 1 : 0);
   }

Automatic Reconnect with Exponential Backoff
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

Enable automatic reconnect before calling ``apx_client_connect()`` (or
``apx_client_connect_tls_endpoint()``):

.. code-block:: c

   apx_client_reconnect_config_t reconnect_cfg;
   apx_client_reconnect_config_init(&reconnect_cfg);
   /* Defaults:
    *   enabled               = true
    *   initial_delay_ms      = 500     (doubles on each failure)
    *   max_delay_ms          = 10000   (capped at 10 s; resets to 500 ms after connect)
    *   connect_timeout_ms    = 5000
    *   retry_initial_connect = true    (keeps retrying even if server is down at startup)
    *   max_attempts          = 0       (unlimited)
    *   jitter                = true    (+/- 20% randomized backoff)
    */
   apx_client_set_reconnect_config(client, &reconnect_cfg);

When the server disconnects or restarts:

1. All attached nodes (dynamic and static) have their ``.cin``/``.cout`` counts zeroed and
   port-count listeners notified for every port that dropped from ``> 0`` to ``0``.
2. The background reconnect worker retries with exponential backoff, firing ``reconnecting``
   before each retry delay.
3. Upon reconnect, all attached nodes and signal buffers are automatically re-published.
4. Calling ``apx_client_disconnect(client)`` or ``apx_client_delete(client)`` cancels any in-flight
   connect attempt or backoff sleep immediately.

5. Reading & Writing Signals (Typed Helpers & ``dtl_dv_t``)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

For common scalar, string, and byte-array ports, use the typed helpers directly without allocating
``dtl_sv_t`` wrappers:

.. code-block:: c

   apx_port_instance_t *speed_port =
       apx_client_get_port_instance_by_name(client, "SimpleClient", "VehicleSpeed");
   apx_port_instance_t *moving_port =
       apx_client_get_port_instance_by_name(client, "SimpleClient", "IsVehicleMoving");

   /* Read require-port (uint16) */
   uint16_t speed = 0u;
   if (apx_client_read_port_data_u16(client, speed_port, &speed) == APX_NO_ERROR)
   {
       /* Write provide-port (bool) */
       apx_client_write_port_data_bool(client, moving_port, speed > 0u);
   }

   /* Check whether a provider is currently connected (.cin > 0) */
   apx_port_count_t providers = apx_client_get_port_connection_count(client, speed_port);

Available typed helpers on ``apx_client_t``:

* **Booleans**: ``apx_client_read_port_data_bool()`` / ``apx_client_write_port_data_bool()``
* **Signed integers**: ``i8``, ``i16``, ``i32``, ``i64``
* **Unsigned integers**: ``u8``, ``u16``, ``u32``, ``u64``
* **Strings**: ``apx_client_read_port_data_cstr()`` / ``apx_client_write_port_data_cstr()``
* **Byte arrays**: ``apx_client_read_port_data_bytes()`` / ``apx_client_write_port_data_bytes()``
* **Composite records & arrays**: ``apx_client_read_port_data()`` / ``apx_client_write_port_data()``
  using ``dtl_dv_t`` (``dtl_hv_t`` / ``dtl_av_t`` / ``dtl_sv_t``).

Complete Example (``simple-client``)
------------------------------------

A complete, compiler-verified C99 example client lives at ``example/simple_client/src/main.c`` and
is built automatically with ``Debug`` and ``Release`` presets.

It uses ``apx/apx.h``, ``apx_client_connect()``, typed port helpers
(``apx_client_read_port_data_u16()`` / ``apx_client_write_port_data_bool()``), ``.cin``/``.cout``
callbacks, and optional ``--reconnect`` auto-reconnect:

.. literalinclude:: ../../example/simple_client/src/main.c
   :language: c

Building and Running ``simple-client``
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   # Build (Debug or Release)
   cmake --preset clang-debug && cmake --build --preset clang-debug

   # Terminal 1: start apx-server
   ./build/clang-debug/app/apx_server/apx-server example/config/server.json

   # Terminal 2: start simple-client (with auto-reconnect enabled)
   ./build/clang-debug/example/simple_client/simple-client --reconnect

   # Terminal 3: start a VehicleSpeed publisher and drive signal changes
   ./build/clang-debug/app/apx_node/apx-node example/nodes/unsigned_sender.apx
   ./build/clang-debug/app/apx_control/apx-control VehicleSpeed 50   # IsVehicleMoving -> true
   ./build/clang-debug/app/apx_control/apx-control VehicleSpeed 80   # unchanged, no transmit
   ./build/clang-debug/app/apx_control/apx-control VehicleSpeed 0    # IsVehicleMoving -> false
