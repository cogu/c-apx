Server Monitor Internal Design
==============================

The monitor extension gives ``apx-mon`` and ``apx-log`` a dedicated listener,
separate from the operational listener used by signal clients. It uses
configured UNIX-domain or TCP endpoints and marks accepted connections as
monitor connections. TCP can use TLS with client certificate verification.
See :doc:`../extensions/monitor` for setup and :doc:`logging` for event capture.

Session and Channels
--------------------

Each monitor connection has a session with a diagnostic dispatcher and an
event streamer. The dispatcher owns the session's query snapshots, temporary
files, and subscriptions. The streamer owns the session's event queue and
file IDs. Disconnect destroys the session and releases both sets of state.

After the RemoteFile v1.1 handshake, the server publishes three files:

* ``apx.diag.v1.response`` for replies, opened by the diagnostic client.
* ``apx.diag.v1.notify`` for port notifications, opened by the diagnostic client.
* ``server.log`` for event capture, opened by a recorder to start logging.

The diagnostic client publishes ``apx.diag.v1.request``, which the server
opens. Requests and replies need both directions open. Notifications are
sent only while the notification channel is open. None of the diagnostic
channels requires a ``server.log`` subscription.

Each channel uses `RemoteFile v1.1 FileStream
<https://apx.readthedocs.io/en/latest/specifications/protocols/remotefile1_1.html#stream-files-filestream>`_
for open negotiation, flow control, and fragment reassembly. One complete
logical write carries one message. The names select the application protocol
version and the envelope; there is no additional message-length prefix.

Diagnostic Message Format
-------------------------

The envelopes below are packed in field order without padding. Multi-byte
integers are little-endian. A ``String16`` consists of a 16-bit byte length
and that many bytes, without a terminating NUL.

.. list-table::
   :header-rows: 1
   :widths: 18 12 70

   * - Channel
     - Header size
     - Fields in order
   * - Request
     - 8 bytes
     - ``u32 request_id``, ``u16 opcode``, ``u16 flags``
   * - Response
     - 12 bytes
     - ``u32 request_id``, ``u16 opcode``, ``u16 flags``, ``u32 status``
   * - Notification
     - 24 bytes
     - ``u32 subscription_id``, ``u16 event_type``, ``u16 flags``,
       ``u64 sequence``, ``u64 timestamp_ns``

The remaining bytes are the payload. The response echoes the nonzero request
ID and opcode and sets flags to zero. Status zero means success; other
values are :doc:`APX error codes <../api/apx_error>` and the response has no
payload. The dispatcher ignores incomplete request envelopes and zero
request IDs without sending a response. An unknown opcode returns
``APX_UNSUPPORTED_ERROR``.

Set request flags to zero unless specified otherwise. Reserved fields in
the layouts below are zero.
Notification sequence numbers are session-local and start at zero; their
timestamps are monotonic server uptime in nanoseconds.

Request and Response Payloads
-----------------------------

The layouts below are in wire order and exclude the message envelopes.

Server Information
~~~~~~~~~~~~~~~~~~

``GET_SERVER_INFO`` (``0x0001``) takes no payload. Its response is
``u16 protocol_minor`` (currently zero), ``u16 reserved``,
``u64 server_start_unix_ns``, ``u64 uptime_ns``, ``u32 connection_count``,
``u32 node_count``, ``u32 route_count``, and ``String16 server_version``.
The start time is the wall-clock anchor for the monotonic uptime and
notification timestamps.

Paged Lists
~~~~~~~~~~~

Each list request has a 16-byte payload:
``u64 snapshot_id``, ``u32 cursor``, ``u16 max_items``, and a ``u16`` reserved
field. Start with a zero snapshot ID and cursor. For subsequent pages of the
same opcode and session, use the returned snapshot ID and next cursor.
An unknown or mismatched snapshot ID returns ``APX_NOT_FOUND_ERROR``.
Use a positive ``max_items`` small enough for a response to fit the
negotiated block size; zero requests all remaining rows.

The response begins with ``u64 snapshot_id``, ``u32 next_cursor``,
``u16 count``, and a zero ``u16`` reserved field, followed by ``count`` rows.
``next_cursor = 0xFFFFFFFF`` marks the end. Each list snapshot covers one
query, not a transaction spanning different opcodes.

