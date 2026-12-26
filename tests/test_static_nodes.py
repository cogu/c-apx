"""
End-to-end integration tests for hand-written static APX nodes under example/static_nodes/.

Covers:
1. static-simple-client <-> apx-server <-> dynamic apx-node + apx-control + apx-log
   (.cin / .cout port connection counts and boolean on-change wire writes).
2. static-ref-provider (pre-compressed, no raw text, ECDSA P-256 signed) <->
   apx-server (require-signed-nodes=true, Level 2 .apxc binary cache) <->
   static-ref-consumer (ECDSA P-256 signed, 17 callbacks + 2 polled ports),
   including cold cache miss, warm Level 2 cache hit, and unsigned node rejection.
3. Bidirectional static <-> dynamic (apx-node) communication across complex
   APX IDL v1.3 types (signed/unsigned 8..64-bit scalars, booleans, Latin-1 and
   UTF-8 fixed/dynamic strings, fixed/dynamic arrays, and records with embedded
   dynamic strings and padded_next slot padding).
"""

import json
import os
import select
import shutil
import signal
import socket
import subprocess
import time
from pathlib import Path

from conftest import ApxControl, ApxNodeInstance, ApxServerInstance, _set_pdeathsig, wait_for_unix_socket


def _start_custom_server(tmp_path: Path, apx_server_bin: str, config: dict) -> ApxServerInstance:
    unix_sock = config["socket-server-extension"]["unix-file"]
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
    wait_for_unix_socket(unix_sock, timeout=3.0)
    if config.get("monitor-extension", {}).get("enabled"):
        wait_for_unix_socket(config["monitor-extension"]["socket-file"], timeout=3.0)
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


