#ifndef EDR_CORE_EDR_CRC_H
#define EDR_CORE_EDR_CRC_H

#include <stddef.h>
#include <stdint.h>

uint16_t edr_crc16(const uint8_t *data, size_t len);

#endif //EDR_CORE_EDR_CRC_H
