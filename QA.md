# Vulkan checks

Team Sabre 1.4.0.20 under Wine 11.23 on an RX 6900 XT with RADV 26.3.3. Tests used disposable game copies and private X displays.

## Historical tests before the repository split

- Switched Vulkan off in the launcher and loaded Weapons Range South through DirectX 8. Repeated with Vulkan enabled. Checked 1024 × 768, 1920 × 1080, 2560 × 1080, 3440 × 1440 and 3840 × 2160 across development builds.
- The first widescreen build separated the radar markers from the ring. Retested the inset viewport, status panel, map cycle and loading bar after adjusting their placement.
- Ran the Khronos Vulkan validation layer at 3440 × 1440 through all three map modes. The log contained no validation errors or synchronization hazards.
- The first co-op build skipped the lighting pass in scope view. The fix recognizes the combined render target at the game clear. Two local LAN players tested the opening maps of both campaigns with Weapons Overhaul and the x64 worker. Both cameras remained active across 15 aim cycles per player per map. Both clients returned to the launcher and their session folders closed cleanly. This test preceded the last HUD and eye relief changes.
- Stopped the worker during an earlier range run. The game continued with the local Vulkan passes. Checked the final 4K launcher build for a 3840 × 2160 main image and a 5280 × 2160 combined target with the CAR-15. Checked all 130 modified archive members in the session.
- The Debian build test compiled both CPU targets, ran the Wine launcher tests, read back both archives and checked their hashes.

Native Windows, other GPUs, multiplayer scoreboards and full campaign playthroughs remain unverified. The original game controls object visibility. Objects may disappear at the edges of a wider camera. The existing co-op insertion and seat issues are still present.

## Frame times

Weapons Range South, stationary at spawn, 4K with Weapons Overhaul. The packaged launcher ran 1,200 measured gameplay frames after 200 warmup frames. Recorded the sample before aiming.

| Measurement | Median | 95th percentile | 99th percentile |
| --- | ---: | ---: | ---: |
| Game frame interval | 7.679 ms | 8.551 ms | 9.068 ms |
| Six Vulkan passes | 1.799 ms | 1.802 ms | 1.805 ms |

One game frame exceeded 16.67 ms. The game interval runs between scene clears. GPU timestamps exclude the original game, transfers between processes and presentation. An earlier 4K run during compilation had severe frame stalls. Avoid comparing runs under different background loads.

## Reproduce

1. Set `BHD_PROFILE=1` before starting the launcher. Use an isolated copy with Weapons Range South available. Keep the same scene, settings and camera for each capture.
2. Confirm the log reports `x64 worker connected` and `HDR and SMAA 1x` at the expected dimensions. Aim with a scoped weapon and check the wider target. Check HUD alignment and the three map modes with **M**.
3. Copy `bhd-frames.csv` and `bhd-gpu.csv` from the active game directory before exiting. The launcher removes the session on clean exit.
4. Repeat with `BHD_BYPASS=1` for a DXVK control without the custom passes. Unset both variables after testing.

```sh
python3 -B benchmark.py DXVK=control Vulkan=enabled --limit 1200
sh test.sh
```
