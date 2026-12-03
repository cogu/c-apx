APX Server Internal Design
==========================

This page describes server-side node definition loading in ``apx_core`` and
its interaction with monitoring and logging. For daemon operation and
configuration, see :doc:`../apps/apx_server`. For embedding the server or
writing extensions, see :doc:`../guides/server_programming`.

The `RemoteFile v1.1 compression specification
<https://apx.readthedocs.io/en/latest/specifications/protocols/remotefile1_1.html#compressed-definition-transfer>`_
defines the wire representation. This page describes how ``c-apx`` handles
it in memory and admits node definitions.

Encoded and Logical Definitions
-------------------------------

A node definition has two representations:

* **Encoded transfer data**: the bytes published and transferred through
  RemoteFile. These may be plain APX text or a zlib-wrapped DEFLATE stream.
* **Logical definition data**: the exact uncompressed APX text used for
  hashing, signature verification, parsing, compilation, and inspection.

For a compressed publication, ``apx_file_t`` and its ``rmf_file_info_t`` retain
the encoded size and address range. Write offsets, bounds, and transfer
completion refer to encoded bytes, not the advertised uncompressed size.
The ``apx_node_data_t`` definition buffer initially holds received transfer
data and is replaced with logical text during validated node loading.

On the sending client, node data retains logical text unchanged. A selected
compressed definition has a separate immutable buffer owned by the client
node and prepared before publication. Transfer uses that buffer's encoded
size, while hashing and signing still use logical text. The buffer remains
available for subsequent file opens and is released when the client node is
destroyed. Client-side selection is described in :doc:`../guides/c_client`.

Consumers must not inspect an incomplete or unverified definition buffer.
A successfully loaded node reaches ``APX_DATA_STATE_SYNCHRONIZED`` only after
validation, compilation or restoration from cache, and file-manager
attachment succeed. Any local C-string terminator is outside the logical
size and is not hashed or signed.

Definition Admission Pipeline
-----------------------------

When a client publishes a definition file, the receiver:

1. Validates publication metadata, including the encoded and logical size
   limits.
2. Rejects unsigned publications if signed nodes are required. For either
   signed publication form, verifies the ECDSA-P256 signature over the
   advertised SHA-256 digest against the currently trusted keys. See the
   `RMFP v1.1 signed verification flow
   <https://apx.readthedocs.io/en/latest/specifications/protocols/remotefile1_1.html#signed-file-verification-flow>`_.
3. Reserves temporary memory and, for an eligible SHA-256 publication,
   tries the :doc:`node definition cache <node_definition_cache>`. A
   usable compiled or text entry skips ``FILE_OPEN`` and transfer entirely.
4. If transfer is needed, reassembles the encoded bytes and, for compressed
   definitions, decodes the completed buffer with a strict output bound and
   requires the exact advertised logical size. See :doc:`../api/apx_compress`.
5. On the transfer path, checks any advertised digest against the exact
   logical bytes. For signed definitions, this binds the received bytes to
   the signature already verified at publication. A mismatch rejects the
   definition; it does not fall back to a cache entry.
6. Restores a compatible compiled definition or parses and compiles logical
   text, then attaches the node to its file manager, releases temporary
   resources, and marks the definition synchronized.

Compression and signing are independent. Signing authenticates definition
content; it does not establish the identity of the sending client.

Buffer Ownership and Cleanup
----------------------------

The file manager owns the reassembly buffer. Node data owns the per-node
definition buffer, while the node manager owns temporary snapshots and
decompression/parsing buffers used during loading.

Definition-buffer replacement allocates the replacement before freeing the
old buffer. Failure is propagated rather than allowing a node to be admitted
without its logical definition. The parser's grown input buffer is released
after parsing instead of remaining allocated for the lifetime of the
connection. The retained logical definition belongs to node data and is
released when the node is destroyed.

Rejection closes the definition file and clears its notification handler
before deleting the incomplete node. Other file handlers owned by that node
are also detached. This prevents subsequent writes from dereferencing the
destroyed node. Receiver buffers and memory reservations are released, and a
failed parsing attempt must not poison subsequent node loading on the same
connection.

Definition Transfer Limits
--------------------------

Compile-time limits in ``apx_core/include/apx/cfg.h`` bound definition
admission before requesting or allocating transfer data:

* ``APX_MAX_FILE_SIZE``: maximum encoded and decoded size, each 16 MiB by default.
* ``APX_MAX_DEFINITION_TRANSFER_MEMORY``: server-wide temporary-buffer budget,
  128 MiB by default.
* ``APX_DEFINITION_CODEC_MEMORY_ALLOWANCE``: conservative workspace allowance
  per admitted transfer, 256 KiB by default.

The budget reserves four encoded-buffer sizes, three logical-buffer sizes,
the terminator, and codec workspace. This conservatively accounts for
receiver/parser growth, transfer snapshots, and decoded-buffer replacement.
Exhaustion rejects a publication with ``APX_BUSY_ERROR``; excessive individual
sizes use ``APX_FILE_TOO_LARGE_ERROR``. There is no waiting queue.

Each admitted node holds a reservation against a server-wide counter
protected by a dedicated mutex. The reservation is taken before the cache
lookup, even though a hit does not allocate a receive buffer or decoder state.
Reservations are released after completion, rejection, revocation, or
connection teardown. Receiver/parser growth buffers are included and released.
Persistent node/signal storage and log queues are not included, so this is not
a limit on total server memory. These are build-time overrides, not JSON
settings.

Monitoring and Logging
----------------------

When logical text is available, the receiver exposes only the validated
definition to inspection and normal definition-file logging. A compiled
cache hit can restore a node without its text; see
:doc:`node_definition_cache`. Successful loading triggers a validated-node
notification; failure triggers ``NODE_DEFINITION_REJECTED`` using metadata that
remains available before deleting the incomplete node.

Connection event listeners are copied while holding the listener mutex and
invoked after releasing it. User callbacks must not run while an internal
mutex is held. Stream, container, and definition-event semantics are described
in :doc:`logging`; command-line usage is covered by :doc:`../apps/apx_log`.
