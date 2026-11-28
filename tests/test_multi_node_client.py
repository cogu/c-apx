"""
End-to-end integration tests for multi-node APX clients (Item 26).

Covers:
- Multi-node publication on a single client connection over UNIX domain sockets and TCP.
- Inter-client routing between external peer nodes and different nodes on one multi-node connection.
- Intra-client routing between NodeA (provide port) and NodeB (require port) on the same connection.
- apx-node multi-file loading, --check validation, duplicate node-name rejection, and ambiguous
  provide-port startup warning + write ignoring while unambiguous ports remain controllable.
- RMFP 1.1 interactions: compressed + signed multi-node publication with L2 server caching and
  single-node NACK isolation (parse error, bad signature, duplicate node name).
- Disconnect/reconnect lifecycle and diagnostics visibility in apx-mon and apx-log.
"""

import hashlib
import json
import os
import select
import shutil
import signal
import socket
import struct
import subprocess
import time
from pathlib import Path

import pytest

from conftest import ApxControl, ApxNodeInstance, ApxServerInstance, _set_pdeathsig, wait_for_unix_socket
from test_server_compressed_nodes import (
    encode_numheader32,
    read_msg,
    sign_data_with_openssl,
)

RMF_CMD_NACK_MSG = 1
RMF_CMD_PUBLISH_FILE_MSG = 3
RMF_CMD_OPEN_FILE_MSG = 10
RMF_CMD_PUBLISH_SIGNED_FILE_MSG = 21
RMF_CMD_AREA_START_ADDRESS = 0x3FFFFC00


def _find_free_tcp_port() -> int:
    # socket_server_extension restricts tcp-port to the registered user port range (1024..49151).
    import random

    for _ in range(64):
        port = random.randint(20000, 49000)
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            try:
                s.bind(("127.0.0.1", port))
                return port
            except OSError:
                continue
    raise RuntimeError("Could not find free TCP port in 20000..49000")


def _start_server(tmp_path: Path, apx_server_bin: str, config: dict) -> ApxServerInstance:
    """Start an apx-server instance with UNIX and/or TCP listeners."""
    config_file = str(tmp_path / "server.json")
    socket_path = config.get("socket-server-extension", {}).get("unix-file", "")
    with open(config_file, "w", encoding="utf-8") as f:
        json.dump(config, f, indent=2)

    r_fd, w_fd = os.pipe()
    os.set_inheritable(w_fd, True)
    cmd = [apx_server_bin, "--ready-fd", str(w_fd), config_file]
    server_proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        pass_fds=(w_fd,),
        preexec_fn=_set_pdeathsig,
    )
    os.close(w_fd)

    rlist, _, _ = select.select([r_fd], [], [], 3.0)
    assert rlist, "Server failed to signal readiness"
    os.read(r_fd, 1)
    os.close(r_fd)

    return ApxServerInstance(server_proc, socket_path, tmp_path)


def _spawn_node(
    apx_node_bin: str,
    connect_target: str,
    def_files: list[Path],
    *,
    bind_path: str | None = None,
    extra_args: list[str] | None = None,
) -> ApxNodeInstance:
    cmd = [apx_node_bin, "-c", connect_target]
    if bind_path is None:
        cmd.append("--no-bind")
    else:
        cmd.extend(["-b", bind_path])
    if extra_args:
        cmd.extend(extra_args)
    cmd.extend(str(p) for p in def_files)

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
    node = ApxNodeInstance(proc, def_files[0], bind_path=bind_path)
    if bind_path is not None:
        wait_for_unix_socket(bind_path, timeout=3.0)
    return node


def _wait_for_stderr(node: ApxNodeInstance, pattern: str, timeout: float = 3.0) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if pattern in node.stderr:
            return True
        time.sleep(0.02)
    return pattern in node.stderr