def test_static_simple_client_on_change_and_port_counts(
    tmp_path: Path,
    apx_server_bin: str,
    apx_node_bin: str,
    apx_log_bin: str,
    static_simple_client_bin: str,
    apx_control: ApxControl,
):
    """Verify static-simple-client .cin/.cout callbacks and on-change boolean transmission."""
    sender_def = tmp_path / "SpeedSender.apx"
    observer_def = tmp_path / "MovingObserver.apx"
    sender_def.write_text('APX/1.3\nN"SpeedSender"\nP"VehicleSpeed"S:=0\n', encoding="utf-8")
    observer_def.write_text('APX/1.3\nN"MovingObserver"\nR"IsVehicleMoving"b:=false\n', encoding="utf-8")

    unix_sock = str(tmp_path / "apx.socket")
    mon_sock = str(tmp_path / "monitor.socket")
    server = _start_custom_server(
        tmp_path,
        apx_server_bin,
        {
            "socket-server-extension": {"unix-file": unix_sock},
            "monitor-extension": {"enabled": True, "socket-file": mon_sock},
        },
    )

    apxlog_path = tmp_path / "static_simple.apxlog"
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
    assert apxlog_path.exists()
    time.sleep(0.4)

    sender_bind = str(tmp_path / "sender.socket")
    sender = None
    observer = None
    static_client = None
    try:
        # Start static client first so we observe .cin / .cout transitions 0 -> 1 -> 0!
        static_client = _spawn_process([static_simple_client_bin, "-c", unix_sock], sender_def)
        assert static_client.wait_for_output("[SimpleClient] Connected to APX server", timeout=3.0), (
            static_client.output + "\n" + static_client.stderr
        )

        observer = _spawn_dynamic_node(apx_node_bin, unix_sock, observer_def)
        assert static_client.wait_for_output("[SimpleClient] IsVehicleMoving consumers = 1", timeout=3.0), (
            static_client.output
        )
        assert observer.wait_for_output('"IsVehicleMoving": false', timeout=3.0), observer.output

        sender = _spawn_dynamic_node(apx_node_bin, unix_sock, sender_def, bind_path=sender_bind)
        assert static_client.wait_for_output("[SimpleClient] VehicleSpeed providers = 1", timeout=3.0), (
            static_client.output
        )

        # Speed 0 -> 15 -> 40 -> 0 (only 2 boolean transitions on wire!)
        apx_control.set_signal("VehicleSpeed", 15, connect_path=sender_bind)
        assert static_client.wait_for_output("[SimpleClient] VehicleSpeed = 15", timeout=3.0), static_client.output
        assert static_client.wait_for_output("[SimpleClient] IsVehicleMoving -> true", timeout=3.0), (
            static_client.output
        )
        assert observer.wait_for_output('"IsVehicleMoving": true', timeout=3.0), observer.output

        apx_control.set_signal("VehicleSpeed", 40, connect_path=sender_bind)
        assert static_client.wait_for_output("[SimpleClient] VehicleSpeed = 40", timeout=3.0), static_client.output

        apx_control.set_signal("VehicleSpeed", 0, connect_path=sender_bind)
        assert static_client.wait_for_output("[SimpleClient] VehicleSpeed = 0", timeout=3.0), static_client.output
        assert static_client.wait_for_output("[SimpleClient] IsVehicleMoving -> false", timeout=3.0), (
            static_client.output
        )

        # Stopping sender drops VehicleSpeed provider count back to 0
        sender.stop()
        sender = None
        assert static_client.wait_for_output("[SimpleClient] VehicleSpeed providers = 0", timeout=3.0), (
            static_client.output
        )
        time.sleep(0.15)
    finally:
        if static_client is not None:
            static_client.stop()
        if observer is not None:
            observer.stop()
        if sender is not None:
            sender.stop()
        if log_proc.poll() is None:
            log_proc.send_signal(signal.SIGINT)
        log_out, log_err = log_proc.communicate(timeout=5.0)
        server.stop()

    assert static_client.process.returncode == 0, static_client.stderr
    assert log_proc.returncode == 0, (log_out, log_err)
    assert server.process.returncode == 0, server.stderr

    printed = subprocess.run(
        [apx_log_bin, "print", "--json", str(apxlog_path)],
        capture_output=True,
        text=True,
        check=True,
        timeout=5.0,
    )
    records = [json.loads(line) for line in printed.stdout.splitlines() if line.strip()]
    out_pubs = [r for r in records if r.get("event") == "FILE_PUBLISH" and r.get("file_name") == "SimpleClient.out"]
    assert len(out_pubs) == 1
    out_writes = [
        r["data_hex"].lower()
        for r in records
        if r.get("event") == "FILE_WRITE"
        and r.get("object_id") == out_pubs[0]["object_id"]
        and r.get("connection_id") == out_pubs[0]["connection_id"]
    ]
    assert out_writes == ["00", "01", "00"], f"Expected on-change writes ['00', '01', '00'], got {out_writes}"


