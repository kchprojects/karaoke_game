# CPU vocal-separation spike report

Status: **not benchmarked; no model-quality go/no-go is available.** The Phase C implementation request explicitly deferred the physical latency gate, but did not provide model artifacts, licensed multitracks/stems, or user-supplied songs for this independent spike. No export feasibility, C++ ONNX Runtime timing, peak RSS, SDR, or listening results are claimed.

## Decision

**No-go for integrating a separator into the app at this time.** This is an evidence/readiness decision, not a finding that any candidate model is too slow or sounds poor. Keep separation outside the main build until the benchmark below is run on the specified Ryzen 7 PRO 5850U target and the user accepts the listening result.

## Candidate results

| Candidate | ONNX export | C++ wall time / 4 min | Peak RSS | SDR / pitch agreement | Status |
|---|---:|---:|---:|---:|---|
| HTDemucs v4 | Not tested | Not measured | Not measured | Not measured | Pending model, source audio, and harness |
| MDX-Net vocal | Not tested | Not measured | Not measured | Not measured | Pending model, source audio, and harness |
| Spleeter | Not tested | Not measured | Not measured | Not measured | Pending model, source audio, and harness |

## Required before changing the decision

- Select and pin official model artifacts; record exact version, official URL, and SHA-256 for each downloaded model.
- Record the ONNX Runtime release and export/pre/post-processing details, including any STFT/chunking C++ must reproduce.
- Provide 2–3 test songs and freely licensed multitracks with true vocal stems.
- Run a dedicated C++ ONNX Runtime harness on the Ryzen 7 PRO 5850U; record elapsed time, thread count, peak RSS, and model settings. Python timing is not a substitute.
- Measure quality with listening, SDR on multitracks, and agreement between `YinDetector` contours for estimated and true vocal stems.
- A go requires the balanced tier under five minutes for a four-minute song, under 8 GB peak RAM, and listening quality accepted by the user. Fast (<2 min) and quality (<10 min) tiers are optional.

Do not treat missing measurements as passing results. Keep model files, audio, stems, and virtual environments out of version control.
