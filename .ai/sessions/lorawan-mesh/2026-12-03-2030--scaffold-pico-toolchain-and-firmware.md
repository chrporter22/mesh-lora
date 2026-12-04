# Scaffolded Pico firmware toolchain + skeletons

- **Date:** 2026-12-03 20:30
- **Developer:** user + planning agent
- **Topic:** lorawan-mesh

## Request

After the user approved scaffolding in parallel with their hardware bring-up, this session set up the Docker toolchain and built skeleton firmware trees for `pico-sensor` and `pico-tx`. Both produce UF2 images that can be flashed to the user's Pico 2W boards.

## What was done

**Toolchain (`infra/`)**
- `infra/Dockerfile.pico-toolchain` — Debian bookworm-slim base + `gcc-arm-none-eabi`, `libnewlib-arm-none-eabi`, `libstdc++-arm-none-eabi-newlib`, `cmake`, `ninja-build`, `git`, `libusb-1.0-0-dev`, `python3` + `pip`. Pico SDK 2.0.0 cloned at `/opt/pico-sdk`. CMake pinned to 3.31.6 via `pip install cmake==3.31.6` because the Debian 3.25.1 is missing ASM-build state needed by the boot_stage2 module, and CMake 4.x dropped compatibility with the mbedtls submodule's old `cmake_minimum_required` syntax.
- `infra/pico-build.sh` — entrypoint script: takes a firmware directory, runs `cmake -G Ninja -B build -S . -DPICO_BOARD=pico_w` and `cmake --build build --config Release`, lists the resulting UF2.
- `infra/docker-compose.yml` — `pico-build` service, bind-mounts project root at `/work`, drops to `${HOST_UID:-1000}:${HOST_GID:-1000}` so build artifacts are owned by the host user.

**`firmware/pico-sensor/`**
- `CMakeLists.txt` — Pico SDK pattern: include `pico_sdk_init.cmake` **before** `project()`. Links `pico_stdlib` + `hardware_i2c`. Stdout over USB-CDC.
- `src/main.cpp` — prints `pico-sensor v0.1.0-DEV fw=BME680-i2c` banner + I2C config line. Idle loop. BME680 driver is the next subtask.

**`firmware/pico-tx/`**
- `CMakeLists.txt` — same SDK pattern; links `pico_stdlib` + `hardware_uart`.
- `src/uart_config.h` — pin assignments per PRD §11 R1 Option 2: HAT UART on `uart0` (GP0/GP1), sensor UART on `uart1` (GP4/GP5) at 921600 baud. HAT baud placeholder 115200; flagged in the file's comment that the WaveShare AT spec default needs confirmation.
- `src/main.cpp` — prints `pico-tx v0.1.0-DEV fw=AT-forwarder` banner + UART config, initializes both UARTs. Idle loop. AT-forwarder logic is the next subtask.

**Verified build outputs:**
- `firmware/pico-sensor/build/pico_sensor.uf2` (60 928 bytes) and `pico_sensor.elf` (591 848 bytes).
- `firmware/pico-tx/build/pico_tx.uf2` (61 440 bytes) and `pico_tx.elf` (587 748 bytes).

## Notable findings

- **`pico_sdk_init.cmake` must be included before `project()`.** First attempt had `project()` first, which made CMake probe the system `cc` and never apply the cross-compilation toolchain. The fix was a one-line re-order. Standard Pico example pattern; documented in the file comments so future agents don't trip on it.
- **Debian bookworm CMake 3.25.1 is too old for Pico SDK 2.0.0** (ASM-build internal state missing). CMake 4.x is too new (mbedtls submodule uses pre-3.5 `cmake_minimum_required` syntax). Pinned to 3.31.6.
- **`g++-arm-none-eabi` package does not exist on Debian bookworm.** C++ headers come from `libstdc++-arm-none-eabi-newlib`. The `gcc-arm-none-eabi` package includes the cross-g++ driver.
- **`HOST_UID`/`HOST_GID` (not `UID`/`GID`) for the `user:` directive.** `UID` is a bash readonly variable, so the docker-compose env var needs a different name. Documented in the compose file.
- **Picotool builds itself via FetchContent on first configure** (~50 s extra on cold cache). Acceptable; not worth pre-baking in the image.

## Open threads

- **User directive still depends on caller passing `HOST_UID` / `HOST_GID`.** Without them, files end up owned by 1000:1000 which is fine on this workstation but may surprise other environments. Acceptable for now; could be improved with a wrapper that auto-detects `id -u` / `id -g` in a Makefile or shell helper.
- **`firmware/pico-sensor/` is still a skeleton.** No BME680 driver, no `$ENV,...` line emitter over UART yet. Next session.
- **`firmware/pico-tx/` is still a skeleton.** UARTs initialized but no AT-forwarder loop. Needs WaveShare AT spec to be read first (open sub-question).
- **WaveShare AT spec** still not pulled from the wiki. Read before the next AT-forwarder subtask.
- **No git commits.** Plan docs and code are uncommitted; per the `no-agent-push` skill the user pushes. Scaffolded trees are ready to commit on a feature branch once the user approves.
- **LITELLM ESCALATE marker** appeared earlier in this session; ignored per prior session memory.
