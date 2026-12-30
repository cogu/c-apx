apx-node
========

``apx-node`` is an interactive APX client node runner. It instantiates an APX node based on an input definition
file (``.apx``), connects to the ``apx-server`` over a variety of network transports, publishes provide-ports, observes
require-ports, and exposes a JSON message router socket for external tools to inspect and alter signal values at
runtime.

Synopsis
--------

.. code-block:: text

   apx-node [-b | --bind <bind_path>] [--no-bind]
            [-c | --connect <connect_path>]
            [--ndjson] [--reconnect]
            [--reconnect-initial-ms <ms>] [--reconnect-max-ms <ms>]
            [--no-signature] [--compressed] [--check]
            [--tls] [--ca-cert <path>] [--client-cert <path>] [--client-key <path>]
            [--vsock <cid>:<port>]
            [--version] [-h | --help]
            <file.apx> [<file2.apx> ...]

Command-Line Options
--------------------

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Description
   * - ``<file.apx> [<file2.apx> ...]``
     - One or more paths to APX definition files describing nodes hosted on the same APX client connection
       (at least one file is mandatory). If multiple loaded nodes define the same provide-port name, ``apx-node``
       emits a startup warning and marks that provide-port name as ambiguous so JSON control writes targeting it
       are ignored while all unambiguous provide-ports remain controllable.
   * - ``-b <endpoint>``, ``--bind <endpoint>``
     - Endpoint on which ``apx-node`` starts its local JSON message server. Accepts a UNIX domain socket path or a
       TCP address with optional ``:port`` (e.g. ``127.0.0.1:5100``, ``localhost:5100``, or ``[::1]:5100``).
       External utilities (such as :doc:`apx_control` or ``nc``) connect here to manipulate provide-ports.
       Default on Linux: ``/tmp/apx_node.socket``. Default on Windows: ``127.0.0.1:5100``. Default TCP port when
       omitted: ``5100``.
   * - ``--no-bind``
     - Disable the local JSON message server. In this mode, ``apx-node`` runs purely as an observer and signal
       publisher.
   * - ``-c <endpoint>``, ``--connect <endpoint>``
     - Endpoint of the remote ``apx-server``. Accepts a UNIX domain socket path or a TCP address with optional
       ``:port`` (e.g. ``127.0.0.1:5000``, ``localhost:5000``, or ``[::1]:5000``). Default on Linux:
       ``/tmp/apx.socket`` (or ``127.0.0.1:5020`` when ``--tls`` is specified). Default on Windows: ``127.0.0.1:5000``.
       Default TCP port when omitted: ``5000`` (or ``5020`` when ``--tls`` is specified).
   * - ``--tls``
     - Connect to ``apx-server`` over encrypted TLS (IPv4, IPv6, or hostname). When ``-c`` is omitted, defaults to
       ``127.0.0.1:5020``. Also defaults port to ``5020`` if ``-c`` omits a port. Cannot be combined with ``--vsock``.
   * - ``--ndjson``
     - Emit a strict, machine-readable Newline-Delimited JSON (NDJSON) event stream on ``stdout`` (one compact JSON
       object per line, immediately flushed). Suppresses human-readable startup/shutdown banners on ``stdout`` and
       routes all CLI, parser, read, and JSON control write errors to ``stderr``. See
       `3. Structured NDJSON Output Mode`_ below for the event schema.
   * - ``--reconnect``
     - Enable automatic reconnection with exponential backoff and jitter when the ``apx-server`` connection drops or
       is not yet available at startup (``retry_initial_connect`` is enabled). Default backoff starts at ``500`` ms
       and caps at ``10000`` ms, with a 5-second connect timeout. Sending ``SIGINT`` or ``SIGTERM`` cancels any
       active reconnect attempt or backoff sleep and exits cleanly.
   * - ``--reconnect-initial-ms <ms>``
     - Override the initial reconnect backoff delay in milliseconds (positive integer; default ``500``). Requires
       ``--reconnect``.
   * - ``--reconnect-max-ms <ms>``
     - Override the maximum reconnect backoff delay in milliseconds (positive integer; default ``10000``). Requires
       ``--reconnect`` and must be greater than or equal to the initial delay.
   * - ``--ca-cert <path>``
     - Path to Root CA certificate PEM file to verify server authenticity when connecting via TLS.
       Automatically discovers ``example/secure/config/certs/ca_cert.pem`` or ``tests/certs/ca_cert.pem`` if omitted.
   * - ``--client-cert <path>``
     - Path to client certificate PEM file for Mutual TLS (mTLS) authentication. When both ``--client-cert`` and
       ``--client-key`` are omitted under ``--tls``, automatically discovers
       ``example/secure/config/certs/client_cert.pem`` or ``tests/certs/client_cert.pem`` if present.
   * - ``--client-key <path>``
     - Path to client private key PEM file for Mutual TLS (mTLS) authentication (auto-discovers
       ``example/secure/config/certs/client_key.pem`` or ``tests/certs/client_key.pem`` together with
       ``--client-cert`` when omitted).
   * - ``--no-signature``
     - Bypass automatic discovery of companion signature files and publish the node unsigned.
   * - ``--compressed``
     - Transfer the APX definition using zlib-wrapped DEFLATE at the backend's default level
       (currently 6). Takes no argument. Without this option, definitions are sent as plain text.
       Works with signed or unsigned definitions and requires a compression-capable server.
       Signal data and initial values remain uncompressed; there is no automatic fallback.
   * - ``--check``
     - Parse and compile each given APX definition file independently one at a time (e.g.
       ``apx-node --check *.apx``), report the number of provide and require ports for each valid
       file, and exit without connecting to a server or starting the local JSON message server.
       Cross-file provide-port ambiguity warnings and duplicate node-name checks are not performed
       in ``--check`` mode. If an error is detected in a file, report the line number and error
       details, continue checking remaining files, and exit with a non-zero status.
   * - ``--vsock <cid>:<port>``
     - Connect to ``apx-server`` using Linux VSOCK (AF_VSOCK) transport (Linux only; unsupported on Windows).
       The ``<cid>`` parameter can be a numeric Context ID or alias: ``host`` (2), ``local`` (1, requires
       ``vsock_loopback`` for local loopback), ``hypervisor`` (0), or ``any`` (0xFFFFFFFF).
   * - ``--version``
     - Display version information and exit.
   * - ``-h``, ``--help``
     - Display usage help and exit.

