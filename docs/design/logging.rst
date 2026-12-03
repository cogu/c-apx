Event Logging Internal Design
=============================

This page describes structured server event logging: the monitor extension's
``server.log`` stream and the ``.apxlog`` container written by ``apx-log``.
For command-line usage, see :doc:`../apps/apx_log`.

Logging Components
------------------

The logging path separates event production, streaming, storage, and presentation:

* ``apx_core`` supplies connection/file notifications and explicit notifications
  for validated or rejected node definitions.
* ``monitor-extension`` manages subscriptions, generates snapshots, assigns
  stream-scoped file IDs, serializes events, and queues live events. Its bounded
  queue reports overflow through ``EVENTS_DROPPED``.
* ``apx-log record`` receives event payloads and stores them in a binary
  container. It does not interpret signal data or decompress node definitions.
* ``apx-log info`` inspects container metadata, while ``apx-log print`` decodes
  event fields for text or NDJSON presentation.

Ordinary text logging is a separate surface. Server diagnostics are delivered
through the server logging API and text-log extension; a text warning does not
automatically become a structured event. Definition rejection therefore has an
explicit event notification as well as an ordinary text diagnostic.

Stream Lifecycle
----------------

The :doc:`monitor extension <monitor>` publishes ``server.log`` as a
`RemoteFile v1.1 FileStream
<https://apx.readthedocs.io/en/latest/specifications/protocols/remotefile1_1.html#stream-files-filestream>`_
over its dedicated diagnostic connection.

Opening the file activates a subscription:

1. ``STREAM_BEGIN`` identifies the stream and supplies the format version,
   monotonic clock identifier, wall-clock anchor, and server version.
2. A snapshot describes active connections, validated nodes, published files,
   and initial values. Snapshot events carry ``SNAPSHOT``; initial file data
   also carries ``INITIAL_VALUE``.
3. ``SNAPSHOT_END`` marks the end of initial state.
4. The streamer drains pending live events and continues sending new ones.

Events carry sequence numbers and relative monotonic timestamps. File IDs
identify files within a stream and owning connection; an address alone cannot
identify a file across different connections.

The streamer uses a bounded per-session queue. On overflow it counts the
discarded incoming events. When it can queue both a loss marker and a new
event, it queues ``EVENTS_DROPPED`` before the new event. The marker covers
overflow of that queue, not every reason an event might be missing.
Sequence gaps are therefore significant even without a marker. The snapshot
is assembled from server state, not a transaction across all connections.

The stop path attempts to send ``STREAM_END``. A capture can end without that
event, for example on connection loss.

Event Format
------------

On the connection, one logical RemoteFile write to ``server.log`` carries one
event. RemoteFile fragments are reassembled before the event is delivered.
NumHeader32 and the RemoteFile address header provide transport framing; the
event itself has a 28-byte common header followed by its event-specific payload.

The header fields are packed, with little-endian integers and no padding:

.. code-block:: text

   Offset  Field
   0       u16 event_type
   2       u16 flags
   4       u64 sequence
   12      u64 timestamp_ns
   20      u32 connection_id
   24      u32 object_id
   28      event payload through the end of the record

Event types use an application-level namespace independent of RemoteFile
command IDs. Unknown event types can be retained by the recorder even when a
consumer does not understand their payloads. Flags ``0x0001`` (``SNAPSHOT``)
and ``0x0002`` (``INITIAL_VALUE``) identify initial state. ``String16``
payload fields contain a little-endian ``u16`` byte length followed by
unterminated string bytes.