def _wait_for_mon_nodes(apx_mon_bin: str, monitor_socket: str, expected_names: set[str], timeout: float = 3.0) -> list[dict]:
    deadline = time.monotonic() + timeout
    last_nodes: list[dict] = []
    while time.monotonic() < deadline:
        res = subprocess.run(
            [apx_mon_bin, "-c", monitor_socket, "--json", "nodes"],
            capture_output=True,
            text=True,
            timeout=3.0,
        )
        if res.returncode == 0:
            payload = json.loads(res.stdout)
            last_nodes = payload.get("nodes", payload) if isinstance(payload, dict) else payload
            names = {n["node_name"] for n in last_nodes}
            if names == expected_names:
                return last_nodes
        time.sleep(0.05)
    return last_nodes


@pytest.mark.parametrize("transport", ["unix", "tcp"])
def test_multi_node_apx_node_unix_and_tcp_inter_and_intra_routing(
    tmp_path: Path, apx_server_bin: str, apx_node_bin: str, apx_control: ApxControl, transport: str
):
    """One apx-node connection hosting NodeA and NodeB routes signals both intra-client
    (NodeA <-> NodeB) and inter-client (PeerNode <-> NodeA/NodeB) over UNIX and TCP."""
    node_a_def = tmp_path / "NodeA.apx"
    node_b_def = tmp_path / "NodeB.apx"
    peer_def = tmp_path / "PeerNode.apx"

    node_a_def.write_text(
        'APX/1.3\n'
        'N"NodeA"\n'
        'P"SignalA"S:=10\n'
        'R"SignalB"S:=0\n'
        'R"ExternalIn"S:=0\n',
        encoding="utf-8",
    )
    node_b_def.write_text(
        'APX/1.3\n'
        'N"NodeB"\n'
        'P"SignalB"S:=20\n'
        'R"SignalA"S:=0\n'
        'P"ExternalOut"S:=30\n',
        encoding="utf-8",
    )
    peer_def.write_text(
        'APX/1.3\n'
        'N"PeerNode"\n'
        'P"ExternalIn"S:=40\n'
        'R"ExternalOut"S:=0\n',
        encoding="utf-8",
    )

    if transport == "unix":
        unix_sock = str(tmp_path / "apx.socket")
        server_cfg = {"socket-server-extension": {"unix-file": unix_sock}}
        connect_target = unix_sock
    else:
        tcp_port = _find_free_tcp_port()
        server_cfg = {"socket-server-extension": {"tcp-port": tcp_port}}
        connect_target = f"127.0.0.1:{tcp_port}"

    server = _start_server(tmp_path, apx_server_bin, server_cfg)
    multi_bind = str(tmp_path / "multi.socket")
    peer_bind = str(tmp_path / "peer.socket")
    multi_node = None
    peer_node = None
    try:
        multi_node = _spawn_node(apx_node_bin, connect_target, [node_a_def, node_b_def], bind_path=multi_bind)
        peer_node = _spawn_node(apx_node_bin, connect_target, [peer_def], bind_path=peer_bind)

        # Initial values routed across intra-client and inter-client links
        assert multi_node.wait_for_output('"SignalA": 10', timeout=3.0), multi_node.output
        assert multi_node.wait_for_output('"SignalB": 20', timeout=3.0), multi_node.output
        assert multi_node.wait_for_output('"ExternalIn": 40', timeout=3.0), multi_node.output
        assert peer_node.wait_for_output('"ExternalOut": 30', timeout=3.0), peer_node.output

        # Live intra-client updates: NodeA -> NodeB and NodeB -> NodeA on the same connection
        apx_control.set_signal("SignalA", 111, connect_path=multi_bind)
        assert multi_node.wait_for_output('"SignalA": 111', timeout=3.0), multi_node.output

        apx_control.set_signal("SignalB", 222, connect_path=multi_bind)
        assert multi_node.wait_for_output('"SignalB": 222', timeout=3.0), multi_node.output

        # Live inter-client updates: PeerNode -> NodeA and NodeB -> PeerNode
        apx_control.set_signal("ExternalIn", 444, connect_path=peer_bind)
        assert multi_node.wait_for_output('"ExternalIn": 444', timeout=3.0), multi_node.output

        apx_control.set_signal("ExternalOut", 333, connect_path=multi_bind)
        assert peer_node.wait_for_output('"ExternalOut": 333', timeout=3.0), peer_node.output
    finally:
        if peer_node is not None:
            peer_node.stop()
        if multi_node is not None:
            multi_node.stop()
        server.stop()

    assert server.process.returncode == 0, server.stderr


