# Wall clock

> [简体中文](wall-clock.zh-CN.md)

## Ownership

`contracts/hmi_wall_clock.h` declares a plain UTC calendar reading plus one injectable source, and
`runtime/hmi_wall_clock.c` owns the conversion between civil dates and day numbers. `core`,
`contracts` and `runtime` stay free of OS and LVGL headers, so the operating-system access lives only
in a platform port: `platform/rtthread/hmi_rtc_port.c` for the firmware and `sim/product_host.c` for
the host twin. Binding happens during startup; polling is a pure read.

The contract always yields UTC. A local offset, a 12/24-hour choice and the rendered string are
Product presentation decisions, because two Products on one board can disagree about both. Keep the
offset next to the code that explains it instead of hiding it in a formatter.

## Availability

`hmi_wall_clock_read()` reports false and leaves the output zeroed when no source is bound, when
the source fails, when the source marks its sample invalid, or when the sample is outside
1970..9999 with sane month/day/hour/minute/second fields. A hardware counter is an external input:
an out-of-range reading is rejected rather than clamped, because a clamped value is indistinguishable
from a real one on screen. Consumers keep showing their placeholder (`--:--`) on false, so a board
whose RTC was never set looks uninitialised instead of claiming 1970-01-01.

A counter that resets to its epoch sentinel after a power loss cannot be told apart from a reading of
exactly that second. The platform port therefore rejects everything at or below `HMI_RTC_FLOOR_UTC`,
which defaults to the d13x driver sentinel (2020-05-20T00:00:00Z) and says so in its start-up log.
A board without RTC backup advances past that sentinel within one second, so a Product that needs a
trustworthy clock must either set it every power-up or raise the floor to its manufacturing date.

## Polling

The RT-Thread port reads the RTC directly with `get_timestamp()`. Both the UI and runtime can read the current counter immediately after a write.

## Extending

`hmi_wall_time_shift()` converts a UTC sample plus a signed offset into a local date, normalising
across month, leap-year and year boundaries; it refuses when the result leaves the representable range
instead of wrapping. Use it for the offset rather than adding seconds to a `time_t`, so the arithmetic
stays independent of the toolchain's timezone data and of a 32-bit `time_t` horizon.

`hmi_wall_clock_write()` validates month lengths and leap days. The RT-Thread port checks that the timestamp fits the target `time_t`, calls `set_timestamp()` and reads the counter back. It accepts the requested second or the following second. If the read fails or returns a different value, the port retries the read up to ten times at 100 µs intervals. It writes the counter only once. A failed operation or a mismatched reading returns false.

Local UI actions use `hmi_snapshot_set_clock()`. A successful write increments `clock_write_seq` in the snapshot. ATE uses `hmi_wall_clock_write()` directly so that a fixture write cannot acknowledge a pending UI action.

## Consumers

The reference Demo renders the clock as a 24-hour `HH:MM` header label with a documented example
offset, and shows `--:--` while the reading is unavailable; see its Product documentation for the
offset it uses and why. A real Product replaces that offset with its own market's.

See [runtime production](runtime-production.md) for the thread boundaries this contract sits inside.
