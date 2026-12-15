# UI freeze investigation — 2026-12-15

OpenOCD / WCH-Link connected to CH32V003. The original 9,528-byte board
image matched the local binary byte for byte before source changes.
No firmware was flashed during this investigation.

## Observations

- User reported the display stuck at 2:23 after a long press.
- `timeout.log` shows the CPU in `timebase_ticks` called by `main`, with
  `AppState.page = PAGE_SETTINGS`, process idle, dirty = 0. The application
  had moved on while the OLED still displayed older content.
- `pc-samples.jsonl` includes nine samples over about 4.2 seconds in
  `ssd1306_write_bytes` / `I2C_GetFlagStatus`, waiting for BUSY to clear.
  The millisecond counter continued advancing.
- I2C STAR1 = 0x0500 (BERR and AF), STAR2 = 0x0007 (BUSY/MSL/TRA).
- The final stop in `timeout.log` was explicitly requested through OpenOCD,
  not a hit of the timeout breakpoint. Do not interpret it as a breakpoint hit.

This establishes a display/application mismatch and repeated I2C waits under
observation, not the original electrical trigger. Debugger halts can themselves
perturb I2C transactions; hardware timing/pull-ups/power remain unverified.
The main-loop AppState address in these old logs is specific to the original ELF.

## Changes prepared (not flashed)

- Abort a frame on its first failed transaction; return success/failure to main.
- Detect I2C errors and bound each wait to 3 ms, with an iteration fallback.
- On failure, issue STOP, retain dirty state, retry after 100 ms.
- Recovery releases PC1/SDA and clocks PC2/SCL nine times using open-drain
  outputs, issues STOP, resets I2C and reconfigures the display.
- Use page addressing to match page/column commands, including after an
  interrupted frame. Retry configuration if initialization fails.
- Debugger counters: `ssd1306_fault_count`, `ssd1306_last_error`.

`python3 filmprocesser/tests/check_display_faults.py` passed with ASan/UBSan:
normal transfer, BUSY, NACK, event timeout, stopped tick counter, partial frame,
held-low lines, and initialization/recovery. These are host mocks, not physical
bus tests. Target firmware compiled successfully.

Flash: 9,528 -> 10,056 bytes. Static RAM: 1,116 -> 1,124 bytes.
The linker additionally reserves 512 bytes for stack.

Next hardware verification: flash the prepared firmware, operate the UI without
repeated debugger halts, then inspect the error counters if symptoms recur.
