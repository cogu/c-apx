"""
End-to-end integration tests for example/simple_client (simple-client).

Verifies:
- Boolean provide-port P"IsVehicleMoving"b:=false works end-to-end across apx-server.
- VehicleSpeed > 0 sets IsVehicleMoving to true; VehicleSpeed == 0 sets it to false.
- On-change suppression: repeated non-zero VehicleSpeed updates do not re-transmit
  IsVehicleMoving over the APX wire (verified via apx-log FILE_WRITE records).
"""

import json
import os
import select
import shutil
import signal
import subprocess
import time
from pathlib import Path

from conftest import ApxControl, ApxNodeInstance, ApxServerInstance, _set_pdeathsig, wait_for_unix_socket


def _start_monitored_server(tmp_path: Path, apx_server_bin: str) -> tuple[ApxServerInstance, str]:
    unix_sock = str(tmp_path / "apx.socket")
    mon_sock = str(tmp_path / "monitor.socket")
    config_file = str(tmp_path / "server.json")
    config = {
        "socket-server-extension": {"unix-file": unix_sock},
        "monitor-extension": {"enabled": True, "socket-file": mon_sock},
    }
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
    assert rlist, "Server did not signal readiness"
    os.read(r_fd, 1)
    os.close(r_fd)
    wait_for_unix_socket(mon_sock, timeout=3.0)
    return ApxServerInstance(proc, unix_sock, tmp_path, config_path=config_file), mon_sock


def _spawn_node(apx_node_bin: str, connect_sock: str, def_file: Path, bind_path: str | None = None) -> ApxNodeInstance:
    cmd = [apx_node_bin, "-c", connect_sock]
    if bind_path is None:
        cmd.append("--no-bind")
    else:
        cmd.extend(["-b", bind_path])
    cmd.append(str(def_file))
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
    node = ApxNodeInstance(proc, def_file, bind_path=bind_path)
    if bind_path is not None:
        wait_for_unix_socket(bind_path, timeout=3.0)
    return node


def test_simple_client_boolean_provide_port_and_on_change_behavior(
    tmp_path: Path,
    apx_server_bin: str,
    apx_node_bin: str,
    apx_log_bin: str,
    simple_client_bin: str,
    apx_control: ApxControl,
):
    """Verify simple-client publishes boolean IsVehicleMoving on-change only."""
    sender_def = tmp_path / "SpeedSender.apx"
    observer_def = tmp_path / "MovingObserver.apx"
    sender_def.write_text('APX/1.3\nN"SpeedSender"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")
    observer_def.write_text('APX/1.3\nN"MovingObserver"\nR"IsVehicleMoving"b:=false\n', encoding="utf-8")

    server, mon_sock = _start_monitored_server(tmp_path, apx_server_bin)
    apxlog_path = tmp_path / "simple_client.apxlog"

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

    sender_bind = str(tmp_path / "sender.socket")
    sender = None
    observer = None
    simple_client = None
    try:
        sender = _spawn_node(apx_node_bin, server.socket_path, sender_def, bind_path=sender_bind)
        observer = _spawn_node(apx_node_bin, server.socket_path, observer_def, bind_path=None)

        client_cmd = [simple_client_bin, "-c", server.socket_path]
        stdbuf_bin = shutil.which("stdbuf")
        if stdbuf_bin:
            client_cmd = [stdbuf_bin, "-oL", *client_cmd]
        client_proc = subprocess.Popen(
            client_cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
            preexec_fn=_set_pdeathsig,
        )
        simple_client = ApxNodeInstance(client_proc, sender_def, bind_path=None)

        assert simple_client.wait_for_output("[SimpleClient] Connected to APX server", timeout=3.0), (
            simple_client.output + "\n" + simple_client.stderr
        )
        assert observer.wait_for_output('"IsVehicleMoving": false', timeout=3.0), observer.output

        # 1. Speed 0 -> 10: IsVehicleMoving transitions false -> true
        apx_control.set_signal("VehicleSpeed", 10, connect_path=sender_bind)
        assert simple_client.wait_for_output("[SimpleClient] VehicleSpeed = 10", timeout=3.0), simple_client.output
        assert simple_client.wait_for_output("[SimpleClient] IsVehicleMoving -> true", timeout=3.0), simple_client.output
        assert observer.wait_for_output('"IsVehicleMoving": true', timeout=3.0), observer.output

        # 2. Speed 10 -> 25 -> 80: vehicle is still moving, so IsVehicleMoving must NOT be resent
        apx_control.set_signal("VehicleSpeed", 25, connect_path=sender_bind)
        assert simple_client.wait_for_output("[SimpleClient] VehicleSpeed = 25", timeout=3.0), simple_client.output
        apx_control.set_signal("VehicleSpeed", 80, connect_path=sender_bind)
        assert simple_client.wait_for_output("[SimpleClient] VehicleSpeed = 80", timeout=3.0), simple_client.output

        # 3. Speed 80 -> 0: IsVehicleMoving transitions true -> false
        apx_control.set_signal("VehicleSpeed", 0, connect_path=sender_bind)
        assert simple_client.wait_for_output("[SimpleClient] VehicleSpeed = 0", timeout=3.0), simple_client.output
        assert simple_client.wait_for_output("[SimpleClient] IsVehicleMoving -> false", timeout=3.0), simple_client.output
        wait_deadline = time.monotonic() + 3.0
        while time.monotonic() < wait_deadline and observer.output.count('"IsVehicleMoving": false') < 2:
            time.sleep(0.02)
        assert observer.output.count('"IsVehicleMoving": false') == 2, observer.output
        assert observer.output.count('"IsVehicleMoving": true') == 1, observer.output

        time.sleep(0.15)
    finally:
        if simple_client is not None:
            simple_client.stop()
        if observer is not None:
            observer.stop()
        if sender is not None:
            sender.stop()
        if log_proc.poll() is None:
            log_proc.send_signal(signal.SIGINT)
        log_out, log_err = log_proc.communicate(timeout=5.0)
        server.stop()

    assert simple_client.process.returncode == 0, simple_client.stderr
    assert log_proc.returncode == 0, (log_out, log_err)
    assert server.process.returncode == 0, server.stderr

    # Verify wire-level on-change behavior in apx-log:
    # SimpleClient.out should have exactly 3 FILE_WRITE events: initial 0x00, 0x01 (true), 0x00 (false).
    printed = subprocess.run(
        [apx_log_bin, "print", "--json", str(apxlog_path)],
        capture_output=True,
        text=True,
        check=True,
        timeout=5.0,
    )
    records = [json.loads(line) for line in printed.stdout.splitlines() if line.strip()]
    out_pubs = [r for r in records if r.get("event") == "FILE_PUBLISH" and r.get("file_name") == "SimpleClient.out"]
    assert len(out_pubs) == 1, out_pubs
    out_obj_id = out_pubs[0]["object_id"]
    out_conn_id = out_pubs[0]["connection_id"]
    out_writes = [
        r["data_hex"].lower()
        for r in records
        if r.get("event") == "FILE_WRITE"
        and r.get("object_id") == out_obj_id
        and r.get("connection_id") == out_conn_id
    ]
    assert out_writes == ["00", "01", "00"], f"Expected exactly 3 on-change writes (00, 01, 00), got {out_writes}"
