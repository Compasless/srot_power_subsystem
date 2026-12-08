# AGENTS.md — srot_power_subsystem

This repo owns the ESP32-C3 SuperMini magnetic thruster power switch and
ESP-NOW voltage sender. Read README.md before changing firmware or wiring.

Run `python tools/srot_repos.py pull` from the parent SROT workbench before
work. Develop and publish on `main`, the default checkout. The user retired
`r_n_d`. Contributions to other owners' repositories use pull requests.

## Power-board invariants

- D2/GPIO4 is active-low Hall input; D1/GPIO3 is active-high power enable;
  D0/GPIO2 reads the analog battery divider. Changes must update wiring docs.
- Boot OFF; debounce enabling only; absence cuts on the next loop pass.
  Radio and serial must not block the enabled switch. Preserve watchdog reset.
- Tests and flashing require disconnected thruster power. Logic tests keep D1 LOW.
- Every external input carries value, timestamp and validity. Invalid voltage
  reports 0 V, preserving the kill indication and existing receiver semantics.
- `shared/espnow_proto.h` must remain byte-identical to srot-control-board.
  Channel 1, 4 Hz, six bytes; no unilateral protocol changes.
- Divider ratio requires real multimeter calibration; never reuse raw-count
  scaling. Never feed 5 V signals to the C3.
- Update README.md and docs/ with behavior or integration changes. Run the
  native tests and application build; flash the application again after device
  tests if hardware testing is requested. Keep an active serial monitor open
  unless a requested flash needs the port, then reopen it.
- Use the configured human Git identity, with no AI co-author trailers.

## Shared invariants (identical in every repo's AGENTS.md)

These are **co-owned across repos**. Changing one unilaterally breaks a partner silently — no
exception is raised, the vehicle just behaves wrong.

1. **The wire constants are frozen unless changed on both sides in the same PR.**
   `MAV_CMD_SROT_MOVE = 31000`; the `SROT_MOVE` p1 type codes and their ordering; the
   `FlightMode` integers; `PCA_RELAY_BASE_CH = 8`; `MAVLINK_BAUD = 115200`;
   `GCS_FAILSAFE_MS = 5000`.
   `duburi_ws` mirrors all of these in `fc/srot_protocol.py` and has a test
   (`test_srot_protocol_drift.py`) that **reads this repo's headers directly** and fails on
   divergence. That test is the safety net — do not defeat it, and do expect it to catch you.

2. **`movement::Type` is append-only.** The wire mapping is `mv_type = wire + 1`, so inserting
   a value silently renumbers every verb after it — `forward` would become `strafe`. Add at the
   end and raise the bound in `mav_commands.cpp` in the same commit.

3. **Every command reaches exactly one terminal ACK.** `ACCEPTED` / `CANCELLED` / `FAILED` /
   `DENIED`, plus `TEMPORARILY_REJECTED` on a mutex miss. `IN_PROGRESS` is not terminal. A
   companion action client that never receives a terminal result **hangs**, which is worse
   than any error.
   *Held again as of 2026-08-01 (`AUDIT.md` R35).* It was violated on a mid-move failsafe for
   two days. Two things make it hold, and both must stay: AUTO being displaced ends the move
   (`movement::cancel()`, **not** `abort()` — abort parks in a brake phase that only advances
   inside the AUTO branch you just left), and the `mv_*` publish is **unconditional**, so the
   falling edge that latches `mv_done_seq` is observable from outside AUTO. Re-gating that
   publish on the mode would silently reintroduce the hang.

4. **Depth sign: `VFR_HUD.alt` is negative below the surface.** Positive-down internally is
   fine; the wire convention is what matters. The whole companion stack compares depth against
   negative constants, so a sign flip does not error — it silently disables every depth guard.

5. **A heartbeat ≥ 1 Hz is mandatory** or this board surfaces after `GCS_FAILSAFE_MS`.

6. **Never break the contract to fix a bug.** If the right fix changes the wire, say so and
   coordinate — do not add a compensating hack on one side. Both codebases are in active
   development; a clean change on both sides is cheaper than a workaround that outlives its
   reason.
