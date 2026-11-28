"""
Tests for APX server lifecycle, readiness synchronization, and socket cleanup.
"""

import os
import socket
import pytest
from conftest import ApxServerInstance, wait_for_unix_socket


def test_server_startup_and_connect(apx_server: ApxServerInstance):
    """Verify that apx_server starts up cleanly and accepts client connections."""
    assert apx_server.is_running, "Server process should be running"
    assert os.path.exists(apx_server.socket_path), "UNIX socket file should exist"

    # Connect to the server socket
    client_sock = apx_server.connect()
    assert client_sock is not None
    client_sock.close()


def test_server_multiple_clients(apx_server: ApxServerInstance):
    """Verify that multiple clients can connect concurrently to the server."""
    clients = [apx_server.connect() for _ in range(5)]
    for client in clients:
        assert client.fileno() > 0
    for client in clients:
        client.close()


def test_server_graceful_shutdown_and_socket_cleanup(apx_server: ApxServerInstance):
    """Verify that SIGTERM triggers clean shutdown and removes the socket file."""
    socket_file = apx_server.socket_path
    assert os.path.exists(socket_file), "Socket file should exist while server is running"

    apx_server.stop()

    assert not apx_server.is_running, "Server should have stopped"
    assert apx_server.process.returncode == 0, (
        f"Server exited with unexpected code: {apx_server.process.returncode}\n"
        f"--- Server stderr ---\n{apx_server.stderr}"
    )
    assert not os.path.exists(socket_file), "Socket file should be unlinked/removed after server shutdown"


def test_wait_for_unix_socket_fallback(apx_server: ApxServerInstance):
    """Verify that active connect polling helper validates server readiness."""
    wait_for_unix_socket(apx_server.socket_path, timeout=1.0)


def test_server_socket_config_override(tmp_path, apx_server_bin: str):
    """Verify that --socket-config overrides socket settings in a base configuration file."""
    import json
    import subprocess
    import select
    from conftest import _set_pdeathsig

    base_socket = str(tmp_path / "base.socket")
    override_socket = str(tmp_path / "override.socket")
    config_file = str(tmp_path / "server.json")

    with open(config_file, "w", encoding="utf-8") as f:
        json.dump({
            "socket-server-extension": {
                "unix-file": base_socket
            }
        }, f)

    r_fd, w_fd = os.pipe()
    os.set_inheritable(w_fd, True)

    override_cfg = json.dumps({"unix-file": override_socket})
    cmd = [
        apx_server_bin,
        "--ready-fd", str(w_fd),
        "--socket-config", override_cfg,
        config_file
    ]
    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        pass_fds=(w_fd,),
        preexec_fn=_set_pdeathsig
    )
    os.close(w_fd)

    rlist, _, _ = select.select([r_fd], [], [], 3.0)
    assert rlist, "Server should signal ready"
    os.read(r_fd, 1)
    os.close(r_fd)

    assert os.path.exists(override_socket), "Override socket should have been created"
    assert not os.path.exists(base_socket), "Base socket should NOT have been created"

    # Connect to override socket
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(override_socket)
    s.close()

    proc.terminate()
    out, err = proc.communicate(timeout=3.0)
    assert proc.returncode == 0, (
        f"Server exited with unexpected code: {proc.returncode}\n"
        f"--- Server stderr ---\n{err.decode('utf-8', errors='replace')}"
    )
    assert not os.path.exists(override_socket), "Override socket should be cleaned up"


def test_server_survives_client_node_disconnect(
    apx_server: ApxServerInstance,
    spawn_apx_node,
):
    """
    Verify that when an APX client node disconnects (e.g. via SIGINT / SIGTERM),
    the server does not terminate (e.g. from unhandled SIGPIPE on socket writes)
    and continues serving remaining clients.
    """
    from pathlib import Path
    repo_root = Path(__file__).resolve().parent.parent
    listener_apx = repo_root / "example" / "nodes" / "unsigned_listener.apx"
    sender_apx = repo_root / "example" / "nodes" / "small_unsigned_sender.apx"

    assert listener_apx.is_file()
    assert sender_apx.is_file()

    # 1. Connect listener node
    listener = spawn_apx_node(listener_apx, bind=False)
    assert listener.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)

    # 2. Connect sender node
    sender = spawn_apx_node(sender_apx, bind=False)
    assert sender.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)

    # 3. Disconnect sender node via stop() (SIGINT)
    sender.stop()
    assert not sender.is_running

    # 4. Verify server is still running healthy
    assert apx_server.is_running, "Server terminated unexpectedly after client disconnect"
    assert apx_server.process.poll() is None

    # 5. Connect another client to confirm server still accepts and processes connections
    sender2 = spawn_apx_node(sender_apx, bind=False)
    assert sender2.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)
    assert apx_server.is_running

    sender2.stop()
    listener.stop()


