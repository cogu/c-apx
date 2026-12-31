Hosted Static APX Node Runtime (apx_static_node)
================================================

The ``apx_static_node`` module (``apx/static_node.h``) provides the hosted C99 runtime contract
used by hand-written and ``py-apx``-generated static APX nodes (``ApxNode_<Name>.c``).

See :doc:`../guides/static_client_py_apx` for an end-to-end tutorial on generating and building
static APX clients with ``py-apx`` and ``c-apx``.

Overview
--------

* Attaches immutable ROM node descriptors (``apx_static_node_desc_t``) directly to ``apx_client_t``
  without invoking the APX IDL parser, bytecode compiler, or Virtual Machine.
* Supports precomputed SHA-256 digests, pre-compressed zlib definitions, and pre-signed ECDSA P-256
  signatures directly in ``const`` byte arrays.
* Provides lock-free :math:`O(\log N)` ROM partition-table callback dispatch for incoming ``.in``
  updates and thread-safe ``.cin`` / ``.cout`` connection-count queries.

API Reference
-------------

Data Types
~~~~~~~~~~

.. doxygenstruct:: apx_static_node_desc_tag
   :members:
.. doxygenstruct:: apx_static_node_handlers_tag
   :members:

Validation & Partition Lookup
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_static_node_validate_desc
.. doxygenfunction:: apx_static_partition_find_u16
.. doxygenfunction:: apx_static_partition_find_u32

Construction & Client Attachment
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_node_instance_new_static

Thread-Safe Port Data Access
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_static_node_read_require_data
.. doxygenfunction:: apx_static_node_write_provide_data

Connection State & Port Connection Counts
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_static_node_is_connected
.. doxygenfunction:: apx_static_node_get_provide_port_connection_count
.. doxygenfunction:: apx_static_node_get_require_port_connection_count