.. list-table::
   :header-rows: 1
   :widths: 15 26 59

   * - Opcode
     - Request
     - Row layout
   * - ``0x0002``
     - ``LIST_CONNECTIONS``
     - ``u32 connection_id``, ``u8 connection_type``, ``u8 connection_state``,
       ``u16 reserved``, ``u64 connected_at_ns``, ``String16 tag``,
       ``String16 endpoint``. The current server writes zero for
       ``connected_at_ns`` and an empty endpoint.
   * - ``0x0003``
     - ``LIST_NODES``
     - ``u32 node_id``, ``u32 connection_id``, ``u32 provide_port_count``,
       ``u32 require_port_count``, ``String16 node_name``.
   * - ``0x0004``
     - ``LIST_ROUTES``
     - ``u32 provide_node_id``, ``u32 provide_port_id``,
       ``u32 require_node_id``, ``u32 require_port_id``, ``String16 port_name``.
   * - ``0x0005``
     - ``LIST_UNCONNECTED_PORTS``
     - ``u32 node_id``, ``u32 port_id``, ``u8 direction`` (0: require,
       1: provide), ``u8 reason`` (0: no provider, 1: no consumer,
       2: shadowed), ``u16 reserved``, ``String16 port_name``.
   * - ``0x0008``
     - ``LIST_MULTI_PROVIDERS``
     - ``u32 node_id``, ``u32 port_id``, ``u8 status`` (0: shadowed,
       1: active), three reserved zero bytes, ``String16 port_name``.

Connection types are 0 (default), 1 (monitor), and 2 (event). Connection
states are 0 (created), 1 (connecting), 2 (accepted), and 3 (closed).
``LIST_ROUTES`` returns one row per active provider-to-requirer route.
``LIST_MULTI_PROVIDERS`` returns the providers for signatures with multiple
candidates, even if no require port is connected.

Node Definition and Data Files
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

``GET_NODE_DEFINITION`` (``0x0006``) and ``SNAPSHOT_NODE_DATA`` (``0x0007``)
both take a single ``String16`` node selector: ``NodeName`` or
``<decimal_connection_id>:NodeName``. An unqualified selector matching
multiple nodes returns ``APX_AMBIGUOUS_NODE_ERROR``.

``GET_NODE_DEFINITION`` returns one ``u32`` file address for
``apx.diag.v1.def.<request_id>``. ``SNAPSHOT_NODE_DATA`` returns two ``u32``
addresses, provide then require, for ``apx.diag.v1.data.<request_id>.p`` and
``apx.diag.v1.data.<request_id>.r``. An absent direction is represented by
``RMF_INVALID_ADDRESS`` (``0x7FFFFFFF``). The client opens each fixed file to
read its copied contents. The dispatcher releases the copy and revokes the
file when the client closes it. Definition retrieval needs validated logical text;
a :doc:`compiled cache hit <node_definition_cache>` without text cannot
supply it.

Subscriptions
~~~~~~~~~~~~~

``SUBSCRIBE_PORTS`` (``0x0010``) takes ``u16 selector_count`` (1 to 256),
``u16 reserved``, and that many pairs of ``String16 node_name`` and
``String16 port_name``. These selectors use bare node names, not the
connection-qualified syntax used for node files.

The successful response begins with ``u32 subscription_id``,
``u16 result_count``, and ``u16 reserved``. The ID is scoped to the session.
There is one 20-byte result per selector: ``u16 selector_index`` (zero-based),
``u16 reserved``, ``u32 status``, ``u32 node_id``, ``u32 port_id``, and
``u32 value_size`` in bytes. An unresolved selector has status
``APX_NOT_FOUND_ERROR`` and zero IDs and size. If no selector resolves,
the request itself returns ``APX_NOT_FOUND_ERROR`` with no payload.

``UNSUBSCRIBE`` (``0x0011``) takes ``u32 subscription_id`` and returns no
payload. An unknown or already removed ID returns ``APX_NOT_FOUND_ERROR``.

Notifications
-------------

Initial and live samples use ``PORT_VALUE`` (``0x0001``). Its payload is
``u32 node_id``, ``u32 port_id``, and the serialized port value through the
end of the message. With the ``SEND_INITIAL`` request flag (``0x0001``),
initial samples carry the ``INITIAL_VALUE`` notification flag (``0x0001``)
and can arrive before the subscription response.

The current dispatcher does not emit ``SUBSCRIPTION_INVALIDATED``
(``0x0002``) or ``NOTIFICATIONS_DROPPED`` (``0x00FE``). Do not rely on explicit
subscription invalidation, loss markers, or replay on the notification
channel.

For command usage and output, see :doc:`../apps/apx_mon`.