def test_server_handshake_timeout_reclaims_slots_from_silent_clients(tmp_path, apx_server_bin: str):
    """
    Verify that silent clients that never send a RemoteFile greeting header are evicted
    after handshake-timeout-ms, freeing connection slots for legitimate clients.
    """
    import time
    from test_server_compressed_nodes import encode_numheader32, read_msg, start_server

    log_file = tmp_path / "server.log"
    server = start_server(tmp_path, apx_server_bin, {
        "apx-server": {
            "max-concurrent-connections": 2,
            "handshake-timeout-ms": 300,
        },
        "socket-server-extension": {"unix-file": str(tmp_path / "apx.socket")},
        "textlog-extension": {
            "enabled": True,
            "file-enabled": True,
            "file-path": str(log_file),
            "log-level": "WARNING",
        },
    })
    silent_sockets = []
    try:
        # Exhaust both connection slots with silent clients that never send a greeting.
        for _ in range(2):
            sock = server.connect()
            sock.settimeout(3.0)
            silent_sockets.append(sock)

        # Both silent sockets should be closed by the server after the handshake timeout expires.
        for sock in silent_sockets:
            assert sock.recv(64) == b""

        # Legitimate client can now connect and complete the RMFP/1.1 greeting handshake.
        legit = server.connect()
        try:
            legit.settimeout(3.0)
            legit.sendall(encode_numheader32(b"RMFP/1.1\nMessage-Size: 32\n\n"))
            accept_msg = read_msg(legit)
            assert len(accept_msg) >= 12
            assert int.from_bytes(accept_msg[4:8], "little") == 20  # RMF_CMD_ACCEPT_HEADER
        finally:
            legit.close()
        time.sleep(0.1)
    finally:
        for sock in silent_sockets:
            sock.close()
        server.stop()

    assert server.process.returncode == 0, server.stderr
    log_text = log_file.read_text()
    assert "Handshake timeout: closing inactive connection" in log_text


def test_server_handshake_timeout_disabled_when_zero(tmp_path, apx_server_bin: str):
    """Verify handshake-timeout-ms: 0 disables handshake eviction."""
    import select
    from test_server_compressed_nodes import encode_numheader32, read_msg, start_server

    server = start_server(tmp_path, apx_server_bin, {
        "apx-server": {"handshake-timeout-ms": 0},
        "socket-server-extension": {"unix-file": str(tmp_path / "apx.socket")},
    })
    sock = server.connect()
    try:
        sock.settimeout(3.0)
        # Wait 600ms without sending a greeting; server must keep the socket open.
        readable, _, _ = select.select([sock], [], [], 0.6)
        assert not readable, "Silent connection was unexpectedly closed when handshake-timeout-ms is 0"
        sock.sendall(encode_numheader32(b"RMFP/1.1\nMessage-Size: 32\n\n"))
        accept_msg = read_msg(sock)
        assert int.from_bytes(accept_msg[4:8], "little") == 20
    finally:
        sock.close()
        server.stop()

    assert server.process.returncode == 0, server.stderr


def test_server_rejects_oversized_greeting_and_message_without_leaking_slot(tmp_path, apx_server_bin: str):
    """Verify bogus 0x7FFFFFFF NumHeader32 frames (pre- and post-handshake) are rejected
    immediately without allocating memory or leaking connection slots (even with handshake-timeout-ms: 0).
    """
    import time
    from test_server_compressed_nodes import encode_numheader32, read_msg, start_server

    log_file = tmp_path / "server.log"
    server = start_server(tmp_path, apx_server_bin, {
        "apx-server": {
            "max-concurrent-connections": 1,
            "handshake-timeout-ms": 0,
        },
        "socket-server-extension": {"unix-file": str(tmp_path / "apx.socket")},
        "textlog-extension": {
            "enabled": True,
            "file-enabled": True,
            "file-path": str(log_file),
            "log-level": "WARNING",
        },
    })
    try:
        # 1. Pre-handshake: 4-byte NumHeader32 claiming 0x7FFFFFFF (~2 GiB) greeting
        sock1 = server.connect()
        try:
            sock1.settimeout(3.0)
            sock1.sendall(b"\xff\xff\xff\xff")
            assert sock1.recv(64) == b""
        finally:
            sock1.close()

        # 2. Slot must be reclaimed immediately; complete greeting then send bogus 0x7FFFFFFF frame
        sock2 = server.connect()
        try:
            sock2.settimeout(3.0)
            sock2.sendall(encode_numheader32(b"RMFP/1.1\nMessage-Size: 32\n\n"))
            accept_msg = read_msg(sock2)
            assert int.from_bytes(accept_msg[4:8], "little") == 20
            sock2.sendall(b"\xff\xff\xff\xff")
            assert sock2.recv(64) == b""
        finally:
            sock2.close()

        # 3. Post-handshake slot must also be reclaimed immediately for a legitimate client
        sock3 = server.connect()
        try:
            sock3.settimeout(3.0)
            sock3.sendall(encode_numheader32(b"RMFP/1.1\nMessage-Size: 32\n\n"))
            accept_msg = read_msg(sock3)
            assert int.from_bytes(accept_msg[4:8], "little") == 20
        finally:
            sock3.close()
        time.sleep(0.1)
    finally:
        server.stop()

    assert server.process.returncode == 0, server.stderr
    log_text = log_file.read_text()
    assert "Oversized greeting rejected" in log_text
    assert "Oversized message rejected" in log_text


