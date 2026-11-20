# Measuring 8080 costs on the Pico

Use the diagnostic builds to measure SAPI-1 and PMD 85 on the actual Pico.
No serial terminal, debugger or wiring changes are needed. The normal
firmware has no profiler menu and compiles the measurement hooks away.
Both normal and diagnostic Pico profiles now use the hardware-tested audio
batching path. Initial profile readings collected before batching are retained
as historical comparison data, rather than current cost breakdowns.

## Firmware

| Board | Diagnostic environment | Firmware |
| --- | --- | --- |
| picoM8 RGB222, USB keyboard | `picom8_profile` | `.pio/build/picom8_profile/firmware.uf2` |
| Bobricius RGB332, matrix keyboard | `picom8_rgb332_profile` | `.pio/build/picom8_rgb332_profile/firmware.uf2` |

Rebuild with `pio run -e picom8_profile` or
`pio run -e picom8_rgb332_profile`, then install its UF2 using the same
BOOTSEL procedure as a normal firmware update. Keep the same clock, board,
SD files and machine settings throughout the comparison.

The diagnostic bus timing helpers are shared functions to preserve space for
PMD's two video snapshots and its 8 KiB monitor ROM. The corrected diagnostic
builds stay within the matching normal build's static SRAM budget. Reinstall
the rebuilt UF2 if an older
diagnostic image reported insufficient RAM.

The 8080 diagnostic environments also keep unused Z80 code/tables in flash
to leave room for PMD 85-3's monitor and for staging a replacement ROM while
the previous one is retained. The 8080 code remains in SRAM and PMD keeps both
video snapshots. Normal builds still run the Z80 from SRAM; these diagnostic
images are intended for SAPI-1/PMD measurements only.
Current static SRAM use is 202,420 bytes for RGB222 and 183,452 bytes for
RGB332, freeing about 23 KiB compared with the previous diagnostic images.
PMD 85-3 startup still needs confirmation on the physical board.

## Collect a reading

1. Record the normal firmware's FPS and Load for the workload, if available.
   Diagnostic instrumentation adds overhead, so its Load is a separate value.
2. Install the diagnostic UF2 for your board and select the machine/preset.
3. Let it run for **10 seconds** after booting or changing the workload.
   For the first comparison, leave the machine idle at its prompt with no tape.
4. Open the usual runtime menu with Scroll Lock, or your matrix-keyboard menu
   shortcut. Scroll to **8080 cost profile**, directly above **Restart picoM8**,
   and press Enter. From the initial selection, **Up, Up, Enter** reaches it
   directly. Emulation pauses while the report is displayed.
5. Check that the timer row says **Batch: ON**. Record CPU execution, Bus / I-O,
   Audio timing, Tape / devices, Steps/s, Samples, Window, Clock, Timer read,
   Batch state and the diagnostic FPS/Load. The Batch label distinguishes the
   updated firmware from older images collected before audio batching.
6. Press Esc twice to resume. Wait at least five seconds before another reading.
   Collect three readings per case to see whether they are stable.

Start with these four cases, labeling each result:

| Case | Workload |
| --- | --- |
| PMD 85-1 | Idle BASIC/monitor prompt; state which one |
| PMD 85-3 | Same kind of idle prompt |
| SAPI-1 ZPS-1 | Idle MicroBASIC prompt |
| SAPI-1 ZPS-2 | Idle MIKOS prompt |

Then repeat with a BASIC program or tape loading if the idle results point
to a different bottleneck. Specify the file/program and measurement stage.
The report is currently for the 8080 machines; it does not profile Z80 machines.

## Meaning of the numbers

The four percentages are **shares of sampled Core 0 instruction work**,
approximately summing to 100% after rounding. They are not percentages of
the complete frame budget and must not be added to the menu's Load value.

- **CPU execution:** 8080 decoding, registers, flags and cycle accounting,
  excluding the timed memory/I/O callbacks.
- **Bus / I-O:** memory reads/writes, port accesses and interrupt-controller
  callbacks, including register side effects performed inside them.
- **Audio timing:** CPU-side beeper timing, sample generation and audio-lock
  waits. The audio-output timer/mixer on Core 1 is outside this measurement.
- **Tape / devices:** device advancement outside the CPU callbacks, such as
  the SAPI UART/tape transport and PMD cassette timing, plus loop bookkeeping.

Steps/s counts CPU-step calls, including HALT waits and interrupt acceptance.
Samples counts timed steps in the last completed window. Normal sampling
uses one step roughly every 128 steps with a varied stride to avoid repeatedly
sampling the same instruction in a short loop. Reports refresh about every
three seconds; entering a menu freezes the last completed report. Resuming
starts a fresh window so menu navigation time is excluded.

The profiler uses the framework's existing cycle counter and calibrates
back-to-back counter-read cost. It does not replace SysTick or change the
Pico clock. Measurement bookkeeping between phases is excluded, but added
branches/calls, changed code placement and cross-core contention still affect
the diagnostic build. Treat the shares as bottleneck estimates and report
FPS/Load alongside them, especially if the diagnostic cannot maintain 50 FPS.
Input sampling, video capture/publication and all Core 1 work are outside
the four instruction-work buckets.

After collecting the results, reinstall the matching normal `picom8` or
`picom8_rgb332` UF2. Saved baseline/candidate comparison images remain in
`.pio/i8080-generic-comparison/`.
