"""
Pytest fixtures and helpers for APX server and client testing.
"""

import ctypes
import json
import os
import select
import shutil
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path
from typing import Any
import pytest

PR_SET_PDEATHSIG = 1
SIGTERM = 15


def _set_pdeathsig():
    """Linux kernel helper: deliver SIGTERM to child if parent process dies."""
    if sys.platform.startswith("linux"):
        try:
            libc = ctypes.CDLL("libc.so.6")
            libc.prctl(PR_SET_PDEATHSIG, SIGTERM)
        except Exception:
            pass


def wait_for_unix_socket(socket_path: str, timeout: float = 3.0, poll_interval: float = 0.005):
    """
    Polls a UNIX domain socket by attempting non-blocking connects.
    Succeeds only when server has called bind() AND listen().
    Rejects stale or non-listening socket files with ECONNREFUSED.
    """
    start_time = time.monotonic()
    while time.monotonic() - start_time < timeout:
        if os.path.exists(socket_path):
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            try:
                s.settimeout(0.1)
                s.connect(socket_path)
                s.close()
                return
            except (ConnectionRefusedError, FileNotFoundError):
                s.close()
        time.sleep(poll_interval)

    raise TimeoutError(f"APX Server failed to accept connections on {socket_path} within {timeout}s")


class ApxServerInstance:
    """Represents a running apx_server instance for testing."""

    def __init__(self, process: subprocess.Popen, socket_path: str, tmp_dir: Path, config_path: str = ""):
        self.process = process
        self.socket_path = socket_path
        self.config_path = config_path
        self.tmp_dir = tmp_dir
        self._stdout = ""
        self._stderr = ""

    @property
    def is_running(self) -> bool:
        return self.process.poll() is None

    @property
    def stdout(self) -> str:
        return self._stdout

    @property
    def stderr(self) -> str:
        return self._stderr

    def connect(self) -> socket.socket:
        """Create a client socket connected to this APX server."""
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.connect(self.socket_path)
        return sock

    def client_args(self, *extra_args: str) -> list[str]:
        """Returns standard CLI connect arguments for APX clients: ['-c', socket_path, *extra_args]."""
        return ["-c", self.socket_path, *extra_args]

    def stop(self, timeout: float = 3.0):
        """Gracefully terminate server and verify clean exit."""
        if self.is_running:
            self.process.terminate()
            try:
                out, err = self.process.communicate(timeout=timeout)
            except subprocess.TimeoutExpired:
                self.process.kill()
                out, err = self.process.communicate()
            self._stdout = out.decode("utf-8", errors="replace") if isinstance(out, bytes) else (out or "")
            self._stderr = err.decode("utf-8", errors="replace") if isinstance(err, bytes) else (err or "")
        elif not self._stdout and not self._stderr:
            try:
                out, err = self.process.communicate(timeout=0.1)
                self._stdout = out.decode("utf-8", errors="replace") if isinstance(out, bytes) else (out or "")
                self._stderr = err.decode("utf-8", errors="replace") if isinstance(err, bytes) else (err or "")
            except Exception:
                pass


class ApxNodeInstance:
    """Represents a running apx_node instance for testing."""

    def __init__(self, process: subprocess.Popen, definition_file: Path | str, bind_path: str | None = None):
        self.process = process
        self.definition_file = Path(definition_file)
        self.bind_path = bind_path
        self._output_lines: list[str] = []
        self._stderr_lines: list[str] = []
        self._lock = threading.Lock()
        self._line_event = threading.Event()
        self._stdout_thread = threading.Thread(target=self._read_stdout, daemon=True)
        self._stderr_thread = threading.Thread(target=self._read_stderr, daemon=True)
        self._stdout_thread.start()
        self._stderr_thread.start()

    def _read_stdout(self):
        try:
            if self.process.stdout:
                for line in iter(self.process.stdout.readline, ''):
                    if not line:
                        break
                    clean_line = line.rstrip('\r\n')
                    with self._lock:
                        self._output_lines.append(clean_line)
                        self._line_event.set()
        except Exception:
            pass

    def _read_stderr(self):
        try:
            if self.process.stderr:
                for line in iter(self.process.stderr.readline, ''):
                    if not line:
                        break
                    clean_line = line.rstrip('\r\n')
                    with self._lock:
                        self._stderr_lines.append(clean_line)
        except Exception:
            pass

    @property
    def is_running(self) -> bool:
        return self.process.poll() is None

    @property
    def lines(self) -> list[str]:
        with self._lock:
            return list(self._output_lines)

    @property
    def stderr_lines(self) -> list[str]:
        with self._lock:
            return list(self._stderr_lines)

    @property
    def output(self) -> str:
        with self._lock:
            return "\n".join(self._output_lines)

    @property
    def stderr(self) -> str:
        with self._lock:
            return "\n".join(self._stderr_lines)

    def wait_for_output(self, pattern: str, timeout: float = 3.0) -> bool:
        """Wait until pattern appears in any output line."""
        start_time = time.monotonic()
        while time.monotonic() - start_time < timeout:
            with self._lock:
                for line in self._output_lines:
                    if pattern in line:
                        return True
            self._line_event.wait(timeout=0.05)
            self._line_event.clear()
        with self._lock:
            return any(pattern in line for line in self._output_lines)

    def stop(self, timeout: float = 3.0):
        """Gracefully terminate apx_node process and verify clean exit."""
        if self.is_running:
            self.process.terminate()
            try:
                self.process.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()


