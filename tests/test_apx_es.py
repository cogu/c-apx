"""
End-to-end multi-process interoperability tests for zero-heap APX-ES clients
communicating with live apx-server and dynamic apx-node instances.

Covers:
1. apx-es-simple-client (NumHeader16 default) <-> apx-server <-> apx-node + apx-control
   (.cin / .cout port connection counts 0 -> 1 -> 0 and bidirectional signal updates).
2. apx-es-simple-client with NumHeader32 framing over TCP loopback.
3. apx-es-ref-provider (pre-compressed DEFLATE + pre-signed ECDSA P-256) <->
   apx-server (require-signed-nodes=true, Level 2 .apxc cache) <-> apx-es-ref-consumer,
   including unsigned node NACK rejection and warm Level 2 cache hit on reconnect.
4. Throttled 32-byte TX MTU fragmentation stress test (--mtu 32) for
   PUBLISH_SIGNED_COMPRESSED_FILE, 728-byte compressed .apx, and 222-byte .out.
5. Server restart & client reconnect recovery (.cin / .cout reset to 0 on disconnect
   and clean re-synchronization after server restart).
"""

import json
import os
import select
import shutil
import socket
import subprocess
import time
from pathlib import Path

from conftest import ApxControl, ApxNodeInstance, ApxServerInstance, _set_pdeathsig, wait_for_unix_socket


def _find_free_tcp_port() -> int:
    for port in range(15000, 49000):
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            try:
                s.bind(("127.0.0.1", port))
                return port
            except OSError:
                continue
    raise RuntimeError("No free TCP port in 15000..49000")


def _start_custom_server(tmp_path: Path, apx_server_bin: str, config: dict) -> ApxServerInstance:
    unix_sock = config["socket-server-extension"].get("unix-file", "")
    config_file = str(tmp_path / "server.json")
    with open(config_file, "w", encoding="utf-8") as f:
        json.dump(config, f, indent=2)

    r_fd, w_fd = os.pipe()
    os.set_inheritable(w_fd, True)
    proc = subprocess.Popen(
        [apx_server_bin, "--ready-fd", str(w_fd), config_file],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        pass_fds=(w_fd,),
        preexec_fn=_set_pdeathsig,
    )
    os.close(w_fd)
    rlist, _, _ = select.select([r_fd], [], [], 3.0)
    assert rlist, "APX server did not signal readiness"
    os.read(r_fd, 1)
    os.close(r_fd)
    if unix_sock:
        wait_for_unix_socket(unix_sock, timeout=3.0)
    return ApxServerInstance(proc, unix_sock, tmp_path, config_path=config_file)


def _spawn_process(cmd: list[str], dummy_def: Path) -> ApxNodeInstance:
    stdbuf_bin = shutil.which("stdbuf")
    full_cmd = [stdbuf_bin, "-oL", *cmd] if stdbuf_bin else cmd
    proc = subprocess.Popen(
        full_cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        bufsize=1,
        preexec_fn=_set_pdeathsig,
    )
    return ApxNodeInstance(proc, dummy_def, bind_path=None)


def _spawn_dynamic_node(
    apx_node_bin: str, connect_sock: str, def_file: Path, bind_path: str | None = None
) -> ApxNodeInstance:
    cmd = [apx_node_bin, "-c", connect_sock]
    if bind_path is None:
        cmd.append("--no-bind")
    else:
        cmd.extend(["-b", bind_path])
    cmd.append(str(def_file))
    node = _spawn_process(cmd, def_file)
    node.bind_path = bind_path
    if bind_path is not None:
        wait_for_unix_socket(bind_path, timeout=3.0)
    return node


