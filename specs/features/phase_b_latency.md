# Phase B latency results

Status: **deferred by user; the physical POC gate is not yet passed.**

The software implementation is present: the Latency widget reports actual input/output period sizes,
ring-buffer overflow counts, a computed mic-to-screen estimate, and a five-click speaker-to-microphone
loopback median and spread. No device-backed timing result is recorded here because the manual audio
run has not been performed. Null-backend tests validate callback, tracker, and measurement logic but do
not model physical device, acoustic, compositor, or display latency.

## Measurement method

The estimator uses:

- Input latency: loopback round trip minus the reported output period, clamped to zero. Before a
  loopback result exists, the displayed estimate uses the reported input period as a conservative
  provisional value.
- Detector delay: half of the 1024-sample analysis window + half of the 480-sample hop + a 1 ms
  compute allowance.
- UI wait/render and display: two 60 Hz refresh intervals in total.

The widget's loopback action emits five short clicks and reports the median and max-minus-min spread.
If no capture onset is detected within the timeout, it reports failure and asks the user to check the
selected devices. Turn test tone and mic monitoring off for the measurement to reduce false onsets.

## Target-device results

| Measurement | Result |
|---|---|
| OS / audio backend | Linux; backend/device details not recorded |
| Input device / period | Not recorded |
| Output device / period | Not recorded |
| Loopback round-trip median / spread | Exploratory runs: 18.9 ms / 1.6 ms and 76 ms / 0 ms; backend per run not confirmed |
| Bluetooth output delay (record-only) | Not measured |
| Computed mic-to-screen estimate | Not measured |
| Mic-to-screen target (about 50 ms) | **Pending manual gate; user reports live response now seems normal** |
| 10-minute separate-device drift / overflow check | Not run |
| 60 FPS and sung-scale check | Not run |

## Manual gate still required

1. Run the app under X11/XWayland, select a non-Bluetooth microphone and the built-in speakers, then
   start audio. Verify the input level and detected note while singing a scale.
2. In the Latency widget, run the five-click loopback measurement. Record the displayed backend,
   period sizes, median/spread, and computed estimate above. Repeat until stable.
3. If the estimate exceeds about 50 ms, tune period size, backend, hop/window (respecting the minimum
   frequency), then vsync, and record the final settings and result.
4. Separately select Bluetooth headphones, place an earcup near the microphone, measure the additional
   output delay, and record it only as a future offset.
5. Select Bluetooth output with a separate non-Bluetooth microphone and run for 10 minutes. Confirm
   there is no growing overflow count or timing drift; verify 60 FPS, orientation switching, and
   dock-layout persistence.

The user explicitly chose to defer the remaining measurement and continue implementation. This is not a recorded pass: no computed mic-to-screen estimate, device periods, Bluetooth delay, or drift check has been supplied. Revisit the physical gate before claiming Phase B latency acceptance.