.. list-table::
   :header-rows: 1
   :widths: 14 31 55

   * - Type ID
     - Event
     - Payload fields in order
   * - ``0x0001``
     - ``STREAM_BEGIN``
     - ``u16`` format major, minor, clock ID, and reserved zero; ``u64``
       Unix start time in ns; 16-byte stream ID; server version (``String16``).
       The header sequence and timestamp are zero.
   * - ``0x0002``
     - ``SNAPSHOT_END``
     - No payload.
   * - ``0x0010``
     - ``CONNECTION_CREATE``
     - ``u8`` connection type, ``u8`` state, ``u16`` reserved zero,
       then tag and endpoint (two ``String16`` values).
   * - ``0x0011``
     - ``CONNECTION_CLOSE``
     - ``u32`` reason.
   * - ``0x0020`` / ``0x0021``
     - ``NODE_ATTACH`` / ``NODE_DETACH``
     - Node name (``String16``) for attach; no payload for detach.
       The object ID is the node ID.
   * - ``0x0022``
     - ``NODE_DEFINITION_REJECTED``
     - ``u32`` address, encoded size, and logical size; ``u16`` encoding
       and stage; ``u32`` detected error and intended NACK; file name (``String16``).
   * - ``0x0030``
     - ``FILE_PUBLISH``
     - ``u32`` address and size, ``u16`` file type and digest type,
       32 digest bytes, then file name (``String16``).
   * - ``0x0031`` / ``0x0032`` / ``0x0033``
     - ``FILE_REVOKE`` / ``FILE_OPEN`` / ``FILE_CLOSE``
     - No payload. The object ID is the file ID, as for all file events.
   * - ``0x0034``
     - ``FILE_WRITE``
     - ``u32`` file-relative offset followed by data through the end of the
       event. A large write can span multiple events with increasing offsets.
   * - ``0x0050``
     - ``PROVIDER_CHANGE``
     - ``u32`` old connection ID and old port ID; ``u8`` reason and policy;
       ``u16`` reserved zero; old node name, new node name, and port name
       (three ``String16`` values). The header identifies the new connection
       and port. See :ref:`provider-arbitration`.
   * - ``0x00FE``
     - ``EVENTS_DROPPED``
     - ``u64`` first dropped sequence and ``u64`` dropped count.
   * - ``0x00FF``
     - ``STREAM_END``
     - ``u32`` status.

Capture Container
-----------------

The recorder stores complete event messages, including their common headers,
without RemoteFile address headers or TLS framing. The ``.apxlog`` v1.0
header is 64 bytes:

.. code-block:: text

   Offset  Field
   0       8-byte magic: 00 41 50 58 4c 4f 47 0a
   8       u16 major version (1)
   10      u16 minor version (0)
   12      u32 header size (64)
   16      u32 flags (bit 0: finalized; bit 1: index present)
   20      u32 reserved (0)
   24      u64 capture start Unix time, ns
   32      u64 capture end Unix time, ns
   40      u64 record count
   48      u64 index offset
   56      u64 data offset (64)

Each record is a canonical `NumHeader32
<https://apx.readthedocs.io/en/latest/specifications/protocols/numheader.html#numheader32>`_
length (one byte through 127, four bytes otherwise) and exactly that many
event bytes. The current recorder leaves ``index_offset`` zero and does not
write an index trailer. Normal shutdown rewrites the header with the capture
timestamps, record count, and finalized flag. That flag describes container
finalization, not whether all events arrived. An interrupted recording can
be scanned sequentially for complete records; a truncated record can
produce a read error.

.. _logging-definition-events:

Definition Events
-----------------

Successful Definitions
~~~~~~~~~~~~~~~~~~~~~~

When logical APX text is available, live and snapshot definition-file events
use that validated text and its uncompressed size, regardless of transfer
encoding. A :doc:`compiled cache hit <node_definition_cache>` can restore a
node without the text; there are then no definition bytes to record.

Live events are deferred until definition validation, compilation or
restoration from cache, and file-manager attachment succeed, then emitted as
``FILE_PUBLISH``, ``FILE_OPEN``, and ``FILE_WRITE``. Snapshots likewise include
only validated definitions. Non-definition file events retain their existing
transport semantics.

The logged source address identifies the RemoteFile, but adding the logged
logical size does not reconstruct a compressed transport address range.
Actual RemoteFile metadata and transfer bounds remain encoded and unchanged.
Neither the monitor logging path nor ``apx-log`` needs a decompression step.
Definition-transfer compression does not imply compression of ``server.log``
or ``.apxlog`` containers.

Rejected Definitions
~~~~~~~~~~~~~~~~~~~~

``NODE_DEFINITION_REJECTED`` records a failed loading attempt for either plain
or compressed transfer. It preserves:

* Sending connection ID and announced file name.
* Transfer encoding and advertised encoded/logical sizes.
* Failure stage: admission, transfer, decompression, digest verification,
  signature verification, parsing, compilation/attachment, or allocation.
* Specific detected error and intended client NACK code.

Connection ID zero is valid. Announced names are not authenticated client
identities, and resource failures do not establish that a client is malicious.

Detection and response codes can differ: an Adler-32 failure is
``APX_CHECKSUM_ERROR`` while the NACK remains ``APX_PARSE_ERROR`` for
compatibility. The event describes error detection, not successful NACK
delivery, and is emitted independently of whether the NACK can be queued or
delivered. Failure metadata remains available before node destruction;
see :doc:`apx_server` for receiver ownership and cleanup.

Rejected bytes are not emitted as normal definition-file data. Rejection
events describe live history and are not reproduced in snapshots. Ordinary
text logging also reports rejection and NACK-queuing failures.