def test_multi_node_apx_node_ambiguous_provide_port_warning_and_ignore(
    apx_server: ApxServerInstance,
    spawn_apx_node,
    apx_node_bin: str,
    apx_control: ApxControl,
    tmp_path: Path,
):
    """When two loaded nodes share a provide-port name, apx-node warns at startup and keeps
    running; unambiguous ports remain controllable while writes to the ambiguous port are ignored."""
    node1_def = tmp_path / "AmbNode1.apx"
    node2_def = tmp_path / "AmbNode2.apx"
    dup_node1_def = tmp_path / "DupAmbNode1.apx"
    observer_def = tmp_path / "Observer.apx"

    node1_def.write_text(
        'APX/1.3\n'
        'N"AmbNode1"\n'
        'P"SharedSig"S:=1\n'
        'P"OnlyA"S:=2\n',
        encoding="utf-8",
    )
    node2_def.write_text(
        'APX/1.3\n'
        'N"AmbNode2"\n'
        'P"SharedSig"S:=3\n'
        'P"OnlyB"S:=4\n',
        encoding="utf-8",
    )
    dup_node1_def.write_text(
        'APX/1.3\n'
        'N"AmbNode1"\n'
        'P"OtherPort"S:=9\n',
        encoding="utf-8",
    )
    observer_def.write_text(
        'APX/1.3\n'
        'N"Observer"\n'
        'R"SharedSig"S:=0\n'
        'R"OnlyA"S:=0\n'
        'R"OnlyB"S:=0\n',
        encoding="utf-8",
    )

    # 1. --check validates each file independently (no cross-file ambiguity warnings or duplicate-node errors)
    check_ok = subprocess.run(
        [apx_node_bin, "--check", str(node1_def), str(node2_def), str(dup_node1_def)],
        capture_output=True,
        text=True,
        timeout=3.0,
    )
    assert check_ok.returncode == 0, check_ok.stderr
    assert "AmbNode1: Provide-Ports: 2, Require-Ports: 0" in check_ok.stdout
    assert "AmbNode2: Provide-Ports: 2, Require-Ports: 0" in check_ok.stdout
    assert "AmbNode1: Provide-Ports: 1, Require-Ports: 0" in check_ok.stdout
    assert "Ambiguous provide-port" not in check_ok.stderr

    # 2. Live multi-node startup with duplicate node names fails cleanly
    run_dup = subprocess.run(
        [apx_node_bin, "-c", apx_server.socket_path, "--no-bind", str(node1_def), str(dup_node1_def)],
        capture_output=True,
        text=True,
        timeout=3.0,
    )
    assert run_dup.returncode != 0
    assert "already exists" in run_dup.stderr.lower()

    # 3. Live multi-node apx-node: warns, starts cleanly, unambiguous ports work, ambiguous port ignored
    multi_node = spawn_apx_node([node1_def, node2_def], bind=True)
    observer = spawn_apx_node(observer_def, bind=False)

    assert _wait_for_stderr(multi_node, "Ambiguous provide-port 'SharedSig'"), multi_node.stderr
    assert observer.wait_for_output('"OnlyA": 2', timeout=3.0), observer.output
    assert observer.wait_for_output('"OnlyB": 4', timeout=3.0), observer.output
    assert observer.wait_for_output('"SharedSig": 1', timeout=3.0), observer.output

    # Unambiguous ports on both nodes are controllable
    apx_control.set_signal("OnlyA", 200, connect_path=multi_node.bind_path)
    apx_control.set_signal("OnlyB", 400, connect_path=multi_node.bind_path)
    assert observer.wait_for_output('"OnlyA": 200', timeout=3.0), observer.output
    assert observer.wait_for_output('"OnlyB": 400', timeout=3.0), observer.output

    # Ambiguous port write is ignored with a warning and must NOT update the observer
    apx_control.set_signal("SharedSig", 999, connect_path=multi_node.bind_path)
    assert _wait_for_stderr(multi_node, "Ignoring write on ambiguous provide-port 'SharedSig'"), multi_node.stderr
    time.sleep(0.15)
    assert '"SharedSig": 999' not in observer.output


