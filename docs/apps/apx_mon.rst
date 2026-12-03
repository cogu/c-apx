apx-mon
=======

``apx-mon`` is an interactive diagnostic and inspection utility for querying active state, routing tables, connected clients, and live signal values from a running :doc:`apx_server` daemon. It connects to the server's :doc:`../extensions/monitor` and provides both human-readable tabular output and machine-readable JSON/NDJSON streams.

Architecture & How It Works
---------------------------

``apx-mon`` interacts with ``apx-server`` via a dedicated, secure diagnostic session:

1. **Dedicated Diagnostic Endpoint**:
   Rather than connecting through the operational signal port (default ``5000``), ``apx-mon`` connects to the dedicated diagnostic listener hosted by ``monitor-extension`` (UNIX domain socket ``/tmp/apx.socket`` or TCP port ``5080``, with optional mutual TLS).

2. **RemoteFile v1.1 Stream Files**:
   The diagnostic protocol is layered entirely on RemoteFile v1.1 Stream Files (``FileStream``), avoiding custom socket framing:

   * **``apx.diag.v1.request``**: Published by ``apx-mon`` to transmit diagnostic requests to the server.
   * **``apx.diag.v1.response``**: Published by the server to return query results and command acknowledgments.
   * **``apx.diag.v1.notify``**: Published by the server for asynchronous port value notifications and invalidation events.

3. **Multiplexed Requests and Zero Idle Overhead**:
   Requests and responses carry 32-bit correlation IDs (``request_id``), allowing requests to be matched deterministically. The server maintains zero shadow copies or duplicate caches while idle; queries take immediate, read-only snapshots directly from internal server structures.

4. **Dynamic Node Definition Transfer**:
   When requesting node definitions with ``get-apx``, the server dynamically provisions a temporary APX file (``<NodeName>.apx``) and streams it directly across the RemoteFile channel.

Routing command handlers own the query-result arrays and coordinate fetching,
sorting, and cleanup. Separate helpers handle JSON serialization, node-label
formatting, filtering, and table rendering; these helpers borrow query results
and release only the temporary display data they create.

Synopsis
--------

.. code-block:: text

   apx-mon [OPTIONS] COMMAND [ARGS...]

Global Options
--------------

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Description
   * - ``-c <addr>``, ``--connect <addr>``
     - Address or path to the diagnostic endpoint. Accepts a UNIX domain socket path (e.g. ``/tmp/apx.socket`` or
       ``/run/apx/apx_monitor.socket``) or TCP hostname/IP with optional ``:port`` (e.g. ``127.0.0.1:5080``). Default
       on Linux: ``/tmp/apx.socket`` (or ``127.0.0.1:5080`` with ``--tls``). Default on Windows: ``127.0.0.1:5080``.
       Default TCP port when omitted: ``5080``.
   * - ``--tls``
     - Enable TLS transport for encrypted communication with the monitor endpoint. When ``-c`` is omitted, defaults to
       ``127.0.0.1:5080``.
   * - ``--ca-cert <file>``
     - Path to the trusted CA certificate (PEM) used to authenticate the APX server.
   * - ``--client-cert <file>``
     - Path to the client public certificate (PEM) for mutual TLS (mTLS) authentication.
   * - ``--client-key <file>``
     - Path to the client private key (PEM) for mutual TLS (mTLS) authentication.
   * - ``--json``
     - Emit structured JSON output (or newline-delimited JSON for streaming commands).
   * - ``-h``, ``--help``
     - Display command-line usage summary and exit.
   * - ``-v``, ``--version``
     - Display version information and exit.

Commands
--------

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Command
     - Description
   * - ``info``
     - Display server summary information, including server version, protocol version, start timestamp, uptime, and active connection/node/route counts.
   * - ``clients``
     - List all client and monitor connections currently established with the APX server.
   * - ``nodes``
     - List all registered APX nodes, their connection IDs, and provide/require port counts.
   * - ``routing [OPTIONS]``
     - List active signal routes or unconnected ports.
   * - ``get-apx <[connection_id:]node_name>``
     - Fetch and display the full APX IDL specification text (``.apx``) for the specified node.
   * - ``dump <[connection_id:]node_name>``
     - Save snapshots of the node's raw provide- and require-port buffers as ``node_name.out`` and ``node_name.in`` in the current directory, overwriting existing files.
   * - ``watch <selector...>``
     - Subscribe to live signal changes on one or more port selectors (e.g. ``NodeName:PortName`` or ``NodeID:PortID``). Streams updates continuously until interrupted.
   * - ``top``
     - Interactive terminal dashboard continuously displaying live server uptime, active connections, and registered node metrics at 1-second intervals.

