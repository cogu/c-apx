File Manager Command Pipeline
=============================

The file manager validates outgoing local-file writes and queues commands for
its worker to process. The worker takes commands from a FIFO ring buffer and
hands writes to the connection for transmission. Queue acceptance is not
confirmation of delivery. The command queue, payload storage, and ownership
rules are internal to ``c-apx``; they do not change RemoteFile framing.

Copied Writes
-------------

``apx_file_manager_write_local_data()`` takes a copy so the caller can reuse
its buffer after the call returns. Signal routing uses this path to preserve
the bytes present at enqueue time. Once the write is validated, the file
manager chooses storage based on the payload size:

.. list-table::
   :header-rows: 1
   :widths: 18 42 40

   * - Payload
     - Storage
     - Queued command
   * - 1 to 8 bytes
     - Inline in the command, up to ``APX_SMALL_DATA_SIZE``. The builder
       copies only the payload length; no separate allocation is needed.
     - ``APX_CMD_SEND_LOCAL_SMALL_DATA``
   * - 9 to 32 bytes
     - A block from the worker's small-object allocator (SOA), up to
       ``SOA_SMALL_OBJECT_MAX_SIZE``.
     - ``APX_CMD_SEND_LOCAL_SOA_DATA``
   * - More than 32 bytes
     - A separate heap buffer.
     - ``APX_CMD_SEND_LOCAL_DATA``

``apx_file_manager_send_local_small_data()`` also copies inline, but requires
the caller to stay within the inline size limit. See the command field and
ownership comments in `command.h
<https://github.com/cogu/c-apx/blob/master/apx_core/include/apx/command.h>`_
for command layouts.

Borrowed and Transferred Buffers
--------------------------------

The other send APIs do not choose a storage tier or copy the payload:

* ``apx_file_manager_send_local_const_data()`` queues a borrowed read-only
  pointer, for example to node definition bytes. The caller must keep the
  bytes valid and unchanged until the worker has finished with the command.
  The worker never frees them.
* ``apx_file_manager_send_local_data()`` passes a heap buffer to the worker
  without copying it, regardless of its size. With a valid file manager and
  a non-null buffer, the call consumes the buffer: the file manager frees it
  if validation or enqueue fails, and the worker owns it after enqueue
  succeeds. The caller must not free or reuse it.

Cleanup and Locking
-------------------

For copied writes, a failed enqueue discards inline bytes with the command,
returns an SOA block to its allocator, or frees the new heap buffer. The
original caller buffer is never freed. After the worker processes an accepted
write, it releases owned payload storage even if the send fails. At teardown,
the remaining queued commands are discarded and their owned payloads released
before the allocator is destroyed. Inline and borrowed payloads need no
separate deallocation.

Each worker owns its allocator. The existing ``queue_lock`` protects both
queue operations and SOA allocation and release while the worker is active.
Allocation and enqueue of an SOA-backed command share one critical section,
so a failed enqueue can return the block before unlocking. The worker
releases the queue lock before transmitting or calling connection callbacks.
No separate allocator thread is needed.
