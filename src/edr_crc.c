#include "edr_crc.h"

#define EDR_CRC16_INIT 0xFFFFU
#define EDR_CRC16_POLY 0x1021U
#define EDR_CRC16_MSB_MASK 0x8000U

uint16_t edr_crc16(const uint8_t *data, const size_t len) {
    uint16_t crc = EDR_CRC16_INIT;

    if (data == NULL || len == 0U) {
        return crc;
    }

    for (size_t i = 0U; i < len; i += 1U) {
        crc = (uint16_t)((uint32_t)crc ^ ((uint32_t)data[i] << 8U));

        for (uint32_t bit = 0U; bit < 8U; bit += 1U) {
            if (((uint32_t)crc & EDR_CRC16_MSB_MASK) != 0U) {
                crc = (uint16_t)(((uint32_t)crc << 1U) ^ EDR_CRC16_POLY);
            } else {
                crc = (uint16_t)((uint32_t)crc << 1U);
            }
        }
    }

    return crc;
}
