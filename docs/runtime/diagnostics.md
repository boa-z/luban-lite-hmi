# Diagnostics and serial debugging

## Responsibility and ownership

Log is for important human-readable events, Diagnostics for current state and counters. UART remains RT-Thread Console; FinSH/MSH owns command tokenization; ULog owns filtering, formatting and asynchronous output. No new logger, shell, UART protocol or print queue is introduced.

The portable diagnostics library depends only on public contracts. The application statically owns its diagnostics object and binds Runtime; Core has no diagnostics dependency. All mutations and snapshot copies must be serialized by the caller. Unbound instrumentation is a no-op. Host programs can bind and query the same API without RT-Thread, LVGL or the SDK.

The production port publishes owner counters under a short RT-Thread priority-mutex state lock (`hmi_execution_state_lock`). MSH copies the snapshot and signal under that lock, then formats and writes UART outside publication locks; a separate command mutex protects query buffers. Queries do not sample devices or transmit CAN. The runtime thread owns Core and the protocol adapters; LVGL UI, CAN TX and the watchdog run on their own threads. The UI increments only the watchdog heartbeat after a successful presentation. Board queries read published copies rather than concurrent live Core state. See runtime-production.md for thread details.

## Counters and snapshot semantics

Runtime and board-driver counters describe different boundaries. Runtime tracks accepted, dispatched, malformed, unrouted and decode_failed frames; runtime connection changes advance the generation. Board CAN diagnostics report physical-bus RX, driver TX success/failure and native drops. Queue admission is separate from driver completion and does not prove remote acceptance. Compare deltas over explicitly bounded observation windows.

CAN diagnostics are sampled from the board at startup and at most every 100 ms during publication. `board_available` distinguishes a configured bus from one known only through runtime accounting. `rx_seen` and `tx_seen` guard last-activity ages; age is unsigned millisecond subtraction, valid within one uint32 clock cycle. Unavailable fields are reported explicitly rather than as zeroes. When the native driver is available, the snapshot also carries controller state, bus-error type counters, driver RX/TX packet counters, and a read-only hardware snapshot (mode, status, TEC, REC, last error code).

Signal lookup reads the published Domain snapshot under the state lock and copies the value. Keys use canonical names; key/unit strings borrow the immutable Product catalog lifetime. Age is unsigned millisecond subtraction, valid within one uint32 clock cycle. UNKNOWN is reported explicitly; its numeric age is not evidence of received data. Reading diagnostics or counters never increments Domain revision or changes vehicle settings.

## Logging policy

Components log important events through native ULog tags: `hmi.boot`, `hmi.board`, `hmi.can`, `hmi.wdog`, and `hmi.ui` for the LVGL log callback. `hmi_debug_lvgl_log_init()` registers that callback after LVGL initialization and before objects are created. Debug output follows native ULog settings; the SDK uses asynchronous Console output. Diagnostics queries and logs may interleave on UART; raw capture preserves what was actually received.

Structured trace history, trace draining and per-owner log copies are not provided. No UI or touch counters are collected; LVGL flush events and input callbacks are not instrumented.

### Runtime events

`hmi.exec` identifies failed startup stages. The `event=runtime` summary reports cumulative action drops, full TX queues, malformed frames and decode failures. Per-bus `event=rx` reports changes in driver drop and error counters, including the error delta, controller state, error-type breakdown (ACK, bit, format, stuff, CRC, TX direction) and a read-only hardware snapshot (mode, status, TEC, REC, last error code). Both summaries share a ten-second window at diagnostic sampling points. TX failures have independent per-bus limits. The first successful write after a reported failure emits `event=tx result=recovered`. Check current counters with `hmi_exec`, `hmi diag` and `hmi can`. The `hmi.rtc` tag identifies the system UTC clock with `source=system`.

## MSH queries

```text
hmi info
hmi diag
hmi_exec
hmi can
hmi can 1
hmi signal vehicle.speed
```

Invalid or extra arguments print usage without mutation. `hmi diag` prints runtime and both bus summaries; `hmi can` prints all buses and `hmi can 1` selects one. `hmi_exec` prints runtime thread iteration and CAN transmit counters. `signal not found` is explicit; a known Demo key is vehicle.speed. `info` prints Product, platform SHA, SDK SHA, LVGL version, board, build date/time, display version and uptime. CAN live capture is reserved for a future bounded, filtered static buffer (bus/id/count); there is no unbounded dump hook and no RX callback UART output.

Build identity is generated by tools/build_identity.py through SCons. The generated header also names the selected Product through HMI_BUILD_PRODUCT (manifest identity.id, otherwise hmi_product_t.id) and its revision through HMI_BUILD_PRODUCT_REVISION, so an archived header states which Product composed the image. Clean repositories report full SHA; dirty repositories append a content/status fingerprint including untracked nonignored source. The board name is normalized from Kconfig. Source SHA plus image SHA256 binds evidence; build date alone is insufficient. An inaccessible repository is marked unavailable. The SDK may be dirty because a separate private submodule is dirty; do not clean another task's files just to remove this marker.

## Host capture and evidence

```sh
python -m pip install -r tools/serial/requirements.txt
python tools/serial/hmi_serial.py --port /dev/ttyUSB0 capture evidence/serial.log
python tools/serial/hmi_serial.py --port /dev/ttyUSB0 command "hmi info" --output evidence/info.txt
python tools/serial/hmi_serial.py --port /dev/ttyUSB0 command "hmi diag" --output evidence/diag.txt
python tools/serial/hmi_serial.py --port /dev/ttyUSB0 command "hmi can" --output evidence/can.txt
```

On Windows replace /dev/ttyUSB0 with the explicit COM port. Use the same Python interpreter for installing requirements and running the helper. Files append raw bytes, including ANSI escapes and malformed UTF-8; the helper does not interpret protocol success. capture runs until Ctrl-C or --duration seconds. command stops after --idle silence following data or the --timeout deadline; silence exits with failure. An echoed command alone is not proof that the board executed it. Control lines are configured inactive before opening, but adapter/OS behavior must be considered when reset is tied to DTR/RTS.

Only one process may own the board serial port: stop capture before running separate command invocations, or use a single external terminal with session logging. Do not run the listed capture and command processes concurrently. To capture boot, start capture before the operator resets the board. Save the whole boot log and each command response. The helper has no implicit flashing or reboot action.

Before flashing, reserve the shared board using SDK project-management policy and record its restore image. Copy the exact generated image to an evidence directory and save SHA256 (PowerShell Get-FileHash or Linux sha256sum). Save the generated build identity header, .config, image/map/ELF and SDK/platform revisions next to it. Then obtain boot log, info.txt, diag.txt, can.txt and a known signal response from the physical board; exercise the CAN fixture. Never manufacture board logs from Host fixtures.

## Validation and limits

HOST_PASS requires the framework-only build and the architecture gate. Diagnostics rendering, the MSH frontend, the serial helper and build identity have no dedicated host tests; they are checked on the board. Linux is the CI default.

IMAGE_READY requires the selected SDK firmware build plus artifact hash. BOARD_PASS additionally requires physical boot/MSH/fixture evidence tied to that image. Current work reports BOARD_NOT_RUN when no board port is available. Structured trace history, coredump, network logging, custom UART parser and extra Demo pages are not provided.

See the [RT-Thread adapter](../../platform/rtthread/README.md) and [protocol contracts](protocols.md) for adjacent architecture.