class ApxControl:
    """Helper for invoking the apx_control CLI tool."""

    def __init__(self, bin_path: str):
        self.bin_path = bin_path

    def run(self, *args: str, connect_path: str | None = None, timeout: float = 3.0) -> subprocess.CompletedProcess:
        cmd = [self.bin_path]
        if connect_path:
            cmd.extend(["-c", str(connect_path)])
        cmd.extend(str(a) for a in args)
        return subprocess.run(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            timeout=timeout,
            check=True
        )

    def set_signal(self, name: str, value: Any, *, connect_path: str | None = None, timeout: float = 3.0) -> subprocess.CompletedProcess:
        """Convenience method to set a signal value: apx_control -c <connect_path> <name> <value>."""
        return self.run(name, str(value), connect_path=connect_path, timeout=timeout)


def _find_binary(env_var: str, app_name: str, subdir: str = "app") -> str:
    """Finds an executable binary from environment variable, build directories, or PATH."""
    env_bin = os.environ.get(env_var)
    if env_bin and os.path.isfile(env_bin) and os.access(env_bin, os.X_OK):
        return env_bin

    repo_root = Path(__file__).resolve().parent.parent

    names_to_try = [app_name]
    alt_name = app_name.replace("-", "_") if "-" in app_name else app_name.replace("_", "-")
    if alt_name not in names_to_try:
        names_to_try.append(alt_name)

    dir_names = list(dict.fromkeys([app_name.replace("-", "_"), app_name]))
    if app_name in ("apxmon", "apx_mon", "apx-mon"):
        dir_names.extend(["apx_mon", "apxmon", "apx-mon"])
        names_to_try.extend(["apx-mon", "apxmon", "apx_mon"])
    if app_name in ("apxlog", "apx_log", "apx-log"):
        dir_names.extend(["apx_log", "apxlog", "apx-log"])
        names_to_try.extend(["apx-log", "apxlog", "apx_log"])

    candidate_paths = []

    # If APX_BUILD_DIR is set, prioritize searching in that specific build directory
    build_dir_env = os.environ.get("APX_BUILD_DIR")
    if build_dir_env:
        base = Path(build_dir_env).resolve() / subdir
        for n in names_to_try:
            candidate_paths.append(base / n)
        for d in dir_names:
            for n in names_to_try:
                candidate_paths.append(base / d / n)

    presets = [
        "clang-debug",
        "clang-release",
        "gcc-release",
        "gcc-debug",
    ]

    for preset in presets:
        base = repo_root / "build" / preset / subdir if preset else repo_root / "build" / subdir
        for n in names_to_try:
            candidate_paths.append(base / n)
        for d in dir_names:
            for n in names_to_try:
                candidate_paths.append(base / d / n)

    for path in candidate_paths:
        if path.is_file() and os.access(path, os.X_OK):
            return str(path)

    for n in names_to_try:
        system_bin = shutil.which(n)
        if system_bin:
            return system_bin

    raise FileNotFoundError(
        f"Could not find '{app_name}' binary. Please build it first "
        f"(e.g. cmake --build --preset clang-debug --target {app_name}) "
        f"or set the {env_var} environment variable."
    )