Command Details
---------------

info
~~~~

Queries overall operational status from the APX server:

.. code-block:: text

   Server Version:     0.3.0
   Protocol Minor:     0
   Uptime:             1h 12m 34s
   Active Connections: 3
   Active Nodes:       2
   Active Routes:      14

In ``--json`` mode, returns a JSON object with numeric timestamps, millisecond uptimes, and resource counters.

clients
~~~~~~~

Displays a tabular summary of all active client sessions:

.. code-block:: text

   CONN_ID  TYPE       STATE        NODE                 ENDPOINT
   ----------------------------------------------------------------------
   1        CLIENT     CONNECTED    EngineController     127.0.0.1:48212
   2        CLIENT     CONNECTED    DashboardNode        127.0.0.1:48218
   3        MONITOR    CONNECTED    -                    /tmp/apx.socket

nodes
~~~~~

Lists each attached APX node along with its port statistics:

.. code-block:: text

   CONN_ID  NODE_NAME            PROVIDE_PORTS  REQUIRE_PORTS
   ----------------------------------------------------------------------
   1        EngineController     8              2
   2        DashboardNode        0              6

.. _apx-mon-routing:

routing
~~~~~~~

Inspects the server's signal routing table. Each row represents one active
route from a provide-port to a require-port, displayed as ``connection_id:node_name``:

.. code-block:: text

   PORT_NAME                PROVIDER_NODE        REQUIRER_NODE
   ----------------------------------------------------------------------
   CoolantTemp              1:EngineController   0:Dashboard
   EngineSpeed              1:EngineController   0:Dashboard
   VehicleSpeed             1:EngineController   0:Dashboard
   VehicleSpeed             1:EngineController   2:DataLogger

The ``connection_id:`` prefix matches the ``CONN_ID`` reported by ``apx-mon nodes``,
disambiguating nodes with identical names across different connections.

Except for ``--multi-provider``, rows are sorted by ``PORT_NAME`` in ascending,
case-sensitive order. With ``--all``, connected and unconnected ports are
interleaved in a single sorted table.

When invoked with ``--unconnected``, the command reveals ports that are not currently routed:

.. code-block:: text

   PORT_NAME                PROVIDER_NODE        REQUIRER_NODE
   ----------------------------------------------------------------------
   AmbientAirTemp           -                    0:Dashboard
   BatteryVoltage           1:EngineController   -
   VehicleSpeed             4:BackupController   (shadowed)

When multiple nodes provide the same port signature, only one provider is actively routed according to the server's ``multiple-provider-policy`` (``"first"`` or ``"last"``). Non-active standby providers are displayed with ``(shadowed)`` in the ``REQUIRER_NODE`` column of ``--unconnected`` and ``--all`` (and ``"reason": "SHADOWED"`` in ``--json`` mode).

When invoked with ``--multi-provider``, the command lists all ports that currently have two or more connected providers in chronological registration order:

.. code-block:: text

   PORT_NAME                PROVIDER_NODE        STATUS
   ----------------------------------------------------------------------
   VehicleSpeed             1:EngineController   ACTIVE
   VehicleSpeed             4:BackupController   (shadowed)

Options:

* ``--all``: Lists active routes and unconnected ports together in the three-column table.
* ``--unconnected``: Lists all unconnected ports (missing providers, missing consumers, or shadowed providers).
* ``--no-provider``: Lists require-ports waiting for a provider in a two-column table (``PORT_NAME``, ``NODE``).
* ``--no-requester`` (or ``--no-consumer``): Lists provide-ports waiting for a consumer in a two-column table (``PORT_NAME``, ``NODE``).
* ``--multi-provider``: Lists ports with multiple providers and indicates which provider is ``ACTIVE`` vs. ``(shadowed)``.
* ``--strip-id``: Omits the connection ID prefix from the node columns in tabular reports, displaying only the node name.