def test_static_to_static_signed_compressed_and_level2_cache(
    tmp_path: Path,
    apx_server_bin: str,
    static_simple_client_bin: str,
    static_ref_provider_bin: str,
    static_ref_consumer_bin: str,
):
    """
    Verify static RefProvider (pre-compressed, no raw text, ECDSA P-256 signed)
    and static RefConsumer (ECDSA P-256 signed) communicate across apx-server
    with require-signed-nodes=true and Level 2 (.apxc) caching (cold + warm hit).
    """
    repo_root = Path(__file__).resolve().parent.parent
    pubkey_path = repo_root / "tests" / "certs" / "client_pubkey.pem"
    cache_dir = tmp_path / "cache"
    unix_sock = str(tmp_path / "apx.socket")
    dummy_def = repo_root / "example" / "static_nodes" / "reference_nodes" / "RefConsumer.apx"

    log_file = tmp_path / "server.log"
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
            "textlog-extension": {
                "enabled": True,
                "log-level": "DEBUG",
                "file-enabled": True,
                "file-path": str(log_file),
            },
        },
    )

    consumer = None
    provider1 = None
    provider2 = None
    unsigned_client = None
    try:
        # 1. Unsigned static node must be rejected by apx-server when require-signed-nodes=true
        unsigned_client = _spawn_process([static_simple_client_bin, "-c", unix_sock], dummy_def)
        deadline = time.monotonic() + 3.0
        while time.monotonic() < deadline and "Signature" not in unsigned_client.stderr:
            time.sleep(0.05)
        assert "Signature" in unsigned_client.stderr, unsigned_client.stderr
        unsigned_client.stop()
        unsigned_client = None

        # 2. Cold cache miss: signed RefConsumer + pre-compressed & signed RefProvider
        consumer = _spawn_process([static_ref_consumer_bin, "-c", unix_sock], dummy_def)
        assert consumer.wait_for_output("[RefConsumer] Connected to APX server", timeout=3.0), (
            consumer.output + "\n" + consumer.stderr
        )

        provider1 = _spawn_process([static_ref_provider_bin, "-c", unix_sock, "--wait-ack"], dummy_def)
        assert provider1.wait_for_output("[RefProvider] Published 23 signals", timeout=5.0), (
            provider1.output + "\n" + provider1.stderr
        )
        assert provider1.wait_for_output("[RefProvider] ConsumerAck = 23", timeout=5.0), (
            provider1.output + "\n" + provider1.stderr
        )
        provider1.process.wait(timeout=3.0)
        assert provider1.process.returncode == 0, provider1.stderr
        provider1 = None

        # Verify all 21 callback ports + 2 polled ports on RefConsumer
        expected_lines = [
            "[RefConsumer] AmbientTemp = -15",
            "[RefConsumer] GearMode = 3",
            "[RefConsumer] SteeringAngle = -275",
            "[RefConsumer] EngineRpm = 3450",
            "[RefConsumer] TorqueNm = -12345",
            "[RefConsumer] OdometerKm(polled) = 98765",
            "[RefConsumer] EnergyDelta = -1234567890",
            "[RefConsumer] TimestampNs = 1700000000123456789",
            "[RefConsumer] FaultActive = true",
            "[RefConsumer] ControlByte = 0xA5",
            "[RefConsumer] CanFrameIdBytes(polled) = 12 34 56 78",
            "[RefConsumer] PayloadBlob(len=5) = DE AD BE EF 42",
            "[RefConsumer] VinPrefix_len = 7, byte4 = 0xF6",
            "[RefConsumer] StationName = Göteborg",
            "[RefConsumer] DriverTag_len = 5, byte0 = 0xC5",
            "[RefConsumer] StatusText = Malmö OK",
            "[RefConsumer] WheelSpeeds = [1200, 1205, 1198, 1202]",
            "[RefConsumer] SampleHistory(len=3) = -250 0 475",
            "[RefConsumer] DiagEvent = {Code=4201, Label=OK-å, Severity=2, Active=true}",
            "[RefConsumer] VehiclePosition = {Coord={X=-420, Y=315}, Heading=2745}",
            "[RefConsumer] SensorFrame = {Header=AABBCCDD, Readings=[-125,0,375], Payload(len=3)=010203, Seq=77}",
            "[RefConsumer] Waypoints = [(-100,100), (0,-50), (250,500), (1000,-1000)]",
            "[RefConsumer] DiagLog(len=2) = {1001,OK,1,false} {2002,ERR-ö,3,true}",
        ]
        for expected in expected_lines:
            assert consumer.wait_for_output(expected, timeout=3.0), (
                f"Missing '{expected}' in RefConsumer output:\n{consumer.output}\nStderr:\n{consumer.stderr}"
            )

        # Verify Level 1 (text/*.apx) and Level 2 (bin/*.apxc) cache artifacts were persisted
        apx_cached = list(cache_dir.rglob("*.apx"))
        apxc_cached = list(cache_dir.rglob("*.apxc"))
        assert len(apx_cached) == 2, apx_cached
        assert len(apxc_cached) == 2, apxc_cached

        # 3. Warm Level 2 (.apxc) cache hit with signature verification: reconnect RefProvider
        provider2 = _spawn_process([static_ref_provider_bin, "-c", unix_sock, "--expect-ack", "46"], dummy_def)
        assert provider2.wait_for_output("[RefProvider] ConsumerAck = 46", timeout=5.0), (
            provider2.output + "\n" + provider2.stderr
        )
        provider2.process.wait(timeout=3.0)
        assert provider2.process.returncode == 0, provider2.stderr
        provider2 = None
    finally:
        for proc_wrapper in (unsigned_client, provider1, provider2, consumer):
            if proc_wrapper is not None:
                proc_wrapper.stop()
        server.stop()

    assert consumer.process.returncode == 0, consumer.stderr
    assert server.process.returncode == 0, server.stderr
    assert "(cache hit: binary)" in log_file.read_text(encoding="utf-8")


