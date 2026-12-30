# `edr-core` Binary Storage Format (v1)

This document defines the binary layout, storage partitioning, integrity mechanism, and retention rules used by `edr-core`.

The specification serves as an Interface Control Document (ICD): both the embedded library and any external host or diagnostic tool can rely on it to encode, decode, and verify recorded events across architectures without depending on compiler layout details.

## 1. Design Goals and Constraints

* **Deterministic $O(1)$ writes:** Logging a new event must execute in constant time without scanning storage. This is required for predictable behavior on resource-constrained or real-time targets.
* **Zero dynamic allocation:** All sizes are fixed and known at compile time or initialization time. The library never calls `malloc`, `calloc`, `realloc`, or `free`.
* **Fixed frame size (24 bytes):** Fixed-size records avoid heap-like fragmentation, simplify offset arithmetic (`slot_index * 24`), and make worst-case storage capacity trivial to calculate.
* **Explicit serialization:** Multi-byte values use explicit little-endian byte shifts rather than raw struct casts or `__attribute__((packed))`, avoiding padding discrepancies and unaligned memory access faults on targets such as ARM Cortex-M.
* **Freestanding C11 compatibility:** The format and its codec require no operating system, no filesystem, and no hosted C library headers.

## 2. Dual-Partition Storage Layout

Rather than mixing critical and routine events in a single ring buffer (which would force linear scanning to skip protected `CRIT` slots and degrade write complexity to $O(N)$), `edr-core` splits the contiguous backing storage into two independent partitions sized at initialization:

```text
Offset 0                                    ring_capacity * 24
|--- Partition 0: General Ring Buffer ------|--- Partition 1: Critical Store ---|
| slot 0 | slot 1 | ... | slot R-1          | slot R | ... | slot R+C-1         |
```

Where:

* `R = ring_capacity`: number of 24-byte slots reserved for `DEBUG`, `INFO`, and `WARN` events.
* `C = crit_capacity`: number of 24-byte slots reserved for `CRIT` events.
* Total required storage size in bytes: `(R + C) * 24`.
* Byte offset of slot `i`: `i * 24`.

Both partitions share a single global monotonic sequence counter (`seq_num`), so events from both areas can still be merged into a single chronological timeline during post-mortem extraction.

**Trade-off:** Reserving a dedicated partition means slots allocated to `CRIT` stay empty when no critical event occurs. This static overhead is preferred over dynamic sharing because it guarantees bounded $O(1)$ write latency and prevents bursts of routine logs from complicating or delaying critical fault capture.

Either `R = 0` or `C = 0` is allowed at initialization, provided that at least one slot exists in total (`R > 0` or `C > 0`). This supports single-purpose deployments such as a critical-fault-only recorder (`R = 0, C > 0`) or a routine circular buffer (`R > 0, C = 0`).

* If `R == 0`, logging `DEBUG`, `INFO`, or `WARN` returns `EDR_ERR_DISABLED` without advancing `seq_num` or modifying statistics.
* If `C == 0`, logging `CRIT` returns `EDR_ERR_DISABLED` without advancing `seq_num` or incrementing `dropped_crit_count`.
* If both `R == 0` and `C == 0`, initialization fails with `EDR_ERR_INVALID_ARG`.


## 3. Frame Format (24 Bytes)

Every slot stores a single fixed-length frame of exactly **24 bytes**.

| Byte Offset | Size (Bytes) | Field | Logical Type | Description |
| :--- | :--- | :--- | :--- | :--- |
| `0..1` | 2 | `magic` | `uint16_t` | Fixed start-of-frame marker (`0xED52`, little-endian: `52 ED`). |
| `2` | 1 | `ver_sev` | `uint8_t` | Bit-packed format version (upper 4 bits) and severity (lower 4 bits). |
| `3` | 1 | `subsystem_id` | `uint8_t` | Caller-defined source module identifier (`0..255`). |
| `4..5` | 2 | `event_code` | `uint16_t` | Caller-defined event or fault code (`0..65535`). |
| `6..9` | 4 | `seq_num` | `uint32_t` | Global monotonic sequence number (starts at `1`; `0` is reserved). |
| `10..13` | 4 | `timestamp_ms` | `uint32_t` | Timestamp in milliseconds provided by the HAL clock. |
| `14..21` | 8 | `payload` | `uint8_t[8]` | Opaque caller-defined context bytes (unused trailing bytes zero-padded). |
| `22..23` | 2 | `crc16` | `uint16_t` | CRC-16/CCITT-FALSE computed over bytes `0..21`. |

Total: `2 + 1 + 1 + 2 + 4 + 4 + 8 + 2 = 24 bytes`.

### Field Details and Design Rationale

