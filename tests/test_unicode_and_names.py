"""
Integration tests verifying UTF-8 string support, JSON escape round-trips,
ScopedName port/type routing, and server resilience against malformed UTF-8
or invalid identifier definitions (Backlog Item 22).
"""

import json
import socket
import struct
from pathlib import Path
from conftest import ApxServerInstance


def _send_rmf_frame(sock: socket.socket, payload: bytes) -> None:
    """Send a NumHeader32-framed payload."""
    n = len(payload)
    if n <= 127:
        hdr = bytes([n])
    else:
        hdr = struct.pack(">I", 0x80000000 | n)
    sock.sendall(hdr + payload)


def _recv_exact(sock: socket.socket, size: int) -> bytes:
    buf = bytearray()
    while len(buf) < size:
        chunk = sock.recv(size - len(buf))
        if not chunk:
            raise EOFError("Socket closed early")
        buf.extend(chunk)
    return bytes(buf)


def _recv_rmf_frame(sock: socket.socket) -> bytes:
    first = _recv_exact(sock, 1)[0]
    if (first & 0x80) == 0:
        length = first
    else:
        rest = _recv_exact(sock, 3)
        length = struct.unpack(">I", bytes([first & 0x7F]) + rest)[0]
    return _recv_exact(sock, length)


def _publish_definition_and_expect_nack(server_unix_socket: Path, file_name: str, definition_bytes: bytes) -> int:
    """Connect raw RMFP/1.1 client, publish a .apx definition, upload its bytes, and return NACK error code."""
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
        sock.settimeout(3.0)
        sock.connect(str(server_unix_socket))

        greeting = b"RMFP/1.1\nNumHeader-Format:32\n\n"
        _send_rmf_frame(sock, greeting)

        # Expect RMF_CMD_ACCEPT_HEADER (cmd 20 at high cmd address 0x3FFFFC00)
        frame = _recv_rmf_frame(sock)
        assert len(frame) >= 8

        # Publish NodeName.apx at address 0x04000000 (definition area)
        def_addr = 0x04000000
        cmd_addr = 0x3FFFFC00
        addr_bytes = struct.pack(">I", 0x80000000 | cmd_addr)
        publish_cmd = (
            struct.pack("<IIIHH", 3, def_addr, len(definition_bytes), 0, 0)
            + bytes(32)
            + file_name.encode("ascii")
            + b"\x00"
        )
        _send_rmf_frame(sock, addr_bytes + publish_cmd)

        # Wait for RMF_CMD_FILE_OPEN (cmd 10) for def_addr, then send raw definition bytes
        while True:
            msg = _recv_rmf_frame(sock)
            if len(msg) >= 12 and msg[0] & 0x80:
                rx_addr = struct.unpack(">I", msg[:4])[0] & 0x3FFFFFFF
                if rx_addr == cmd_addr:
                    cmd_type = struct.unpack("<I", msg[4:8])[0]
                    if cmd_type == 10:  # RMF_CMD_FILE_OPEN
                        break
                    if cmd_type == 1:  # RMF_CMD_NACK
                        return struct.unpack("<I", msg[8:12])[0]

        # Upload definition bytes to def_addr
        def_addr_bytes = struct.pack(">I", 0x80000000 | def_addr)
        _send_rmf_frame(sock, def_addr_bytes + definition_bytes)

        # Expect RMF_CMD_NACK (cmd 1)
        while True:
            msg = _recv_rmf_frame(sock)
            if len(msg) >= 12 and msg[0] & 0x80:
                rx_addr = struct.unpack(">I", msg[:4])[0] & 0x3FFFFFFF
                if rx_addr == cmd_addr:
                    cmd_type = struct.unpack("<I", msg[4:8])[0]
                    if cmd_type == 1:  # RMF_CMD_NACK
                        return struct.unpack("<I", msg[8:12])[0]


