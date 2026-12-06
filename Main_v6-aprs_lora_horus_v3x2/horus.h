#ifndef HORUS_H_
#define HORUS_H_
/*
 * Horus Binary V2 (32 byte packet) - 4FSK transmitter helpers.
 * Packet layout, Golay(23,12) FEC, interleaver and scrambler follow
 * projecthorus/horusdemodlib (horus_l2.c). No lookup tables, small RAM.
 */
#include <stdint.h>
#include <SX127XLT.h>

#define HORUS_V2_PACKET_LEN     32
#define HORUS_V2_PREAMBLE_LEN   4
#define HORUS_V2_UW_LEN         2
#define HORUS_V2_PARITY_LEN     31      // 22 Golay codewords * 11 bits = 242 bits
#define HORUS_V2_PAYLOAD_OFFSET (HORUS_V2_PREAMBLE_LEN + HORUS_V2_UW_LEN)
#define HORUS_V2_FRAME_LEN      (HORUS_V2_PAYLOAD_OFFSET + HORUS_V2_PACKET_LEN + HORUS_V2_PARITY_LEN)   // 69

struct horus_v2_packet
{
  uint16_t payload_id;
  uint16_t counter;
  uint8_t  hours;
  uint8_t  minutes;
  uint8_t  seconds;
  float    latitude;
  float    longitude;
  uint16_t altitude;      // metres
  uint8_t  speed;         // km/h
  uint8_t  sats;
  int8_t   temperature;   // degC
  uint8_t  battery;       // 0..255 = 0..5.0 V
  uint8_t  custom[9];
  uint16_t checksum;      // CRC16-CCITT over the first 30 bytes
} __attribute__((packed));

// CRC16-CCITT (init 0xFFFF, poly 0x1021) as used by Horus
uint16_t horus_crc16(const uint8_t *data, uint8_t length);

// frame must hold HORUS_V2_FRAME_LEN bytes and already contain the 32 byte packet at
// frame + HORUS_V2_PAYLOAD_OFFSET (checksum filled in). Adds preamble, unique word, Golay parity,
// interleaves and scrambles in place. Returns the frame length.
uint8_t horus_v2_encode_frame(uint8_t *frame);

// 4FSK-modulate the frame with an SX1278 (direct mode, frequency hopping via the FRF registers)
void horus_v2_transmit(SX127XLT *radio, const uint8_t *frame, uint8_t length);

// ---- Horus Binary V3 (ASN.1 UPER, 32 or 48 byte frame, CRC16 at the start) ----
#define HORUS_V3_MAX_PACKET_LEN  48
#define HORUS_V3_MAX_FRAME_LEN   (HORUS_V2_PAYLOAD_OFFSET + 48 + 44)    // 98

struct horus_v3_data
{
  const char *callsign;          // 1..15 chars of - / 0-9 A-Z a-z
  uint16_t    sequence;
  int32_t     time_of_day;       // seconds since 00:00 UTC, -1 = unknown
  int32_t     latitude_e5;       // degrees * 100000
  int32_t     longitude_e5;
  int32_t     altitude_m;        // -1000 = unknown
  bool        has_speed;   uint16_t speed_kmh;
  bool        has_sats;    uint8_t  sats;
  bool        has_ascent;  int32_t  ascent_cms;      // cm/s
  bool        has_temp;    int16_t  temp_x10;        // 0.1 degC (internal sensor)
  bool        has_battery; uint16_t battery_mv;
};

// Builds the complete frame (preamble + unique word + UPER packet with CRC + Golay parity, interleaved, scrambled).
// frame must hold HORUS_V3_MAX_FRAME_LEN bytes. Returns the frame length, 0 on error.
uint8_t horus_v3_encode_frame(uint8_t *frame, const horus_v3_data *d);

// housekeeping values from the ATmega328: supply voltage in mV and (uncalibrated) die temperature in degC
uint16_t horus_read_vcc_mv(void);
int8_t   horus_read_temperature(void);
int16_t  horus_read_temperature_x10(void);   // 0.1 degC

#endif /* HORUS_H_ */