Core Capabilities
-----------------

1. JSON Signal Router Interface
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

By default, ``apx-node`` opens a local control socket (UNIX socket at ``/tmp/apx_node.socket`` or TCP). External tools
(such as :doc:`apx_control`, shell utilities like ``nc`` or ``socat``, or test scripts) connect to this socket and
send Newline-Delimited JSON (NDJSON) messages to set provide-port values:

.. code-block:: json

   {"VehicleSpeed": 72.5}

When ``apx-node`` receives this command, it serializes the value into the node's local output virtual file
(``<Node>.out``) using the APX VM bytecode, which triggers transmission to the server. Fixed (``B[N]``) and dynamic
(``B[N*]``) byte-array ports accept JSON arrays of unsigned byte integers in the range ``0``–``255``, for example:

.. code-block:: json

   {"Payload": [102, 97, 108, 99, 111, 110]}

2. Require-Port Monitoring
~~~~~~~~~~~~~~~~~~~~~~~~~~

When any require-port on the node receives updated data from the APX server, ``apx-node`` deserializes the payload and
prints the signal change directly to standard output as JSON. In default mode:

.. code-block:: text

   "VehicleSpeed": 256

Byte-array ports (``B[N]`` and ``B[N*]``) serialize as JSON arrays of integers (``0``–``255``). For ``APX/1.3`` nodes,
require-port updates arriving while the port has zero connected providers (``.cin`` count ``0``) are suppressed so
initial default bounce-back values are not printed.

3. Structured NDJSON Output Mode
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Passing ``--ndjson`` switches ``stdout`` to a strict line-delimited JSON event stream intended for test harnesses and
machine-readable consumers. Every line on ``stdout`` is a single valid JSON object terminated by ``\n`` and flushed
immediately under an internal output mutex; all startup/shutdown banners are suppressed and all errors are written to
``stderr``.

Event types (lowercase ``snake_case``):

* **Connection lifecycle and server errors**:

  .. code-block:: json

     {"event":"connected"}
     {"event":"disconnected"}
     {"event":"reconnecting","attempt":1,"delay_ms":500}
     {"event":"error","node":"Sensor","code":70,"message":"Signature verification failure"}

  The ``"node"`` field on ``"error"`` events is omitted when the error is not associated with a specific node.

* **Require-port signal updates**:

  .. code-block:: json

     {"event":"signal","node":"Display","port":"VehicleSpeed","value":256}

  Includes ``"node"`` so multi-node ``apx-node`` processes can unambiguously attribute every signal update.

* **Port connector count updates** (``APX/1.3`` ``.cin`` / ``.cout`` files):

  .. code-block:: json

     {"event":"port_count","node":"Display","port":"VehicleSpeed","direction":"require","count":1}
     {"event":"port_count","node":"Sensor","port":"VehicleSpeed","direction":"provide","count":1}

  Emitted using delta-from-zero semantics: ports already connected on initial synchronization emit ``count > 0``,
  unconnected ports remain quiet, and on server disconnect any previously connected port emits ``"count": 0`` before
  ``{"event":"disconnected"}``.

4. Cryptographic Signature Discovery (RMFP/1.1)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

When supplied with ``EngineNode.apx``, ``apx-node`` checks for companion signature files in the same directory:

* ``EngineNode.apx.sig``
* ``EngineNode.sig``

If found, ``apx-node`` reads the 64-byte raw binary ECDSA NIST P-256 signature, initializes the Remote File Protocol
in version 1.1 mode, and authenticates the definition file to the server.

Usage Examples
--------------

Compressed Definition Transfer
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Select definition compression explicitly:

.. code-block:: bash

   apx-node --compressed -c /tmp/apx.socket EngineNode.apx

Companion signatures are discovered as usual and authenticate the original
definition text. Add ``--no-signature`` to publish unsigned. Compression is
honored even when the encoded definition is larger than its plain-text form.
There is currently no command-line compression-level option; applications
using the C client API can select a level explicitly.

Standard Local Run
~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-node nodes/SensorNode.apx

Connect with Custom Socket Paths
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-node -c /tmp/apx_custom.socket -b /tmp/sensor_ctrl.socket nodes/SensorNode.apx

Connect Over TLS with Mutual Authentication (mTLS)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-node --tls \
     --ca-cert certs/ca_cert.pem \
     --client-cert certs/client_cert.pem \
     --client-key certs/client_key.pem \
     -c 127.0.0.1:5020 \
     nodes/SecureNode.apx

Connect Over Linux VSOCK (Guest to Host)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-node --vsock 2:52000 nodes/SensorNode.apx

Send Signal Updates via Netcat (NDJSON)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   echo '{"VehicleSpeed": 75}' | nc -q 0 -U /tmp/apx_node.socket

Machine-Readable NDJSON Output with Auto-Reconnect
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-node --ndjson --reconnect --reconnect-initial-ms 250 --reconnect-max-ms 5000 \
     -c /tmp/apx.socket nodes/Display.apx
