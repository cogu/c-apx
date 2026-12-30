"""
Integration tests for apx-node --ndjson structured event output, port_count events,
JSON byte-array round-tripping, and --reconnect auto-reconnect support.
"""

import json
import os
import select
import shutil
import socket
import subprocess
import time
from pathlib import Path

import pytest

from conftest import ApxNodeInstance, ApxServerInstance, _set_pdeathsig, wait_for_unix_socket
from test_server_compressed_nodes import start_server


def parse_ndjson_lines(node: ApxNodeInstance) -> list[dict]:
    """Parse every line of node stdout as strict single-line JSON objects."""
    events: list[dict] = []
    for raw_line in node.lines:
        parsed = json.loads(raw_line)
        assert isinstance(parsed, dict), f"Expected JSON object on stdout, got: {raw_line!r}"
        events.append(parsed)
    return events


def wait_for_event(node: ApxNodeInstance, predicate, timeout: float = 3.0) -> dict:
    """Wait until an NDJSON stdout event satisfies predicate and return it."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        for raw_line in node.lines:
            ev = json.loads(raw_line)
            if predicate(ev):
                return ev
        time.sleep(0.01)
    parsed = [json.loads(line) for line in node.lines]
    raise AssertionError(
        f"Timed out waiting for matching NDJSON event.\n"
        f"Events seen ({len(parsed)}):\n{json.dumps(parsed, indent=2)}\n"
        f"Stderr:\n{node.stderr}"
    )


def wait_for_stderr(node: ApxNodeInstance, pattern: str, timeout: float = 3.0) -> bool:
    """Wait until pattern appears in stderr."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if pattern in node.stderr:
            return True
        time.sleep(0.01)
    return pattern in node.stderr


def send_json_line(bind_path: str, payload: dict) -> None:
    """Send a single NDJSON object to an apx-node JSON control socket."""
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
        client.connect(bind_path)
        client.sendall((json.dumps(payload) + "\n").encode("utf-8"))


def spawn_standalone_apx_node(
    apx_node_bin: str,
    connect_path: str,
    definition_files: list[Path],
    *,
    bind_path: str | None = None,
    extra_args: list[str] | None = None,
) -> ApxNodeInstance:
    """Spawn apx-node directly against an arbitrary socket path (may not exist yet)."""
    cmd = [apx_node_bin, "-c", connect_path]
    if bind_path is None:
        cmd.append("--no-bind")
    else:
        cmd.extend(["-b", bind_path])
    if extra_args:
        cmd.extend(extra_args)
    cmd.extend(str(p) for p in definition_files)

    stdbuf_bin = shutil.which("stdbuf")
    if stdbuf_bin:
        cmd = [stdbuf_bin, "-oL", *cmd]

    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        bufsize=1,
        preexec_fn=_set_pdeathsig,
    )
    node = ApxNodeInstance(proc, definition_files[0], bind_path=bind_path)
    if bind_path is not None:
        wait_for_unix_socket(bind_path, timeout=3.0)
    return node


def start_unix_server(apx_server_bin: str, tmp_path: Path, socket_path: str) -> ApxServerInstance:
    """Start an isolated apx-server bound to socket_path using --ready-fd."""
    r_fd, w_fd = os.pipe()
    os.set_inheritable(w_fd, True)
    socket_cfg = json.dumps({"unix-file": socket_path})
    proc = subprocess.Popen(
        [apx_server_bin, "--ready-fd", str(w_fd), "--socket-config", socket_cfg],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        pass_fds=(w_fd,),
        preexec_fn=_set_pdeathsig,
    )
    os.close(w_fd)
    rlist, _, _ = select.select([r_fd], [], [], 3.0)
    if not rlist:
        os.close(r_fd)
        proc.kill()
        out, err = proc.communicate()
        raise TimeoutError(f"apx-server timed out.\nStdout: {out.decode()}\nStderr: {err.decode()}")
    ready = os.read(r_fd, 1)
    os.close(r_fd)
    if not ready:
        out, err = proc.communicate()
        raise RuntimeError(f"apx-server exited early.\nStdout: {out.decode()}\nStderr: {err.decode()}")
    return ApxServerInstance(proc, socket_path, tmp_path)


