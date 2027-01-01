Embedded APX-ES Integrator Guide
================================

``apx_es`` (APX for Embedded Systems) is a standalone, strict C99, zero-heap, zero-OS client library
for microcontrollers and real-time operating systems (bare-metal ARM Cortex-M, AUTOSAR OS / Vector
MICROSAR OS, Amber OS, FreeRTOS, and multiplexed IPC transports such as ``bifrost-ipc``).

Unlike hosted ``apx_core`` (which bundles the APX IDL parser, bytecode compiler, APX VM, sockets,
and dynamic containers), ``libapx_es.a`` executes pre-generated static C99 nodes produced by
``py-apx`` (``apx-gen``) with:

* **Zero dynamic memory allocation** (verified automatically in CI by ``nm -u libapx_es.a``:
  no ``malloc``, ``calloc``, ``realloc``, ``free``, ``strdup``, ``printf``, ``pthread_*``, or
  ``__assert_fail``).
* **Drop-in compatibility with ``py-apx`` generated nodes**: the exact same unmodified
  ``ApxNode_<Name>.c`` / ``ApxNode_<Name>.h`` files compile and link against either hosted
  ``apx::apx_core`` or embedded ``apx::apx_es`` via ``apx_es/include/facade/apx/static_node.h``.
* **Full APX IDL v1.3 & RemoteFile v1.1 support**: ``.cin``/``.cout`` port connection counts,
  pre-compressed zlib-DEFLATE definitions in ROM (without runtime zlib), pre-signed ECDSA P-256
  definitions (without runtime cryptography), incremental TX fragmentation (``more_bit``) down to
  16-byte MTUs, and ``NACK`` handling.
* **Dual-mode transport & framing**: defaults to ``NumHeader16`` (``Message-Size: 16``), with
  optional ``NumHeader32`` and zero-overhead ``MESSAGE`` framing for IPC channel layers.

.. contents:: On this page
   :local:
   :depth: 2

Architecture & Framing Modes
----------------------------

``apx_es_client_t`` supports three framing modes via ``apx_es_client_config_t::framing_mode``:

.. list-table::
   :header-rows: 1
   :widths: 28 22 50

   * - Framing Mode
     - Ingress Function
     - Intended Use Case
   * - ``APX_ES_FRAMING_NUMHEADER16`` (default)
     - ``apx_es_client_on_rx_bytes()``
     - Byte-stream transports (UART, SPI byte stream, TCP/UNIX socket). Sends
       ``RMFP/1.1\nMessage-Size: 16\n\n`` and prefixes frames with 1- or 2-byte ``NumHeader16``
       (up to 32,895 bytes per frame) in-place with zero extra copies.
   * - ``APX_ES_FRAMING_NUMHEADER32``
     - ``apx_es_client_on_rx_bytes()``
     - Byte-stream transports requiring ``Message-Size: 32`` compatibility (1- or 4-byte
       ``NumHeader32``).
   * - ``APX_ES_FRAMING_MESSAGE``
     - ``apx_es_client_on_message()``
     - Message-framed IPC channels (such as ``bifrost-ipc`` over multiplexed SPI) where the
       underlying channel already frames complete RMFP messages. ``stream_rx_buf`` and
       ``stream_frame_buf`` may be ``NULL`` to save RAM.

.. note::

   ``apx-server`` natively negotiates both ``Message-Size: 16`` (``NumHeader16``) and
   ``Message-Size: 32`` (``NumHeader32``) on the same server instance.

Two-Phase Startup & Static Buffer Binding
-----------------------------------------

Embedded ECUs and AUTOSAR SWCs often read initial signal values or stage output signals during
startup **before** the underlying IPC, SPI, or socket link comes up. ``apx_es`` separates
initialization into two deterministic phases:

1. **Phase 1 — Static Init (before scheduler / transport open)**:

   * Initialize ``apx_es_client_t`` via ``apx_es_client_create(&client, &cfg)`` with caller-owned
     static buffers (``cmd_queue_buf``, ``tx_buf``, optional ``rx_buf``, and in byte-stream modes
     ``stream_rx_buf`` + ``stream_frame_buf``).
   * For each static node attached to that client (up to ``APX_ES_MAX_NODES`` per client), call
     ``apx_es_client_bind_node_storage(&client, &node_slot, &node_bufs)`` followed immediately by
     the generated ``ApxNode_Attach_<Name>((struct apx_client_tag *)&client)``.
   * Provide and require port buffers are populated with their ROM initial values immediately, so
     ``ApxNode_Read_<Name>_*`` and ``ApxNode_Write_<Name>_*`` are safe to call right away.