@pytest.fixture(scope="session")
def apx_server_bin() -> str:
    """Finds the apx-server executable from environment or build directories."""
    return _find_binary("APX_SERVER_BIN", "apx-server")


@pytest.fixture(scope="session")
def apx_node_bin() -> str:
    """Finds the apx-node executable from environment or build directories."""
    return _find_binary("APX_NODE_BIN", "apx-node")


@pytest.fixture(scope="session")
def apx_control_bin() -> str:
    """Finds the apx-control executable from environment or build directories."""
    return _find_binary("APX_CONTROL_BIN", "apx-control")


@pytest.fixture(scope="session")
def apx_sign_bin() -> str:
    """Finds the apx-sign executable from environment or build directories."""
    return _find_binary("APX_SIGN_BIN", "apx-sign")


@pytest.fixture(scope="session")
def apx_mon_bin() -> str:
    """Finds the apx-mon executable from environment or build directories."""
    return _find_binary("APX_MON_BIN", "apx-mon")


@pytest.fixture(scope="session")
def simple_client_bin() -> str:
    """Finds the simple-client example executable from environment or build directories."""
    return _find_binary("APX_SIMPLE_CLIENT_BIN", "simple-client", subdir="example")


@pytest.fixture(scope="session")
def static_simple_client_bin() -> str:
    """Finds the static-simple-client example executable from environment or build directories."""
    return _find_binary(
        "APX_STATIC_SIMPLE_CLIENT_BIN", "static-simple-client", subdir="example/static_nodes/simple_client"
    )


@pytest.fixture(scope="session")
def static_ref_provider_bin() -> str:
    """Finds the static-ref-provider example executable from environment or build directories."""
    return _find_binary(
        "APX_STATIC_REF_PROVIDER_BIN", "static-ref-provider", subdir="example/static_nodes/reference_nodes"
    )


@pytest.fixture(scope="session")
def static_ref_consumer_bin() -> str:
    """Finds the static-ref-consumer example executable from environment or build directories."""
    return _find_binary(
        "APX_STATIC_REF_CONSUMER_BIN", "static-ref-consumer", subdir="example/static_nodes/reference_nodes"
    )


@pytest.fixture(scope="session")
def static_dyn_bytes_bin() -> str:
    """Finds the static-dyn-bytes example executable from environment or build directories."""
    return _find_binary("APX_STATIC_DYN_BYTES_BIN", "static-dyn-bytes", subdir="example/static_nodes/dynamic_bytes")


@pytest.fixture(scope="session")
def static_temp_sensor_bin() -> str:
    """Finds the static-temp-sensor example executable from environment or build directories."""
    return _find_binary("APX_STATIC_TEMP_SENSOR_BIN", "static-temp-sensor", subdir="example/static_nodes/one_way_polled")


@pytest.fixture(scope="session")
def static_temp_display_bin() -> str:
    """Finds the static-temp-display example executable from environment or build directories."""
    return _find_binary(
        "APX_STATIC_TEMP_DISPLAY_BIN", "static-temp-display", subdir="example/static_nodes/one_way_polled"
    )


@pytest.fixture(scope="session")
def apx_es_simple_client_bin() -> str:
    """Finds the apx-es-simple-client executable from environment or build directories."""
    return _find_binary("APX_ES_SIMPLE_CLIENT_BIN", "apx-es-simple-client", subdir="apx_es")


@pytest.fixture(scope="session")
def apx_es_ref_provider_bin() -> str:
    """Finds the apx-es-ref-provider executable from environment or build directories."""
    return _find_binary("APX_ES_REF_PROVIDER_BIN", "apx-es-ref-provider", subdir="apx_es")


@pytest.fixture(scope="session")
def apx_es_ref_consumer_bin() -> str:
    """Finds the apx-es-ref-consumer executable from environment or build directories."""
    return _find_binary("APX_ES_REF_CONSUMER_BIN", "apx-es-ref-consumer", subdir="apx_es")


@pytest.fixture(scope="session")
def apxmon_bin(apx_mon_bin: str) -> str:
    """Backward compatibility alias for apx_mon_bin."""
    return apx_mon_bin


@pytest.fixture(scope="session")
def apx_log_bin() -> str:
    """Finds the apx-log executable from environment or build directories."""
    return _find_binary("APX_LOG_BIN", "apx-log")


