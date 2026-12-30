#ifndef EDR_CORE_EDR_CODEC_H
#define EDR_CORE_EDR_CODEC_H

#include <stdbool.h>
#include <stdint.h>

#include "edr/edr_types.h"

bool edr_codec_is_blank(const uint8_t raw[EDR_FRAME_SIZE]);

edr_status_t edr_codec_encode(const edr_frame_t *frame, uint8_t out_raw[EDR_FRAME_SIZE]);

edr_status_t edr_codec_decode(const uint8_t raw[EDR_FRAME_SIZE], edr_frame_t *out_frame);

#endif //EDR_CORE_EDR_CODEC_H
