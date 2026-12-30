"""
Out-of-tree consumer verification for standalone apx_core library packaging:
- Static install (-DBUILD_SHARED_LIBS=OFF -DAPX_BUILD_APPS=OFF ...) + find_package(apx) + pkg-config
- Shared install (-DBUILD_SHARED_LIBS=ON -DAPX_BUILD_APPS=OFF ...) + find_package(apx) + pkg-config
- add_subdirectory(c-apx) consumer linking apx::apx_core (verifying apps/server/examples default OFF)

Each consumer mode compiles and executes:
1. A C99 static APX node client (reusing ApxNode_SimpleClient.c/.h out-of-tree)
2. A C++17 dynamic APX client (exercising apx/apx.h, definition compression, and typed port APIs)
"""

import os
import shutil
import subprocess
from pathlib import Path

import pytest

from conftest import ApxServerInstance

REPO_ROOT = Path(__file__).resolve().parent.parent


def _cmake_generator_args() -> list[str]:
    if shutil.which("ninja"):
        return ["-G", "Ninja"]
    return []


def _write_consumer_sources(src_dir: Path, use_find_package: bool) -> None:
    """Populate a minimal out-of-tree C + C++17 consumer project."""
    src_dir.mkdir(parents=True, exist_ok=True)

    # Copy ApxNode_SimpleClient sources out-of-tree to verify generated static node headers/deps
    static_src = REPO_ROOT / "example" / "static_nodes" / "simple_client"
    shutil.copy2(static_src / "include" / "SimpleClient_Types.h", src_dir / "SimpleClient_Types.h")
    shutil.copy2(static_src / "include" / "ApxNode_SimpleClient.h", src_dir / "ApxNode_SimpleClient.h")
    shutil.copy2(static_src / "include" / "ApxNode_SimpleClient_Cbk.h", src_dir / "ApxNode_SimpleClient_Cbk.h")
    shutil.copy2(static_src / "src" / "ApxNode_SimpleClient.c", src_dir / "ApxNode_SimpleClient.c")

    (src_dir / "static_consumer.c").write_text(
        '#include "ApxNode_SimpleClient.h"\n'
        '#include "ApxNode_SimpleClient_Cbk.h"\n'
        '#include "apx/apx.h"\n'
        "#include <assert.h>\n"
        "#include <stdbool.h>\n"
        "#include <stdio.h>\n"
        "#include <string.h>\n"
        "\n"
        "void SimpleClient_VehicleSpeed_Cbk(VehicleSpeed_t val) { (void)val; }\n"
        "void SimpleClient_IsVehicleMoving_ConnectionCount_Cbk(apx_port_count_t count) { (void)count; }\n"
        "void SimpleClient_VehicleSpeed_ConnectionCount_Cbk(apx_port_count_t count) { (void)count; }\n"
        "void SimpleClient_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)\n"
        "{\n"
        "  (void)port_id;\n"
        "  (void)error;\n"
        "}\n"
        "\n"
        "int main(int argc, char **argv)\n"
        "{\n"
        "  apx_client_t *client = apx_client_new();\n"
        "  assert(client != NULL);\n"
        "  assert(ApxNode_Attach_SimpleClient(client) == APX_NO_ERROR);\n"
        "  assert(ApxNode_Write_SimpleClient_IsVehicleMoving(true) == APX_NO_ERROR);\n"
        "  VehicleSpeed_t speed = 99u;\n"
        "  assert(ApxNode_Read_SimpleClient_VehicleSpeed(&speed) == APX_NO_ERROR);\n"
        "  assert(speed == 0u);\n"
        "  if (argc > 1)\n"
        "  {\n"
        "    assert(apx_client_connect(client, argv[1]) == APX_NO_ERROR);\n"
        "    assert(apx_client_wait_connected(client, 3000u));\n"
        "    assert(apx_client_is_connected(client));\n"
        "    apx_client_disconnect(client);\n"
        "  }\n"
        "  ApxNode_Detach_SimpleClient();\n"
        "  apx_client_delete(client);\n"
        "  return 0;\n"
        "}\n",
        encoding="utf-8",
    )

    (src_dir / "cpp_consumer.cpp").write_text(
        '#include "apx/apx.h"\n'
        "#include <cassert>\n"
        "#include <cstdint>\n"
        "\n"
        "int main()\n"
        "{\n"
        "  apx_client_t *client = apx_client_new();\n"
        "  assert(client != nullptr);\n"
        "  // Exercise bundled compression (zlib/miniz) and crypto (mbedtls) linkage\n"
        "  assert(apx_client_set_definition_compression(client, true, 6) == APX_NO_ERROR);\n"
        '  char const *def = "APX/1.3\\nN\\"ExtCppNode\\"\\nP\\"Active\\"b:=false\\nP\\"Count\\"S:=0\\n";\n'
        "  assert(apx_client_build_node(client, def) == APX_NO_ERROR);\n"
        '  apx_port_instance_t *p_active = apx_client_get_port_instance_by_name(client, "ExtCppNode", "Active");\n'
        '  apx_port_instance_t *p_count = apx_client_get_port_instance_by_name(client, "ExtCppNode", "Count");\n'
        "  assert(p_active != nullptr && p_count != nullptr);\n"
        "  assert(apx_client_write_port_data_bool(client, p_active, true) == APX_NO_ERROR);\n"
        "  assert(apx_client_write_port_data_u16(client, p_count, 42u) == APX_NO_ERROR);\n"
        "  apx_client_delete(client);\n"
        "  return 0;\n"
        "}\n",
        encoding="utf-8",
    )

    if use_find_package:
        apx_import = "find_package(apx 0.5 REQUIRED)\n"
    else:
        apx_import = (
            f'add_subdirectory("{REPO_ROOT.as_posix()}" c-apx)\n'
            "if(TARGET apx-server OR TARGET apx-node OR TARGET simple-client)\n"
            '  message(FATAL_ERROR "Subproject mode should not build apps, server, or examples by default")\n'
            "endif()\n"
        )

    (src_dir / "CMakeLists.txt").write_text(
        "cmake_minimum_required(VERSION 3.28)\n"
        "project(apx_consumer_test LANGUAGES C CXX)\n"
        "set(CMAKE_C_STANDARD 99)\n"
        "set(CMAKE_C_STANDARD_REQUIRED ON)\n"
        "set(CMAKE_CXX_STANDARD 17)\n"
        "set(CMAKE_CXX_STANDARD_REQUIRED ON)\n"
        "\n"
        + apx_import
        + "\n"
        "add_executable(static_consumer static_consumer.c ApxNode_SimpleClient.c)\n"
        "target_link_libraries(static_consumer PRIVATE apx::apx_core)\n"
        "\n"
        "add_executable(cpp_consumer cpp_consumer.cpp)\n"
        "target_link_libraries(cpp_consumer PRIVATE apx::apx_core)\n",
        encoding="utf-8",
    )