#### `magic` (bytes `0..1`)
A 2-byte marker (`0xED52`) lets recovery and diagnostic tools quickly reject blank memory and misaligned data. Two bytes are chosen over one byte to reduce accidental false positives (1 in 65,536 instead of 1 in 256 before CRC validation). The value `0xED52` is deliberately neither `0x0000`, `0xFFFF`, nor a symmetric pattern like `0xAAAA`, so endianness mistakes remain immediately visible in a hex dump (`52 ED` in little-endian).

#### `ver_sev` (byte `2`)
To keep the total frame size at 24 bytes while still carrying a format version and a full 8-byte payload, `version` and `severity` share a single byte:

```text
Bit position:   7   6   5   4 | 3   2   1   0
Field:        [    version    |   severity    ]
```

* **Upper nibble (bits `7..4`):** Format version (`0x1` for v1, range `0..15`). Storing an explicit version ensures future format revisions can be rejected cleanly instead of misinterpreting shifted fields.
* **Lower nibble (bits `3..0`):** Event severity (range `0..15`).

Encoding and decoding must use explicit bitwise shifts and masks (`& 0x0FU`, `<< 4U`, `>> 4U`) rather than C struct bit-fields, because C bit-field ordering and padding are implementation-defined.

Defined severity values for v1:

| Value | Name | Partition | Purpose |
| :--- | :--- | :--- | :--- |
| `0` | `DEBUG` | Partition 0 (Ring) | Development and integration diagnostics. |
| `1` | `INFO` | Partition 0 (Ring) | Normal lifecycle and state transitions. |
| `2` | `WARN` | Partition 0 (Ring) | Non-fatal anomalies and degraded states. |
| `3` | `CRIT` | Partition 1 (Critical) | Critical faults protected from routine overwrites. |
| `4..15` | Reserved | Rejected in v1 | Reserved for future revisions. |

#### `subsystem_id` (byte `3`) and `event_code` (bytes `4..5`)
Both identifiers are opaque to `edr-core`. Separating the module ID from the event code allows callers to organize fault catalogs cleanly (for example, power, radio, navigation, or watchdog modules) without coupling the library to application-specific enums.

#### `seq_num` (bytes `6..9`)
A strictly increasing `uint32_t` starting at `1` (`0` is reserved to represent an unassigned state). Event ordering **must always rely on `seq_num`**, never on `timestamp_ms`, because:

* multiple events can share the same millisecond timestamp,
* local monotonic clocks often reset to `0` after a reboot or adjust after time synchronization,
* a 32-bit millisecond counter wraps around roughly every 49.7 days.

Sequential numbering also makes missing frames immediately visible during post-mortem analysis. A `uint32_t` holds up to `4,294,967,295` events (over 13 years at 10 events per second). Sequence counter wrap-around is outside the scope of v1.

#### `timestamp_ms` (bytes `10..13`)
Supplied by the HAL `get_timestamp_ms` callback at write time. A 32-bit unsigned millisecond counter wraps after `4,294,967,295 ms` (approximately 49.71 days). Systems operating longer without reset must interpret timestamps relative to `seq_num` progression.

#### `payload` (bytes `14..21`)
Fixed 8-byte opaque slot for event-specific context (sensor readings, register values, voltages, counters). Eight bytes naturally hold one `uint64_t` or two `uint32_t` values. If the caller provides fewer than 8 bytes, `edr-core` pads the remaining trailing bytes with `0x00` so uninitialized stack data is never written to storage or included in the CRC.

Interpretation of `payload` bytes belongs exclusively to the caller and off-target decoding tools, keyed by `subsystem_id` and `event_code`.

#### `crc16` (bytes `22..23`)
Checksum protecting bytes `0..21`, serialized in little-endian order.

## 4. Endianness and Serialization

All multi-byte integer fields (`magic`, `event_code`, `seq_num`, `timestamp_ms`, `crc16`) are encoded in **little-endian** byte order (least significant byte at the lowest address).

Little-endian matches x86/x64 host tools and the majority of modern embedded microcontrollers (ARM Cortex-M, Cortex-A/R, RISC-V). Even on big-endian targets, explicit byte-by-byte serialization guarantees identical binary output and avoids undefined behavior from unaligned pointer dereferencing.

Example encoding of `magic = 0xED52` at offset `0..1`:

* `raw[0] = 0x52` (least significant byte)
* `raw[1] = 0xED` (most significant byte)

## 5. Blank Slot Convention (`0xFF`)

An unused (erased) slot consists of 24 consecutive `0xFF` bytes.

This mirrors physical **NOR Flash** behavior, where an erase cycle resets all bits to logical `1` (`0xFF`) and programming only clears bits from `1` to `0`.

During slot inspection, three states are distinguished:

1. **Blank:** all 24 bytes equal `0xFF`.
2. **Valid:** `magic == 0xED52`, `version == 0x1`, `severity <= 3`, `seq_num >= 1`, and recomputed CRC matches stored `crc16`.
3. **Corrupt (including torn writes):** not all bytes are `0xFF`, and at least one validity check above fails.