def test_multi_node_rmfp11_compressed_signed_cache_and_nack_isolation(
    tmp_path: Path, apx_server_bin: str, apx_node_bin: str, apx_control: ApxControl
):
    """Verify multi-node RMFP 1.1 features:
    1) Compressed + ECDSA-signed multi-node apx-node with L2 server cache hits on reconnect.
    2) Single-node NACK isolation on a multi-node connection (bad syntax, bad signature, and
       duplicate node name all NACK without harming sibling valid nodes).
    """
    key_path = tmp_path / "node_key.pem"
    pub_path = tmp_path / "node_pub.pem"
    subprocess.run(
        ["openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", str(key_path)],
        check=True,
    )
    subprocess.run(
        ["openssl", "ec", "-in", str(key_path), "-pubout", "-out", str(pub_path)],
        check=True,
    )

    signed_a = tmp_path / "SignedA.apx"
    signed_b = tmp_path / "SignedB.apx"
    signed_a_text = 'APX/1.3\nN"SignedA"\nP"ValA"S:=11\nR"ValB"S:=0\n'
    signed_b_text = 'APX/1.3\nN"SignedB"\nP"ValB"S:=22\nR"ValA"S:=0\n'
    signed_a.write_text(signed_a_text, encoding="utf-8")
    signed_b.write_text(signed_b_text, encoding="utf-8")
    (tmp_path / "SignedA.apx.sig").write_bytes(sign_data_with_openssl(key_path, signed_a_text.encode()))
    (tmp_path / "SignedB.apx.sig").write_bytes(sign_data_with_openssl(key_path, signed_b_text.encode()))

    cache_dir = tmp_path / "cache"
    log_file = tmp_path / "server.log"
    unix_sock = str(tmp_path / "apx.socket")
    server = _start_server(
        tmp_path,
        apx_server_bin,
        {
            "apx-server": {
                "security": {
                    "require-signed-nodes": True,
                    "trusted-keys": [str(pub_path)],
                },
                "cache": {
                    "level": 2,
                    "path": str(cache_dir),
                },
            },
            "socket-server-extension": {"unix-file": unix_sock},
            "textlog-extension": {
                "enabled": True,
                "file-enabled": True,
                "file-path": str(log_file),
                "log-level": "INFO",
            },
        },
    )

    # Part 1: Cold run with --compressed + signed multi-node apx-node, then warm reconnect hitting L2 cache
    try:
        bind1 = str(tmp_path / "signed1.socket")
        node1 = _spawn_node(
            apx_node_bin, unix_sock, [signed_a, signed_b], bind_path=bind1, extra_args=["--compressed"]
        )
        try:
            assert node1.wait_for_output('"ValA": 11', timeout=3.0), node1.output
            assert node1.wait_for_output('"ValB": 22', timeout=3.0), node1.output
            apx_control.set_signal("ValA", 77, connect_path=bind1)
            assert node1.wait_for_output('"ValA": 77', timeout=3.0), node1.output
        finally:
            node1.stop()

        bind2 = str(tmp_path / "signed2.socket")
        node2 = _spawn_node(
            apx_node_bin, unix_sock, [signed_a, signed_b], bind_path=bind2, extra_args=["--compressed"]
        )
        try:
            assert node2.wait_for_output('"ValA": 11', timeout=3.0), node2.output
            assert node2.wait_for_output('"ValB": 22', timeout=3.0), node2.output
            apx_control.set_signal("ValB", 88, connect_path=bind2)
            assert node2.wait_for_output('"ValB": 88', timeout=3.0), node2.output
        finally:
            node2.stop()

        # Part 2: Raw multi-node RMFP 1.1 connection testing single-node NACK isolation
        # Publish SignedA (cached hit), BadSig (bad signature -> NACK), BadSyntax (signed valid sig but bad APX -> NACK),
        # duplicate SignedA (NACK APX_NODE_ALREADY_EXISTS_ERROR), and SignedB (cached hit) all on ONE socket.
        sock = server.connect()
        try:
            sock.settimeout(3.0)
            sock.sendall(encode_numheader32(b"RMFP/1.1\nMessage-Size: 32\n\n"))
            accept_msg = read_msg(sock)
            assert struct.unpack("<I", accept_msg[4:8])[0] == 20  # RMF_CMD_ACCEPT_HEADER

            def _send_signed_publish(addr: int, name: str, raw_bytes: bytes, sig_bytes: bytes):
                digest = hashlib.sha256(raw_bytes).digest()
                cmd = struct.pack(
                    "<IIIHH",
                    RMF_CMD_PUBLISH_SIGNED_FILE_MSG,
                    addr,
                    len(raw_bytes),
                    0,  # fixed file
                    1,  # ECDSA P-256
                ) + digest + sig_bytes + name.encode("utf-8") + b"\x00"
                sock.sendall(encode_numheader32(struct.pack(">I", 0xBFFFFC00) + cmd))

            def _wait_for_nack(expected_name: str) -> int:
                deadline = time.monotonic() + 3.0
                while time.monotonic() < deadline:
                    msg = read_msg(sock)
                    if len(msg) >= 12 and struct.unpack(">I", msg[:4])[0] == (0x80000000 | RMF_CMD_AREA_START_ADDRESS):
                        cmd_id = struct.unpack("<I", msg[4:8])[0]
                        if cmd_id == RMF_CMD_NACK_MSG:
                            err_code = struct.unpack("<I", msg[8:12])[0]
                            name_bytes = msg[12:].split(b"\x00", 1)[0]
                            if name_bytes.decode("utf-8", errors="replace") == expected_name:
                                return err_code
                raise AssertionError(f"Did not receive NACK for {expected_name}")

            # 2a. Valid SignedA (cache hit!)
            _send_signed_publish(
                0x04000000, "SignedA.apx", signed_a_text.encode(), (tmp_path / "SignedA.apx.sig").read_bytes()
            )
            # 2b. Invalid signature on BadSig.apx -> NACK (80 = APX_SIGNATURE_VERIFICATION_ERROR)
            bad_sig_text = b'APX/1.3\nN"BadSig"\nP"X"C:=0\n'
            _send_signed_publish(0x04000400, "BadSig.apx", bad_sig_text, b"\x00" * 64)
            assert _wait_for_nack("BadSig") == 80

            # 2c. Valid signature on BadSyntax.apx -> server opens file, we send bad syntax -> NACK
            bad_syntax_text = b'APX/1.3\nN"BadSyntax"\nP"Broken"???\n'
            bad_syntax_sig = sign_data_with_openssl(key_path, bad_syntax_text)
            _send_signed_publish(0x04000800, "BadSyntax.apx", bad_syntax_text, bad_syntax_sig)
            # Wait for OPEN_FILE(0x04000800), then send the invalid body
            opened = False
            deadline = time.monotonic() + 3.0
            while time.monotonic() < deadline:
                msg = read_msg(sock)
                if len(msg) >= 12 and struct.unpack(">I", msg[:4])[0] == (0x80000000 | RMF_CMD_AREA_START_ADDRESS):
                    if struct.unpack("<I", msg[4:8])[0] == RMF_CMD_OPEN_FILE_MSG:
                        if struct.unpack("<I", msg[8:12])[0] == 0x04000800:
                            opened = True
                            break
            assert opened, "Server did not open BadSyntax.apx"
            sock.sendall(encode_numheader32(struct.pack(">I", 0x80000000 | 0x04000800) + bad_syntax_text))
            bad_syntax_err = _wait_for_nack("BadSyntax")
            assert bad_syntax_err != 0

            # 2d. Duplicate SignedA.apx -> NACK (21 = APX_NODE_ALREADY_EXISTS_ERROR)
            _send_signed_publish(
                0x04000C00, "SignedA.apx", signed_a_text.encode(), (tmp_path / "SignedA.apx.sig").read_bytes()
            )
            assert _wait_for_nack("SignedA") == 21

            # 2e. Valid SignedB.apx on the same connection still succeeds and server publishes SignedB.in / SignedB.cin
            _send_signed_publish(
                0x04001000, "SignedB.apx", signed_b_text.encode(), (tmp_path / "SignedB.apx.sig").read_bytes()
            )
            # Also publish SignedB.out so SignedB completes and server publishes SignedB.in
            out_cmd = struct.pack(
                "<IIIHH",
                RMF_CMD_PUBLISH_FILE_MSG,
                0x00000000,
                2,
                0,
                0,
            ) + (b"\x00" * 32) + b"SignedB.out\x00"
            sock.sendall(encode_numheader32(struct.pack(">I", 0xBFFFFC00) + out_cmd))

            saw_signed_b_out_open = False
            saw_signed_b_in_pub = False
            deadline = time.monotonic() + 3.0
            while time.monotonic() < deadline and not saw_signed_b_in_pub:
                msg = read_msg(sock)
                if len(msg) >= 12 and struct.unpack(">I", msg[:4])[0] == (0x80000000 | RMF_CMD_AREA_START_ADDRESS):
                    cmd_id = struct.unpack("<I", msg[4:8])[0]
                    if cmd_id == RMF_CMD_OPEN_FILE_MSG and struct.unpack("<I", msg[8:12])[0] == 0x00000000:
                        saw_signed_b_out_open = True
                        sock.sendall(encode_numheader32(struct.pack(">I", 0x80000000 | 0x00000000) + struct.pack("<H", 55)))
                    elif cmd_id == RMF_CMD_PUBLISH_FILE_MSG and b"SignedB.in" in msg:
                        saw_signed_b_in_pub = True
            assert saw_signed_b_out_open, "Server did not open SignedB.out after isolated NACKs"
            assert saw_signed_b_in_pub, "Server did not publish SignedB.in after isolated NACKs"
        finally:
            sock.close()
        time.sleep(0.1)
    finally:
        server.stop()

    assert server.process.returncode == 0, server.stderr
    log_text = log_file.read_text()
    assert "cache hit: binary" in log_text, log_text


