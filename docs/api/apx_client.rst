Client Connection and Lifecycle (apx_client)
============================================

The ``apx_client`` module provides the runtime client interface for connecting to an APX server,
managing dynamic and static nodes, handling automatic reconnects, and transferring signal data.
Client applications can include the self-sufficient umbrella header ``apx/apx.h`` (C99 and C++17
compatible).

Overview
--------

The client runtime encapsulates:

* Unified endpoint connection (``apx_client_connect()``, ``apx_client_connect_tls_endpoint()``)
  over UNIX domain sockets, IPv4/IPv6/hostnames, TLS/mTLS, and Linux VSOCK.
* Thread-safe connection state queries (``apx_client_is_connected()``,
  ``apx_client_wait_connected()``) and optional exponential-backoff auto-reconnect.
* Dynamic node compilation from memory or ``.apx`` files (with optional adjacent ``.sig`` loading)
  and static node attachment via ``apx_client_attach_static_node()``.
* Typed scalar, C-string, byte-array, and ``dtl_dv_t`` port read/write helpers plus ``.cin``/
  ``.cout`` port connection-count queries and listener callbacks.

API Reference
-------------

Data Types
~~~~~~~~~~

.. doxygentypedef:: apx_client_t
.. doxygenstruct:: apx_client_reconnect_config_tag
   :members:
.. doxygenstruct:: apx_client_tls_config_tag
   :members:
.. doxygenstruct:: apx_client_event_listener_tag
   :members:

Lifecycle Functions
~~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_client_create
.. doxygenfunction:: apx_client_destroy
.. doxygenfunction:: apx_client_new
.. doxygenfunction:: apx_client_delete

Connection & Reconnect Management
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_client_reconnect_config_init
.. doxygenfunction:: apx_client_set_reconnect_config
.. doxygenfunction:: apx_client_get_reconnect_config
.. doxygenfunction:: apx_client_is_connected
.. doxygenfunction:: apx_client_wait_connected
.. doxygenfunction:: apx_client_connect
.. doxygenfunction:: apx_client_connect_tls_endpoint
.. doxygenfunction:: apx_client_disconnect
.. doxygenfunction:: apx_client_register_event_listener
.. doxygenfunction:: apx_client_unregister_event_listener

Node Attachment & Manager Access
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_client_set_definition_compression
.. doxygenfunction:: apx_client_build_node
.. doxygenfunction:: apx_client_build_node_from_file
.. doxygenfunction:: apx_client_attach_static_node(apx_client_t *self, apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers, apx_node_instance_t **out_node)
.. doxygenfunction:: apx_client_get_last_attached_node
.. doxygenfunction:: apx_client_get_last_error
.. doxygenfunction:: apx_client_get_last_error_node
.. doxygenfunction:: apx_client_format_parse_error
.. doxygenfunction:: apx_client_get_file_manager
.. doxygenfunction:: apx_client_get_node_manager

Port Lookup & Connection Counts
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_client_get_port_instance_by_name
.. doxygenfunction:: apx_client_get_provide_port_instance_by_id
.. doxygenfunction:: apx_client_get_require_port_instance_by_id
.. doxygenfunction:: apx_client_get_port_connection_count

Port Data Write API
~~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_client_write_port_data
.. doxygenfunction:: apx_client_write_port_data_bool
.. doxygenfunction:: apx_client_write_port_data_i8
.. doxygenfunction:: apx_client_write_port_data_u8
.. doxygenfunction:: apx_client_write_port_data_i16
.. doxygenfunction:: apx_client_write_port_data_u16
.. doxygenfunction:: apx_client_write_port_data_i32
.. doxygenfunction:: apx_client_write_port_data_u32
.. doxygenfunction:: apx_client_write_port_data_i64
.. doxygenfunction:: apx_client_write_port_data_u64
.. doxygenfunction:: apx_client_write_port_data_cstr
.. doxygenfunction:: apx_client_write_port_data_bytes

Port Data Read API
~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_client_read_port_data
.. doxygenfunction:: apx_client_read_port_data_bool
.. doxygenfunction:: apx_client_read_port_data_i8
.. doxygenfunction:: apx_client_read_port_data_u8
.. doxygenfunction:: apx_client_read_port_data_i16
.. doxygenfunction:: apx_client_read_port_data_u16
.. doxygenfunction:: apx_client_read_port_data_i32
.. doxygenfunction:: apx_client_read_port_data_u32
.. doxygenfunction:: apx_client_read_port_data_i64
.. doxygenfunction:: apx_client_read_port_data_u64
.. doxygenfunction:: apx_client_read_port_data_cstr
.. doxygenfunction:: apx_client_read_port_data_bytes