def test_static_and_dynamic_bidirectional_complex_types(
    tmp_path: Path,
    apx_server: ApxServerInstance,
    apx_node_bin: str,
    static_ref_provider_bin: str,
    static_ref_consumer_bin: str,
    apx_control: ApxControl,
):
    """
    Verify bidirectional complex-type routing between static nodes and dynamic apx-node:
    1) static-ref-provider -> apx-server -> dynamic apx-node (+ ConsumerAck via apx-control)
    2) dynamic apx-node (+ raw JSON control writes) -> apx-server -> static-ref-consumer
    """
    repo_root = Path(__file__).resolve().parent.parent
    dummy_def = repo_root / "example" / "static_nodes" / "reference_nodes" / "RefConsumer.apx"

    common_types = (
        'T"AmbientTemp_t"c(-40,125)\n'
        'T"GearMode_t"C(0,3):VT("Park","Reverse","Neutral","Drive")\n'
        'T"SteeringAngle_t"s(-1000,1000)\n'
        'T"EngineRpm_t"S(0,20000)\n'
        'T"TorqueNm_t"l(-100000,100000)\n'
        'T"OdometerKm_t"L(0,1000000)\n'
        'T"EnergyDelta_t"q(-5000000000,5000000000)\n'
        'T"TimestampNs_t"Q\n'
        'T"FaultActive_t"b\n'
        'T"VinPrefix_t"a[8]\n'
        'T"StationName_t"A[12]\n'
        'T"DriverTag_t"a[10*]\n'
        'T"StatusText_t"A[16*]\n'
        'T"WheelSpeeds_t"S(0,5000)[4]\n'
        'T"SampleHistory_t"s(-500,500)[6*]\n'
        'T"DiagEvent_t"{"Code"S(0,9999)"Label"A[8*]"Severity"C(0,3)"Active"b}\n'
        'T"Coord2D_t"{"X"s(-1000,1000)"Y"s(-1000,1000)}\n'
        'T"VehiclePosition_t"{"Coord"T["Coord2D_t"]"Heading"S(0,3599)}\n'
        'T"WaypointList_t"T["Coord2D_t"][4]\n'
        'T"DiagLog_t"T["DiagEvent_t"][4*]\n'
    )

    dyn_observer_def = tmp_path / "DynObserver.apx"
    dyn_observer_def.write_text(
        'APX/1.3\nN"DynObserver"\n'
        + common_types
        + 'P"ConsumerAck"L:=0\n'
        'R"AmbientTemp"T["AmbientTemp_t"]:=0\n'
        'R"SteeringAngle"T["SteeringAngle_t"]:=0\n'
        'R"TorqueNm"T["TorqueNm_t"]:=0\n'
        'R"OdometerKm"T["OdometerKm_t"]:=0\n'
        'R"EnergyDelta"T["EnergyDelta_t"]:=0\n'
        'R"TimestampNs"T["TimestampNs_t"]:=0\n'
        'R"FaultActive"T["FaultActive_t"]:=0\n'
        'R"VinPrefix"T["VinPrefix_t"]:=""\n'
        'R"StationName"T["StationName_t"]:=""\n'
        'R"DriverTag"T["DriverTag_t"]:=""\n'
        'R"StatusText"T["StatusText_t"]:=""\n'
        'R"WheelSpeeds"T["WheelSpeeds_t"]:={0,0,0,0}\n'
        'R"SampleHistory"T["SampleHistory_t"]:={}\n'
        'R"DiagEvent"T["DiagEvent_t"]:={0,"",0,0}\n'
        'R"VehiclePosition"T["VehiclePosition_t"]:={{0,0},0}\n'
        'R"Waypoints"T["WaypointList_t"]:={{0,0},{0,0},{0,0},{0,0}}\n'
        'R"DiagLog"T["DiagLog_t"]:={}\n',
        encoding="utf-8",
    )

    dyn_sender_def = tmp_path / "DynSender.apx"
    dyn_sender_def.write_text(
        'APX/1.3\nN"DynSender"\n'
        + common_types
        + 'P"AmbientTemp"T["AmbientTemp_t"]:=20\n'
        'P"OdometerKm"T["OdometerKm_t"]:=0\n'
        'P"VinPrefix"T["VinPrefix_t"]:="YV100000"\n'
        'P"StatusText"T["StatusText_t"]:=""\n'
        'P"SampleHistory"T["SampleHistory_t"]:={}\n'
        'P"DiagEvent"T["DiagEvent_t"]:={0,"",0,0}\n'
        'P"VehiclePosition"T["VehiclePosition_t"]:={{0,0},0}\n'
        'P"Waypoints"T["WaypointList_t"]:={{0,0},{0,0},{0,0},{0,0}}\n'
        'P"DiagLog"T["DiagLog_t"]:={}\n'
        'R"ConsumerAck"L:=0\n',
        encoding="utf-8",
    )

    # Part 1: static-ref-provider -> dynamic apx-node
    obs_bind = str(tmp_path / "obs.socket")
    dyn_obs = _spawn_dynamic_node(apx_node_bin, apx_server.socket_path, dyn_observer_def, bind_path=obs_bind)
    provider = _spawn_process([static_ref_provider_bin, "-c", apx_server.socket_path, "--wait-ack"], dummy_def)
    try:
        for expected in (
            '"AmbientTemp": -15',
            '"SteeringAngle": -275',
            '"TorqueNm": -12345',
            '"OdometerKm": 98765',
            '"EnergyDelta": -1234567890',
            '"TimestampNs": 1700000000123456789',
            '"FaultActive": true',
            '"VinPrefix": "SE-Möln"',
            '"StationName": "Göteborg"',
            '"DriverTag": "Åre-1"',
            '"StatusText": "Malmö OK"',
            '"WheelSpeeds": [1200, 1205, 1198, 1202]',
            '"SampleHistory": [-250, 0, 475]',
            '"Code": 4201',
            '"Label": "OK-å"',
            '"Heading": 2745',
            '"X": 1000',
            '"Label": "ERR-ö"',
        ):
            assert dyn_obs.wait_for_output(expected, timeout=4.0), (
                f"Dynamic observer missed {expected}:\n{dyn_obs.output}"
            )

        apx_control.set_signal("ConsumerAck", 23, connect_path=obs_bind)
        assert provider.wait_for_output("[RefProvider] ConsumerAck = 23", timeout=3.0), provider.output
        provider.process.wait(timeout=3.0)
        assert provider.process.returncode == 0
    finally:
        provider.stop()
        dyn_obs.stop()

    # Part 2: dynamic apx-node -> static-ref-consumer
    snd_bind = str(tmp_path / "snd.socket")
    dyn_snd = _spawn_dynamic_node(apx_node_bin, apx_server.socket_path, dyn_sender_def, bind_path=snd_bind)
    static_cons = _spawn_process([static_ref_consumer_bin, "-c", apx_server.socket_path], dummy_def)
    try:
        assert static_cons.wait_for_output("[RefConsumer] DiagEvent providers = 1", timeout=3.0), static_cons.output

        payload = {
            "AmbientTemp": -32,
            "OdometerKm": 54321,
            "VinPrefix": "SE-Åre",
            "StatusText": "Göteborg!",
            "SampleHistory": [-100, 250],
            "VehiclePosition": {"Coord": {"X": 125, "Y": -640}, "Heading": 1800},
            "Waypoints": [
                {"X": 10, "Y": -20},
                {"X": 30, "Y": -40},
                {"X": 50, "Y": -60},
                {"X": 70, "Y": -80},
            ],
            "DiagLog": [
                {"Code": 321, "Label": "A", "Severity": 0, "Active": True},
                {"Code": 654, "Label": "BC", "Severity": 2, "Active": False},
            ],
            "DiagEvent": {"Code": 1234, "Label": "Hi", "Severity": 1, "Active": True},
        }
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
            sock.connect(snd_bind)
            sock.sendall((json.dumps(payload) + "\n").encode("utf-8"))

        for expected in (
            "[RefConsumer] AmbientTemp = -32",
            "[RefConsumer] OdometerKm(polled) = 54321",
            "[RefConsumer] VinPrefix_len = 6, byte4 = 0x72",
            "[RefConsumer] StatusText = Göteborg!",
            "[RefConsumer] SampleHistory(len=2) = -100 250",
            "[RefConsumer] VehiclePosition = {Coord={X=125, Y=-640}, Heading=1800}",
            "[RefConsumer] Waypoints = [(10,-20), (30,-40), (50,-60), (70,-80)]",
            "[RefConsumer] DiagLog(len=2) = {321,A,0,true} {654,BC,2,false}",
            "[RefConsumer] DiagEvent = {Code=1234, Label=Hi, Severity=1, Active=true}",
        ):
            assert static_cons.wait_for_output(expected, timeout=4.0), (
                f"Static consumer missed {expected}:\n{static_cons.output}"
            )
        assert dyn_snd.wait_for_output('"ConsumerAck": 23', timeout=3.0), dyn_snd.output
    finally:
        static_cons.stop()
        dyn_snd.stop()