In ``--json`` mode, returns a JSON representation of the routes or unconnected ports.
Arrays use the same port-name ordering, except for ``--multi-provider``.
With ``--all``, the JSON object retains separate ``routes`` and ``unconnected``
arrays, each sorted independently.

get-apx
~~~~~~~

Retrieves the APX Interface Definition Language (IDL) text for any registered node:

.. code-block:: bash

   apx-mon get-apx EngineController

Both ``get-apx`` and ``dump`` accept a node name alone when it is unique on
the server. If multiple connections host that name, the server refuses the
request. Run ``apx-mon nodes`` to find the desired ``CONN_ID``, then use a
qualified selector:

.. code-block:: bash

   apx-mon get-apx 1:EngineController
   apx-mon dump 1:EngineController

Outputs the complete text definition directly to standard output:

.. code-block:: text

   APX/1.3
   N"EngineController"
   P"VehicleSpeed"S:=65535
   P"EngineSpeed"S:=65535
   P"CoolantTemp"C:=255

When combined with ``--json``, the definition is wrapped inside a JSON object: ``{"node_name": "EngineController", "definition": "..."}``.

dump
~~~~

Captures the server's current view of a node's port-data buffers without
adding an operational APX node:

.. code-block:: bash

   apx-mon dump EngineController

The server copies both buffers under one node-data lock, then transfers
immutable snapshots. The command writes ``EngineController.out`` for provide
ports and ``EngineController.in`` for require ports. Absent directions produce
no file. Existing snapshot files are overwritten; unrelated files are not
removed.

The saved files contain only the original binary port-data bytes, including
embedded zeros, without headers or text encoding. A connection prefix selects
the node but is not part of the local filename. Data is not decoded to JSON.
With ``--json``, stdout lists the saved filenames and sizes; the files remain
raw binary. Transfer or file-write failures produce an error and a nonzero
exit status.

watch
~~~~~

Subscribes to live port updates on specified node ports using the ``apx.diag.v1.notify`` event stream:

.. code-block:: bash

   apx-mon watch EngineController:VehicleSpeed EngineController:EngineSpeed

Each value change produces an immediate timestamped event line:

.. code-block:: text

   Subscribed (id=1) to 2 selector(s). Press Ctrl+C to stop.
     Selector #0 -> Node 1, Port 0 (size=2, status=0)
     Selector #1 -> Node 1, Port 1 (size=2, status=0)
   [+0.128 s] Node 1, Port 0: (len=2) 0x2710
   [+0.158 s] Node 1, Port 1: (len=2) 0x0BB8

In ``--json`` mode, events are streamed as Newline-Delimited JSON (NDJSON)
objects containing event type, timestamp, sequence numbers, and hexadecimal
payload values:

.. code-block:: json

   {"subscription_id":1,"event_type":1,"type":"PORT_VALUE","sequence":0,"timestamp_ns":128392100,"node_id":1,"port_id":0,"value_hex":"2710"}

top
~~~

Launches an interactive live monitoring dashboard. The display refreshes once per second, presenting real-time server uptime, active connections, and attached nodes. Press ``Ctrl+C`` to stop.

Usage Examples
--------------

1. Query Server Summary
~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-mon info

2. Connect via Custom UNIX Domain Socket
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-mon -c /run/apx/apx_monitor.socket clients

3. Connect Over TCP with JSON Output
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-mon -c 192.168.1.100:5080 --json nodes

4. Inspect Unconnected Ports
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-mon routing --unconnected

5. Live Watch Signal Changes
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-mon watch EngineController:VehicleSpeed

6. Connect with Mutual TLS (mTLS)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   apx-mon -c 127.0.0.1:5080 --tls \
     --ca-cert /etc/apx/certs/ca.pem \
     --client-cert /etc/apx/certs/monitor_client.pem \
     --client-key /etc/apx/certs/monitor_client.key \
     info
