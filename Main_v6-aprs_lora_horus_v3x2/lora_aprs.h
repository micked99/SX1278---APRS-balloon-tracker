#ifndef LORA_APRS_H_
#define LORA_APRS_H_
#include <stdint.h>
#include <SX127XLT.h>

// Builds and transmits one LoRa-APRS packet:  <0xFF 0x01 + TNC2 text  (no AX.25 framing)
// buf is used as scratch space for the packet. Returns true if the radio reported TX done.
bool lora_aprs_send(SX127XLT *radio, uint8_t *buf, uint8_t buf_size,
                    const char *latitude, const char *longitude, const char *comment);

#endif /* LORA_APRS_H_ */