def test_static_dyn_bytes_prefix_widths(
    tmp_path: Path,
    apx_server_bin: str,
    apx_log_bin: str,
    static_dyn_bytes_bin: str,
):
    """
    Verify static-dyn-bytes <-> apx-server wire traffic (recorded via apx-log)
    across all three dynamic byte-array length-prefix widths:
      - SmallRsp (offset 0,    B[128*]):   1-byte uint8 prefix   (4     -> 04)
      - UdsRsp   (offset 129,  B[4095*]):  2-byte uint16 LE      (300   -> 2c01)
      - LargeRsp (offset 4226, B[68000*]): 4-byte uint32 LE      (66000 -> d0010100)
    """
    unix_sock = str(tmp_path / "apx.socket")
    mon_sock = str(tmp_path / "monitor.socket")
    dummy_def = Path(__file__).resolve().parent.parent / "example/static_nodes/dynamic_bytes/DynBytes.apx"

    server = _start_custom_server(
        tmp_path,
        apx_server_bin,
        {
            "socket-server-extension": {"unix-file": unix_sock},
            "monitor-extension": {"enabled": True, "socket-file": mon_sock},
        },
    )

    apxlog_path = tmp_path / "dyn_bytes.apxlog"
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
    assert apxlog_path.exists()
    time.sleep(0.3)

    static_node = None
    try:
        static_node = _spawn_process([static_dyn_bytes_bin, "-c", unix_sock, "--demo"], dummy_def)
        assert static_node.wait_for_output("[DynBytes] Published demo responses", timeout=5.0), (
            static_node.output + "\n" + static_node.stderr
        )
        static_node.process.wait(timeout=5.0)
        assert static_node.process.returncode == 0, static_node.stderr
        static_node = None
        time.sleep(0.2)
    finally:
        if static_node is not None:
            static_node.stop()
        if log_proc.poll() is None:
            log_proc.send_signal(signal.SIGINT)
        log_out, log_err = log_proc.communicate(timeout=5.0)
        server.stop()

    assert log_proc.returncode == 0, (log_out, log_err)
    assert server.process.returncode == 0, server.stderr

    printed = subprocess.run(
        [apx_log_bin, "print", "--json", str(apxlog_path)],
        capture_output=True,
        text=True,
        check=True,
        timeout=10.0,
    )
    records = [json.loads(line) for line in printed.stdout.splitlines() if line.strip()]
    out_pubs = [r for r in records if r.get("event") == "FILE_PUBLISH" and r.get("file_name") == "DynBytes.out"]
    assert len(out_pubs) == 1
    assert out_pubs[0]["file_size"] == 72230

    # Reconstruct final DynBytes.out buffer from all recorded FILE_WRITE events
    buf = bytearray(72230)
    for r in records:
        if (
            r.get("event") == "FILE_WRITE"
            and r.get("object_id") == out_pubs[0]["object_id"]
            and r.get("connection_id") == out_pubs[0]["connection_id"]
        ):
            off = r["file_offset"]
            raw = bytes.fromhex(r["data_hex"])
            buf[off : off + len(raw)] = raw

    # 1-byte prefix (SmallRsp @ 0): 4 -> 0x04 + [11 22 33 44]
    assert buf[0:5] == bytes([0x04, 0x11, 0x22, 0x33, 0x44])
    # 2-byte LE prefix (UdsRsp @ 129): 300 = 0x012C -> [2C 01] + [62 AB..AB F1]
    assert buf[129:132] == bytes([0x2C, 0x01, 0x62])
    assert buf[129 + 2 + 299] == 0xF1
    # 4-byte LE prefix (LargeRsp @ 4226): 66000 = 0x000101D0 -> [D0 01 01 00] + [DE 5A..5A AD]
    assert buf[4226:4231] == bytes([0xD0, 0x01, 0x01, 0x00, 0xDE])
    assert buf[4226 + 4 + 65999] == 0xAD