## 6. Integrity Verification (CRC-16)

`edr-core` uses **CRC-16/CCITT-FALSE** with the following standard parameters:

* **Width:** 16 bits
* **Polynomial:** `0x1021`
* **Initial value:** `0xFFFF`
* **Input reflection (`RefIn`):** `false`
* **Output reflection (`RefOut`):** `false`
* **Final XOR (`XorOut`):** `0x0000`
* **Standard check vector:** ASCII `"123456789"` yields `0x29B1`

On write, the CRC is computed over `raw[0..21]` (22 bytes) and stored in `raw[22..23]` in little-endian order. On read, the CRC is recomputed over `raw[0..21]` and compared against the decoded `crc16` field. Because the check compares `computed_crc == stored_crc` explicitly after decoding, the endianness of the stored CRC field does not cause false failures.

Combined with the 16-bit `magic` marker, accidental false validation of arbitrary corrupted data is reduced to roughly 1 in 4.3 billion. CRC-16 detects all 1-bit, 2-bit, 3-bit, odd-count bit errors, and burst errors up to 16 bits on short frames.

**Security note:** CRC-16 only detects accidental data corruption (bit flips, bus noise, partial writes, Flash wear). It provides **no cryptographic integrity or authenticity** against intentional tampering.

## 7. Retention, Corruption, and Saturation Policies

### General Ring Partition (`DEBUG`, `INFO`, `WARN`)
* Writes always occur at `ring_write_idx` in $O(1)$ time.
* After a successful HAL write, `ring_write_idx` advances with `(ring_write_idx + 1) % ring_capacity`.
* Once full, new non-critical events overwrite the oldest slot and increment `overwrite_count`.
* If the HAL `storage_write` callback fails, neither `ring_write_idx` nor `seq_num` is incremented, and `EDR_ERR_IO` is returned.

### Critical Partition (`CRIT`)
* Writes are strictly append-only at `crit_write_idx` in $O(1)$ time.
* When `crit_write_idx == crit_capacity`, existing critical entries are preserved (root-cause priority). Subsequent `CRIT` events are rejected with `EDR_ERR_FULL`, and `dropped_crit_count` is incremented so diagnostic tools know how many critical events were lost after saturation.
* If the HAL `storage_write` callback fails, neither `crit_write_idx` nor `seq_num` is incremented, and `EDR_ERR_IO` is returned.

### Corrupted Slots
* Whenever a non-blank slot fails validation (`magic`, `version`, `severity`, `seq_num`, or `crc16`), it is skipped as invalid data, reported with `EDR_ERR_CORRUPT`, and counted in `corrupted_count`. Reading continues cleanly across healthy neighboring slots.
* **Ring partition:** Because a corrupt slot can no longer be trusted (even its severity may have flipped), it may be overwritten when `ring_write_idx` wraps around to it. This preserves recorder availability over time.
* **Critical partition:** During recovery, `crit_write_idx` advances past any non-blank slot (valid or corrupt) so that partially damaged forensic records are not overwritten silently. Only `edr_clear()` resets the partition.

### Ordering and Recovery on Reboot (`edr_init`)
On initialization, `edr-core` scans storage once to rebuild its in-memory state without relying on external metadata:

1. **Sequence continuity:** `next_seq` is set to `(highest valid seq_num across both partitions) + 1`, or `1` if no valid frame is found.
2. **Ring write cursor:** `ring_write_idx` is placed at `(index of valid ring slot with highest seq_num + 1) % ring_capacity`, or `0` if the ring contains no valid frames.
3. **Critical write cursor:** `crit_write_idx` is placed immediately after the last non-blank slot in Partition 1 (or `0` if all slots are `0xFF`).
4. **Health accounting:** Non-blank slots failing validation increment `corrupted_count`.

Chronological reads sort or select entries strictly by `seq_num`. Finding the `k`-th oldest record without dynamic memory allocation runs in $O(N)$ per lookup (or $O(N^2)$ for a full dump), which is acceptable because post-mortem readout is an infrequent cold-path operation on small buffers.

## 8. Known Limitations and Versioning

* **NOR Flash sector erase:** Real NOR Flash cannot overwrite individual bytes in place; an entire sector (commonly 4 KiB) must be erased back to `0xFF` before rewriting. v1 assumes the HAL provides random slot-level write/read semantics (RAM, EEPROM, FRAM, or a sector-aware abstraction layer underneath).
* **Concurrency:** `edr-core` contains no locks or atomic primitives. Callers using multiple RTOS tasks or interrupt contexts must serialize access around `edr_ctx_t` externally.
* **No compression or encryption:** Frames are stored raw for simplicity, auditability, and minimal CPU cost.
* **Format evolution:** Any incompatible change to field offsets, endianness, CRC algorithm, or packing requires incrementing `version` (bits `7..4` of `ver_sev`) so v1 decoders reject newer frames explicitly instead of misreading them.
