"""
Integration tests for apxmon CLI diagnostic application and APX diagnostic protocol.
"""

import json
import os
import re
import select
import subprocess
import time
from pathlib import Path
import pytest
from conftest import _set_pdeathsig, wait_for_unix_socket, ApxServerInstance, ApxNodeInstance, ApxControl


@pytest.fixture
def apx_server_with_monitor(tmp_path: Path, apx_server_bin: str):
    """
    Starts an apx-server instance configured with both standard socket
    extension and the monitor diagnostic extension on UNIX domain sockets.
    """
    server_socket = str(tmp_path / "apx.socket")
    monitor_socket = str(tmp_path / "monitor.socket")
    config_file = str(tmp_path / "server.json")

    config = {
        "socket-server-extension": {
            "unix-file": server_socket
        },
        "monitor-extension": {
            "enabled": True,
            "socket-file": monitor_socket
        }
    }

    with open(config_file, "w", encoding="utf-8") as f:
        json.dump(config, f)

    r_fd, w_fd = os.pipe()
    os.set_inheritable(w_fd, True)

    cmd = [apx_server_bin, "--ready-fd", str(w_fd), config_file]
    startup_wall_ns = time.time_ns()
    startup_monotonic_ns = time.monotonic_ns()
    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        pass_fds=(w_fd,),
        preexec_fn=_set_pdeathsig,
    )
    os.close(w_fd)

    rlist, _, _ = select.select([r_fd], [], [], 3.0)
    assert rlist, "Server did not signal readiness in time"
    os.read(r_fd, 1)
    os.close(r_fd)
    ready_wall_ns = time.time_ns()
    ready_monotonic_ns = time.monotonic_ns()

    wait_for_unix_socket(server_socket, timeout=3.0)
    wait_for_unix_socket(monitor_socket, timeout=3.0)

    server = ApxServerInstance(proc, server_socket, tmp_path, config_path=config_file)
    server.monitor_socket = monitor_socket
    server.startup_wall_time_ns = (startup_wall_ns, ready_wall_ns)
    server.startup_monotonic_time_ns = (startup_monotonic_ns, ready_monotonic_ns)

    yield server

    server.stop(timeout=3.0)
    assert server.process.returncode == 0, (
        f"Server exited with unexpected code: {server.process.returncode}\n"
        f"Stderr: {server.stderr}\nStdout: {server.stdout}"
    )


