API Reference
=============

The APX C library provides a modular API for embedding APX communication, virtual file management, bytecode execution, and server routing into C applications.

.. toctree::
   :maxdepth: 2

   apx_server
   apx_client
   apx_static_node
   apx_node
   apx_file_manager
   apx_vm
   apx_compiler
   apx_types
   apx_error
   apx_compress

Module Overview
---------------

.. list-table::
   :header-rows: 1
   :widths: 20 25 55

   * - Module
     - Header
     - Description
   * - :doc:`apx_server`
     - ``apx/server.h``
     - Server daemon managing client connections, signal routing, and extensions.
   * - :doc:`apx_client`
     - ``apx/client.h``
     - Client runtime managing node registration, server connection, reconnect, and signal exchange.
   * - :doc:`apx_static_node`
     - ``apx/static_node.h``
     - Hosted static APX node descriptor and runtime facade for ``py-apx``-generated C99 nodes.
   * - :doc:`apx_node`
     - ``apx/node.h``
     - Parse tree representation of an APX node, port definitions, and signal instances.
   * - :doc:`apx_file_manager`
     - ``apx/file_manager.h``
     - Remote File Protocol manager handling memory-mapped virtual file transfers.
   * - :doc:`apx_vm`
     - ``apx/vm.h``
     - Virtual machine executing bytecode programs to serialize/deserialize port data.
   * - :doc:`apx_compiler`
     - ``apx/compiler.h``
     - In-memory compiler generating bytecode programs from APX port signatures.
   * - :doc:`apx_types`
     - ``apx/types.h``
     - Core constants, port directions, handle identifiers, and shared types.
   * - :doc:`apx_error`
     - ``apx/error.h``
     - Standardized error codes and diagnostic error string translation.
   * - :doc:`apx_compress`
     - ``apx/compress.h``
     - Compression and bounded decompression codec (zlib and miniz backends).