def test_apx_es_simple_client_numheader16_and_port_counts(
    tmp_path: Path,
    apx_server_bin: str,
    apx_node_bin: str,
    apx_es_simple_client_bin: str,
    apx_control: ApxControl,
):
    """Verify APX-ES SimpleClient (NumHeader16 default) with live apx-server and apx-node."""
    sender_def = tmp_path / "SpeedSender.apx"
    observer_def = tmp_path / "MovingObserver.apx"
    sender_def.write_text('APX/1.3\nN"SpeedSender"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")
    observer_def.write_text('APX/1.3\nN"MovingObserver"\nR"IsVehicleMoving"b:=false\n', encoding="utf-8")

    unix_sock = str(tmp_path / "apx.socket")
    server = _start_custom_server(
        tmp_path,
        apx_server_bin,
        {"socket-server-extension": {"unix-file": unix_sock}},
    )

    sender_bind = str(tmp_path / "sender.socket")
    es_client = None
    sender = None
    observer = None
    try:
        es_client = _spawn_process([apx_es_simple_client_bin, "-c", unix_sock], sender_def)
        assert es_client.wait_for_output("[apx-es-SimpleClient] Connected", timeout=3.0), (
            es_client.output + "\n" + es_client.stderr
        )

        observer = _spawn_dynamic_node(apx_node_bin, unix_sock, observer_def)
        assert es_client.wait_for_output("[apx-es-SimpleClient] IsVehicleMoving consumers = 1", timeout=3.0), (
            es_client.output
        )
        assert observer.wait_for_output('"IsVehicleMoving": false', timeout=3.0), observer.output

        sender = _spawn_dynamic_node(apx_node_bin, unix_sock, sender_def, bind_path=sender_bind)
        assert es_client.wait_for_output("[apx-es-SimpleClient] VehicleSpeed providers = 1", timeout=3.0), (
            es_client.output
        )

        apx_control.set_signal("VehicleSpeed", 25, connect_path=sender_bind)
        assert es_client.wait_for_output("[apx-es-SimpleClient] VehicleSpeed = 25", timeout=3.0), es_client.output
        assert es_client.wait_for_output("[apx-es-SimpleClient] IsVehicleMoving -> true", timeout=3.0), es_client.output
        assert observer.wait_for_output('"IsVehicleMoving": true', timeout=3.0), observer.output

        apx_control.set_signal("VehicleSpeed", 0, connect_path=sender_bind)
        assert es_client.wait_for_output("[apx-es-SimpleClient] VehicleSpeed = 0", timeout=3.0), es_client.output
        assert es_client.wait_for_output("[apx-es-SimpleClient] IsVehicleMoving -> false", timeout=3.0), es_client.output
        assert observer.wait_for_output('"IsVehicleMoving": false', timeout=3.0), observer.output

        sender.stop()
        sender = None
        assert es_client.wait_for_output("[apx-es-SimpleClient] VehicleSpeed providers = 0", timeout=3.0), (
            es_client.output
        )
    finally:
        if es_client is not None:
            es_client.stop()
        if observer is not None:
            observer.stop()
        if sender is not None:
            sender.stop()
        server.stop()

    assert es_client.process.returncode == 0, es_client.stderr
    assert server.process.returncode == 0, server.stderr


def test_apx_es_simple_client_numheader32_tcp(
    tmp_path: Path,
    apx_server_bin: str,
    apx_node_bin: str,
    apx_es_simple_client_bin: str,
    apx_control: ApxControl,
):
    """Verify APX-ES SimpleClient using NumHeader32 framing over TCP loopback."""
    sender_def = tmp_path / "SpeedSender.apx"
    observer_def = tmp_path / "MovingObserver.apx"
    sender_def.write_text('APX/1.3\nN"SpeedSender"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")
    observer_def.write_text('APX/1.3\nN"MovingObserver"\nR"IsVehicleMoving"b:=false\n', encoding="utf-8")

    unix_sock = str(tmp_path / "apx.socket")
    tcp_port = _find_free_tcp_port()
    server = _start_custom_server(
        tmp_path,
        apx_server_bin,
        {
            "socket-server-extension": {
                "unix-file": unix_sock,
                "tcp-port": tcp_port,
            }
        },
    )

    sender_bind = str(tmp_path / "sender.socket")
    es_client = None
    sender = None
    observer = None
    try:
        es_client = _spawn_process(
            [apx_es_simple_client_bin, "-c", f"127.0.0.1:{tcp_port}", "--framing", "nh32"], sender_def
        )
        assert es_client.wait_for_output("[apx-es-SimpleClient] Connected", timeout=3.0), (
            es_client.output + "\n" + es_client.stderr
        )

        observer = _spawn_dynamic_node(apx_node_bin, unix_sock, observer_def)
        sender = _spawn_dynamic_node(apx_node_bin, unix_sock, sender_def, bind_path=sender_bind)
        assert es_client.wait_for_output("[apx-es-SimpleClient] VehicleSpeed providers = 1", timeout=3.0), (
            es_client.output
        )

        apx_control.set_signal("VehicleSpeed", 77, connect_path=sender_bind)
        assert es_client.wait_for_output("[apx-es-SimpleClient] VehicleSpeed = 77", timeout=3.0), es_client.output
        assert observer.wait_for_output('"IsVehicleMoving": true', timeout=3.0), observer.output
    finally:
        if es_client is not None:
            es_client.stop()
        if observer is not None:
            observer.stop()
        if sender is not None:
            sender.stop()
        server.stop()

    assert es_client.process.returncode == 0, es_client.stderr
    assert server.process.returncode == 0, server.stderr


def test_apx_es_signed_compressed_ref_nodes_and_level2_cache(
    tmp_path: Path,
    apx_server_bin: str,
    apx_es_simple_client_bin: str,
    apx_es_ref_provider_bin: str,
    apx_es_ref_consumer_bin: str,
):
    """
    Verify APX-ES RefProvider (pre-compressed + ECDSA P-256 signed, NumHeader16)
    and APX-ES RefConsumer (ECDSA P-256 signed, NumHeader16) against apx-server
    with require-signed-nodes=true and Level 2 (.apxc) cache (cold + warm hit),
    plus NACK rejection of an unsigned APX-ES client.
    """
    repo_root = Path(__file__).resolve().parent.parent
    pubkey_path = repo_root / "tests" / "certs" / "client_pubkey.pem"
    cache_dir = tmp_path / "cache"
    unix_sock = str(tmp_path / "apx.socket")
    dummy_def = repo_root / "example" / "static_nodes" / "reference_nodes" / "RefConsumer.apx"

    server = _start_custom_server(
        tmp_path,
        apx_server_bin,
        {
            "apx-server": {
                "security": {
                    "require-signed-nodes": True,
                    "trusted-keys": [str(pubkey_path)],
                },
                "cache": {
                    "level": 2,
                    "path": str(cache_dir),
                },
            },
            "socket-server-extension": {"unix-file": unix_sock},
        },
    )

    unsigned = None
    provider1 = None
    provider2 = None
    consumer = None
    try:
        # 1. Unsigned APX-ES node must receive NACK when require-signed-nodes=true
        unsigned = _spawn_process([apx_es_simple_client_bin, "-c", unix_sock], dummy_def)
        assert unsigned.wait_for_output("[apx-es-SimpleClient] NACK", timeout=3.0), (
            unsigned.output + "\n" + unsigned.stderr
        )
        unsigned.stop()
        unsigned = None

        # 2. Signed + pre-compressed APX-ES provider & signed APX-ES consumer (cold cache)
        consumer = _spawn_process([apx_es_ref_consumer_bin, "-c", unix_sock], dummy_def)
        assert consumer.wait_for_output("[apx-es-RefConsumer] Connected", timeout=3.0), (
            consumer.output + "\n" + consumer.stderr
        )

        provider1 = _spawn_process([apx_es_ref_provider_bin, "-c", unix_sock], dummy_def)
        assert provider1.wait_for_output("[apx-es-RefProvider] Published values", timeout=3.0), (
            provider1.output + "\n" + provider1.stderr
        )

        assert consumer.wait_for_output("[apx-es-RefConsumer] AmbientTemp = 24", timeout=3.0), consumer.output
        assert consumer.wait_for_output("[apx-es-RefConsumer] GearMode = 3", timeout=3.0), consumer.output
        assert consumer.wait_for_output("[apx-es-RefConsumer] StatusText = APX-ES OK", timeout=3.0), consumer.output
        assert consumer.wait_for_output(
            "[apx-es-RefConsumer] DiagLog len=2 code0=404 label1=WARN", timeout=3.0
        ), consumer.output
        assert consumer.wait_for_output(
            "[apx-es-RefConsumer] Polled OdometerKm=42195 CanId=DEADBEEF", timeout=3.0
        ), consumer.output
        assert provider1.wait_for_output("[apx-es-RefProvider] ConsumerAck = 0xCAFE1234", timeout=3.0), (
            provider1.output
        )

        # Level 2 .apxc binary cache files must exist on disk
        apxc_files = list(cache_dir.rglob("*.apxc"))
        assert len(apxc_files) >= 2, f"Expected >=2 .apxc cache files, found {apxc_files}"

        # 3. Disconnect provider1 and reconnect provider2 (warm Level 2 cache hit)
        provider1.stop()
        provider1 = None
        assert consumer.wait_for_output("[apx-es-RefConsumer] AmbientTemp providers = 0", timeout=3.0), consumer.output

        provider2 = _spawn_process([apx_es_ref_provider_bin, "-c", unix_sock], dummy_def)
        assert provider2.wait_for_output("[apx-es-RefProvider] Published values", timeout=3.0), (
            provider2.output + "\n" + provider2.stderr
        )
        assert provider2.wait_for_output("[apx-es-RefProvider] ConsumerAck = 0xCAFE1234", timeout=3.0), (
            provider2.output
        )
    finally:
        for proc in (unsigned, provider1, provider2, consumer):
            if proc is not None:
                proc.stop()
        server.stop()

    assert server.process.returncode == 0, server.stderr


def test_apx_es_throttled_32b_mtu_fragmentation(
    tmp_path: Path,
    apx_server_bin: str,
    apx_es_ref_provider_bin: str,
    apx_es_ref_consumer_bin: str,
):
    """
    Stress-test APX-ES incremental TX fragmentation with a 32-byte MTU cap (--mtu 32)
    on both RefProvider (pre-compressed + signed) and RefConsumer over NumHeader16
    against live apx-server.
    """
    repo_root = Path(__file__).resolve().parent.parent
    pubkey_path = repo_root / "tests" / "certs" / "client_pubkey.pem"
    unix_sock = str(tmp_path / "apx.socket")
    dummy_def = repo_root / "example" / "static_nodes" / "reference_nodes" / "RefConsumer.apx"

    server = _start_custom_server(
        tmp_path,
        apx_server_bin,
        {
            "apx-server": {
                "security": {
                    "require-signed-nodes": True,
                    "trusted-keys": [str(pubkey_path)],
                },
            },
            "socket-server-extension": {"unix-file": unix_sock},
        },
    )

    provider = None
    consumer = None
    try:
        consumer = _spawn_process([apx_es_ref_consumer_bin, "-c", unix_sock, "--mtu", "32"], dummy_def)
        assert consumer.wait_for_output("[apx-es-RefConsumer] Connected", timeout=5.0), (
            consumer.output + "\n" + consumer.stderr
        )

        provider = _spawn_process([apx_es_ref_provider_bin, "-c", unix_sock, "--mtu", "32"], dummy_def)
        assert provider.wait_for_output("[apx-es-RefProvider] Published values", timeout=5.0), (
            provider.output + "\n" + provider.stderr
        )

        assert consumer.wait_for_output(
            "[apx-es-RefConsumer] DiagLog len=2 code0=404 label1=WARN", timeout=5.0
        ), consumer.output
        assert consumer.wait_for_output(
            "[apx-es-RefConsumer] Polled OdometerKm=42195 CanId=DEADBEEF", timeout=5.0
        ), consumer.output
        assert provider.wait_for_output("[apx-es-RefProvider] ConsumerAck = 0xCAFE1234", timeout=5.0), provider.output
    finally:
        if provider is not None:
            provider.stop()
        if consumer is not None:
            consumer.stop()
        server.stop()

    assert provider.process.returncode == 0, provider.stderr
    assert consumer.process.returncode == 0, consumer.stderr
    assert server.process.returncode == 0, server.stderr


def test_apx_es_server_restart_and_reconnect(
    tmp_path: Path,
    apx_server_bin: str,
    apx_node_bin: str,
    apx_es_simple_client_bin: str,
    apx_control: ApxControl,
):
    """
    Verify APX-ES SimpleClient drops .cin/.cout counts to 0 on server shutdown
    and cleanly re-synchronizes after apx-server restarts on the same socket.
    """
    sender_def = tmp_path / "SpeedSender.apx"
    observer_def = tmp_path / "MovingObserver.apx"
    sender_def.write_text('APX/1.3\nN"SpeedSender"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")
    observer_def.write_text('APX/1.3\nN"MovingObserver"\nR"IsVehicleMoving"b:=false\n', encoding="utf-8")

    unix_sock = str(tmp_path / "apx.socket")
    server1 = _start_custom_server(
        tmp_path,
        apx_server_bin,
        {"socket-server-extension": {"unix-file": unix_sock}},
    )
    server2 = None
    es_client = None
    sender = None
    observer = None
    try:
        es_client = _spawn_process([apx_es_simple_client_bin, "-c", unix_sock, "--reconnect"], sender_def)
        assert es_client.wait_for_output("[apx-es-SimpleClient] Connected", timeout=3.0), es_client.output

        sender_bind1 = str(tmp_path / "sender1.socket")
        sender = _spawn_dynamic_node(apx_node_bin, unix_sock, sender_def, bind_path=sender_bind1)
        assert es_client.wait_for_output("[apx-es-SimpleClient] VehicleSpeed providers = 1", timeout=3.0), (
            es_client.output
        )

        # Stop server1 -> APX-ES client must observe disconnect and zero .cin count
        sender.stop()
        sender = None
        server1.stop()
        server1 = None
        assert es_client.wait_for_output("[apx-es-SimpleClient] Disconnected", timeout=3.0), es_client.output
        assert es_client.wait_for_output("[apx-es-SimpleClient] VehicleSpeed providers = 0", timeout=3.0), (
            es_client.output
        )

        # Start server2 on the same socket -> APX-ES client reconnects automatically
        server2 = _start_custom_server(
            tmp_path,
            apx_server_bin,
            {"socket-server-extension": {"unix-file": unix_sock}},
        )
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline and es_client.output.count("[apx-es-SimpleClient] Connected") < 2:
            time.sleep(0.05)
        assert es_client.output.count("[apx-es-SimpleClient] Connected") >= 2, es_client.output

        sender_bind2 = str(tmp_path / "sender2.socket")
        observer = _spawn_dynamic_node(apx_node_bin, unix_sock, observer_def)
        sender = _spawn_dynamic_node(apx_node_bin, unix_sock, sender_def, bind_path=sender_bind2)
        apx_control.set_signal("VehicleSpeed", 55, connect_path=sender_bind2)
        assert es_client.wait_for_output("[apx-es-SimpleClient] VehicleSpeed = 55", timeout=3.0), es_client.output
        assert observer.wait_for_output('"IsVehicleMoving": true', timeout=3.0), observer.output
    finally:
        if es_client is not None:
            es_client.stop()
        if observer is not None:
            observer.stop()
        if sender is not None:
            sender.stop()
        if server1 is not None:
            server1.stop()
        if server2 is not None:
            server2.stop()

    assert es_client.process.returncode == 0, es_client.stderr
