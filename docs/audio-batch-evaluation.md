# Audio batching and hardware comparison

The first hardware profiling report placed CPU decoding at about 31%, bus/I/O
at 25%, audio timing at 25–26%, and devices/loop bookkeeping at 17–18% of
sampled Core 0 instruction work. These are diagnostic estimates, not normal
frame-budget percentages. The last bucket does not indicate active tape use.
The model/preset behind those initial diagnostic readings and the identical
reported step rates remain unconfirmed.

Audio batching changes only how SAPI-1 and PMD 85 advance their audio clocks.
CPU decoding, bus access and cassette/device advancement are retained.

## Mechanism

- Accumulate completed instruction cycles with a 128-cycle flush threshold,
  allowing one instruction's overshoot.
- Flush at sound-state boundaries while preserving each machine's existing
  behavior: SAPI's new gate applies to the writing instruction; PMD's new pins
  apply after it.
- Flush all remaining cycles at each frame end and before menu suspension.
- Generate samples through the existing mixer and synchronized FIFO. Audio
  output remains on Core 1. Batched delivery introduces a small bounded delay;
  generated sample values and virtual-clock phases match the unbatched path.

This applies to arbitrary 8080 software. Frequent sound changes cause earlier
flushes; no ROM-specific instruction or idle-loop shortcut is used.

## Builds

| Board | Standard build with batching | Compatibility build name |
| --- | --- | --- |
| RGB222 / USB | `picom8` | `picom8_audio_batch` |
| RGB332 / matrix | `picom8_rgb332` | `picom8_rgb332_audio_batch` |

Hardware testing reported SAPI-1 ZPS-2 at about **60% Load**, with working
beeps, and PMD at about **73% Load**. The PMD model is still to be confirmed;
its improvement should not be calculated against a different model's baseline.
The later PMD 85-1 diagnostic report gave CPU 39%, bus 28%, and audio 11% of
sampled work. PMD 85-3 hit the diagnostic RAM limit; the profiling environments
now leave unused Z80 code in flash to provide more heap for this measurement.

Standard Pico and profiling environments now enable `PICOM8_AUDIO_BATCH=1`.
The compatibility build names produce the same enabled implementation. The
library's default stays off for host/Pi builds unless explicitly enabled.
Preserved unbatched baseline UF2s and the tested candidates remain in
`.pio/i8080-audio-batch-comparison/` for rollback and further comparisons.

Compare the **normal baseline and normal candidate**, not the diagnostic build's
84% Load. Use the same Pico, clock, preset, ROM, software and tape state. Let
startup settle for ten seconds, then take three Load/FPS readings per build.
Check the beeper and cassette behavior too. Report the exact machine model or
SAPI preset with each result. Keep normal Load/FPS measurements separate from
instrumented profile readings.

## Validation

`make -C tools/host test-audio-batch` compares generated samples with an
independent, clock-by-clock reference, covering stable gates, dense edges,
zero/long advances, fractional sample periods, resets and menu suspension.
It also checks reduced lock acquisitions with stable sound pins. The original
unbatched waveform checks run in the same test executable.
