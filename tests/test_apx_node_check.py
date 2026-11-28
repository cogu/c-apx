"""Integration tests for apx-node --check CLI option."""

import subprocess
from pathlib import Path

import pytest

from conftest import _set_pdeathsig


def test_apx_node_check_valid_file(apx_node_bin):
    """Test --check on a valid APX definition file."""
    repo_root = Path(__file__).resolve().parent.parent
    apx_file = repo_root / "example" / "nodes" / "unsigned_listener.apx"

    proc = subprocess.run(
        [apx_node_bin, "--check", str(apx_file)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 0
    assert "Initializing APX connection" not in proc.stdout
    assert "Closing APX connection" not in proc.stdout
    assert "Provide-Ports: 0, Require-Ports: 6" in proc.stdout


def test_apx_node_check_valid_sender_file(apx_node_bin):
    """Test --check on another valid APX definition file reporting provide ports."""
    repo_root = Path(__file__).resolve().parent.parent
    apx_file = repo_root / "example" / "nodes" / "unsigned_sender.apx"

    proc = subprocess.run(
        [apx_node_bin, "--check", str(apx_file)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 0
    assert "Initializing APX connection" not in proc.stdout
    assert "Closing APX connection" not in proc.stdout
    assert "Provide-Ports: 6, Require-Ports: 0" in proc.stdout


def test_apx_node_check_compilation_error_reports_line(apx_node_bin, tmp_path):
    """Test --check reports line number and error on compilation failure."""
    bad_apx = tmp_path / "bad_compile.apx"
    bad_apx.write_text(
        "APX/1.2\n"
        'N"TestNode"\n'
        'P"BadPort"u:=1\n'
        'P"GoodPort"S:=0\n'
    )

    proc = subprocess.run(
        [apx_node_bin, "--check", str(bad_apx)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 1
    assert "Parsing" in proc.stdout and "Failed" in proc.stdout
    assert "Error on line 3: Element type error" in proc.stderr


def test_apx_node_check_parse_error_reports_line(apx_node_bin, tmp_path):
    """Test --check reports line number on parse error."""
    bad_apx = tmp_path / "bad_parse.apx"
    bad_apx.write_text(
        "APX/1.2\n"
        'N"TestNode"\n'
        'P"GoodPort"S:=0\n'
        'P"BadSyntax"$$$\n'
    )

    proc = subprocess.run(
        [apx_node_bin, "--check", str(bad_apx)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 1
    assert "Parsing" in proc.stdout and "Failed" in proc.stdout
    assert "Error on line 4: Parse error" in proc.stderr
    assert f"{bad_apx}:4:13: error: Parse error" in proc.stderr
    assert '    P"BadSyntax"$$$\n                ^\n' in proc.stderr


def test_apx_node_check_init_value_range_error_reports_line(apx_node_bin, tmp_path):
    """Test --check reports line number on initial value out of range."""
    bad_apx = tmp_path / "bad_init.apx"
    bad_apx.write_text(
        "APX/1.2\n"
        'N"TestNode"\n'
        'P"CabTiltLockWarning"C(0,7):=15\n'
    )

    proc = subprocess.run(
        [apx_node_bin, "--check", str(bad_apx)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 1
    assert "Parsing" in proc.stdout and "Failed" in proc.stdout
    assert "Error on line 3: Value out of range" in proc.stderr


def test_apx_node_check_nonexistent_file(apx_node_bin):
    """Test --check fails when file does not exist."""
    proc = subprocess.run(
        [apx_node_bin, "--check", "/tmp/nonexistent_apx_file_12345.apx"],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 1
    assert "Could not read file" in proc.stderr


def test_apx_node_check_in_help(apx_node_bin):
    """Test that --check is listed in --help usage output."""
    proc = subprocess.run(
        [apx_node_bin, "--help"],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 0
    assert "--check" in proc.stdout


def test_apx_node_check_v12_named_type_ref_warning(apx_node_bin, tmp_path):
    """Test --check warns on named type references in APX/1.2 nodes while still succeeding."""
    apx_file = tmp_path / "v12_named_ref.apx"
    apx_file.write_text(
        "APX/1.2\n"
        'N"TestNode"\n'
        'T"Speed_T"S\n'
        'P"VehicleSpeed"T["Speed_T"]:=0\n'
    )

    proc = subprocess.run(
        [apx_node_bin, "--check", str(apx_file)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 0
    assert "Provide-Ports: 1, Require-Ports: 0" in proc.stdout
    assert 'Warning on line 4: Named type reference T["Speed_T"] is not allowed in APX/1.2' in proc.stderr


def test_apx_node_check_v13_named_type_ref_no_warning(apx_node_bin, tmp_path):
    """Test --check emits no warning for named type references in APX/1.3 nodes."""
    apx_file = tmp_path / "v13_named_ref.apx"
    apx_file.write_text(
        "APX/1.3\n"
        'N"TestNode"\n'
        'T"Speed_T"S\n'
        'P"VehicleSpeed"T["Speed_T"]:=0\n'
    )

    proc = subprocess.run(
        [apx_node_bin, "--check", str(apx_file)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 0
    assert "Provide-Ports: 1, Require-Ports: 0" in proc.stdout
    assert "Warning" not in proc.stderr


def test_apx_node_normal_mode_v12_named_type_ref_warning(apx_node_bin, tmp_path):
    """Test normal mode also prints parser warnings on named type references in APX/1.2 nodes."""
    apx_file = tmp_path / "v12_named_ref.apx"
    apx_file.write_text(
        "APX/1.2\n"
        'N"TestNode"\n'
        'T"Speed_T"S\n'
        'P"VehicleSpeed"T["Speed_T"]:=0\n'
    )

    proc = subprocess.run(
        [apx_node_bin, "--no-bind", "-c", str(tmp_path / "missing.socket"), str(apx_file)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert 'Warning on line 4: Named type reference T["Speed_T"] is not allowed in APX/1.2' in proc.stderr


def test_apx_node_check_prints_error_before_warnings(apx_node_bin):
    """Test --check prints errors before parser warnings on failure."""
    repo_root = Path(__file__).resolve().parent.parent
    apx_file = repo_root / "example" / "faulty_nodes" / "faulty_node_a.apx"

    proc = subprocess.run(
        [apx_node_bin, "--check", str(apx_file)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 1
    assert "Parsing" in proc.stdout and "Failed" in proc.stdout
    err_pos = proc.stderr.find("Error on line 6: Value out of range")
    warn_pos = proc.stderr.find("Warning on line 6:")
    assert err_pos != -1
    assert warn_pos != -1
    assert err_pos < warn_pos


def test_apx_node_check_prints_warnings_and_error_sorted_by_line(apx_node_bin, tmp_path):
    """Test --check prints warnings and errors interleaved in line order."""
    apx_file = tmp_path / "line_order.apx"
    apx_file.write_text(
        "APX/1.2\n"
        'N"TestNode"\n'
        'T"Speed_T"S\n'
        'P"Sig1"T["Speed_T"]:=0\n'
        'P"Sig2"C(0,10):=99\n'
        'R"Sig3"T["Speed_T"]:=0\n'
    )

    proc = subprocess.run(
        [apx_node_bin, "--check", str(apx_file)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 1
    assert "Parsing" in proc.stdout and "Failed" in proc.stdout
    warn4_pos = proc.stderr.find("Warning on line 4:")
    err5_pos = proc.stderr.find("Error on line 5: Value out of range")
    warn6_pos = proc.stderr.find("Warning on line 6:")
    assert warn4_pos != -1
    assert err5_pos != -1
    assert warn6_pos != -1
    assert warn4_pos < err5_pos < warn6_pos


@pytest.mark.parametrize("port_line", [
    'P"QueuedOut"C:Q[10]\n',
    'R"QueuedIn"C:Q[5]\n',
])
def test_apx_node_check_queued_port_rejected(apx_node_bin, tmp_path, port_line):
    """Test --check rejects queued ports Q[n] with APX_NOT_IMPLEMENTED_ERROR and line number."""
    queued_apx = tmp_path / "queued.apx"
    queued_apx.write_text(
        "APX/1.2\n"
        'N"QueuedNode"\n'
        'P"NormalPort"S:=0\n'
        + port_line
    )

    proc = subprocess.run(
        [apx_node_bin, "--check", str(queued_apx)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 1
    assert "Parsing" in proc.stdout and "Failed" in proc.stdout
    assert "Error on line 4: Not implemented" in proc.stderr


def test_apx_node_check_parse_error_diagnostic_caret(apx_node_bin, tmp_path):
    """Test --check prints compiler-style file:line:col diagnostic with caret on parse error."""
    bad_apx = tmp_path / "bad_record.apx"
    bad_apx.write_text(
        "APX/1.3\n"
        'N"TestNode"\n'
        'P"Rec"{"A"C"B"Z}\n'
    )

    proc = subprocess.run(
        [apx_node_bin, "--check", str(bad_apx)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert proc.returncode == 1
    assert "Error on line 3: Parse error" in proc.stderr
    assert f"{bad_apx}:3:15: error: Parse error\n" in proc.stderr
    assert '    P"Rec"{"A"C"B"Z}\n                  ^\n' in proc.stderr


def test_apx_node_check_multiple_files_isolated_and_continues_on_error(apx_node_bin, tmp_path):
    """Test --check validates each file independently without cross-file ambiguity warnings or
    duplicate node-name errors, and continues checking remaining files after a failure."""
    file_a = tmp_path / "node_a.apx"
    file_b = tmp_path / "node_b.apx"
    file_bad = tmp_path / "node_bad.apx"

    # Both files share the same node name AND provide-port name; --check checks each one in isolation.
    file_a.write_text('APX/1.3\nN"SharedName"\nP"SharedPort"S:=1\n')
    file_b.write_text('APX/1.3\nN"SharedName"\nP"SharedPort"S:=2\nR"InPort"C:=0\n')
    file_bad.write_text('APX/1.3\nN"BrokenNode"\nP"BadPort"???\n')

    ok_proc = subprocess.run(
        [apx_node_bin, "--check", str(file_a), str(file_b)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert ok_proc.returncode == 0, ok_proc.stderr
    assert "SharedName: Provide-Ports: 1, Require-Ports: 0" in ok_proc.stdout
    assert "SharedName: Provide-Ports: 1, Require-Ports: 1" in ok_proc.stdout
    assert "Ambiguous" not in ok_proc.stderr
    assert ok_proc.stderr == ""

    # When an earlier file fails, --check still validates the remaining files and exits with code 1.
    mixed_proc = subprocess.run(
        [apx_node_bin, "--check", str(file_bad), str(file_a)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert mixed_proc.returncode == 1
    assert f"Parsing {file_bad}" in mixed_proc.stdout and "Failed" in mixed_proc.stdout
    assert f"Parsing {file_a}" in mixed_proc.stdout
    assert "SharedName: Provide-Ports: 1, Require-Ports: 0" in mixed_proc.stdout
    assert "Error on line 3" in mixed_proc.stderr