def test_apxmon_help_and_version(apxmon_bin: str):
    """Verify that apxmon responds to -h and -v."""
    res = subprocess.run([apxmon_bin, "-h"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
    assert "Usage: apx-mon [OPTIONS] COMMAND" in res.stdout
    assert "info" in res.stdout
    assert "clients" in res.stdout
    assert "nodes" in res.stdout
    assert "routing" in res.stdout
    assert "get-apx" in res.stdout
    assert "dump" in res.stdout
    assert "get-def" not in res.stdout
    assert "watch" in res.stdout

    res_ver = subprocess.run([apxmon_bin, "-v"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
    assert "apx-mon" in res_ver.stdout


def test_apxmon_info(apx_server_with_monitor, apxmon_bin: str):
    """Verify apxmon info command in text and json format."""
    sock = apx_server_with_monitor.monitor_socket

    # Text output
    res = subprocess.run([apxmon_bin, "-c", sock, "info"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
    assert "Server Version:" in res.stdout
    assert "Uptime:" in res.stdout
    assert re.search(r"^Uptime:\s+\d+h \d+m \d+s \(\d+ ms\)$", res.stdout, re.MULTILINE)
    assert "Active Connections:" in res.stdout
    assert "Active Nodes:" in res.stdout

    # JSON output
    res_json = subprocess.run([apxmon_bin, "-c", sock, "--json", "info"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
    data = json.loads(res_json.stdout)
    assert "server_version" in data
    assert "uptime_ms" in data
    assert "active_connections" in data
    assert "active_nodes" in data
    assert "total_ports" in data
    assert isinstance(data["uptime_ms"], int)


def test_apxmon_server_uptime(apx_server_with_monitor, apxmon_bin: str):
    command = [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket, "--json", "info"]
    startup_wall_ns, ready_wall_ns = apx_server_with_monitor.startup_wall_time_ns
    startup_monotonic_ns, ready_monotonic_ns = apx_server_with_monitor.startup_monotonic_time_ns

    def query_info():
        before_ns = time.monotonic_ns()
        result = subprocess.run(command, capture_output=True, text=True, check=True, timeout=5.0)
        after_ns = time.monotonic_ns()
        data = json.loads(result.stdout)
        assert before_ns - ready_monotonic_ns <= data["uptime_ns"] <= after_ns - startup_monotonic_ns
        assert startup_wall_ns <= data["server_start_unix_ns"] <= ready_wall_ns
        assert data["uptime_ms"] == data["uptime_ns"] // 1_000_000
        return data

    first = query_info()
    second = query_info()
    assert second["server_start_unix_ns"] == first["server_start_unix_ns"]
    assert second["uptime_ns"] > first["uptime_ns"]


def test_apxmon_top_server_uptime(apx_server_with_monitor, apxmon_bin: str):
    process = subprocess.Popen(
        [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket, "top"],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        preexec_fn=_set_pdeathsig,
    )
    try:
        try:
            output, error = process.communicate(timeout=1.2)
        except subprocess.TimeoutExpired:
            process.terminate()
            output, error = process.communicate(timeout=5.0)
        assert process.returncode == 0, error
        uptime_lines = [line for line in output.splitlines() if line.startswith("Uptime:")]
        assert uptime_lines, output
        max_uptime_seconds = (
            time.monotonic_ns() - apx_server_with_monitor.startup_monotonic_time_ns[0]
        ) // 1_000_000_000
        for line in uptime_lines:
            sample = re.fullmatch(r"Uptime:\s+(\d+)h (\d+)m (\d+)s", line)
            assert sample is not None, line
            hours, minutes, seconds = map(int, sample.groups())
            assert 0 <= minutes < 60
            assert 0 <= seconds < 60
            assert 0 <= hours * 3600 + minutes * 60 + seconds <= max_uptime_seconds
    finally:
        if process.poll() is None:
            process.kill()
            process.communicate(timeout=5.0)


def test_apxmon_clients(apx_server_with_monitor, apxmon_bin: str):
    """Verify apxmon clients command in text and json format."""
    sock = apx_server_with_monitor.monitor_socket

    # Text output
    res = subprocess.run([apxmon_bin, "-c", sock, "clients"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
    assert "CONN_ID" in res.stdout
    assert "TYPE" in res.stdout
    assert "STATE" in res.stdout
    assert "NODE" in res.stdout

    # JSON output
    res_json = subprocess.run([apxmon_bin, "-c", sock, "--json", "clients"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
    clients = json.loads(res_json.stdout)
    assert isinstance(clients, list)
    if len(clients) > 0:
        assert "nodes" in clients[0]


def _spawn_node(cmd: list[str], apx_file: Path, bind_path: str | None = None) -> ApxNodeInstance:
    import shutil
    stdbuf_bin = shutil.which("stdbuf")
    if stdbuf_bin:
        cmd = [stdbuf_bin, "-oL", *cmd]
    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        bufsize=1,
        preexec_fn=_set_pdeathsig
    )
    return ApxNodeInstance(proc, apx_file, bind_path=bind_path)


def _wait_for_node(sock: str, apxmon_bin: str, node_name: str, timeout: float = 3.0) -> dict:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        res = subprocess.run(
            [apxmon_bin, "-c", sock, "--json", "nodes"],
            capture_output=True, text=True
        )
        if res.returncode == 0:
            try:
                nodes = json.loads(res.stdout)
                for node in nodes:
                    if node.get("node_name") == node_name:
                        return node
            except Exception:
                pass
        time.sleep(0.05)
    raise TimeoutError(f"Node '{node_name}' did not register in server within {timeout}s")


def test_apxmon_nodes_and_get_apx(apx_server_with_monitor, apxmon_bin: str, apx_node_bin: str, tmp_path: Path):
    """Verify nodes listing and get-apx command."""
    sock = apx_server_with_monitor.monitor_socket
    repo_root = Path(__file__).resolve().parent.parent
    sender_apx = repo_root / "example" / "nodes" / "unsigned_sender.apx"
    assert sender_apx.is_file()

    # Start unsigned_sender node connected to the server's primary socket
    node_cmd = [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "--no-bind", str(sender_apx)]
    node = _spawn_node(node_cmd, sender_apx)

    try:
        assert node.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
        _wait_for_node(sock, apxmon_bin, "unsigned_sender", timeout=3.0)

        # Run nodes in text format
        res = subprocess.run([apxmon_bin, "-c", sock, "nodes"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
        assert "CONN_ID" in res.stdout
        assert "NODE_NAME" in res.stdout
        assert "unsigned_sender" in res.stdout

        # Run nodes in json format
        res_json = subprocess.run([apxmon_bin, "-c", sock, "--json", "nodes"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
        nodes = json.loads(res_json.stdout)
        assert isinstance(nodes, list)
        matching = [n for n in nodes if n.get("node_name") == "unsigned_sender"]
        assert len(matching) == 1
        assert matching[0]["provide_port_count"] >= 1

        # Run get-apx in text format
        res_def = subprocess.run([apxmon_bin, "-c", sock, "get-apx", "unsigned_sender"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        assert res_def.returncode == 0, f"res_def failed:\nstdout: {res_def.stdout}\nstderr: {res_def.stderr}"
        assert "APX/1.3" in res_def.stdout
        assert 'N"unsigned_sender"' in res_def.stdout

        # Run get-apx in json format
        res_def_json = subprocess.run([apxmon_bin, "-c", sock, "--json", "get-apx", "unsigned_sender"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        assert res_def_json.returncode == 0, f"res_def_json failed:\nstdout: {res_def_json.stdout}\nstderr: {res_def_json.stderr}"
        def_obj = json.loads(res_def_json.stdout)
        assert def_obj.get("node_name") == "unsigned_sender"
        assert "APX/1.3" in def_obj.get("definition", "")
    finally:
        node.stop()


@pytest.mark.parametrize(
    ("arguments", "expected_error"),
    [
        (["get-apx"], "Error: 'get-apx' requires a node name argument"),
        (["dump"], "Error: 'dump' requires a node name argument"),
        (["get-def", "apx_sender"], "Error: Unknown command 'get-def'"),
    ],
)
def test_apxmon_get_apx_usage_errors(
    apx_server_with_monitor, apxmon_bin: str, arguments: list[str], expected_error: str,
):
    result = subprocess.run(
        [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket, *arguments],
        capture_output=True, text=True, timeout=5.0,
    )
    assert result.returncode == 1
    assert expected_error in result.stderr


def test_apxmon_routing(apx_server_with_monitor, apxmon_bin: str, apx_node_bin: str):
    """Verify routing and routing --unconnected command."""
    sock = apx_server_with_monitor.monitor_socket
    repo_root = Path(__file__).resolve().parent.parent
    listener_apx = repo_root / "example" / "nodes" / "unsigned_listener.apx"
    sender_apx = repo_root / "example" / "nodes" / "unsigned_sender.apx"

    # Start listener node
    listener_cmd = [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "--no-bind", str(listener_apx)]
    listener = _spawn_node(listener_cmd, listener_apx)

    try:
        assert listener.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
        _wait_for_node(sock, apxmon_bin, "unsigned_listener", timeout=3.0)

        # Before sender is connected: VehicleSpeed should be unconnected
        res_unconn = subprocess.run([apxmon_bin, "-c", sock, "routing", "--unconnected"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
        assert "VehicleSpeed" in res_unconn.stdout
        assert "-" in res_unconn.stdout
        assert "unsigned_listener" in res_unconn.stdout

        res_unconn_json = subprocess.run([apxmon_bin, "-c", sock, "--json", "routing", "--unconnected"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
        unconn_list = json.loads(res_unconn_json.stdout)
        assert any(item.get("port_name") == "VehicleSpeed" for item in unconn_list)

        # Test --no-provider
        res_np = subprocess.run([apxmon_bin, "-c", sock, "routing", "--no-provider"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
        assert "VehicleSpeed" in res_np.stdout
        assert "unsigned_listener" in res_np.stdout

        res_np_strip = subprocess.run([apxmon_bin, "-c", sock, "routing", "--no-provider", "--strip-id"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
        assert "VehicleSpeed" in res_np_strip.stdout
        assert "unsigned_listener" in res_np_strip.stdout
        assert ":" not in res_np_strip.stdout

        # Start sender node
        sender_cmd = [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "--no-bind", str(sender_apx)]
        sender = _spawn_node(sender_cmd, sender_apx)

        try:
            assert sender.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
            _wait_for_node(sock, apxmon_bin, "unsigned_sender", timeout=3.0)

            # Route should now exist
            res_routes = subprocess.run([apxmon_bin, "-c", sock, "routing"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
            assert "VehicleSpeed" in res_routes.stdout

            res_routes_json = subprocess.run([apxmon_bin, "-c", sock, "--json", "routing"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
            route_list = json.loads(res_routes_json.stdout)
            assert any(item.get("port_name") == "VehicleSpeed" for item in route_list)
        finally:
            sender.stop()
    finally:
        listener.stop()


@pytest.mark.parametrize("flag", [None, "--unconnected", "--all", "--no-provider", "--no-consumer", "--no-requester"])
def test_apxmon_routing_empty(apx_server_with_monitor, apxmon_bin: str, flag: str | None):
    args = ["routing", *([flag] if flag else [])]
    command = [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket]
    result = subprocess.run([*command, *args], capture_output=True, text=True, check=True, timeout=5.0)
    lines = result.stdout.splitlines()
    expected_header = (
        ["PORT_NAME", "NODE"]
        if flag in ("--no-provider", "--no-consumer", "--no-requester")
        else ["PORT_NAME", "PROVIDER_NODE", "REQUIRER_NODE"]
    )
    assert len(lines) == 2
    assert lines[0].split() == expected_header
    result_json = subprocess.run(
        [*command, "--json", *args], capture_output=True, text=True, check=True, timeout=5.0
    )
    data = json.loads(result_json.stdout)
    if flag == "--all":
        assert data == {"routes": [], "unconnected": []}
    else:
        assert data == []


@pytest.mark.parametrize("json_output", [False, True], ids=["text", "json"])
def test_apxmon_routing_sorted_by_port_name(
    apx_server_with_monitor, apxmon_bin: str, apx_node_bin: str, tmp_path: Path, json_output: bool
):
    definitions = [
        ("SortProvider", 'P"Zulu"C\nP"Mike"C\nP"Charlie"C\nP"Yankee"C\nP"Bravo"C\n'),
        ("SortRequirer", 'R"Zulu"C\nR"Mike"C\nR"Charlie"C\nR"Xray"C\nR"Alpha"C\n'),
    ]
    connected = ["Charlie", "Mike", "Zulu"]
    unconnected = ["Alpha", "Bravo", "Xray", "Yankee"]
    command = [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket]
    nodes = []
    try:
        for node_name, ports in definitions:
            definition = tmp_path / f"{node_name}.apx"
            definition.write_text(f'APX/1.3\nN"{node_name}"\n{ports}', encoding="utf-8")
            node = _spawn_node(
                [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "--no-bind", str(definition)],
                definition,
            )
            nodes.append(node)
            assert node.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)

        deadline = time.monotonic() + 3.0
        while True:
            result = subprocess.run(
                [*command, "--json", "routing", "--all"],
                capture_output=True, text=True, check=True, timeout=5.0,
            )
            data = json.loads(result.stdout)
            if len(data["routes"]) == 3 and len(data["unconnected"]) == 4:
                break
            assert time.monotonic() < deadline, data
            time.sleep(0.05)

        cases = [
            (None, connected),
            ("--unconnected", unconnected),
            ("--all", ["Alpha", "Bravo", "Charlie", "Mike", "Xray", "Yankee", "Zulu"]),
            ("--no-provider", ["Alpha", "Xray"]),
            ("--no-consumer", ["Bravo", "Yankee"]),
            ("--no-requester", ["Bravo", "Yankee"]),
        ]
        for flag, expected in cases:
            for strip_args in ([[]] if json_output else [[], ["--strip-id"]]):
                result = subprocess.run(
                    [
                        *command, *(["--json"] if json_output else []), "routing",
                        *([flag] if flag else []), *strip_args,
                    ],
                    capture_output=True, text=True, check=True, timeout=5.0,
                )
                if json_output:
                    data = json.loads(result.stdout)
                    if flag == "--all":
                        assert [item["port_name"] for item in data["routes"]] == connected
                        assert [item["port_name"] for item in data["unconnected"]] == unconnected
                    else:
                        assert [item["port_name"] for item in data] == expected
                else:
                    assert [line.split()[0] for line in result.stdout.splitlines()[2:]] == expected
    finally:
        for node in reversed(nodes):
            node.stop()


@pytest.mark.parametrize("duplicate_names", [False, True])
def test_apxmon_routing_names_and_fanout(
    apx_server_with_monitor, apxmon_bin: str, apx_node_bin: str, tmp_path: Path, duplicate_names: bool
):
    provider = "PowertrainControllerWithALongName"
    requirers = (
        (provider, provider) if duplicate_names else ("Dashboard", "DiagnosticRecorderWithALongName")
    )
    port_name = "VehicleSpeedWithALongPortName"
    definitions = [
        (provider, f'P"{port_name}"C\nP"UnconsumedValue"C\n'),
        (requirers[0], f'R"{port_name}"C\nR"MissingValue"C\n'),
        (requirers[1], f'R"{port_name}"C\n'),
    ]
    nodes = []
    command = [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket]
    try:
        for index, (node_name, ports) in enumerate(definitions):
            subprocess.run(
                [*command, "info"], capture_output=True, text=True, check=True, timeout=5.0
            )
            definition = tmp_path / f"node_{index}.apx"
            definition.write_text(f'APX/1.3\nN"{node_name}"\n{ports}', encoding="utf-8")
            node = _spawn_node(
                [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "--no-bind", str(definition)],
                definition,
            )
            nodes.append(node)
            assert node.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)

        deadline = time.monotonic() + 3.0
        while True:
            result_json = subprocess.run(
                [*command, "--json", "routing"], capture_output=True, text=True, check=True, timeout=5.0
            )
            routes = json.loads(result_json.stdout)
            if len(routes) == 2:
                break
            assert time.monotonic() < deadline, routes
            time.sleep(0.05)

        for route in routes:
            assert set(route) == {
                "port_name", "provide_node_id", "provide_port_id", "require_node_id", "require_port_id"
            }
            assert route["port_name"] == port_name
            assert all(isinstance(value, int) for key, value in route.items() if key != "port_name")
        assert len({route["provide_node_id"] for route in routes}) == 1
        assert len({route["require_node_id"] for route in routes}) == 2

        result_nodes = subprocess.run(
            [*command, "--json", "nodes"], capture_output=True, text=True, check=True, timeout=5.0
        )
        node_items = json.loads(result_nodes.stdout)
        assert len(node_items) == 3
        assert len({node["connection_id"] for node in node_items}) == 3
        assert len({node["node_name"] for node in node_items}) == (1 if duplicate_names else 3)
        assert any(node["connection_id"] != node["node_id"] for node in node_items)
        endpoints = {
            node["node_id"]: f'{node["connection_id"]}:{node["node_name"]}' for node in node_items
        }

        result = subprocess.run(
            [*command, "routing"], capture_output=True, text=True, check=True, timeout=5.0
        )
        lines = result.stdout.splitlines()
        assert lines[0].split() == ["PORT_NAME", "PROVIDER_NODE", "REQUIRER_NODE"]
        rows = [line.split() for line in lines[2:]]
        assert len(rows) == 2
        assert {tuple(row) for row in rows} == {
            (port_name, endpoints[route["provide_node_id"]], endpoints[route["require_node_id"]])
            for route in routes
        }
        for line, row in zip(lines[2:], rows):
            assert line.index(row[1]) == lines[0].index("PROVIDER_NODE")
            assert line.rindex(row[2]) == lines[0].index("REQUIRER_NODE")

        result_unconnected = subprocess.run(
            [*command, "routing", "--unconnected"], capture_output=True, text=True, check=True, timeout=5.0
        )
        result_unconnected_json = subprocess.run(
            [*command, "--json", "routing", "--unconnected"],
            capture_output=True, text=True, check=True, timeout=5.0,
        )
        unconnected = json.loads(result_unconnected_json.stdout)
        assert len(unconnected) == 2
        assert {port["port_name"] for port in unconnected} == {"UnconsumedValue", "MissingValue"}
        for port in unconnected:
            assert set(port) == {"node_id", "port_id", "direction", "reason", "port_name"}
            assert isinstance(port["node_id"], int)
            assert isinstance(port["port_id"], int)
        expected_unconn_rows = {
            ("UnconsumedValue", endpoints[port["node_id"]], "-") if port["direction"] == "PROVIDE"
            else ("MissingValue", "-", endpoints[port["node_id"]])
            for port in unconnected
        }
        assert {tuple(line.split()) for line in result_unconnected.stdout.splitlines()[2:]} == expected_unconn_rows

        # Also test --all
        result_all = subprocess.run(
            [*command, "routing", "--all"], capture_output=True, text=True, check=True, timeout=5.0
        )
        all_lines = result_all.stdout.splitlines()
        assert all_lines[0].split() == ["PORT_NAME", "PROVIDER_NODE", "REQUIRER_NODE"]
        all_rows = [tuple(line.split()) for line in all_lines[2:]]
        assert len(all_rows) == len(routes) + len(unconnected)

        # Also test --no-provider
        result_np = subprocess.run(
            [*command, "routing", "--no-provider"], capture_output=True, text=True, check=True, timeout=5.0
        )
        np_lines = result_np.stdout.splitlines()
        assert np_lines[0].split() == ["PORT_NAME", "NODE"]
        assert any("MissingValue" in line for line in np_lines[2:])
        assert not any("UnconsumedValue" in line for line in np_lines[2:])

        result_np_strip = subprocess.run(
            [*command, "routing", "--no-provider", "--strip-id"], capture_output=True, text=True, check=True, timeout=5.0
        )
        np_strip_lines = result_np_strip.stdout.splitlines()
        assert np_strip_lines[0].split() == ["PORT_NAME", "NODE"]
        for line in np_strip_lines[2:]:
            parts = line.split()
            if parts[0] == "MissingValue":
                assert parts[1] == requirers[0]
                assert ":" not in parts[1]

        # Also test --no-consumer and alias --no-requester
        for flag in ["--no-consumer", "--no-requester"]:
            result_nc = subprocess.run(
                [*command, "routing", flag], capture_output=True, text=True, check=True, timeout=5.0
            )
            nc_lines = result_nc.stdout.splitlines()
            assert nc_lines[0].split() == ["PORT_NAME", "NODE"]
            assert any("UnconsumedValue" in line for line in nc_lines[2:])
            assert not any("MissingValue" in line for line in nc_lines[2:])

            result_nc_strip = subprocess.run(
                [*command, "routing", flag, "--strip-id"], capture_output=True, text=True, check=True, timeout=5.0
            )
            nc_strip_lines = result_nc_strip.stdout.splitlines()
            assert nc_strip_lines[0].split() == ["PORT_NAME", "NODE"]
            for line in nc_strip_lines[2:]:
                parts = line.split()
                if parts[0] == "UnconsumedValue":
                    assert parts[1] == provider
                    assert ":" not in parts[1]

        # Also test --unconnected with --strip-id
        result_unconn_strip = subprocess.run(
            [*command, "routing", "--unconnected", "--strip-id"], capture_output=True, text=True, check=True, timeout=5.0
        )
        unconn_strip_lines = result_unconn_strip.stdout.splitlines()
        assert unconn_strip_lines[0].split() == ["PORT_NAME", "PROVIDER_NODE", "REQUIRER_NODE"]
        for line in unconn_strip_lines[2:]:
            parts = line.split()
            if parts[0] == "UnconsumedValue":
                assert parts[1] == provider
                assert parts[2] == "-"
            elif parts[0] == "MissingValue":
                assert parts[1] == "-"
                assert parts[2] == requirers[0]

        # Also test routing with --strip-id
        result_routes_strip = subprocess.run(
            [*command, "routing", "--strip-id"], capture_output=True, text=True, check=True, timeout=5.0
        )
        routes_strip_lines = result_routes_strip.stdout.splitlines()
        assert routes_strip_lines[0].split() == ["PORT_NAME", "PROVIDER_NODE", "REQUIRER_NODE"]
        for line in routes_strip_lines[2:]:
            parts = line.split()
            assert parts[0] == port_name
            assert parts[1] == provider
            assert parts[2] in requirers
            assert ":" not in parts[1]
            assert ":" not in parts[2]
    finally:
        for node in reversed(nodes):
            node.stop()


@pytest.mark.parametrize("json_output", [False, True], ids=["text", "json"])
@pytest.mark.parametrize("selector_count", [1, 2])
def test_apxmon_watch(
    apx_server_with_monitor, apxmon_bin: str, apx_node_bin: str,
    apx_control: ApxControl, tmp_path: Path, json_output: bool, selector_count: int,
):
    """Verify live signal watch notifications via apxmon watch command."""
    sock = apx_server_with_monitor.monitor_socket
    repo_root = Path(__file__).resolve().parent.parent
    sender_apx = repo_root / "example" / "nodes" / "unsigned_sender.apx"

    bind_socket = str(tmp_path / "sender.socket")
    sender_cmd = [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "-b", bind_socket, str(sender_apx)]
    sender = _spawn_node(sender_cmd, sender_apx, bind_path=bind_socket)

    try:
        assert sender.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
        wait_for_unix_socket(bind_socket, timeout=3.0)
        _wait_for_node(sock, apxmon_bin, "unsigned_sender", timeout=3.0)

        # Launch apxmon watch as background process
        selectors = ["unsigned_sender:VehicleSpeed", "unsigned_sender:VehicleMode"][:selector_count]
        initial_values = [(1, 2, "FFFF"), (0, 1, "0F")][:selector_count]
        watch_cmd = [
            apxmon_bin, "-c", sock, *(["--json"] if json_output else []),
            "watch", *selectors,
        ]
        watch_proc = subprocess.Popen(
            watch_cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
            preexec_fn=_set_pdeathsig
        )

        try:
            assert watch_proc.stdout is not None
            deadline = time.monotonic() + 3.0
            buffer = b""
            received_signal = False
            subscribed = False
            mapped_selectors = 0
            received_initial = 0
            last_sequence = -1
            while not received_signal:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    break
                readable, _, _ = select.select([watch_proc.stdout], [], [], remaining)
                if not readable:
                    break
                chunk = os.read(watch_proc.stdout.fileno(), 4096)
                if not chunk:
                    break
                buffer += chunk
                while b"\n" in buffer:
                    raw_line, buffer = buffer.split(b"\n", 1)
                    line = raw_line.decode("utf-8")
                    max_timestamp_ns = (
                        time.monotonic_ns() - apx_server_with_monitor.startup_monotonic_time_ns[0]
                    )
                    if json_output:
                        entry = json.loads(line)
                        if entry.get("type") != "PORT_VALUE":
                            continue
                        assert isinstance(entry["timestamp_ns"], int)
                        assert 0 <= entry["timestamp_ns"] <= max_timestamp_ns
                        assert entry["sequence"] == last_sequence + 1
                        last_sequence = entry["sequence"]
                        port_id = entry["port_id"]
                        value_hex = entry["value_hex"]
                        value_size = len(value_hex) // 2
                    else:
                        if line.startswith("Subscribed "):
                            assert not subscribed
                            assert f"to {selector_count} selector(s)" in line
                            subscribed = True
                            continue
                        if line.startswith("  Selector #"):
                            assert subscribed
                            mapping = re.fullmatch(
                                r"  Selector #(\d+) -> Node \d+, Port (\d+) \(size=(\d+), status=0\)",
                                line,
                            )
                            assert mapping is not None, line
                            assert int(mapping.group(1)) == mapped_selectors
                            assert int(mapping.group(2)) == initial_values[mapped_selectors][0]
                            assert int(mapping.group(3)) == initial_values[mapped_selectors][1]
                            mapped_selectors += 1
                            continue
                        if not line.startswith("["):
                            continue
                        assert subscribed, f"Notification printed before subscription announcement: {line}"
                        assert mapped_selectors == selector_count, line
                        sample = re.fullmatch(
                            r"\[\+(\d+)\.(\d{3}) s\] Node \d+, Port (\d+): \(len=(\d+)\) 0x([0-9A-F]+)",
                            line,
                        )
                        assert sample is not None, line
                        seconds, milliseconds, port, size, value_hex = sample.groups()
                        timestamp_ms = int(seconds) * 1000 + int(milliseconds)
                        assert 0 <= timestamp_ms <= max_timestamp_ns // 1_000_000
                        port_id = int(port)
                        value_size = int(size)
                        assert len(value_hex) == value_size * 2
                    if received_initial < selector_count:
                        assert (port_id, value_size, value_hex) == initial_values[received_initial]
                        received_initial += 1
                        if received_initial == selector_count:
                            res = apx_control.set_signal("VehicleSpeed", 123, connect_path=bind_socket)
                            assert res.returncode == 0
                    else:
                        received_signal = port_id == 1 and value_hex == "7B00"
                    if received_signal:
                        break

            assert received_signal, "apxmon watch did not receive expected PORT_VALUE notification"
        finally:
            watch_proc.terminate()
            try:
                _, watch_error = watch_proc.communicate(timeout=3.0)
            except subprocess.TimeoutExpired:
                watch_proc.kill()
                _, watch_error = watch_proc.communicate(timeout=3.0)
            assert watch_proc.returncode == 0, watch_error
    finally:
        sender.stop()


def test_apxmon_watch_failed_subscription(apx_server_with_monitor, apxmon_bin: str):
    result = subprocess.run(
        [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket, "watch", "MissingNode:MissingPort"],
        capture_output=True, text=True, timeout=5.0,
    )
    assert result.returncode == 1
    assert result.stdout == ""
    assert result.stderr == "Error: Failed to subscribe to ports (error=12)\n"


@pytest.mark.parametrize("directions", ["provide", "require", "both", "none"])
def test_apxmon_dump(
    apx_server_with_monitor, apxmon_bin: str, apx_node_bin: str, tmp_path: Path, directions: str,
):
    node_name = "SnapshotNode"
    ports = ""
    expected = {}
    if directions in ("provide", "both"):
        ports += 'P"Speed"S:=100\nP"Bytes"C[20000]\n'
        expected["SnapshotNode.out"] = b"\x64\x00" + bytes(20000)
    if directions in ("require", "both"):
        ports += 'R"Requested"L:=0x01000002\n'
        expected["SnapshotNode.in"] = b"\x02\x00\x00\x01"
    definition_text = f'APX/1.3\nN"{node_name}"\n{ports}'
    definition = tmp_path / "source.apx"
    definition.write_text(definition_text, encoding="utf-8")
    node = _spawn_node(
        [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "--no-bind", str(definition)], definition
    )
    command = [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket]
    output_dir = tmp_path / "dump"
    output_dir.mkdir()
    try:
        assert node.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
        deadline = time.monotonic() + 3.0
        while True:
            nodes_result = subprocess.run(
                [*command, "--json", "nodes"], capture_output=True, text=True, check=True, timeout=5.0
            )
            listed = json.loads(nodes_result.stdout)
            if any(item["node_name"] == node_name for item in listed):
                break
            assert time.monotonic() < deadline, nodes_result.stdout
            time.sleep(0.05)

        # Existing files must be replaced, not appended to or left with trailing bytes.
        for name in expected:
            (output_dir / name).write_bytes(b"old" * 10000)
        result = subprocess.run(
            [*command, "dump", node_name], cwd=output_dir,
            capture_output=True, text=True, timeout=10.0,
        )
        assert result.returncode == 0, result.stderr
        assert {path.name for path in output_dir.iterdir()} == set(expected)
        for name, value in expected.items():
            assert (output_dir / name).read_bytes() == value
            assert f"Saved {name} ({len(value)} bytes)" in result.stdout
        result_json = subprocess.run(
            [*command, "--json", "dump", node_name], cwd=output_dir,
            capture_output=True, text=True, check=True, timeout=10.0,
        )
        assert json.loads(result_json.stdout) == [
            {"name": name, "size": len(value)} for name, value in expected.items()
        ]
        result_apx = subprocess.run(
            [*command, "get-apx", node_name], capture_output=True, text=True, check=True, timeout=10.0
        )
        assert result_apx.stdout == definition_text
    finally:
        node.stop()


def test_apxmon_dump_live_data(
    apx_server_with_monitor, apxmon_bin: str, apx_node_bin: str,
    apx_control: ApxControl, tmp_path: Path,
):
    repo_root = Path(__file__).resolve().parent.parent
    listener_definition = repo_root / "example" / "nodes" / "unsigned_listener.apx"
    sender_definition = repo_root / "example" / "nodes" / "unsigned_sender.apx"
    bind_socket = str(tmp_path / "sender.socket")
    listener = _spawn_node(
        [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "--no-bind", str(listener_definition)],
        listener_definition,
    )
    sender = _spawn_node(
        [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "-b", bind_socket, str(sender_definition)],
        sender_definition, bind_path=bind_socket,
    )
    command = [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket, "dump"]
    try:
        assert listener.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
        assert sender.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
        wait_for_unix_socket(bind_socket, timeout=3.0)
        assert listener.wait_for_output('"VehicleSpeed": 65535', timeout=3.0)
        for value in (100, 123):
            written = apx_control.set_signal("VehicleSpeed", value, connect_path=bind_socket)
            assert written.returncode == 0
            assert listener.wait_for_output(f'"VehicleSpeed": {value}', timeout=3.0)
            expected = b"\x0f" + value.to_bytes(2, "little") + b"\xff" * 4 + bytes(21)
            for name, extension in (("unsigned_sender", ".out"), ("unsigned_listener", ".in")):
                subprocess.run(
                    [*command, name], cwd=tmp_path,
                    capture_output=True, text=True, check=True, timeout=10.0,
                )
                assert (tmp_path / f"{name}{extension}").read_bytes() == expected
    finally:
        sender.stop()
        listener.stop()


def test_apxmon_node_selection(
    apx_server_with_monitor, apxmon_bin: str, apx_node_bin: str, tmp_path: Path,
):
    command = [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket]
    nodes = []
    try:
        for index, value in enumerate((17, 34)):
            definition = tmp_path / f"source_{index}.apx"
            definition.write_text(f'APX/1.3\nN"Duplicate"\nP"Value"C:={value}\n', encoding="utf-8")
            node = _spawn_node(
                [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "--no-bind", str(definition)], definition
            )
            nodes.append(node)
            assert node.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
        deadline = time.monotonic() + 3.0
        while True:
            result = subprocess.run(
                [*command, "--json", "nodes"], capture_output=True, text=True, check=True, timeout=5.0
            )
            listed = json.loads(result.stdout)
            if len(listed) == 2:
                break
            assert time.monotonic() < deadline, result.stdout
            time.sleep(0.05)

        (tmp_path / "Duplicate.out").write_bytes(b"unchanged")
        for subcommand in ("get-apx", "dump"):
            ambiguous = subprocess.run(
                [*command, subcommand, "Duplicate"], cwd=tmp_path,
                capture_output=True, text=True, timeout=5.0,
            )
            assert ambiguous.returncode == 1
            assert ambiguous.stdout == ""
            assert "multiple nodes named 'Duplicate'" in ambiguous.stderr
            assert "apx-mon nodes" in ambiguous.stderr
            assert "connection-id:node-name" in ambiguous.stderr
        assert (tmp_path / "Duplicate.out").read_bytes() == b"unchanged"

        observed = set()
        for item in listed:
            selector = f'{item["connection_id"]}:Duplicate'
            definition_result = subprocess.run(
                [*command, "get-apx", selector], capture_output=True, text=True, check=True, timeout=5.0
            )
            value = 17 if ":=17\n" in definition_result.stdout else 34
            assert f":={value}\n" in definition_result.stdout
            observed.add(value)
            definition_json = subprocess.run(
                [*command, "--json", "get-apx", selector],
                capture_output=True, text=True, check=True, timeout=5.0,
            )
            assert json.loads(definition_json.stdout) == {
                "node_name": "Duplicate", "definition": definition_result.stdout,
            }
            dumped = subprocess.run(
                [*command, "dump", selector], cwd=tmp_path,
                capture_output=True, text=True, check=True, timeout=5.0,
            )
            assert "Saved Duplicate.out (1 bytes)" in dumped.stdout
            assert (tmp_path / "Duplicate.out").read_bytes() == bytes([value])
        assert observed == {17, 34}

        for selector in ("MissingNode", "4294967294:Duplicate", "x:Duplicate", "4294967296:Duplicate", ":Duplicate"):
            for subcommand in ("get-apx", "dump"):
                result = subprocess.run(
                    [*command, subcommand, selector], cwd=tmp_path,
                    capture_output=True, text=True, timeout=5.0,
                )
                assert result.returncode == 1, (selector, result.stdout)
                assert result.stderr.startswith("Error:")
    finally:
        for node in reversed(nodes):
            node.stop()


def test_apxmon_large_definition(
    apx_server_with_monitor, apxmon_bin: str, apx_node_bin: str, tmp_path: Path,
):
    definition_text = 'APX/1.3\nN"LargeDefinition"\n' + "".join(
        f'P"Signal_{index:04d}_WithALongNameToExerciseMultiChunkDefinitionTransfers"C\n'
        for index in range(1500)
    )
    assert len(definition_text.encode()) > 65536
    definition = tmp_path / "large.apx"
    definition.write_text(definition_text, encoding="utf-8")
    node = _spawn_node(
        [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "--no-bind", str(definition)], definition
    )
    command = [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket]
    try:
        assert node.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
        deadline = time.monotonic() + 5.0
        while True:
            listed = subprocess.run(
                [*command, "--json", "nodes"],
                capture_output=True, text=True, check=True, timeout=10.0,
            )
            if any(item["provide_port_count"] == 1500 for item in json.loads(listed.stdout)):
                break
            assert time.monotonic() < deadline, (listed.stdout, node.output, node.stderr)
            time.sleep(0.05)
        while True:
            result = subprocess.run(
                [*command, "get-apx", "LargeDefinition"],
                capture_output=True, text=True, timeout=10.0,
            )
            if result.returncode == 0:
                break
            assert time.monotonic() < deadline, f"get-apx failed: {result.stderr}"
            time.sleep(0.05)
        assert result.stdout == definition_text
    finally:
        node.stop()


@pytest.mark.parametrize("failure", ["create", "write"])
def test_apxmon_dump_write_error(
    apx_server_with_monitor, apxmon_bin: str, apx_node_bin: str, tmp_path: Path, failure: str,
):
    definition = tmp_path / "source.apx"
    definition.write_text('APX/1.3\nN"WriteError"\nP"Value"C\n', encoding="utf-8")
    node = _spawn_node(
        [apx_node_bin, "-c", apx_server_with_monitor.socket_path, "--no-bind", str(definition)], definition
    )
    try:
        assert node.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
        _wait_for_node(apx_server_with_monitor.monitor_socket, apxmon_bin, "WriteError", timeout=3.0)
        if failure == "create":
            (tmp_path / "WriteError.out").mkdir()
        else:
            if not Path("/dev/full").exists():
                pytest.skip("write-failure test requires /dev/full")
            (tmp_path / "WriteError.out").symlink_to("/dev/full")
        result = subprocess.run(
            [apxmon_bin, "-c", apx_server_with_monitor.monitor_socket, "dump", "WriteError"],
            cwd=tmp_path, capture_output=True, text=True, timeout=5.0,
        )
        assert result.returncode == 1
        assert "Failed to save WriteError.out" in result.stderr
        if failure == "write":
            assert "File write failed" in result.stderr
        assert "Saved" not in result.stdout
    finally:
        node.stop()


def test_apxmon_tls_mtls(tmp_path: Path, apx_server_bin: str, apxmon_bin: str):
    """Verify that apxmon can connect to the monitor extension over TLS with mTLS."""
    import socket
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        monitor_port = s.getsockname()[1]

    repo_root = Path(__file__).resolve().parent.parent
    certs_dir = repo_root / "tests" / "certs"
    ca_cert = str(certs_dir / "ca_cert.pem")
    server_cert = str(certs_dir / "server_cert.pem")
    server_key = str(certs_dir / "server_key.pem")
    client_cert = str(certs_dir / "client_cert.pem")
    client_key = str(certs_dir / "client_key.pem")

    server_socket = str(tmp_path / "apx.socket")
    config_file = str(tmp_path / "server.json")

    config = {
        "socket-server-extension": {
            "unix-file": server_socket
        },
        "monitor-extension": {
            "enabled": True,
            "tcp-port": monitor_port,
            "bind-address": "127.0.0.1",
            "tls": {
                "server-cert": server_cert,
                "server-key": server_key,
                "ca-cert": ca_cert,
                "require-client-cert": True
            }
        }
    }

    with open(config_file, "w", encoding="utf-8") as f:
        json.dump(config, f)

    r_fd, w_fd = os.pipe()
    os.set_inheritable(w_fd, True)

    cmd = [apx_server_bin, "--ready-fd", str(w_fd), config_file]
    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        pass_fds=(w_fd,),
        preexec_fn=_set_pdeathsig,
    )
    os.close(w_fd)

    rlist, _, _ = select.select([r_fd], [], [], 3.0)
    assert rlist, "Server did not signal readiness in time"
    os.read(r_fd, 1)
    os.close(r_fd)

    try:
        # 1. Connect with valid client cert -> should succeed
        res = subprocess.run([
            apxmon_bin,
            "-c", f"127.0.0.1:{monitor_port}",
            "--tls",
            "--ca-cert", ca_cert,
            "--client-cert", client_cert,
            "--client-key", client_key,
            "info"
        ], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
        assert "Server Version:" in res.stdout

        # 2. Connect without client cert -> should fail due to require-client-cert
        res_fail = subprocess.run([
            apxmon_bin,
            "-c", f"127.0.0.1:{monitor_port}",
            "--tls",
            "--ca-cert", ca_cert,
            "info"
        ], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        assert res_fail.returncode != 0
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3.0)
        except subprocess.TimeoutExpired:
            proc.kill()