def test_multi_node_disconnect_reconnect_diagnostics_apxmon_and_apxlog(
    tmp_path: Path,
    apx_server_bin: str,
    apx_node_bin: str,
    apx_mon_bin: str,
    apx_log_bin: str,
    apx_control: ApxControl,
):
    """Verify disconnect and reconnect of a multi-node apx-node updates apx-mon and apx-log cleanly."""
    node_a_def = tmp_path / "DiagNodeA.apx"
    node_b_def = tmp_path / "DiagNodeB.apx"
    node_a_def.write_text('APX/1.3\nN"DiagNodeA"\nP"SigX"S:=5\n', encoding="utf-8")
    node_b_def.write_text('APX/1.3\nN"DiagNodeB"\nR"SigX"S:=0\n', encoding="utf-8")

    unix_sock = str(tmp_path / "apx.socket")
    mon_sock = str(tmp_path / "monitor.socket")
    apxlog_path = tmp_path / "session.apxlog"

    server = _start_server(
        tmp_path,
        apx_server_bin,
        {
            "socket-server-extension": {"unix-file": unix_sock},
            "monitor-extension": {"enabled": True, "socket-file": mon_sock},
        },
    )
    wait_for_unix_socket(mon_sock, timeout=3.0)

    log_proc = subprocess.Popen(
        [apx_log_bin, "record", "-c", mon_sock, str(apxlog_path)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        preexec_fn=_set_pdeathsig,
    )
    deadline = time.monotonic() + 3.0
    while time.monotonic() < deadline and not apxlog_path.exists():
        time.sleep(0.05)
    assert apxlog_path.exists(), "apx-log did not create log file"
    time.sleep(0.5)

    try:
        # 1. Connect 2-node apx-node and verify both nodes share one conn_id in apx-mon
        bind1 = str(tmp_path / "diag1.socket")
        node1 = _spawn_node(apx_node_bin, unix_sock, [node_a_def, node_b_def], bind_path=bind1)
        try:
            assert node1.wait_for_output('"SigX": 5', timeout=3.0), node1.output
            mon_nodes = _wait_for_mon_nodes(apx_mon_bin, mon_sock, {"DiagNodeA", "DiagNodeB"})
            assert {n["node_name"] for n in mon_nodes} == {"DiagNodeA", "DiagNodeB"}
            conn_ids = {n["connection_id"] for n in mon_nodes}
            assert len(conn_ids) == 1, f"Expected both nodes on same connection_id, got {mon_nodes}"
        finally:
            node1.stop()

        # 2. After disconnect, both nodes disappear from apx-mon
        mon_after_disconnect = _wait_for_mon_nodes(apx_mon_bin, mon_sock, set())
        assert mon_after_disconnect == [], mon_after_disconnect

        # 3. Reconnect 2-node apx-node: both nodes re-appear and route live updates
        bind2 = str(tmp_path / "diag2.socket")
        node2 = _spawn_node(apx_node_bin, unix_sock, [node_a_def, node_b_def], bind_path=bind2)
        try:
            assert node2.wait_for_output('"SigX": 5', timeout=3.0), node2.output
            mon_reconnected = _wait_for_mon_nodes(apx_mon_bin, mon_sock, {"DiagNodeA", "DiagNodeB"})
            assert {n["node_name"] for n in mon_reconnected} == {"DiagNodeA", "DiagNodeB"}
            apx_control.set_signal("SigX", 777, connect_path=bind2)
            assert node2.wait_for_output('"SigX": 777', timeout=3.0), node2.output
        finally:
            node2.stop()

        assert _wait_for_mon_nodes(apx_mon_bin, mon_sock, set()) == []
        time.sleep(0.15)
    finally:
        if log_proc.poll() is None:
            log_proc.send_signal(signal.SIGINT)
        log_out, log_err = log_proc.communicate(timeout=5.0)
        server.stop()

    assert log_proc.returncode == 0, (log_out, log_err)
    assert server.process.returncode == 0, server.stderr

    # Verify apx-log recorded both nodes' definitions across connect/reconnect
    printed = subprocess.run(
        [apx_log_bin, "print", "--json", str(apxlog_path)],
        capture_output=True,
        text=True,
        check=True,
        timeout=5.0,
    )
    records = [json.loads(line) for line in printed.stdout.splitlines() if line.strip()]
    pub_files = [r.get("file_name") for r in records if r.get("event") == "FILE_PUBLISH"]
    events = [r.get("event") for r in records]
    assert events.count("CONNECTION_CREATE") >= 2, events
    assert events.count("CONNECTION_CLOSE") >= 2, events
    assert pub_files.count("DiagNodeA.apx") >= 2, pub_files
    assert pub_files.count("DiagNodeB.apx") >= 2, pub_files