2. **Phase 2 — Link Open & Cooperative Run**:

   * When the transport / IPC channel becomes ready, call ``apx_es_client_on_open(&client)``.
   * Feed received data via ``apx_es_client_on_rx_bytes()`` (stream modes) or
     ``apx_es_client_on_message()`` (message mode).
   * Periodically invoke ``apx_es_client_run(&client)`` from your main superloop or cyclic RTOS
     runnable (e.g. ``ApxEs_MainFunction()``) to drain queued RMFP publishes, opens, and incremental
     TX fragments without blocking.
   * When the transport link drops, call ``apx_es_client_on_close(&client)``. All attached nodes
     reset their ``.cin``/``.cout`` port connection counts to ``0`` and notify application
     connection-count callbacks **outside** the critical-section lock.

Minimal Static Setup Example
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: c

   #include "ApxNode_SimpleClient.h"
   #include "apx_es/client.h"

   static apx_es_client_t m_client;
   static apx_es_node_t m_node;
   static uint8_t m_cmd_buf[16u * sizeof(apx_es_cmd_t)];
   static uint8_t m_tx_buf[256];
   static uint8_t m_rx_buf[256];
   static uint8_t m_stream_rx[512];
   static uint8_t m_stream_frame[256];

   static uint8_t m_out_buf[1];
   static uint8_t m_in_buf[2];
   static apx_port_count_t m_cout_buf[1];
   static apx_port_count_t m_cin_buf[1];

   apx_error_t ApxEs_Init(apx_es_transport_t transport, apx_es_lock_t lock)
   {
     apx_es_client_config_t cfg = {0};
     apx_es_node_buffers_t bufs = {0};
     apx_error_t err;

     cfg.cmd_queue_buf = m_cmd_buf;
     cfg.cmd_queue_capacity = 16u;
     cfg.tx_buf = m_tx_buf;
     cfg.tx_buf_size = sizeof(m_tx_buf);
     cfg.rx_buf = m_rx_buf;
     cfg.rx_buf_size = sizeof(m_rx_buf);
     cfg.stream_rx_buf = m_stream_rx;
     cfg.stream_rx_buf_size = sizeof(m_stream_rx);
     cfg.stream_frame_buf = m_stream_frame;
     cfg.stream_frame_buf_size = sizeof(m_stream_frame);
     cfg.transport = transport;
     cfg.lock = lock;
     cfg.framing_mode = APX_ES_FRAMING_NUMHEADER16;

     err = apx_es_client_create(&m_client, &cfg);
     if (err != APX_NO_ERROR)
     {
       return err;
     }

     bufs.provide_data = m_out_buf;
     bufs.provide_data_cap = sizeof(m_out_buf);
     bufs.require_data = m_in_buf;
     bufs.require_data_cap = sizeof(m_in_buf);
     bufs.provide_counts = m_cout_buf;
     bufs.provide_counts_cap = 1u;
     bufs.require_counts = m_cin_buf;
     bufs.require_counts_cap = 1u;

     err = apx_es_client_bind_node_storage(&m_client, &m_node, &bufs);
     if (err != APX_NO_ERROR)
     {
       return err;
     }
     return ApxNode_Attach_SimpleClient((struct apx_client_tag *)&m_client);
   }

RTOS, AUTOSAR OS & Tier-1 BSP Integration
-----------------------------------------

In multi-task or interrupt-driven environments, ``apx_es`` uses a caller-provided
``apx_es_lock_t`` critical-section vtable (``lock(arg)`` / ``unlock(arg)``) to guard shared port
data buffers (``.out`` / ``.in``), connection-count arrays (``.cout`` / ``.cin``), and the static
RMFP command ring buffer.

Critical-Section Options (AUTOSAR OS / Vector MICROSAR OS)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

See ``apx_es/port/autosar_os/apx_es_autosar_os_template.h`` for a ready-to-adapt reference header
covering both integration strategies:

* **Option 1 — ISR-Safe Critical Section (Safest)**:

  * **AUTOSAR OS**: ``SuspendAllInterrupts()`` / ``ResumeAllInterrupts()`` (nestable across
    Category 1 and Category 2 ISRs).
  * **Tier-1 BSP**: Your supplier Board Support Package critical-section hook (e.g.
    ``Bsp_EnterCritical()`` / ``Bsp_ExitCritical()``).
  * Allows application tasks **and** ISRs to safely invoke ``ApxNode_Read_*`` /
    ``ApxNode_Write_*``.

* **Option 2 — Task-Preemption Lock (Lower Interrupt Latency)**:

  * **AUTOSAR OS Resource**: ``GetResource(RES_SCHEDULER)`` / ``ReleaseResource(RES_SCHEDULER)``
    (or a dedicated ceiling-priority resource shared by all APX-using tasks).
  * **AUTOSAR BSW Schedule Manager**: ``SchM_Enter_ApxEs_*()`` / ``SchM_Exit_ApxEs_*()``.
  * Keeps hardware interrupts enabled, minimizing IRQ jitter. **Constraint**: ISRs must **never**
    call ``ApxNode_Read_*``, ``ApxNode_Write_*``, or touch the APX command queue.

