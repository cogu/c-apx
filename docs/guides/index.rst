Developer Guides
================

These guides explain how to build software using the ``c-apx`` C library, from embedding client runtimes and handling signal events to instrumenting servers and writing custom server extensions.

.. toctree::
   :maxdepth: 2

   c_client
   static_client_py_apx
   apx_es
   server_programming

Guides Overview
---------------

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Guide
     - Description
   * - :doc:`c_client`
     - How to write a dynamic APX client in C or C++: standalone ``apx::apx_core`` installation, ``apx/apx.h``, unified ``apx_client_connect()``, auto-reconnect, typed port helpers, and ``.cin``/``.cout`` port counts.
   * - :doc:`static_client_py_apx`
     - End-to-end guide to generating static C99 APX nodes with ``py-apx`` (``apx-gen``), linking against standalone ``c-apx`` (CMake / ``pkg-config``), handling ``.cin``/``.cout``, build-time signing & compression, and AUTOSAR R23-11 SWCs.
   * - :doc:`apx_es`
     - Zero-heap, zero-OS embedded ``apx_es`` integrator guide: ``NumHeader16`` / ``MESSAGE`` framing, two-phase AUTOSAR startup, AUTOSAR OS / Tier-1 BSP critical sections, ``bifrost-ipc`` multi-channel binding, and ARM Cortex-M cross-compilation.
   * - :doc:`server_programming`
     - How to program the APX server in C: server lifecycle, registering server and connection event listeners (``new_connection``, ``file_published``, logging), and authoring custom server extensions.
