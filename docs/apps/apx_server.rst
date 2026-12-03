apx-server
==========

The ``apx-server`` daemon is the central routing broker in an APX network. It accepts client node connections
over multiple transport mechanisms, validates node definitions and cryptographic signatures, matches provide-ports
with require-ports, and routes signal updates between nodes.

Synopsis
--------

.. code-block:: text

   apx-server [-h | --help] [--version]
              [-r <fd> | --ready-fd <fd>]
              [-s <json> | --socket-config <json>]
              [<config_file | config_dir>]

Command-Line Options
--------------------

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Description
   * - ``-h``, ``--help``
     - Display command-line usage summary and exit.
   * - ``--version``
     - Display version information and exit.
   * - ``-r <fd>``, ``--ready-fd <fd>``
     - Readiness notification file descriptor. When provided, the server writes a single newline character
       (``\n``) to this file descriptor once all extensions are loaded and listener sockets are actively accepting
       connections, then closes the descriptor. This allows parent processes (such as test runners, systemd
       wrappers, and process supervisors) to synchronize deterministically without arbitrary sleep polling.
   * - ``-s <json>``, ``--socket-config <json>``
     - Inline JSON string providing configuration for the ``socket-server-extension``. When passed, it configures
       or overrides the socket server listener without modifying configuration files on disk. Must be a valid
       JSON object.
   * - ``<config_file | config_dir>``
     - Optional path to a JSON configuration file or a directory containing a configuration file.

Configuration Resolution
------------------------

When launched with a positional path argument:

1. **Directory Path**: If the argument points to a directory, ``apx-server`` searches for ``server.json``. If
   ``server.json`` is not found, it falls back to ``apx_server.json``.
2. **File Path**: If the argument points directly to a file, the file is loaded and parsed as JSON.
3. **CLI Socket Override**: If ``-s`` / ``--socket-config`` is provided alongside a file or directory configuration,
   the parsed inline socket configuration replaces any ``"socket-server-extension"`` entry from the configuration file.
4. **No Config Argument**: If no path is provided and ``--socket-config`` is supplied, a blank server configuration is
   created and populated exclusively with the socket settings.

Server Core Configuration Schema
--------------------------------

Server configuration files are formatted as JSON objects. The core server options are specified under the
``"apx-server"`` key:

.. code-block:: json

   {
     "apx-server": {
       "security": {
         "require-signed-nodes": true,
         "trusted-keys": [
           "/etc/apx/certs/trusted_node_pubkey.pem"
         ]
       },
       "multiple-provider-policy": "first",
       "max-concurrent-connections": 256,
       "handshake-timeout-ms": 3000,
       "cache": {
         "level": 0,
         "path": "/var/cache/apx",
         "max-versions-per-node": 10,
         "max-size-mb": 64
       }
     }
   }

.. _server-multiple-provider-policy:

Configuration Parameters
~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 25 15 15 45

   * - Parameter
     - Type
     - Default
     - Description
   * - ``security.require-signed-nodes``
     - Boolean
     - ``false``
     - When set to ``true``, client nodes connecting to the server must supply a valid cryptographic signature
       accompanying their APX definition (RMFP/1.1). Unsigned nodes or nodes signed with keys not in
       ``trusted-keys`` are rejected. Also accepts key name ``require_signed_nodes``.
   * - ``security.trusted-keys``
     - Array | String
     - ``[]``
     - List of file paths to trusted public key PEM files (or inline PEM strings). Signatures presented by client
       nodes are verified against these keys. Also accepts key name ``trusted_keys``.
   * - ``multiple-provider-policy``
     - String
     - ``"first"``
     - Arbitration policy when multiple connected nodes provide a port with the same signature: ``"first"``
       (the oldest registered provider remains active and newer providers are shadowed until the active provider
       disconnects) or ``"last"`` (the newest registered provider takes over from the previous active
       provider). Also accepts key name ``multiple_provider_policy``. See :ref:`provider-arbitration` for details.
   * - ``max-concurrent-connections``
     - Integer
     - ``256``
     - Maximum number of concurrent client connections accepted by the server (valid range: 1 to 65535). If this
       limit is reached, additional incoming connections are rejected until an active connection disconnects.
       Also accepts key name ``max_concurrent_connections``.
   * - ``handshake-timeout-ms``
     - Integer
     - ``3000``
     - Maximum time in milliseconds allowed for a newly accepted client connection to complete its initial RMFP
       greeting handshake (including TLS handshake when using ``tls-server-extension``). Connections that remain
       unaccepted past this limit are closed with a warning so their connection slots are reclaimed (Slowloris /
       handshake starvation protection). Set to ``0`` to disable handshake timeout enforcement.
       Also accepts key name ``handshake_timeout_ms``.
   * - ``cache.level``
     - Integer
     - ``0``
     - Node definition cache level: ``0`` (disabled), ``1`` (Level 1 SHA-256 text cache under ``<path>/text/`` — skips
       definition transfer and decompression on unsigned SHA-256 hits and signature-verified signed hits), or ``2``
       (Level 2 compiled binary cache under ``<path>/bin/`` + companion Level 1 text cache — skips definition transfer,
       parsing, and VM compilation on unsigned SHA-256 hits and signature-verified signed hits, and skips parsing and
       VM compilation on post-transfer cache hits, including for ``DIGEST_NONE`` nodes). See
       :doc:`../design/node_definition_cache` for lookup and fallback details.
   * - ``cache.path``
     - String
     - ``""``
     - Root filesystem directory for cached node definitions (required when ``cache.level > 0``). Each writable
       ``apx-server`` instance acquires an exclusive OS lock on ``<path>/.lock`` so multiple servers on the same
       machine cannot accidentally share and thrash the same cache directory; if another instance already holds the
       lock, the second server logs a warning and disables caching. At startup with ``cache.level: 2``, writable servers
       also sweep incompatible ``.apxc`` files on format/ABI upgrades (preserving ``<path>/text/``), remove orphan
       temporary files, and pre-validate ``<path>/bin/*.apxc`` before binding listening sockets. If the directory cannot
       be created or accessed, caching is disabled with a startup warning. If the cache directory is readable but not
       writable, the cache runs in read-only mode with a startup warning (no lock required).
   * - ``cache.max-versions-per-node``
     - Integer
     - ``10``
     - Maximum number of cached SHA-256 versions retained per node name (``0`` disables the per-node limit).
       Also accepts key name ``max_versions_per_node``.
   * - ``cache.max-size-mb``
     - Integer
     - ``64``
     - Maximum total cache disk usage in MiB across all cached definitions (``0`` disables the global size cap).
       Also accepts key name ``max_size_mb``.

Extension Configuration Sections
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Additional top-level keys in the configuration file configure registered server extensions:

* ``"socket-server-extension"``: Configures UNIX domain socket, TCP/IP, and Linux VSOCK endpoints, systemd socket
  activation, and UNIX group whitelisting. See :doc:`../extensions/socket_server`.
* ``"tls-server-extension"``: Configures encrypted TLS listeners and Mutual TLS (mTLS) client verification.
  See :doc:`../extensions/tls_server`.
* ``"textlog-extension"``: Configures server event text logging to stdout or file. See :doc:`../extensions/text_log`.
* ``"monitor-extension"``: Configures runtime server monitoring. See :doc:`../extensions/monitor`.


Daemon Lifecycle & Signal Handling
----------------------------------

Signals
~~~~~~~

* **``SIGTERM`` / ``SIGINT``**: Initiates graceful shutdown. The server terminates worker threads, detaches
  connected clients, stops all server extensions, unlinks UNIX domain socket files, and frees all allocated memory.
* **``SIGPIPE``**: Automatically ignored by the server to ensure client disconnects or write failures on closed
  sockets never terminate the daemon.

Readiness Notification (``--ready-fd``)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

When spawning ``apx-server`` as a child process or under service managers, use ``--ready-fd``:

.. code-block:: python

   # Example: Deterministic Python / pytest startup
   r_fd, w_fd = os.pipe()
   os.set_inheritable(w_fd, True)

   proc = subprocess.Popen(
       ["apx-server", "--ready-fd", str(w_fd), "-s", json.dumps({"unix-file": "/tmp/apx.socket"})],
       pass_fds=(w_fd,)
   )
   os.close(w_fd)

   # Block until server signals readiness byte
   ready = os.read(r_fd, 1)
   os.close(r_fd)

Systemd Integration
-------------------

``apx-server`` supports socket activation under systemd. In this mode, systemd binds `/run/apx/apx.socket` and
passes the pre-bound file descriptor (descriptor 3, ``SD_LISTEN_FDS_START``) upon launch:

.. code-block:: ini

   # /etc/systemd/system/apx-server.socket
   [Unit]
   Description=APX Server Socket Activation
   PartOf=apx-server.service

   [Socket]
   ListenStream=/run/apx/apx.socket
   SocketMode=0660
   SocketUser=apx
   SocketGroup=apx-users

   [Install]
   WantedBy=sockets.target

.. code-block:: ini

   # /etc/systemd/system/apx-server.service
   [Unit]
   Description=APX Server Daemon
   Requires=apx-server.socket
   After=network.target apx-server.socket

   [Service]
   Type=simple
   ExecStart=/usr/bin/apx-server /etc/apx/server.json
   Restart=on-failure
   User=apx
   Group=apx
   # Optional: automatically creates /var/cache/apx owned by User/Group when cache.level > 0
   CacheDirectory=apx

To enable socket activation in ``server.json``:

.. code-block:: json

   {
     "socket-server-extension": {
       "enabled": true,
       "unix-systemd": true,
       "unix-tag": "local"
     }
   }

Usage Examples
--------------

1. Launch with Configuration File
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-server /etc/apx/server.json

2. Quick Ad-Hoc UNIX Domain Socket
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-server --socket-config '{"unix-file": "/tmp/apx.socket"}'

3. Dual TCP and UNIX Domain Socket with Group Whitelisting
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-server --socket-config '{
     "unix-file": "/tmp/apx.socket",
     "allowed-groups": ["apx-users", "wheel"],
     "tcp-port": 5000
   }'