Concurrency & Task/ISR Boundary Rules
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

1. **Single Communication Owner**: Call ``apx_es_client_on_open()``, ``apx_es_client_on_close()``,
   ``apx_es_client_on_rx_bytes()`` / ``apx_es_client_on_message()``, and ``apx_es_client_run()``
   from a **single** dedicated communication task (for example, a cyclic 5 ms or 10 ms
   ``ApxEs_MainFunction()`` runnable) or bare-metal main superloop. If bytes arrive in a DMA /
   UART / SPI ISR, copy them into a lock-protected ``adt_byte_ringbuf_t`` and drain them in the
   communication task.
2. **Thread-Safe Port APIs**: Application SWC tasks may freely call ``ApxNode_Write_*``,
   ``ApxNode_Read_*``, ``ApxNode_IsConnected_*``, and ``ApxNode_GetConnectionCount_*`` from any
   task context once ``apx_es_lock_t`` is configured.
3. **Lock-Free Callbacks**: ``apx_es_node_t`` **never** invokes generated port callbacks
   (``*_Cbk()``), connection-count callbacks (``*_ConnectionCount_Cbk()``), or read-error
   callbacks (``*_OnReadError_Cbk()``) while holding ``apx_es_lock_t``. Application callbacks may
   therefore call ``ApxNode_Write_*`` or ``ApxNode_Read_*`` without deadlocking.

Multi-Channel IPC Binding (``bifrost-ipc`` Pattern)
---------------------------------------------------

Because ``apx_es_client_t`` holds zero global state, an ECU can instantiate **one independent
``apx_es_client_t`` per multiplexed IPC channel** (for example, 16 logical channels over a single
SPI bus in ``bifrost-ipc``), attaching one or multiple static nodes to each channel:

* Configure ``cfg.framing_mode = APX_ES_FRAMING_MESSAGE`` when the IPC channel layer already
  frames messages on the wire.
* Wire the channel's TX query and transmit functions into ``cfg.transport.send_avail`` and
  ``cfg.transport.send``.
* Wire the channel's open, close, and message-received callbacks to ``apx_es_client_on_open()``,
  ``apx_es_client_on_close()``, and ``apx_es_client_on_message()``.
* Drive ``apx_es_client_run(&channel_client[ch])`` for each active channel from your cyclic
  communication task.

Bare-Metal ARM Cortex-M Cross-Compilation
-----------------------------------------

``apx_es`` includes:

* ``apx_es/port/baremetal/apx_es_platform_template.h`` — nestable Cortex-M ``PRIMASK`` interrupt
  save/restore critical section.
* ``cmake/arm-none-eabi-toolchain.cmake`` — standalone bare-metal CMake toolchain supporting
  Cortex-M0+ (Arduino Zero / ATSAMD21), Cortex-M3 (Arduino Due / ATSAM3X8E), Cortex-M4, and
  Cortex-M7 with ``-Os -ffunction-sections -fdata-sections``.

Cross-compiling standalone ``libapx_es.a`` (requiring ``arm-none-eabi-gcc`` in ``PATH``):

.. code-block:: bash

   # Arduino Zero (Cortex-M0+)
   cmake -S apx_es -B build/arm-m0plus -G Ninja \
       -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi-toolchain.cmake \
       -DAPX_ARM_CPU=cortex-m0plus
   cmake --build build/arm-m0plus
   arm-none-eabi-size --totals build/arm-m0plus/libapx_es.a

   # Arduino Due (Cortex-M3)
   cmake -S apx_es -B build/arm-m3 -G Ninja \
       -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi-toolchain.cmake \
       -DAPX_ARM_CPU=cortex-m3
   cmake --build build/arm-m3
   arm-none-eabi-size --totals build/arm-m3/libapx_es.a

Host POSIX Simulation & Verification
------------------------------------

``apx_es/port/host_posix/`` provides a POSIX ``pthread_mutex_t`` lock adapter and an
``msocket``-backed TCP/UNIX socket bridge (with optional ``--mtu <N>`` throttling) used to run
unmodified static nodes on ``libapx_es.a`` directly against a live ``apx-server`` and ``apx-node``
on Linux:

.. code-block:: bash

   # Run zero-heap APX-ES unit tests, wire-parity tests, and nm -u zero-heap gate
   cmake --preset clang-test && cmake --build --preset clang-test
   ctest --preset clang-test -L apx_es --output-on-failure

   # Run live multi-process APX-ES interop tests against apx-server
   cmake --preset clang-debug && cmake --build --preset clang-debug
   pytest -v tests/test_apx_es.py