def test_ndjson_strict_output_and_signal_events(apx_server: ApxServerInstance, spawn_apx_node, tmp_path: Path):
    """Verifies strict NDJSON stdout separation, connected/port_count/signal events, and stderr error routing."""
    provider_apx = tmp_path / "Sensor.apx"
    provider_apx.write_text('APX/1.3\nN"Sensor"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")

    consumer_apx = tmp_path / "Display.apx"
    consumer_apx.write_text('APX/1.3\nN"Display"\nR"VehicleSpeed"S:=0\n', encoding="utf-8")

    consumer = spawn_apx_node(consumer_apx, bind=False, extra_args=["--ndjson"])
    wait_for_event(consumer, lambda ev: ev == {"event": "connected"})

    provider = spawn_apx_node(provider_apx, bind=True, extra_args=["--ndjson"])
    assert provider.bind_path is not None
    wait_for_event(provider, lambda ev: ev == {"event": "connected"})

    wait_for_event(
        provider,
        lambda ev: ev
        == {
            "event": "port_count",
            "node": "Sensor",
            "port": "VehicleSpeed",
            "direction": "provide",
            "count": 1,
        },
    )
    wait_for_event(
        consumer,
        lambda ev: ev
        == {
            "event": "port_count",
            "node": "Display",
            "port": "VehicleSpeed",
            "direction": "require",
            "count": 1,
        },
    )

    send_json_line(provider.bind_path, {"VehicleSpeed": 256})
    wait_for_event(
        consumer,
        lambda ev: ev
        == {
            "event": "signal",
            "node": "Display",
            "port": "VehicleSpeed",
            "value": 256,
        },
    )

    # Invalid write on JSON control socket must go to stderr, never pollute stdout
    send_json_line(provider.bind_path, {"VehicleSpeed": "invalid"})
    assert wait_for_stderr(provider, "Write failed on port 'VehicleSpeed'"), (
        f"Expected write error on stderr.\nStderr:\n{provider.stderr}\nStdout:\n{provider.output}"
    )

    provider.stop()
    consumer.stop()
    assert provider.process.returncode == 0, provider.stderr
    assert consumer.process.returncode == 0, consumer.stderr

    # Every line emitted across the entire lifetime (including shutdown) must be valid JSON
    parse_ndjson_lines(provider)
    parse_ndjson_lines(consumer)


def test_ndjson_multi_node_disambiguation_and_port_counts(
    apx_server: ApxServerInstance, spawn_apx_node, tmp_path: Path
):
    """Verifies node disambiguation for multi-node apx-node and provide/require port_count 0->1->2->1->0 transitions."""
    sensor_apx = tmp_path / "Sensor.apx"
    sensor_apx.write_text('APX/1.3\nN"Sensor"\nP"VehicleSpeed"S:=5\n', encoding="utf-8")

    display_a_apx = tmp_path / "DisplayA.apx"
    display_a_apx.write_text('APX/1.3\nN"DisplayA"\nR"VehicleSpeed"S:=0\n', encoding="utf-8")

    display_b_apx = tmp_path / "DisplayB.apx"
    display_b_apx.write_text('APX/1.3\nN"DisplayB"\nR"VehicleSpeed"S:=0\n', encoding="utf-8")

    provider = spawn_apx_node(sensor_apx, bind=True, extra_args=["--ndjson"])
    assert provider.bind_path is not None
    wait_for_event(provider, lambda ev: ev == {"event": "connected"})

    # Single apx-node process hosting DisplayA and DisplayB
    multi_consumer = spawn_apx_node([display_a_apx, display_b_apx], bind=False, extra_args=["--ndjson"])
    wait_for_event(multi_consumer, lambda ev: ev == {"event": "connected"})

    wait_for_event(
        provider,
        lambda ev: ev.get("event") == "port_count"
        and ev.get("node") == "Sensor"
        and ev.get("port") == "VehicleSpeed"
        and ev.get("direction") == "provide"
        and ev.get("count") == 2,
    )
    wait_for_event(
        multi_consumer,
        lambda ev: ev
        == {
            "event": "port_count",
            "node": "DisplayA",
            "port": "VehicleSpeed",
            "direction": "require",
            "count": 1,
        },
    )
    wait_for_event(
        multi_consumer,
        lambda ev: ev
        == {
            "event": "port_count",
            "node": "DisplayB",
            "port": "VehicleSpeed",
            "direction": "require",
            "count": 1,
        },
    )

    send_json_line(provider.bind_path, {"VehicleSpeed": 120})
    wait_for_event(
        multi_consumer,
        lambda ev: ev == {"event": "signal", "node": "DisplayA", "port": "VehicleSpeed", "value": 120},
    )
    wait_for_event(
        multi_consumer,
        lambda ev: ev == {"event": "signal", "node": "DisplayB", "port": "VehicleSpeed", "value": 120},
    )

    # Connect a third consumer in a separate process to observe count -> 3 -> 2
    display_c_apx = tmp_path / "DisplayC.apx"
    display_c_apx.write_text('APX/1.3\nN"DisplayC"\nR"VehicleSpeed"S:=0\n', encoding="utf-8")
    extra_consumer = spawn_apx_node(display_c_apx, bind=False, extra_args=["--ndjson"])
    wait_for_event(
        provider,
        lambda ev: ev.get("event") == "port_count" and ev.get("count") == 3,
    )
    extra_consumer.stop()
    assert extra_consumer.process.returncode == 0
    wait_for_event(
        provider,
        lambda ev: ev.get("event") == "port_count" and ev.get("count") == 2,
    )

    # Disconnect provider: consumers see require count -> 0 and must NOT emit init bounce-back signal (value 0)
    provider.stop()
    assert provider.process.returncode == 0
    wait_for_event(
        multi_consumer,
        lambda ev: ev
        == {
            "event": "port_count",
            "node": "DisplayA",
            "port": "VehicleSpeed",
            "direction": "require",
            "count": 0,
        },
    )
    wait_for_event(
        multi_consumer,
        lambda ev: ev
        == {
            "event": "port_count",
            "node": "DisplayB",
            "port": "VehicleSpeed",
            "direction": "require",
            "count": 0,
        },
    )
    # Give a brief moment to verify no spurious value=0 bounce-back signal appears
    time.sleep(0.05)
    consumer_events = parse_ndjson_lines(multi_consumer)
    bounce_signals = [
        ev for ev in consumer_events if ev.get("event") == "signal" and ev.get("value") == 0
    ]
    assert bounce_signals == [], f"Unexpected unprovided bounce-back signals: {bounce_signals}"

    multi_consumer.stop()
    assert multi_consumer.process.returncode == 0
    parse_ndjson_lines(provider)
    parse_ndjson_lines(multi_consumer)


def test_ndjson_byte_arrays_fixed_and_dynamic(apx_server: ApxServerInstance, spawn_apx_node, tmp_path: Path):
    """Verifies JSON integer-array input and NDJSON output for fixed B[N], dynamic B[N*], and record byte-array fields."""
    provider_apx = tmp_path / "ByteSender.apx"
    provider_apx.write_text(
        'APX/1.3\n'
        'N"ByteSender"\n'
        'P"FixedBytes"B[4]:={0,0,0,0}\n'
        'P"DynBytes"B[16*]:={}\n'
        'P"Frame"{"Tag"C"Payload"B[8*]}:={0,{}}\n',
        encoding="utf-8",
    )

    consumer_apx = tmp_path / "ByteReceiver.apx"
    consumer_apx.write_text(
        'APX/1.3\n'
        'N"ByteReceiver"\n'
        'R"FixedBytes"B[4]:={0,0,0,0}\n'
        'R"DynBytes"B[16*]:={}\n'
        'R"Frame"{"Tag"C"Payload"B[8*]}:={0,{}}\n',
        encoding="utf-8",
    )

    consumer = spawn_apx_node(consumer_apx, bind=False, extra_args=["--ndjson"])
    wait_for_event(consumer, lambda ev: ev == {"event": "connected"})

    provider = spawn_apx_node(provider_apx, bind=True, extra_args=["--ndjson"])
    assert provider.bind_path is not None
    wait_for_event(provider, lambda ev: ev == {"event": "connected"})
    wait_for_event(
        consumer,
        lambda ev: ev.get("event") == "port_count" and ev.get("port") == "Frame" and ev.get("count") == 1,
    )

    # Fixed byte array B[4]
    send_json_line(provider.bind_path, {"FixedBytes": [0, 102, 255, 42]})
    wait_for_event(
        consumer,
        lambda ev: ev
        == {
            "event": "signal",
            "node": "ByteReceiver",
            "port": "FixedBytes",
            "value": [0, 102, 255, 42],
        },
    )

    # Dynamic byte array B[16*] ("falcon" bytes) and then empty []
    falcon = [102, 97, 108, 99, 111, 110]
    send_json_line(provider.bind_path, {"DynBytes": falcon})
    wait_for_event(
        consumer,
        lambda ev: ev
        == {
            "event": "signal",
            "node": "ByteReceiver",
            "port": "DynBytes",
            "value": falcon,
        },
    )

    send_json_line(provider.bind_path, {"DynBytes": []})
    wait_for_event(
        consumer,
        lambda ev: ev
        == {
            "event": "signal",
            "node": "ByteReceiver",
            "port": "DynBytes",
            "value": [],
        },
    )

    # Record containing a dynamic byte array field
    send_json_line(provider.bind_path, {"Frame": {"Tag": 7, "Payload": [1, 2, 3]}})
    wait_for_event(
        consumer,
        lambda ev: ev
        == {
            "event": "signal",
            "node": "ByteReceiver",
            "port": "Frame",
            "value": {"Tag": 7, "Payload": [1, 2, 3]},
        },
    )

    # Out-of-range byte (256) and boolean element must fail cleanly to stderr
    send_json_line(provider.bind_path, {"FixedBytes": [1, 2, 3, 256]})
    assert wait_for_stderr(provider, "Write failed on port 'FixedBytes'")
    send_json_line(provider.bind_path, {"DynBytes": [True]})
    assert wait_for_stderr(provider, "Write failed on port 'DynBytes'")

    provider.stop()
    consumer.stop()
    assert provider.process.returncode == 0
    assert consumer.process.returncode == 0
    parse_ndjson_lines(provider)
    parse_ndjson_lines(consumer)


def test_ndjson_server_error_event(tmp_path: Path, apx_server_bin: str, apx_node_bin: str):
    """Verifies that server-side rejection emits a structured NDJSON error event on stdout."""
    certs = Path(__file__).parent / "certs"
    socket_path = str(tmp_path / "secure_apx.socket")
    server = start_server(
        tmp_path,
        apx_server_bin,
        {
            "apx-server": {
                "security": {
                    "trusted-keys": [str(certs / "client_pubkey.pem")],
                    "require-signed-nodes": True,
                }
            },
            "socket-server-extension": {"unix-file": socket_path},
        },
    )
    node_apx = tmp_path / "UnsignedSensor.apx"
    node_apx.write_text('APX/1.2\nN"UnsignedSensor"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")

    node = spawn_standalone_apx_node(
        apx_node_bin,
        socket_path,
        [node_apx],
        bind_path=None,
        extra_args=["--ndjson", "--no-signature"],
    )
    try:
        err_ev = wait_for_event(node, lambda ev: ev.get("event") == "error", timeout=3.0)
        assert err_ev.get("node") == "UnsignedSensor"
        assert isinstance(err_ev.get("code"), int) and err_ev["code"] != 0
        assert isinstance(err_ev.get("message"), str) and len(err_ev["message"]) > 0
    finally:
        node.stop()
        server.stop()

    assert node.process.returncode == 0, node.stderr
    assert server.process.returncode == 0, server.stderr
    parse_ndjson_lines(node)


def test_apx_node_reconnect_across_server_restart_ndjson(
    tmp_path: Path, apx_server_bin: str, apx_node_bin: str
):
    """Verifies apx-node --ndjson --reconnect survives apx-server stop/restart and resumes routing."""
    socket_path = str(tmp_path / "reconnect_apx.socket")
    provider_apx = tmp_path / "Sensor.apx"
    provider_apx.write_text('APX/1.3\nN"Sensor"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")
    consumer_apx = tmp_path / "Display.apx"
    consumer_apx.write_text('APX/1.3\nN"Display"\nR"VehicleSpeed"S:=0\n', encoding="utf-8")

    server1 = start_unix_server(apx_server_bin, tmp_path, socket_path)
    provider_bind = str(tmp_path / "provider.socket")
    reconnect_args = ["--ndjson", "--reconnect", "--reconnect-initial-ms", "50", "--reconnect-max-ms", "150"]

    consumer = spawn_standalone_apx_node(
        apx_node_bin, socket_path, [consumer_apx], bind_path=None, extra_args=reconnect_args
    )
    provider = spawn_standalone_apx_node(
        apx_node_bin, socket_path, [provider_apx], bind_path=provider_bind, extra_args=reconnect_args
    )

    server2 = None
    try:
        wait_for_event(consumer, lambda ev: ev == {"event": "connected"})
        wait_for_event(provider, lambda ev: ev == {"event": "connected"})
        wait_for_event(
            consumer,
            lambda ev: ev.get("event") == "port_count" and ev.get("count") == 1,
        )

        send_json_line(provider_bind, {"VehicleSpeed": 42})
        wait_for_event(
            consumer,
            lambda ev: ev == {"event": "signal", "node": "Display", "port": "VehicleSpeed", "value": 42},
        )

        # Stop server: consumer must report port_count=0 before disconnected, then reconnecting
        server1.stop()
        assert server1.process.returncode == 0, server1.stderr

        wait_for_event(consumer, lambda ev: ev == {"event": "disconnected"}, timeout=3.0)
        wait_for_event(
            consumer,
            lambda ev: ev.get("event") == "reconnecting"
            and isinstance(ev.get("attempt"), int)
            and ev["attempt"] >= 1
            and isinstance(ev.get("delay_ms"), int)
            and ev["delay_ms"] > 0,
            timeout=3.0,
        )

        # Verify port_count -> 0 appeared before disconnected
        events_at_disconnect = parse_ndjson_lines(consumer)
        idx_zero = next(
            i
            for i, ev in enumerate(events_at_disconnect)
            if ev.get("event") == "port_count" and ev.get("count") == 0
        )
        idx_disc = next(
            i for i, ev in enumerate(events_at_disconnect) if ev.get("event") == "disconnected"
        )
        assert idx_zero < idx_disc, f"Expected port_count=0 before disconnected: {events_at_disconnect}"

        # Restart server on the same socket path
        server2 = start_unix_server(apx_server_bin, tmp_path, socket_path)

        # Wait until both nodes emit a second "connected" event
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline:
            c_conns = sum(1 for ev in parse_ndjson_lines(consumer) if ev.get("event") == "connected")
            p_conns = sum(1 for ev in parse_ndjson_lines(provider) if ev.get("event") == "connected")
            if c_conns >= 2 and p_conns >= 2:
                break
            time.sleep(0.02)
        else:
            raise AssertionError(
                f"Nodes did not reconnect.\nConsumer: {consumer.output}\nProvider: {provider.output}"
            )

        # Wait for port_count == 1 after second connected
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline:
            evs = parse_ndjson_lines(consumer)
            connected_indices = [i for i, ev in enumerate(evs) if ev.get("event") == "connected"]
            if len(connected_indices) >= 2 and any(
                ev.get("event") == "port_count" and ev.get("count") == 1
                for ev in evs[connected_indices[-1] :]
            ):
                break
            time.sleep(0.02)
        else:
            raise AssertionError(f"Consumer port_count did not recover:\n{consumer.output}")

        send_json_line(provider_bind, {"VehicleSpeed": 99})
        wait_for_event(
            consumer,
            lambda ev: ev == {"event": "signal", "node": "Display", "port": "VehicleSpeed", "value": 99},
            timeout=3.0,
        )
    finally:
        provider.stop()
        consumer.stop()
        if server2 is not None:
            server2.stop()
            assert server2.process.returncode == 0, server2.stderr
        elif server1.is_running:
            server1.stop()

    assert provider.process.returncode == 0, provider.stderr
    assert consumer.process.returncode == 0, consumer.stderr
    parse_ndjson_lines(provider)
    parse_ndjson_lines(consumer)


def test_apx_node_reconnect_start_before_server_and_sigterm_mid_backoff(
    tmp_path: Path, apx_server_bin: str, apx_node_bin: str
):
    """Verifies apx-node --reconnect starts before server, connects once server appears, and exits cleanly mid-backoff."""
    socket_path = str(tmp_path / "late_server.socket")
    node_apx = tmp_path / "LateSensor.apx"
    node_apx.write_text('APX/1.2\nN"LateSensor"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")

    # 1. Start node before server exists
    bind_path = str(tmp_path / "late_node.socket")
    node = spawn_standalone_apx_node(
        apx_node_bin,
        socket_path,
        [node_apx],
        bind_path=bind_path,
        extra_args=["--ndjson", "--reconnect", "--reconnect-initial-ms", "50", "--reconnect-max-ms", "150"],
    )
    server = None
    try:
        wait_for_event(node, lambda ev: ev.get("event") == "reconnecting", timeout=3.0)
        server = start_unix_server(apx_server_bin, tmp_path, socket_path)
        wait_for_event(node, lambda ev: ev == {"event": "connected"}, timeout=5.0)
    finally:
        node.stop()
        if server is not None:
            server.stop()
            assert server.process.returncode == 0, server.stderr

    assert node.process.returncode == 0, node.stderr
    parse_ndjson_lines(node)

    # 2. SIGTERM while sleeping in a long (5000ms) reconnect backoff must exit promptly
    dead_socket = str(tmp_path / "never_exists.socket")
    sleeper = spawn_standalone_apx_node(
        apx_node_bin,
        dead_socket,
        [node_apx],
        bind_path=None,
        extra_args=["--reconnect", "--reconnect-initial-ms", "5000", "--reconnect-max-ms", "10000"],
    )
    assert sleeper.wait_for_output("[APX-CONNECTION] Reconnecting (attempt=1", timeout=3.0), (
        f"Expected Reconnecting line in default mode.\nStdout:\n{sleeper.output}\nStderr:\n{sleeper.stderr}"
    )
    t0 = time.monotonic()
    sleeper.stop(timeout=2.0)
    elapsed = time.monotonic() - t0
    assert sleeper.process.returncode == 0, sleeper.stderr
    assert elapsed < 1.5, f"apx-node took too long to exit on SIGTERM mid-backoff: {elapsed:.2f}s"


def test_apx_node_cli_reconnect_and_ndjson_error_handling(apx_node_bin: str, tmp_path: Path):
    """Verifies CLI validation for --reconnect-* options and stderr-only failure in --ndjson mode."""
    node_apx = tmp_path / "Dummy.apx"
    node_apx.write_text('APX/1.2\nN"Dummy"\nP"Val"C:=0\n', encoding="utf-8")

    # --reconnect-initial-ms without --reconnect is rejected
    res = subprocess.run(
        [apx_node_bin, "--ndjson", "--reconnect-initial-ms", "100", "--no-bind", str(node_apx)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        timeout=3.0,
    )
    assert res.returncode != 0
    assert res.stdout == ""
    assert "require --reconnect" in res.stderr

    # Missing file with --ndjson writes nothing to stdout and reports error on stderr
    res2 = subprocess.run(
        [apx_node_bin, "--ndjson", "--no-bind", str(tmp_path / "nonexistent.apx")],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        timeout=3.0,
    )
    assert res2.returncode != 0
    assert res2.stdout == ""
    assert "Could not read file" in res2.stderr
