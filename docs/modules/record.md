# core/record + core/crc — log record framing

Responsibility: serialise flight records as
`seq | timestamp_ms | type | length | payload | crc16` (layout in
`firmware/include/flash_layout.h`) and decode them back with
resynchronisation for the boot-time flash scan: `record_resync()` finds
the next valid record start after garbage or a torn tail. CRC16-CCITT and
CRC32-IEEE live in `core/crc` (check values covered by host tests).
