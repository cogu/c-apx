"""
End-to-end integration tests for v0.5.1 client API improvements:
- Unified apx_client_connect() with UNIX sockets and TCP hostnames (localhost:<port>)
- Auto-reconnect with exponential backoff across apx-server restarts (dynamic & static nodes)
- Initial connect retry when client starts before apx-server
- Immediate cancellation of backoff sleep on SIGTERM / apx_client_disconnect()
- Dynamic & static .cin/.cout port-count drop-to-0 notifications on disconnect
- C++17 compilation & linking against apx/apx.h and libapx_core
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

from conftest import ApxControl, ApxNodeInstance, ApxServerInstance, _set_pdeathsig, wait_for_unix_socket


def _pick_free_tcp_port() -> int:
    # apx_socket_extension enforces TCP_USER_PORT_BEGIN (1024) .. TCP_USER_PORT_END (49151).
    for port in range(20000, 49000):
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            try:
                s.bind(("127.0.0.1", port))
                return port
            except OSError:
                continue
    raise RuntimeError("Could not find a free TCP port in 20000..49000")


def _wait_for_tcp_port(host: str, port: int, timeout: float = 3.0) -> None:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            s.settimeout(0.1)
            try:
                s.connect((host, port))
                return
            except OSError:
                time.sleep(0.02)
    raise TimeoutError(f"TCP server did not listen on {host}:{port} within {timeout}s")


def _start_server(tmp_path: Path, apx_server_bin: str, unix_sock: str | None = None, tcp_port: int | None = None) -> ApxServerInstance:
    ext_cfg: dict[str, object] = {}
    if unix_sock is not None:
        ext_cfg["unix-file"] = unix_sock
    if tcp_port is not None:
        ext_cfg["tcp-port"] = tcp_port

    config_file = str(tmp_path / "server.json")
    with open(config_file, "w", encoding="utf-8") as f:
        json.dump({"socket-server-extension": ext_cfg}, f, indent=2)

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

    if unix_sock is not None:
        wait_for_unix_socket(unix_sock, timeout=3.0)
    if tcp_port is not None:
        _wait_for_tcp_port("127.0.0.1", tcp_port, timeout=3.0)

    return ApxServerInstance(proc, unix_sock or f"127.0.0.1:{tcp_port}", tmp_path, config_path=config_file)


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
    apx_node_bin: str, connect_endpoint: str, def_file: Path, bind_path: str | None = None
) -> ApxNodeInstance:
    cmd = [apx_node_bin, "-c", connect_endpoint]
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


def _wait_for_output_count(proc: ApxNodeInstance, pattern: str, expected_count: int, timeout: float = 5.0) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if proc.output.count(pattern) >= expected_count:
            return True
        time.sleep(0.03)
    return proc.output.count(pattern) >= expected_count


def test_dynamic_client_auto_reconnect_across_server_restart_unix(
    tmp_path: Path,
    apx_server_bin: str,
    apx_node_bin: str,
    simple_client_bin: str,
    apx_control: ApxControl,
):
    """Dynamic simple-client reconnects cleanly across apx-server stop + restart over UNIX socket."""
    unix_sock = str(tmp_path / "apx.socket")
    sender_def = tmp_path / "SpeedSender.apx"
    observer_def = tmp_path / "MovingObserver.apx"
    sender_def.write_text('APX/1.3\nN"SpeedSender"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")
    observer_def.write_text('APX/1.3\nN"MovingObserver"\nR"IsVehicleMoving"b:=false\n', encoding="utf-8")

    server = _start_server(tmp_path, apx_server_bin, unix_sock=unix_sock)
    sender = None
    observer = None
    client = None
    try:
        client = _spawn_process(
            [
                simple_client_bin,
                "-c",
                unix_sock,
                "--reconnect",
                "--reconnect-initial-ms",
                "100",
                "--reconnect-max-ms",
                "400",
            ],
            sender_def,
        )
        assert _wait_for_output_count(client, "[SimpleClient] Connected to APX server", 1, timeout=4.0), (
            client.output + "\n" + client.stderr
        )

        sender_bind1 = str(tmp_path / "sender1.socket")
        sender = _spawn_dynamic_node(apx_node_bin, unix_sock, sender_def, bind_path=sender_bind1)
        observer = _spawn_dynamic_node(apx_node_bin, unix_sock, observer_def)

        assert client.wait_for_output("[SimpleClient] VehicleSpeed providers = 1", timeout=4.0), client.output
        assert client.wait_for_output("[SimpleClient] IsVehicleMoving consumers = 1", timeout=4.0), client.output

        apx_control.set_signal("VehicleSpeed", 25, connect_path=sender_bind1)
        assert client.wait_for_output("[SimpleClient] IsVehicleMoving -> true", timeout=4.0), client.output
        assert observer.wait_for_output('"IsVehicleMoving": true', timeout=4.0), observer.output

        # Stop peers and server -> client must drop port counts to 0 and begin reconnecting
        sender.stop()
        sender = None
        observer.stop()
        observer = None
        server.stop()
        assert server.process.returncode == 0, server.stderr

        assert client.wait_for_output("[SimpleClient] Disconnected from APX server", timeout=4.0), client.output
        assert client.wait_for_output("[SimpleClient] VehicleSpeed providers = 0", timeout=4.0), client.output
        assert client.wait_for_output("[SimpleClient] IsVehicleMoving consumers = 0", timeout=4.0), client.output
        assert client.wait_for_output("[SimpleClient] Reconnecting (attempt=1", timeout=4.0), client.output

        # Restart apx-server on the same UNIX socket path -> client must reconnect automatically
        server = _start_server(tmp_path, apx_server_bin, unix_sock=unix_sock)
        assert _wait_for_output_count(client, "[SimpleClient] Connected to APX server", 2, timeout=5.0), (
            client.output + "\n" + client.stderr
        )

        # Re-attach peers and verify live signal routing resumes
        sender_bind2 = str(tmp_path / "sender2.socket")
        sender = _spawn_dynamic_node(apx_node_bin, unix_sock, sender_def, bind_path=sender_bind2)
        observer = _spawn_dynamic_node(apx_node_bin, unix_sock, observer_def)
        assert _wait_for_output_count(client, "[SimpleClient] VehicleSpeed providers = 1", 2, timeout=4.0), client.output
        assert _wait_for_output_count(client, "[SimpleClient] IsVehicleMoving consumers = 1", 2, timeout=4.0), (
            client.output
        )

        # Initial bounce-back of SpeedSender (0) transitions IsVehicleMoving back to false; then 55 -> true
        assert client.wait_for_output("[SimpleClient] IsVehicleMoving -> false", timeout=4.0), client.output
        apx_control.set_signal("VehicleSpeed", 55, connect_path=sender_bind2)
        assert client.wait_for_output("[SimpleClient] VehicleSpeed = 55", timeout=4.0), client.output
        assert _wait_for_output_count(client, "[SimpleClient] IsVehicleMoving -> true", 2, timeout=4.0), client.output
        assert observer.wait_for_output('"IsVehicleMoving": true', timeout=4.0), observer.output
    finally:
        if client is not None:
            client.stop()
        if observer is not None:
            observer.stop()
        if sender is not None:
            sender.stop()
        server.stop()

    assert client.process.returncode == 0, client.stderr
    assert server.process.returncode == 0, server.stderr


def test_static_client_auto_reconnect_across_server_restart_tcp_hostname(
    tmp_path: Path,
    apx_server_bin: str,
    apx_node_bin: str,
    static_simple_client_bin: str,
    apx_control: ApxControl,
):
    """Static simple-client connects via localhost:<port> and auto-reconnects across TCP server restart."""
    tcp_port = _pick_free_tcp_port()
    tcp_endpoint = f"localhost:{tcp_port}"
    sender_def = tmp_path / "SpeedSender.apx"
    observer_def = tmp_path / "MovingObserver.apx"
    sender_def.write_text('APX/1.3\nN"SpeedSender"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")
    observer_def.write_text('APX/1.3\nN"MovingObserver"\nR"IsVehicleMoving"b:=false\n', encoding="utf-8")

    server = _start_server(tmp_path, apx_server_bin, tcp_port=tcp_port)
    sender = None
    observer = None
    client = None
    try:
        client = _spawn_process(
            [
                static_simple_client_bin,
                "-c",
                tcp_endpoint,
                "--reconnect",
                "--reconnect-initial-ms",
                "100",
                "--reconnect-max-ms",
                "400",
            ],
            sender_def,
        )
        assert _wait_for_output_count(client, "[SimpleClient] Connected to APX server", 1, timeout=4.0), (
            client.output + "\n" + client.stderr
        )

        sender_bind1 = str(tmp_path / "sender1.socket")
        sender = _spawn_dynamic_node(apx_node_bin, f"127.0.0.1:{tcp_port}", sender_def, bind_path=sender_bind1)
        observer = _spawn_dynamic_node(apx_node_bin, f"127.0.0.1:{tcp_port}", observer_def)
        assert client.wait_for_output("[SimpleClient] VehicleSpeed providers = 1", timeout=4.0), client.output
        assert client.wait_for_output("[SimpleClient] IsVehicleMoving consumers = 1", timeout=4.0), client.output

        apx_control.set_signal("VehicleSpeed", 30, connect_path=sender_bind1)
        assert client.wait_for_output("[SimpleClient] IsVehicleMoving -> true", timeout=4.0), client.output
        assert observer.wait_for_output('"IsVehicleMoving": true', timeout=4.0), observer.output

        # Stop peers and restart server on the same TCP port
        sender.stop()
        sender = None
        observer.stop()
        observer = None
        server.stop()
        assert server.process.returncode == 0, server.stderr

        assert client.wait_for_output("[SimpleClient] Disconnected from APX server", timeout=4.0), client.output
        assert client.wait_for_output("[SimpleClient] VehicleSpeed providers = 0", timeout=4.0), client.output
        assert client.wait_for_output("[SimpleClient] IsVehicleMoving consumers = 0", timeout=4.0), client.output
        assert client.wait_for_output("[SimpleClient] Reconnecting (attempt=1", timeout=4.0), client.output

        server = _start_server(tmp_path, apx_server_bin, tcp_port=tcp_port)
        assert _wait_for_output_count(client, "[SimpleClient] Connected to APX server", 2, timeout=5.0), (
            client.output + "\n" + client.stderr
        )

        sender_bind2 = str(tmp_path / "sender2.socket")
        sender = _spawn_dynamic_node(apx_node_bin, f"127.0.0.1:{tcp_port}", sender_def, bind_path=sender_bind2)
        observer = _spawn_dynamic_node(apx_node_bin, f"127.0.0.1:{tcp_port}", observer_def)
        assert _wait_for_output_count(client, "[SimpleClient] VehicleSpeed providers = 1", 2, timeout=4.0), client.output
        assert client.wait_for_output("[SimpleClient] IsVehicleMoving -> false", timeout=4.0), client.output

        apx_control.set_signal("VehicleSpeed", 70, connect_path=sender_bind2)
        assert client.wait_for_output("[SimpleClient] VehicleSpeed = 70", timeout=4.0), client.output
        assert _wait_for_output_count(client, "[SimpleClient] IsVehicleMoving -> true", 2, timeout=4.0), client.output
        assert observer.wait_for_output('"IsVehicleMoving": true', timeout=4.0), observer.output
    finally:
        if client is not None:
            client.stop()
        if observer is not None:
            observer.stop()
        if sender is not None:
            sender.stop()
        server.stop()

    assert client.process.returncode == 0, client.stderr
    assert server.process.returncode == 0, server.stderr


def test_client_starts_before_server_initial_retry(
    tmp_path: Path,
    apx_server_bin: str,
    apx_node_bin: str,
    simple_client_bin: str,
    apx_control: ApxControl,
):
    """Client with reconnect enabled starts before apx-server and connects once server binds."""
    unix_sock = str(tmp_path / "late_apx.socket")
    sender_def = tmp_path / "SpeedSender.apx"
    sender_def.write_text('APX/1.3\nN"SpeedSender"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")

    server = None
    sender = None
    client = None
    try:
        client = _spawn_process(
            [
                simple_client_bin,
                "-c",
                unix_sock,
                "--reconnect",
                "--reconnect-initial-ms",
                "100",
                "--reconnect-max-ms",
                "300",
            ],
            sender_def,
        )
        assert client.wait_for_output("[SimpleClient] Reconnecting (attempt=1", timeout=4.0), (
            client.output + "\n" + client.stderr
        )
        assert client.is_running

        server = _start_server(tmp_path, apx_server_bin, unix_sock=unix_sock)
        assert client.wait_for_output("[SimpleClient] Connected to APX server", timeout=5.0), (
            client.output + "\n" + client.stderr
        )

        sender_bind = str(tmp_path / "sender.socket")
        sender = _spawn_dynamic_node(apx_node_bin, unix_sock, sender_def, bind_path=sender_bind)
        assert client.wait_for_output("[SimpleClient] VehicleSpeed providers = 1", timeout=4.0), client.output
        apx_control.set_signal("VehicleSpeed", 12, connect_path=sender_bind)
        assert client.wait_for_output("[SimpleClient] IsVehicleMoving -> true", timeout=4.0), client.output
    finally:
        if client is not None:
            client.stop()
        if sender is not None:
            sender.stop()
        if server is not None:
            server.stop()

    assert client.process.returncode == 0, client.stderr
    assert server is not None and server.process.returncode == 0, server.stderr if server else ""


def test_client_clean_shutdown_mid_backoff(tmp_path: Path, static_simple_client_bin: str):
    """SIGTERM during a long reconnect backoff wakes the worker immediately and exits cleanly."""
    missing_sock = str(tmp_path / "never_started.socket")
    dummy_def = tmp_path / "dummy.apx"
    dummy_def.write_text("", encoding="utf-8")

    client = _spawn_process(
        [
            static_simple_client_bin,
            "-c",
            missing_sock,
            "--reconnect",
            "--reconnect-initial-ms",
            "5000",
            "--reconnect-max-ms",
            "10000",
        ],
        dummy_def,
    )
    try:
        assert client.wait_for_output("[SimpleClient] Reconnecting (attempt=1", timeout=4.0), (
            client.output + "\n" + client.stderr
        )
        t0 = time.monotonic()
        client.stop(timeout=2.0)
        elapsed = time.monotonic() - t0
    finally:
        if client.is_running:
            client.stop()

    assert client.process.returncode == 0, client.stderr
    assert elapsed < 1.5, f"Expected immediate backoff cancellation (<1.5s), took {elapsed:.2f}s"


def test_cpp_umbrella_header_compile_and_link(tmp_path: Path, simple_client_bin: str):
    """Verify apx/apx.h compiles cleanly as C++17 and links against libapx_core."""
    cxx = shutil.which("clang++-21") or shutil.which("clang++") or shutil.which("g++")
    if cxx is None:
        pytest.skip("No C++ compiler found")

    repo_root = Path(__file__).resolve().parent.parent
    # Infer active build directory from simple_client_bin (<build_dir>/example/simple_client/simple-client)
    build_dir = Path(simple_client_bin).resolve().parents[2]
    lib_candidates = list(build_dir.glob("libapx_core.*"))
    if not lib_candidates:
        pytest.skip(f"libapx_core not found in {build_dir}")

    cpp_src = tmp_path / "cpp_smoke.cpp"
    cpp_bin = tmp_path / "cpp_smoke"
    cpp_src.write_text(
        '#include "apx/apx.h"\n'
        "#include <cassert>\n"
        "#include <cstring>\n"
        "int main() {\n"
        "  apx_client_t *client = apx_client_new();\n"
        "  assert(client != nullptr);\n"
        "  apx_client_reconnect_config_t cfg;\n"
        "  apx_client_reconnect_config_init(&cfg);\n"
        "  assert(cfg.initial_delay_ms == 500u);\n"
        "  assert(apx_client_set_reconnect_config(client, &cfg) == APX_NO_ERROR);\n"
        '  char const *def = "APX/1.3\\nN\\"CppNode\\"\\nP\\"Flag\\"b:=false\\n";\n'
        "  assert(apx_client_build_node(client, def) == APX_NO_ERROR);\n"
        '  apx_port_instance_t *p = apx_client_get_port_instance_by_name(client, "CppNode", "Flag");\n'
        "  assert(p != nullptr);\n"
        "  assert(apx_client_write_port_data_bool(client, p, true) == APX_NO_ERROR);\n"
        "  assert(!apx_client_is_connected(client));\n"
        "  assert(apx_client_get_port_connection_count(client, p) == 0u);\n"
        "  apx_client_delete(client);\n"
        "  return 0;\n"
        "}\n",
        encoding="utf-8",
    )

    sanitizer_flags: list[str] = []
    compression_backend = "zlib"
    cache_file = build_dir / "CMakeCache.txt"
    if cache_file.is_file():
        for line in cache_file.read_text(encoding="utf-8", errors="ignore").splitlines():
            if line.startswith("APX_SANITIZERS:"):
                san_val = line.split("=", 1)[1].strip()
                if san_val:
                    sanitizer_flags.append(f"-fsanitize={san_val}")
            elif line.startswith("APX_COMPRESSION_BACKEND:"):
                compression_backend = line.split("=", 1)[1].strip() or "zlib"

    has_shared = any(p.suffix in (".so", ".dylib") for p in lib_candidates)
    if has_shared:
        link_flags = [f"-L{build_dir}", f"-Wl,-rpath,{build_dir}", "-lapx_core"]
    else:
        link_flags = [str(build_dir / "libapx_core.a")]
        for sub_archive in (
            build_dir / "mbedtls" / "library" / "libmbedtls.a",
            build_dir / "mbedtls" / "library" / "libmbedx509.a",
            build_dir / "mbedtls" / "library" / "libmbedcrypto.a",
            build_dir / "mbedtls" / "3rdparty" / "everest" / "libeverest.a",
            build_dir / "mbedtls" / "3rdparty" / "p256-m" / "libp256m.a",
            build_dir / "_deps" / "miniz-build" / "libminiz.a",
        ):
            if sub_archive.is_file():
                link_flags.append(str(sub_archive))
        if compression_backend == "zlib":
            link_flags.append("-lz")
        link_flags.append("-lpthread")

    compile_cmd = [
        cxx,
        "-std=c++17",
        "-Wall",
        "-Wextra",
        "-Werror",
        *sanitizer_flags,
        str(cpp_src),
        f"-I{repo_root / 'apx_core' / 'include'}",
        f"-I{repo_root / 'adt' / 'include'}",
        f"-I{repo_root / 'bstr' / 'include'}",
        f"-I{repo_root / 'cutil' / 'include'}",
        f"-I{repo_root / 'dtl_type' / 'include'}",
        f"-I{repo_root / 'msocket' / 'include'}",
        f"-I{build_dir}",
        *link_flags,
        "-o",
        str(cpp_bin),
    ]
    res = subprocess.run(compile_cmd, capture_output=True, text=True, timeout=15.0)
    assert res.returncode == 0, f"C++ compile/link failed:\n{res.stderr}"

    run_res = subprocess.run([str(cpp_bin)], capture_output=True, text=True, timeout=10.0)
    assert run_res.returncode == 0, f"C++ smoke binary failed:\n{run_res.stderr}"