def test_static_one_way_polled_nodes(
    apx_server: ApxServerInstance,
    static_temp_sensor_bin: str,
    static_temp_display_bin: str,
):
    """
    Verify one-directional, purely polled (handlers == NULL) static nodes end-to-end:
      - static-temp-sensor (provide-only: num_provide_ports == 1, num_require_ports == 0)
      - static-temp-display (require-only: num_provide_ports == 0, num_require_ports == 1)
    """
    repo_root = Path(__file__).resolve().parent.parent
    sensor_def = repo_root / "example" / "static_nodes" / "one_way_polled" / "TempSensor.apx"
    display_def = repo_root / "example" / "static_nodes" / "one_way_polled" / "TempDisplay.apx"

    sensor = None
    display = None
    try:
        display = _spawn_process(
            [static_temp_display_bin, "-c", apx_server.socket_path, "--expect", "-125"], display_def
        )
        assert display.wait_for_output("[TempDisplay] Connected to APX server", timeout=3.0), (
            display.output + "\n" + display.stderr
        )

        sensor = _spawn_process([static_temp_sensor_bin, "-c", apx_server.socket_path, "--value", "-125"], sensor_def)
        assert sensor.wait_for_output("[TempSensor] Published Temperature = -125", timeout=3.0), (
            sensor.output + "\n" + sensor.stderr
        )

        assert display.wait_for_output("[TempDisplay] Temperature = -125", timeout=3.0), (
            display.output + "\n" + display.stderr
        )
        display.process.wait(timeout=3.0)
        assert display.process.returncode == 0, display.stderr
        display = None
    finally:
        if display is not None:
            display.stop()
        if sensor is not None:
            sensor.stop()

    assert sensor.process.returncode == 0, sensor.stderr
