# Simple APX C Client Example (`simple-client`)

A minimal, self-contained C99 example demonstrating how to write an APX client using `apx_client_t` (`src/main.c`).

## APX Node Definition

```apx
APX/1.3
N"SimpleClient"
P"IsVehicleMoving"b:=false
R"VehicleSpeed"S:=0
```

Whenever `VehicleSpeed` (`uint16`) is updated by another node, `simple-client` evaluates `VehicleSpeed > 0` and writes `IsVehicleMoving` (`bool`) **only when the boolean state changes** (on-change transmission).

## Building

`simple-client` is built automatically with `Debug` and `Release` builds (and is excluded from `cmake --install`):

```bash
cmake --preset clang-debug && cmake --build --preset clang-debug
```

The binary is created at `build/clang-debug/example/simple_client/simple-client`.

## Running

1. Start `apx-server`:

   ```bash
   ./build/clang-debug/app/apx_server/apx-server example/config/server.json
   ```

2. Start `simple-client` (defaults to `/tmp/apx.socket` on Linux or `127.0.0.1:5000` on Windows):

   ```bash
   ./build/clang-debug/example/simple_client/simple-client
   ```

   Or specify a custom UNIX socket or TCP endpoint:

   ```bash
   ./build/clang-debug/example/simple_client/simple-client -c 127.0.0.1:5000
   ```

3. Start a sender node (e.g. `example/nodes/unsigned_sender.apx`) and send `VehicleSpeed` updates using `apx-control`:

   ```bash
   ./build/clang-debug/app/apx_node/apx-node example/nodes/unsigned_sender.apx
   ./build/clang-debug/app/apx_control/apx-control VehicleSpeed 50   # IsVehicleMoving -> true
   ./build/clang-debug/app/apx_control/apx-control VehicleSpeed 80   # unchanged, no transmit
   ./build/clang-debug/app/apx_control/apx-control VehicleSpeed 0    # IsVehicleMoving -> false
   ```
