#include <Arduino.h>
#include <stdio.h>
#include "config.h"
#include "lora_aprs.h"

bool lora_aprs_send(SX127XLT *radio, uint8_t *buf, uint8_t buf_size,
                    const char *latitude, const char *longitude, const char *comment)
{
  // LoRa-APRS header
  buf[0] = '<';
  buf[1] = 0xFF;
  buf[2] = 0x01;

  // TNC2 text:  CALL-SSID>TOCALL[,PATH]:!lat<table>lon<symbol>comment
  char ssid[5] = "";
  if (aprs_source_ssid) snprintf(ssid, sizeof(ssid), "-%d", aprs_source_ssid);
  const char *path = lora_path;

  int n = snprintf((char *)buf + 3, buf_size - 3, "%s%s>%s%s%s:!%s%c%s%c%s",
                   aprs_source_callsign, ssid, lora_destination_callsign,
                   path[0] ? "," : "", path,
                   latitude, aprs_symbol_overlay, longitude, aprs_symbol, comment);
  if (n <= 0) return false;
  uint8_t len = (n > buf_size - 4) ? (buf_size - 1) : (uint8_t)(n + 3);

  radio->resetDevice();
  radio->writeRegister(0x4B, 0x10);                                  // TCXO input of the 1278
  radio->setupLoRa(lora_frequency_hz, lora_frequency_correction,
                   lora_spreading_factor, lora_bandwidth, lora_coding_rate, LDRO_AUTO);
  uint8_t sent = radio->transmit(buf, len, 10000, lora_tx_power, WAIT_TX);   // 10 s timeout, SF12 needs ~3 s
  radio->resetDevice();                                              // radio off
  return sent != 0;
}
