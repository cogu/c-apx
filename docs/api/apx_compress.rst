Compression (apx_compress)
==========================

The ``apx_compress`` module provides internal compression and bounded
decompression of zlib-wrapped DEFLATE streams for APX node definitions.
``APX_COMPRESSION_BACKEND`` selects one backend at build time: ``miniz`` by
default on Windows targets, ``zlib`` elsewhere. Both implement the same
`RemoteFile v1.1 representation
<https://apx.readthedocs.io/en/latest/specifications/protocols/remotefile1_1.html#compressed-definition-transfer>`_;
the backend is not negotiated on the wire. See :doc:`../design/apx_server`
for buffer ownership and receiver limits.

API Reference
-------------

Backend Information
~~~~~~~~~~~~~~~~~~~

.. doxygenfunction:: apx_compress_backend_name

Compression
~~~~~~~~~~~

.. doxygenfunction:: apx_compress_bound
.. doxygenfunction:: apx_compress
.. doxygenfunction:: apx_compress_level

Decompression
~~~~~~~~~~~~~

.. doxygenfunction:: apx_decompress

Both backends report an Adler-32 mismatch as ``APX_CHECKSUM_ERROR``.
Malformed DEFLATE data, incomplete streams, trailing bytes, and output-limit
failures remain distinct errors. No failed stream is retried as another encoding.