def _install_standalone_apx_core(tmp_path: Path, shared: bool) -> Path:
    build_dir = tmp_path / ("build_shared" if shared else "build_static")
    prefix_dir = tmp_path / ("prefix_shared" if shared else "prefix_static")

    cfg_cmd = [
        "cmake",
        "-S",
        str(REPO_ROOT),
        "-B",
        str(build_dir),
        *_cmake_generator_args(),
        "-DCMAKE_BUILD_TYPE=Release",
        f"-DBUILD_SHARED_LIBS={'ON' if shared else 'OFF'}",
        "-DAPX_BUILD_APPS=OFF",
        "-DAPX_BUILD_SERVER=OFF",
        "-DAPX_BUILD_EXAMPLES=OFF",
        f"-DCMAKE_INSTALL_PREFIX={prefix_dir}",
    ]
    res = subprocess.run(cfg_cmd, capture_output=True, text=True, timeout=60.0)
    assert res.returncode == 0, f"Configure failed:\n{res.stdout}\n{res.stderr}"

    res = subprocess.run(["cmake", "--build", str(build_dir)], capture_output=True, text=True, timeout=180.0)
    assert res.returncode == 0, f"Build failed:\n{res.stdout}\n{res.stderr}"

    res = subprocess.run(["cmake", "--install", str(build_dir)], capture_output=True, text=True, timeout=60.0)
    assert res.returncode == 0, f"Install failed:\n{res.stdout}\n{res.stderr}"
    return prefix_dir


def _verify_pkg_config_consumer(prefix_dir: Path, src_dir: Path, shared: bool) -> None:
    pkg_config = shutil.which("pkg-config")
    cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not pkg_config or not cc:
        return

    pc_dirs = list(prefix_dir.glob("lib*/pkgconfig"))
    assert pc_dirs, f"No pkgconfig directory installed in {prefix_dir}"
    env = os.environ.copy()
    env["PKG_CONFIG_PATH"] = str(pc_dirs[0])

    flags_res = subprocess.run(
        [pkg_config, "--cflags", "--libs", "apx_core"],
        capture_output=True,
        text=True,
        env=env,
        timeout=10.0,
    )
    assert flags_res.returncode == 0, f"pkg-config failed:\n{flags_res.stderr}"

    out_bin = src_dir / "pkg_config_static_consumer"
    flags = flags_res.stdout.split()
    rpath_flags = [f"-Wl,-rpath,{pc_dirs[0].parent}"] if shared else []
    compile_cmd = [
        cc,
        "-std=c99",
        str(src_dir / "static_consumer.c"),
        str(src_dir / "ApxNode_SimpleClient.c"),
        *flags,
        *rpath_flags,
        "-o",
        str(out_bin),
    ]
    comp = subprocess.run(compile_cmd, capture_output=True, text=True, timeout=30.0)
    assert comp.returncode == 0, f"pkg-config compile failed:\n{comp.stderr}"

    run = subprocess.run([str(out_bin)], capture_output=True, text=True, timeout=10.0)
    assert run.returncode == 0, f"pkg-config binary failed:\n{run.stderr}"


