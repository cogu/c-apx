"""
End-to-end tests for APX IDL v1.3 boolean literal initializers (=true / =false)
and JSON true/false port updates via apx-node and apx-control.
"""

import json
import socket
import subprocess
from pathlib import Path

import pytest

from conftest import ApxControl, ApxServerInstance


def test_apx_node_check_boolean_literal_initializers(tmp_path: Path, apx_node_bin: str):
    """Verify apx-node --check accepts valid boolean initializers and rejects invalid ones."""
    valid_apx = tmp_path / "ValidBools.apx"
    valid_apx.write_text(
        'APX/1.3\n'
        'N"ValidBools"\n'
        'T"Leaf_t"{"Enabled"b"Val"C}\n'
        'T"Mid_t"{"Leaf"T["Leaf_t"]"Ready"b}\n'
        'T"Top_t"{"Mid"T["Mid_t"]"Active"b}\n'
        'P"FlagTrue"b:=true\n'
        'P"FlagFalse"b:=false\n'
        'P"FlagArray"b[2]:={true,false}\n'
        'P"Nested"T["Top_t"]:={{{true,42},false},true}\n',
        encoding="utf-8",
    )
    res = subprocess.run([apx_node_bin, "--check", str(valid_apx)], capture_output=True, text=True, timeout=5.0)
    assert res.returncode == 0, (res.stdout, res.stderr)

    invalid_cases = [
        ("non_bool_scalar", 'APX/1.3\nN"Bad1"\nP"Count"C:=true\n'),
        (
            "non_bool_grandchild",
            'APX/1.3\nN"Bad2"\n'
            'T"Leaf_t"{"Val"C"Enabled"b}\n'
            'T"Outer_t"{"Leaf"T["Leaf_t"]"Active"b}\n'
            'P"Nested"T["Outer_t"]:={{true,true},false}\n',
        ),
        ("uppercase_literal", 'APX/1.3\nN"Bad3"\nP"Flag"b:=True\n'),
    ]
    for name, text in invalid_cases:
        bad_apx = tmp_path / f"{name}.apx"
        bad_apx.write_text(text, encoding="utf-8")
        bad_res = subprocess.run([apx_node_bin, "--check", str(bad_apx)], capture_output=True, text=True, timeout=5.0)
        assert bad_res.returncode != 0, f"Expected failure for {name}: stdout={bad_res.stdout} stderr={bad_res.stderr}"


def test_apx_node_boolean_initializers_and_control_true_false(
    tmp_path: Path,
    apx_server: ApxServerInstance,
    spawn_apx_node,
    apx_control: ApxControl,
):
    """
    Verify:
      1. Scalar, array, and nested composite (child & grandchild) :=true/:=false
         initializers propagate correctly across apx-server.
      2. apx-control accepts literal `true` / `false` for scalar boolean ports.
      3. Nested JSON true/false updates work for child & grandchild record fields.
      4. Writing JSON `true` to a non-boolean integer port is rejected cleanly.
    """
    common_types = (
        'T"Leaf_t"{"Enabled"b"Val"C}\n'
        'T"Mid_t"{"Leaf"T["Leaf_t"]"Ready"b}\n'
        'T"Top_t"{"Mid"T["Mid_t"]"Active"b}\n'
    )
    sender_apx = tmp_path / "BoolSender.apx"
    sender_apx.write_text(
        'APX/1.3\nN"BoolSender"\n'
        + common_types
        + 'P"Flag"b:=true\n'
        'P"Flags"b[2]:={true,false}\n'
        'P"Nested"T["Top_t"]:={{{true,42},false},true}\n'
        'P"Count"C:=10\n',
        encoding="utf-8",
    )
    receiver_apx = tmp_path / "BoolReceiver.apx"
    receiver_apx.write_text(
        'APX/1.3\nN"BoolReceiver"\n'
        + common_types
        + 'R"Flag"b:=false\n'
        'R"Flags"b[2]:={false,false}\n'
        'R"Nested"T["Top_t"]:={{{false,0},false},false}\n'
        'R"Count"C:=0\n',
        encoding="utf-8",
    )

    sender = spawn_apx_node(sender_apx, bind=True)
    receiver = spawn_apx_node(receiver_apx, bind=False)

    # 1. Verify initial values from :=true / :=false (scalar, array, and nested child/grandchild booleans)
    assert receiver.wait_for_output('"Flag": true', timeout=3.0), receiver.output
    assert receiver.wait_for_output('"Flags": [true, false]', timeout=3.0), receiver.output
    assert receiver.wait_for_output('"Enabled": true', timeout=3.0), receiver.output
    assert receiver.wait_for_output('"Val": 42', timeout=3.0), receiver.output
    assert receiver.wait_for_output('"Ready": false', timeout=3.0), receiver.output
    assert receiver.wait_for_output('"Active": true', timeout=3.0), receiver.output
    assert receiver.wait_for_output('"Count": 10', timeout=3.0), receiver.output

    # 2. Update scalar boolean port using apx-control with JSON `false` and `true` literals
    apx_control.set_signal("Flag", "false", connect_path=sender.bind_path)
    assert receiver.wait_for_output('"Flag": false', timeout=3.0), receiver.output

    prev_true_count = receiver.output.count('"Flag": true')
    apx_control.set_signal("Flag", "true", connect_path=sender.bind_path)
    assert receiver.wait_for_output('"Flag": true', timeout=3.0), receiver.output
    # Confirm second true observation arrived
    import time

    deadline = time.monotonic() + 3.0
    while time.monotonic() < deadline and receiver.output.count('"Flag": true') <= prev_true_count:
        time.sleep(0.05)
    assert receiver.output.count('"Flag": true') > prev_true_count, receiver.output

    # 3. Update nested composite record (grandchild Enabled=false, child Ready=true, Active=false)
    nested_payload = {
        "Nested": {
            "Mid": {"Leaf": {"Enabled": False, "Val": 99}, "Ready": True},
            "Active": False,
        }
    }
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
        sock.connect(sender.bind_path)
        sock.sendall((json.dumps(nested_payload) + "\n").encode("utf-8"))

    assert receiver.wait_for_output('"Enabled": false', timeout=3.0), receiver.output
    assert receiver.wait_for_output('"Val": 99', timeout=3.0), receiver.output
    assert receiver.wait_for_output('"Ready": true', timeout=3.0), receiver.output
    assert receiver.wait_for_output('"Active": false', timeout=3.0), receiver.output

    # 4. Reject JSON `true` sent to non-boolean integer port `Count`
    apx_control.set_signal("Count", "true", connect_path=sender.bind_path)
    assert sender.wait_for_output("Write failed on port 'Count'", timeout=3.0), sender.output
    assert '"Count": 1' not in receiver.output.splitlines(), receiver.output

    # 5. Confirm normal numeric writes to `Count` still work afterwards
    apx_control.set_signal("Count", "25", connect_path=sender.bind_path)
    assert receiver.wait_for_output('"Count": 25', timeout=3.0), receiver.output
    assert '"Count": 1' not in receiver.output.splitlines(), receiver.output
