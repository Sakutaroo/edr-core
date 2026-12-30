#ifndef EDR_CORE_EDR_TYPES_H
#define EDR_CORE_EDR_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EDR_FRAME_SIZE 24U
#define EDR_PAYLOAD_SIZE 8U
#define EDR_FORMAT_VERSION 1U
#define EDR_MAGIC 0xED52U
#define EDR_BLANK_BYTE 0xFFU

typedef enum edr_status_e {
    EDR_OK = 0,
    EDR_ERR_NULL_PTR,
    EDR_ERR_INVALID_ARG,
    EDR_ERR_DISABLED,
    EDR_ERR_FULL,
    EDR_ERR_OUT_OF_RANGE,
    EDR_ERR_CORRUPT,
    EDR_ERR_IO
} edr_status_t;

typedef enum edr_severity_e {
    EDR_SEV_DEBUG = 0,
    EDR_SEV_INFO = 1,
    EDR_SEV_WARN = 2,
    EDR_SEV_CRIT = 3
} edr_severity_t;

typedef struct edr_frame_s {
    uint8_t version;
    edr_severity_t severity;
    uint8_t subsystem_id;
    uint16_t event_code;
    uint32_t seq_num;
    uint32_t timestamp_ms;
    uint8_t payload[EDR_PAYLOAD_SIZE];
    uint16_t crc16;
} edr_frame_t;

typedef struct edr_stats_s {
    uint32_t ring_capacity;
    uint32_t crit_capacity;
    uint32_t ring_count;
    uint32_t crit_count;
    uint32_t next_seq;
    uint32_t overwrite_count;
    uint32_t dropped_crit_count;
    uint32_t corrupted_count;
} edr_stats_t;

#ifdef __cplusplus
}
#endif

#endif //EDR_CORE_EDR_TYPES_H