@pytest.mark.parametrize("shared", [False, True], ids=["static", "shared"])
def test_installed_apx_core_cmake_and_pkg_config_consumers(
    tmp_path: Path,
    apx_server: ApxServerInstance,
    shared: bool,
):
    """Verify standalone apx_core install (static & shared) with out-of-tree CMake & pkg-config consumers."""
    if not shutil.which("cmake"):
        pytest.skip("cmake not found on PATH")

    prefix_dir = _install_standalone_apx_core(tmp_path, shared=shared)

    # Verify clean header layout (all headers scoped under include/apx/)
    inc_entries = [p.name for p in (prefix_dir / "include").iterdir()]
    assert inc_entries == ["apx"], f"Unexpected top-level include entries: {inc_entries}"
    assert (prefix_dir / "include" / "apx" / "apx.h").is_file()
    assert (prefix_dir / "include" / "apx" / "deps" / "pack.h").is_file()
    assert not (prefix_dir / "include" / "apx" / "deps" / "testsocket.h").exists()
    assert not (prefix_dir / "include" / "apx" / "deps" / "msocket_tls_internal.h").exists()

    # Shared install must not install internal bundled static mbedtls archives
    bundled_lib_dirs = list(prefix_dir.glob("lib*/apx"))
    if shared:
        assert not bundled_lib_dirs, f"Shared install should not install bundled static deps: {bundled_lib_dirs}"
    else:
        assert bundled_lib_dirs and list(bundled_lib_dirs[0].glob("libmbedtls.*")), (
            f"Static install missing bundled mbedtls archive in {bundled_lib_dirs}"
        )

    # Configure, build, and execute external CMake consumer via find_package(apx)
    consumer_src = tmp_path / "consumer_src"
    consumer_build = tmp_path / "consumer_build"
    _write_consumer_sources(consumer_src, use_find_package=True)

    res = subprocess.run(
        [
            "cmake",
            "-S",
            str(consumer_src),
            "-B",
            str(consumer_build),
            *_cmake_generator_args(),
            f"-DCMAKE_PREFIX_PATH={prefix_dir}",
        ],
        capture_output=True,
        text=True,
        timeout=30.0,
    )
    assert res.returncode == 0, f"Consumer configure failed:\n{res.stdout}\n{res.stderr}"

    res = subprocess.run(["cmake", "--build", str(consumer_build)], capture_output=True, text=True, timeout=60.0)
    assert res.returncode == 0, f"Consumer build failed:\n{res.stdout}\n{res.stderr}"

    # Run static C consumer live against apx-server and C++17 dynamic consumer
    run_c = subprocess.run(
        [str(consumer_build / "static_consumer"), apx_server.socket_path],
        capture_output=True,
        text=True,
        timeout=10.0,
    )
    assert run_c.returncode == 0, f"static_consumer failed:\n{run_c.stderr}"

    run_cpp = subprocess.run([str(consumer_build / "cpp_consumer")], capture_output=True, text=True, timeout=10.0)
    assert run_cpp.returncode == 0, f"cpp_consumer failed:\n{run_cpp.stderr}"

    # Also verify pkg-config consumer build
    _verify_pkg_config_consumer(prefix_dir, consumer_src, shared=shared)


def test_add_subdirectory_apx_core_consumer(tmp_path: Path):
    """Verify consuming c-apx via add_subdirectory() builds only apx_core and links apx::apx_core."""
    if not shutil.which("cmake"):
        pytest.skip("cmake not found on PATH")

    consumer_src = tmp_path / "subdir_consumer_src"
    consumer_build = tmp_path / "subdir_consumer_build"
    _write_consumer_sources(consumer_src, use_find_package=False)

    res = subprocess.run(
        [
            "cmake",
            "-S",
            str(consumer_src),
            "-B",
            str(consumer_build),
            *_cmake_generator_args(),
            "-DCMAKE_BUILD_TYPE=Release",
            "-DBUILD_SHARED_LIBS=OFF",
        ],
        capture_output=True,
        text=True,
        timeout=60.0,
    )
    assert res.returncode == 0, f"add_subdirectory configure failed:\n{res.stdout}\n{res.stderr}"

    res = subprocess.run(["cmake", "--build", str(consumer_build)], capture_output=True, text=True, timeout=180.0)
    assert res.returncode == 0, f"add_subdirectory build failed:\n{res.stdout}\n{res.stderr}"

    run_c = subprocess.run([str(consumer_build / "static_consumer")], capture_output=True, text=True, timeout=10.0)
    assert run_c.returncode == 0, run_c.stderr

    run_cpp = subprocess.run([str(consumer_build / "cpp_consumer")], capture_output=True, text=True, timeout=10.0)
    assert run_cpp.returncode == 0, run_cpp.stderr