def test_utf8_and_scoped_names_end_to_end(apx_server: ApxServerInstance, spawn_apx_node, tmp_path: Path):
    """End-to-end UTF-8 A[n], Latin-1 a[n], JSON escapes, and ScopedName ports across apx-server and apx-node."""
    provider_apx = tmp_path / "Utf8Provider.apx"
    provider_apx.write_text(
        'APX/1.3\n'
        '# UTF-8 kommentar: åäö\n'
        'N"Utf8Provider"\n'
        'T"audio/Label_T"A[32]\n'
        'P"audio/city"T["audio/Label_T"]:="Malmö"\n'
        'P"audio.note"A[32]:="Line 1\\n\\"Hi\\""\n'
        'P"region/latin1"a[16]:="Malmö"\n',
        encoding="utf-8",
    )

    consumer_apx = tmp_path / "Utf8Consumer.apx"
    consumer_apx.write_text(
        'APX/1.3\n'
        'N"Utf8Consumer"\n'
        'T"audio/Label_T"A[32]\n'
        'R"audio/city"T["audio/Label_T"]\n'
        'R"audio.note"A[32]\n'
        'R"region/latin1"a[16]\n',
        encoding="utf-8",
    )

    consumer = spawn_apx_node(consumer_apx, bind=False)
    assert consumer.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)

    provider = spawn_apx_node(provider_apx, bind=True)
    assert provider.bind_path is not None
    assert provider.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0)

    # Initial values routed from provider to consumer (UTF-8, escaped newline/quote, and Latin-1 -> UTF-8)
    assert consumer.wait_for_output('"audio/city": "Malmö"', timeout=3.0), consumer.output
    assert consumer.wait_for_output('"audio.note": "Line 1\\n\\"Hi\\""', timeout=3.0), consumer.output
    assert consumer.wait_for_output('"region/latin1": "Malmö"', timeout=3.0), consumer.output

    # Live NDJSON update containing UTF-8 multi-byte chars, emoji, and escaped quotes/newlines
    update = json.dumps(
        {"audio/city": "Göteborg 😀", "audio.note": 'A\nB\\C"D', "region/latin1": "Åre"},
        ensure_ascii=False,
    ).encode("utf-8") + b"\n"
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
        client.connect(provider.bind_path)
        client.sendall(update)

    assert consumer.wait_for_output('"audio/city": "Göteborg 😀"', timeout=3.0), consumer.output
    assert consumer.wait_for_output('"audio.note": "A\\nB\\\\C\\"D"', timeout=3.0), consumer.output
    assert consumer.wait_for_output('"region/latin1": "Åre"', timeout=3.0), consumer.output


def test_server_rejects_malformed_utf8_and_invalid_names_cleanly(
    apx_server: ApxServerInstance, spawn_apx_node, tmp_path: Path
):
    """Server returns explicit NACK on malformed UTF-8 / invalid names and stays healthy for valid nodes."""
    unix_sock = Path(apx_server.socket_path)

    bad_definitions = [
        ("BadUtf8.apx", b'APX/1.3\nN"BadUtf8"\nP"Msg"A[16]:="\xc3\x28"\n'),
        ("BadNul.apx", b'APX/1.3\nN"BadNul"\nP"Msg"A[16]:="a\x00b"\n'),
        ("BadNodeName.apx", 'APX/1.3\nN"Malmö"\nP"X"C\n'.encode("utf-8")),
        ("BadPortName.apx", b'APX/1.3\nN"BadPortName"\nP"audio//vol"C\n'),
        ("BadBom.apx", b'\xef\xbb\xbfAPX/1.3\nN"BadBom"\nP"X"C\n'),
    ]

    for fname, raw_def in bad_definitions:
        err_code = _publish_definition_and_expect_nack(unix_sock, fname, raw_def)
        assert err_code != 0, f"Expected non-zero NACK error for {fname}"

    # Verify the server is still completely healthy and accepts a valid node afterward
    ok_apx = tmp_path / "HealthyNode.apx"
    ok_apx.write_text('APX/1.3\nN"HealthyNode"\nP"audio/volume"S:=123\n', encoding="utf-8")
    node = spawn_apx_node(ok_apx, bind=False)
    assert node.wait_for_output("[APX-CONNECTION] connected to APX server", timeout=3.0), node.output