@pytest.fixture
def apx_control(apx_control_bin: str) -> ApxControl:
    """Fixture providing an ApxControl helper instance."""
    return ApxControl(apx_control_bin)


@pytest.fixture
def spawn_apx_node(apx_server: ApxServerInstance, apx_node_bin: str, tmp_path: Path):
    """
    Factory fixture to launch apx_node instances connected to apx_server.
    Handles:
    - Connecting to apx_server via UNIX domain socket (-c apx_server.socket_path).
    - Isolated bind sockets (-b <tmp_path/node_N.socket>) or --no-bind.
    - Deterministic waiting for JSON server listening readiness when bound.
    - Automatic cleanup (SIGTERM) on test teardown.
    - Kernel cleanup via PR_SET_PDEATHSIG.
    """
    nodes: list[ApxNodeInstance] = []
    node_counter = 0

    def _spawn(
        definition_file: str | Path | list[str | Path] | tuple[str | Path, ...],
        *,
        bind: bool | str | Path = False,
        extra_args: list[str] | None = None
    ) -> ApxNodeInstance:
        nonlocal node_counter
        node_counter += 1

        if isinstance(definition_file, (list, tuple)):
            def_files = [str(f) for f in definition_file]
            primary_def = definition_file[0]
        else:
            def_files = [str(definition_file)]
            primary_def = definition_file

        bind_path = None
        cmd = [apx_node_bin, *apx_server.client_args()]

        if bind is False:
            cmd.append("--no-bind")
        elif bind is True:
            bind_socket = str(tmp_path / f"node_{node_counter}.socket")
            cmd.extend(["-b", bind_socket])
            bind_path = bind_socket
        elif isinstance(bind, (str, Path)):
            bind_socket = str(bind)
            cmd.extend(["-b", bind_socket])
            bind_path = bind_socket

        if extra_args:
            cmd.extend(extra_args)

        cmd.extend(def_files)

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

        node = ApxNodeInstance(proc, primary_def, bind_path=bind_path)
        nodes.append(node)

        if bind_path:
            wait_for_unix_socket(bind_path, timeout=3.0)

        return node

    yield _spawn

    for node in nodes:
        node.stop()



@pytest.fixture(scope="function")
def apx_server(tmp_path: Path, apx_server_bin: str):
    """
    Starts an isolated APX server daemon using --ready-fd synchronization.
    - Zero arbitrary sleep() calls.
    - Deterministic startup notification via pipe.
    - Automatic cleanup of child processes on parent crash (PR_SET_PDEATHSIG).
    - Graceful SIGTERM teardown.
    """
    socket_path = str(tmp_path / "apx.socket")

    # 1. Create readiness pipe
    r_fd, w_fd = os.pipe()
    os.set_inheritable(w_fd, True)

    # 2. Launch server using inline --socket-config (no config file on disk needed)
    socket_cfg = json.dumps({"unix-file": socket_path})
    cmd = [apx_server_bin, "--ready-fd", str(w_fd), "--socket-config", socket_cfg]
    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        pass_fds=(w_fd,),
        preexec_fn=_set_pdeathsig
    )
    # Close write end in parent
    os.close(w_fd)

    # 3. Wait for readiness notification from server
    rlist, _, _ = select.select([r_fd], [], [], 3.0)
    if not rlist:
        os.close(r_fd)
        proc.kill()
        stdout, stderr = proc.communicate()
        raise TimeoutError(
            f"apx_server timed out waiting for ready notification.\nStdout: {stdout.decode()}\nStderr: {stderr.decode()}"
        )

    ready_byte = os.read(r_fd, 1)
    os.close(r_fd)

    if not ready_byte:
        proc.kill()
        stdout, stderr = proc.communicate()
        raise RuntimeError(
            f"apx_server exited before signaling readiness.\nStdout: {stdout.decode()}\nStderr: {stderr.decode()}"
        )

    server = ApxServerInstance(proc, socket_path, tmp_path)
    yield server

    # 4. Graceful Teardown
    server.stop(timeout=3.0)
    assert server.process.returncode == 0, (
        f"apx_server exited with unexpected code: {server.process.returncode}\n"
        f"--- Server stderr ---\n{server.stderr}\n"
        f"--- Server stdout ---\n{server.stdout}"
    )
