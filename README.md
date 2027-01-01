# edr-core

[![CI](https://github.com/Sakutaroo/edr-core/actions/workflows/ci.yml/badge.svg)](https://github.com/Sakutaroo/edr-core/actions/workflows/ci.yml)

Minimal, freestanding C11 event data recorder (black-box logger) library designed for memory-constrained embedded systems.

## Key Properties

- **C11 freestanding** with zero dynamic allocation (`malloc`-free) and no `<string.h>` dependency.
- **Hardware-agnostic HAL** injected at initialization (`get_timestamp_ms`, `storage_write`, `storage_read`, and an opaque `void *ctx`).
- **Dual-partition fixed-slot storage** (`24` bytes per frame):
  - **General Ring Buffer** (slots `0 .. R-1`): stores `DEBUG`, `INFO`, and `WARN` events and overwrites the oldest slot when full.
  - **Critical Store** (slots `R .. R+C-1`): append-only partition for `CRIT` events; rejects new entries with `EDR_ERR_FULL` instead of overwriting existing records.
- **Reboot recovery**: `edr_init` scans storage once to rebuild write cursors, valid frame counts, `next_seq`, and `corrupted_count` without relying on a separate index file.
- **Fail-safe state transitions**: write cursors and `next_seq` only advance after `storage_write` succeeds, and `edr_read` / `edr_get_stats` leave output structs untouched on error.

## Binary Frame Layout (24 Bytes, Little-Endian)

| Byte Offset | Size | Field | Description |
| :--- | :---: | :--- | :--- |
| `0..1` | 2 B | `magic` | Fixed marker `0xED52` |
| `2` | 1 B | `version` / `severity` | Format version (`1`) and severity (`0..3`) packed in one byte |
| `3` | 1 B | `subsystem_id` | Caller-defined subsystem identifier |
| `4..5` | 2 B | `event_code` | Caller-defined event code |
| `6..9` | 4 B | `seq_num` | Monotonic sequence number starting at `1` (`0` is rejected) |
| `10..13` | 4 B | `timestamp_ms` | Timestamp returned by `hal.get_timestamp_ms` |
| `14..21` | 8 B | `payload` | Fixed 8-byte payload, zero-padded for shorter inputs |
| `22..23` | 2 B | `crc16` | CRC-16 computed over bytes `0..21` |

Blank (erased) slots consist of 24 bytes set to `0xFF` (`EDR_BLANK_BYTE`).

## Public API

Defined in `include/edr/edr_core.h`:

| Function | Complexity | Description |
| :--- | :--- | :--- |
| `edr_init(ctx, hal, ring_cap, crit_cap)` | `O(R + C)` reads | Validates HAL/capacities and recovers recorder state from storage |
| `edr_log(ctx, sev, subsys, code, payload, len)` | `O(1)` write | Encodes and writes one event frame to the matching partition |
| `edr_read(ctx, index, out_frame)` | `O((index + 1) * (R + C))` reads | Returns the valid frame at chronological rank `index` (`0` = oldest) |
| `edr_get_stats(ctx, out_stats)` | `O(1)` | Copies current capacities, counts, and `next_seq` |
| `edr_clear(ctx)` | `O(R + C)` writes | Writes `0xFF` to all slots and resets state while keeping capacities |

`edr_log` rejects sequence wraparound once `UINT32_MAX` is reached (`next_seq == 0` returns `EDR_ERR_FULL`) rather than wrapping back to `1`.

## Build & Test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DEDR_ENABLE_WERROR=ON -DEDR_ENABLE_SANITIZERS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Test suites:

- `test_crc`: CRC-16 verification.
- `test_codec`: frame encoding, decoding, blank detection, and corruption rejection (white-box).
- `test_core`: public API behavior, guards, ring wraparound, crit saturation, and HAL I/O failure injection (black-box).
- `test_recovery`: reboot state reconstruction, corrupted slots, wrong-partition frames, `UINT32_MAX` sequence boundary, and I/O failures during recovery (white-box).

## Trade-offs & Known Limitations

- **Read complexity**: `edr_read` performs an in-place selection scan with `O(1)` RAM instead of buffering frames for sorting; full dumps scale as `O(T^3)` reads on `T` total slots, making it suited for small embedded buffers.
- **Concurrency**: no internal locking is used to stay freestanding; callers must synchronize concurrent access across threads or ISRs.
- **Volatile statistics**: `overwrite_count` and `dropped_crit_count` are RAM-only and reset to `0` on reboot.
- **Corrupted Ring slots**: if a middle slot of a wrapped Ring buffer is corrupted, `ring_count` only counts valid frames, so the next write onto a valid older slot may increment `ring_count` instead of `overwrite_count`.
- **Fixed layout**: no superblock header is stored; changing `ring_capacity` or `crit_capacity` requires clearing the storage region.
- **NOR Flash erase semantics**: `EDR_BLANK_BYTE` is `0xFF`, so real NOR Flash HAL implementations must handle sector-level erasure when overwriting or clearing slots.
- **Verification scope**: currently tested on host via an in-RAM `fake_hal`; not yet validated on physical MCU hardware.

## Roadmap

- Interactive host CLI simulator for manual fault injection and binary file inspection.
