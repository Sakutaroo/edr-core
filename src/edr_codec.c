#include <stddef.h>

#include "edr_codec.h"
#include "edr_crc.h"

#define EDR_OFF_MAGIC 0U
#define EDR_OFF_VER_SEV (EDR_OFF_MAGIC + 2U)
#define EDR_OFF_SUBSYSTEM_ID (EDR_OFF_VER_SEV + 1U)
#define EDR_OFF_EVENT_CODE (EDR_OFF_SUBSYSTEM_ID + 1U)
#define EDR_OFF_SEQ_NUM (EDR_OFF_EVENT_CODE + 2U)
#define EDR_OFF_TIMESTAMP_MS (EDR_OFF_SEQ_NUM + 4U)
#define EDR_OFF_PAYLOAD (EDR_OFF_TIMESTAMP_MS + 4U)
#define EDR_OFF_CRC16 (EDR_OFF_PAYLOAD + EDR_PAYLOAD_SIZE)
#define EDR_NIBBLE_MASK 0x0FU

_Static_assert(EDR_OFF_CRC16 == 22U, "EDR_OFF_CRC16 must be 22");
_Static_assert(EDR_OFF_CRC16 + 2U == EDR_FRAME_SIZE, "Frame offsets must match EDR_FRAME_SIZE");

static void write_u16_le(uint8_t *dst, const uint16_t value) {
    dst[0] = (uint8_t)((uint32_t)value & 0xFFU);
    dst[1] = (uint8_t)(((uint32_t)value >> 8U) & 0xFFU);
}

static uint16_t read_u16_le(const uint8_t *src) {
    return (uint16_t)((uint32_t)src[0] | ((uint32_t)src[1] << 8U));
}

static void write_u32_le(uint8_t *dst, const uint32_t value) {
    dst[0] = (uint8_t)(value & 0xFFU);
    dst[1] = (uint8_t)((value >> 8U) & 0xFFU);
    dst[2] = (uint8_t)((value >> 16U) & 0xFFU);
    dst[3] = (uint8_t)((value >> 24U) & 0xFFU);
}

static uint32_t read_u32_le(const uint8_t *src) {
    return (uint32_t)src[0] | ((uint32_t)src[1] << 8U) | ((uint32_t)src[2] << 16U) | ((uint32_t)src[3] << 24U);
}

static uint8_t pack_ver_sev(const uint8_t version, const uint8_t severity) {
    return (uint8_t)((((uint32_t)version & EDR_NIBBLE_MASK) << 4U) | ((uint32_t)severity & EDR_NIBBLE_MASK));
}

static void unpack_ver_sev(const uint8_t ver_sev, uint8_t *out_version, uint8_t *out_severity) {
    *out_version = (uint8_t)((uint32_t)ver_sev >> 4U);
    *out_severity = (uint8_t)((uint32_t)ver_sev & EDR_NIBBLE_MASK);
}

bool edr_codec_is_blank(const uint8_t raw[EDR_FRAME_SIZE]) {
    if (raw == NULL) {
        return false;
    }

    for (size_t i = 0U; i < EDR_FRAME_SIZE; i += 1U) {
        if (raw[i] != EDR_BLANK_BYTE) {
            return false;
        }
    }

    return true;
}

edr_status_t edr_codec_encode(const edr_frame_t *frame, uint8_t out_raw[EDR_FRAME_SIZE]) {
    if (frame == NULL || out_raw == NULL) {
        return EDR_ERR_NULL_PTR;
    }

    if (frame->version != EDR_FORMAT_VERSION) {
        return EDR_ERR_INVALID_ARG;
    }
    if ((uint32_t)frame->severity > (uint32_t)EDR_SEV_CRIT) {
        return EDR_ERR_INVALID_ARG;
    }
    if (frame->seq_num == 0U) {
        return EDR_ERR_INVALID_ARG;
    }

    write_u16_le(&out_raw[EDR_OFF_MAGIC], EDR_MAGIC);
    out_raw[EDR_OFF_VER_SEV] = pack_ver_sev(frame->version, (uint8_t)frame->severity);
    out_raw[EDR_OFF_SUBSYSTEM_ID] = frame->subsystem_id;
    write_u16_le(&out_raw[EDR_OFF_EVENT_CODE], frame->event_code);
    write_u32_le(&out_raw[EDR_OFF_SEQ_NUM], frame->seq_num);
    write_u32_le(&out_raw[EDR_OFF_TIMESTAMP_MS], frame->timestamp_ms);
    for (size_t i = 0U; i < EDR_PAYLOAD_SIZE; i += 1U) {
        out_raw[EDR_OFF_PAYLOAD + i] = frame->payload[i];
    }
    write_u16_le(&out_raw[EDR_OFF_CRC16], edr_crc16(out_raw, EDR_OFF_CRC16));

    return EDR_OK;
}

edr_status_t edr_codec_decode(const uint8_t raw[EDR_FRAME_SIZE], edr_frame_t *out_frame) {
    if (raw == NULL || out_frame == NULL) {
        return EDR_ERR_NULL_PTR;
    }

    uint8_t version = 0U;
    uint8_t raw_severity = 0U;
    unpack_ver_sev(raw[EDR_OFF_VER_SEV], &version, &raw_severity);
    const uint16_t magic = read_u16_le(&raw[EDR_OFF_MAGIC]);
    const uint16_t event_code = read_u16_le(&raw[EDR_OFF_EVENT_CODE]);
    const uint16_t stored_crc = read_u16_le(&raw[EDR_OFF_CRC16]);
    const uint32_t seq_num = read_u32_le(&raw[EDR_OFF_SEQ_NUM]);
    const uint32_t timestamp_ms = read_u32_le(&raw[EDR_OFF_TIMESTAMP_MS]);

    if (magic != EDR_MAGIC) {
        return EDR_ERR_CORRUPT;
    }
    if (version != EDR_FORMAT_VERSION) {
        return EDR_ERR_CORRUPT;
    }
    if (raw_severity > (uint8_t)EDR_SEV_CRIT) {
        return EDR_ERR_CORRUPT;
    }
    if (seq_num == 0U) {
        return EDR_ERR_CORRUPT;
    }
    if (edr_crc16(raw, EDR_OFF_CRC16) != stored_crc) {
        return EDR_ERR_CORRUPT;
    }

    out_frame->version = version;
    out_frame->severity = (edr_severity_t)raw_severity;
    out_frame->subsystem_id = raw[EDR_OFF_SUBSYSTEM_ID];
    out_frame->event_code = event_code;
    out_frame->seq_num = seq_num;
    out_frame->timestamp_ms = timestamp_ms;
    for (size_t i = 0U; i < EDR_PAYLOAD_SIZE; i += 1U) {
        out_frame->payload[i] = raw[EDR_OFF_PAYLOAD + i];
    }
    out_frame->crc16 = stored_crc;

    return EDR_OK;
}
