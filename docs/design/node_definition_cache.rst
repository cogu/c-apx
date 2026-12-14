Server Node Definition Cache
============================

``apx-server`` can reuse logical APX text and compiled node definitions across
connections. The cache is optional and disabled by default; see
:doc:`../apps/apx_server` for configuration. The `RemoteFile v1.1 cache rules
<https://apx.readthedocs.io/en/latest/specifications/protocols/remotefile1_1.html#definition-cache-interaction>`_
define when the receiver may skip transfer. The disk layout and compiled
format described here are specific to ``c-apx``.

Lookup and Fallback
-------------------

The cache key combines the node name and the SHA-256 of the exact logical
definition bytes. Plain and compressed publications can therefore reuse the
same entries. Lookup also checks the advertised logical size. The
:doc:`server admission pipeline <apx_server>` checks unsigned-node policy and
verifies signed publications before consulting the cache. Neither a cache hit
nor an unsigned digest authenticates the sending client.

* **Level 2 (compiled):** The server looks in ``bin/`` first when Level 2 is
  enabled. A valid ``.apxc`` entry restores port descriptors, routing
  signatures, and initial values, skipping definition transfer, parsing, and
  compilation. Runtime state such as live signal buffers and connector tables
  is initialized for this connection, not restored from disk.
* **Level 1 (text):** If no usable compiled entry exists, the server looks
  in ``text/``. It checks the byte count and recomputes SHA-256 over the
  stored logical text. A hit skips transfer and decompression but still
  parses and compiles the definition. It can populate a writable Level 2
  cache for the next connection.
* **Transfer:** If neither entry is usable, or the publication has no
  SHA-256 digest, the server requests the file. After validating the
  transferred definition, a Level 2 server can look up compiled data by the
  computed SHA-256, including for unsigned ``DIGEST_NONE`` publications.
  Without an advertised SHA-256, the server does not populate Level 1.

An unusable cache entry falls back to the next path, and invalid entries can
be removed when the cache is writable. An invalid transfer is a node
rejection, not a cache miss. Cache writes are best effort and do not determine
whether a successfully loaded definition is accepted.

Storage and Eviction
--------------------

Level 1 stores ``text/<node>_<sha256>.apx``. Level 2 adds
``bin/<node>_<sha256>.apxc`` under the same cache root, using the same key with
a lowercase hexadecimal digest. The cache checks node names before using
them in paths and reads entries only from regular files.

A writable cache holds an exclusive OS lock on ``.lock`` for the server
lifetime. If the lock cannot be acquired, the server warns and disables
caching. A readable but unwritable cache can still serve hits without taking
the writer lock. If the text directory cannot be created or read, caching
is disabled; if only the binary directory cannot be created or read, the
server falls back to Level 1.

Writes sync a temporary file in the same directory before atomically
replacing the destination. On startup, a writable cache removes orphan
temporary files. With Level 2 enabled, it checks ``bin/.format_version`` and
discards compiled entries if the format, VM version, and compiler ABI stamp
is missing or does not match, leaving Level 1 text intact. Otherwise it
pre-validates compiled entries at startup. Both writable and read-only
caches validate entries on lookup.

Pruning groups text and binary entries by key. After a store it applies
the per-node version limit, then the combined disk-size limit, evicting
older versions first and protecting the key just stored. File modification
times track approximate recency: a hit refreshes a timestamp only when it
is at least one minute old, and a monotonic high-water clock keeps the
recency clock from moving backwards. A cache mutex protects counters and
bookkeeping; a separate mutex serializes pruning.

Compiled Cache Format
---------------------

``.apxc`` v1.0 uses little-endian fields, not serialized C structs. It is
disposable local data, not a RemoteFile payload or an interchange format.
The layout is:

1. A 72-byte header with ``\0APX`` magic, format/VM/compiler ABI versions,
   section and port counts, flags, the total and logical definition sizes,
   the source definition digest, and the IDL version.
2. The node name bytes without a terminating NUL.
3. A section directory with 12 bytes per entry: type, flags, absolute byte
   offset, and length.
4. Section payloads for provide/require port descriptors and initial data,
   plus optional VM programs and optional logical definition text.
5. A 32-byte SHA-256 trailer covering all preceding bytes. This detects file
   corruption; it is separate from the source definition digest and is not
   a signature.

Bump ``APXC_COMPILER_ABI_VERSION`` whenever a change makes cached port
signatures, port layouts, or packed initial values incompatible with a
fresh compilation, even if the ``.apxc`` byte layout is unchanged. For
example, a change to dynamic-array signature normalization invalidates the
old compiled signatures without invalidating the cached source text.

The codec checks compatibility, identity and size binding, section bounds,
and payload consistency before using an entry. The server does not load the
optional VM programs when restoring a node for routing. Normal server
writes keep logical text in the companion Level 1 entry, not in ``.apxc``.
On a pre-transfer compiled hit, the server uses embedded text if present,
otherwise tries the companion entry. It can restore routing without either
source, but definition inspection and event logging then have no definition
bytes to return or record. By contrast, a compiled hit after transfer
already has the validated text from the wire.
