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
ID and opcode; status zero means success, and other values are APX errors.
Notification sequence numbers are session-local and start at zero; their
timestamps are monotonic server uptime in nanoseconds.

Requests and State
------------------

The dispatcher implements these operation groups:

* ``GET_SERVER_INFO`` (``0x0001``) reads server information.
* ``LIST_CONNECTIONS`` (``0x0002``), ``LIST_NODES`` (``0x0003``),
  ``LIST_ROUTES`` (``0x0004``), ``LIST_UNCONNECTED_PORTS`` (``0x0005``), and
  ``LIST_MULTI_PROVIDERS`` (``0x0008``) use paged query snapshots.
* ``GET_NODE_DEFINITION`` (``0x0006``) and ``SNAPSHOT_NODE_DATA`` (``0x0007``)
  transfer data through temporary fixed files rather than large response
  messages.
* ``SUBSCRIBE_PORTS`` (``0x0010``) and ``UNSUBSCRIBE`` (``0x0011``) manage
  watches within the diagnostic session.

List requests start with a 16-byte paging header:
``u64 snapshot_id``, ``u32 cursor``, ``u16 max_items``, and a ``u16`` reserved
field. A zero snapshot ID creates a snapshot; a follow-up uses the returned
ID for the same opcode. The response begins with ``u64 snapshot_id``,
``u32 next_cursor``, ``u16 count``, and a zero ``u16`` reserved field, followed
by the selected rows. ``next_cursor = 0xFFFFFFFF`` marks the end. Each list
snapshot covers one query, not a transaction spanning different opcodes.

Definition requests return a 32-bit file address for
``apx.diag.v1.def.<request_id>``. A data snapshot returns two 32-bit addresses,
provide then require, for ``apx.diag.v1.data.<request_id>.p`` and
``apx.diag.v1.data.<request_id>.r``. An absent direction uses
``RMF_INVALID_ADDRESS``. The client opens the published fixed file to read its
copied contents. The dispatcher releases the copy and revokes the file when
the client closes it. Definition retrieval needs validated logical text;
a :doc:`compiled cache hit <node_definition_cache>` without text cannot
supply it.

``SUBSCRIBE_PORTS`` resolves node/port selectors and returns a subscription
ID and per-selector status. With the ``SEND_INITIAL`` flag (``0x0001``),
initial samples can arrive before the subscription response. Initial and
live samples use ``PORT_VALUE`` (``0x0001``); its payload is ``u32 node_id``,
``u32 port_id``, and the serialized port value. The initial-value flag is
``0x0001``. The diagnostic notification channel does not provide the
event stream's loss accounting or replay semantics.

For command usage and output, see :doc:`../apps/apx_mon`.
