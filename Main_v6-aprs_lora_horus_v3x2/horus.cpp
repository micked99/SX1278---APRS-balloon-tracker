#include <Arduino.h>
#include <avr/io.h>
#include <string.h>
#include "config.h"
#include "horus.h"

#define HORUS_PREAMBLE_BYTE  0xE4      // 11 10 01 00 -> tones 3,2,1,0 helps the modem to lock
#define HORUS_STEP_HZ        61.03515625

// ---------------------------------------------------------------------------------------------
//  CRC16-CCITT
// ---------------------------------------------------------------------------------------------
uint16_t horus_crc16(const uint8_t *data, uint8_t length)
{
  uint16_t crc = 0xFFFF;
  uint8_t x;
  while (length--)
  {
    x = (crc >> 8) ^ *data++;
    x ^= x >> 4;
    crc = (crc << 8) ^ ((uint16_t)x << 12) ^ ((uint16_t)x << 5) ^ (uint16_t)x;
  }
  return crc;
}

// ---------------------------------------------------------------------------------------------
//  Golay (23,12): parity bits by polynomial division (no tables)
// ---------------------------------------------------------------------------------------------
static uint16_t golay23_syndrome(uint32_t c)
{
  for (int8_t x = 11; x >= 0; x--)
  {
    if (c & ((uint32_t)(1UL << 11) << x))
      c ^= (uint32_t)0xC75UL << x;
  }
  return (uint16_t)c;
}

// ---------------------------------------------------------------------------------------------
//  Frame builder
// ---------------------------------------------------------------------------------------------
// ---------------------------------------------------------------------------------------------
//  Layer 2: frame builder. The payload (payload_len bytes) must already sit at frame + 6.
//  Adds preamble, unique word, Golay parity, then interleaves and scrambles in place.
// ---------------------------------------------------------------------------------------------
static uint16_t next_prime(uint16_t x)
{
  for (;;)
  {
    x++;
    bool prime = true;
    for (uint16_t i = 2; i < x; i++) if ((x % i) == 0) { prime = false; break; }
    if (prime) return x;
  }
}

static uint8_t l2_encode_frame(uint8_t *frame, uint8_t payload_len)
{
  uint8_t *pay = frame + HORUS_V2_PAYLOAD_OFFSET;
  uint8_t *par = pay + payload_len;
  uint8_t i;

  for (i = 0; i < HORUS_V2_PREAMBLE_LEN; i++) frame[i] = HORUS_PREAMBLE_BYTE;
  frame[HORUS_V2_PREAMBLE_LEN]     = '$';
  frame[HORUS_V2_PREAMBLE_LEN + 1] = '$';

  // Golay parity: full 12 bit words, plus a final shorter word if the length is not a multiple of 12 bits
  const uint16_t total_bits = (uint16_t)payload_len * 8;
  const uint8_t  nwords = (total_bits + 11) / 12;
  const uint8_t  parity_len = ((uint16_t)nwords * 11 + 7) / 8;
  memset(par, 0, parity_len);
  uint16_t pbit = 0;
  for (uint8_t w = 0; w < nwords; w++)
  {
    uint8_t nbits = (w < nwords - 1) ? 12 : (total_bits - 12 * (nwords - 1));
    uint16_t word = 0;
    for (i = 0; i < nbits; i++)
    {
      uint16_t bi = (uint16_t)w * 12 + i;
      word = (word << 1) | ((pay[bi >> 3] >> (7 - (bi & 7))) & 1);
    }
    uint16_t parity = (nbits == 12) ? golay23_syndrome((uint32_t)word << 11)
                                    : golay23_syndrome((uint32_t)word << 12);   // same convention as horus_l2.c
    for (i = 0; i < 11; i++)
    {
      if ((parity >> (10 - i)) & 1) par[pbit >> 3] |= (0x80 >> (pbit & 7));
      pbit++;
    }
  }

  // interleave + scramble payload and parity (bit order inside bytes is LSB first)
  const uint8_t  nbytes = payload_len + parity_len;
  const uint16_t nbits = (uint16_t)nbytes * 8;
  uint16_t b = (nbytes == 63) ? 389 : next_prime((uint16_t)(((uint32_t)nbits * 100UL) / 162UL));
  uint8_t tmp[HORUS_V3_MAX_PACKET_LEN + 44];
  memset(tmp, 0, nbytes);
  uint16_t j = 0;
  for (uint16_t n = 0; n < nbits; n++)
  {
    if ((pay[n >> 3] >> (n & 7)) & 1) tmp[j >> 3] |= (1 << (j & 7));
    j += b;
    if (j >= nbits) j -= nbits;
  }
  memcpy(pay, tmp, nbytes);

  uint16_t scr = 0x4A80;
  for (uint16_t n = 0; n < nbits; n++)
  {
    uint8_t out = ((scr >> 1) ^ scr) & 1;
    if (out) pay[n >> 3] ^= (1 << (n & 7));
    scr >>= 1;
    scr |= (uint16_t)out << 14;
  }

  return HORUS_V2_PAYLOAD_OFFSET + nbytes;
}

uint8_t horus_v2_encode_frame(uint8_t *frame)
{
  return l2_encode_frame(frame, HORUS_V2_PACKET_LEN);
}

// ---------------------------------------------------------------------------------------------
//  Horus Binary V3: minimal ASN.1 UPER encoder for the Telemetry type (HorusBinaryV3.asn1)
//  Only the fields in horus_v3_data are used, everything else is sent as "absent".
// ---------------------------------------------------------------------------------------------
static void put_bits(uint8_t *buf, uint16_t *pos, uint32_t value, uint8_t nbits)
{
  while (nbits--)
  {
    if ((value >> nbits) & 1) buf[*pos >> 3] |= (0x80 >> (*pos & 7));
    (*pos)++;
  }
}

static int32_t clampl(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

static int8_t callsign_index(char c)      // position in the sorted permitted alphabet "-/0-9A-Za-z" (64 chars)
{
  if (c == '-') return 0;
  if (c == '/') return 1;
  if (c >= '0' && c <= '9') return 2 + (c - '0');
  if (c >= 'A' && c <= 'Z') return 12 + (c - 'A');
  if (c >= 'a' && c <= 'z') return 38 + (c - 'a');
  return -1;
}

uint8_t horus_v3_encode_frame(uint8_t *frame, const horus_v3_data *d)
{
  uint8_t *pay = frame + HORUS_V2_PAYLOAD_OFFSET;        // [0..1] = CRC16, [2..] = UPER data
  uint8_t *up = pay + 2;
  memset(pay, 0, HORUS_V3_MAX_PACKET_LEN);               // zero padding
  uint16_t pos = 0;

  uint8_t len = 0;
  while (d->callsign[len]) len++;
  if (len < 1 || len > 15) return 0;

  put_bits(up, &pos, 0, 1);                              // extension marker: no extension fields
  // presence bits: extraSensors, velocity, sats, ascentRate, pressure, temperature, humidity, milliVolts, counts, powerSave, customData
  put_bits(up, &pos, 0, 1);
  put_bits(up, &pos, d->has_speed, 1);
  put_bits(up, &pos, d->has_sats, 1);
  put_bits(up, &pos, d->has_ascent, 1);
  put_bits(up, &pos, 0, 1);
  put_bits(up, &pos, d->has_temp, 1);
  put_bits(up, &pos, 0, 1);
  put_bits(up, &pos, d->has_battery, 1);
  put_bits(up, &pos, 0, 3);                              // counts, powerSave, customData

  put_bits(up, &pos, len - 1, 4);                        // payloadCallsign: SIZE(1..15), 6 bits per character
  for (uint8_t i = 0; i < len; i++)
  {
    int8_t idx = callsign_index(d->callsign[i]);
    if (idx < 0) return 0;
    put_bits(up, &pos, idx, 6);
  }
  put_bits(up, &pos, d->sequence, 16);
  put_bits(up, &pos, (uint32_t)(clampl(d->time_of_day, -1, 86400) + 1), 17);
  put_bits(up, &pos, (uint32_t)(clampl(d->latitude_e5, -9000000, 9000000) + 9000000L), 25);
  put_bits(up, &pos, (uint32_t)(clampl(d->longitude_e5, -18000000, 18000000) + 18000000L), 26);
  put_bits(up, &pos, (uint32_t)(clampl(d->altitude_m, -1000, 50000) + 1000), 16);

  if (d->has_speed)  put_bits(up, &pos, clampl(d->speed_kmh, 0, 512), 10);
  if (d->has_sats)   put_bits(up, &pos, clampl(d->sats, 0, 31), 5);
  if (d->has_ascent) put_bits(up, &pos, (uint32_t)(clampl(d->ascent_cms, -32767, 32767) + 32767L), 16);
  if (d->has_temp)
  {
    put_bits(up, &pos, 0x8, 4);                          // TemperatureSensors: only "internal" present
    put_bits(up, &pos, (uint32_t)(clampl(d->temp_x10, -1023, 1023) + 1023), 11);
  }
  if (d->has_battery)
  {
    put_bits(up, &pos, 0x8, 4);                          // MilliVoltSensors: only "battery" present
    put_bits(up, &pos, clampl(d->battery_mv, 0, 16383), 14);
  }

  uint8_t uper_len = (pos + 7) / 8;
  uint8_t packet_len = (uper_len <= 30) ? 32 : ((uper_len <= 46) ? 48 : 0);
  if (!packet_len) return 0;

  uint16_t crc = horus_crc16(pay + 2, packet_len - 2);   // CRC over everything after the CRC field, padding included
  pay[0] = crc & 0xFF;
  pay[1] = crc >> 8;

  return l2_encode_frame(frame, packet_len);
}

// ---------------------------------------------------------------------------------------------
//  4FSK modulator: carrier in SX1278 direct (continuous) mode, tone = FRF + symbol * spacing
// ---------------------------------------------------------------------------------------------
static inline void set_tone(SX127XLT *radio, uint32_t frf)
{
  radio->setRfFrequencyDirect((uint8_t)(frf >> 16), (uint8_t)(frf >> 8), (uint8_t)frf);
}

void horus_v2_transmit(SX127XLT *radio, const uint8_t *frame, uint8_t length)
{
  const uint32_t symbol_us = 1000000UL / horus_baud;

  radio->resetDevice();
  radio->writeRegister(0x4B, 0x10);                                    // TCXO input of the 1278
  radio->setupDirect(horus_frequency_hz, horus_frequency_correction);  // carrier, deviation 0

  uint8_t fr[3];
  radio->getRfFrequencyRegisters(fr);
  uint32_t base = ((uint32_t)fr[0] << 16) | ((uint32_t)fr[1] << 8) | fr[2];

  radio->writeRegister(REG_PLLHOP, 0xAD);                              // fast hop mode: needed for fast frequency changes
  radio->setTxParams(horus_tx_power, RADIO_RAMP_DEFAULT);

  set_tone(radio, base + (uint32_t)((frame[0] >> 6) & 3) * horus_tone_spacing_steps);   // first tone before carrier on
  radio->setTXDirect();

  uint32_t next = micros();
  for (uint8_t i = 0; i < length; i++)
  {
    uint8_t byte = frame[i];
    for (int8_t s = 6; s >= 0; s -= 2)                                 // 4 symbols per byte, MSB first
    {
      set_tone(radio, base + (uint32_t)((byte >> s) & 3) * horus_tone_spacing_steps);
      next += symbol_us;
      while ((int32_t)(micros() - next) < 0) { }
    }
  }

  radio->resetDevice();                                                // carrier off
}

// ---------------------------------------------------------------------------------------------
//  ATmega328 housekeeping
// ---------------------------------------------------------------------------------------------
uint16_t horus_read_vcc_mv(void)
{
  ADMUX = _BV(REFS0) | _BV(MUX3) | _BV(MUX2) | _BV(MUX1);   // AVcc as reference, measure the 1.1 V bandgap
  delay(3);
  ADCSRA |= _BV(ADSC);
  while (bit_is_set(ADCSRA, ADSC)) { }
  uint16_t adc = ADC;
  if (adc == 0) return 0;
  return (uint16_t)(1125300UL / adc);
}

int16_t horus_read_temperature_x10(void)
{
  ADMUX = _BV(REFS1) | _BV(REFS0) | _BV(MUX3);              // internal 1.1 V reference, temperature sensor
  delay(3);
  ADCSRA |= _BV(ADSC);
  while (bit_is_set(ADCSRA, ADSC)) { }                       // throw the first conversion away
  ADCSRA |= _BV(ADSC);
  while (bit_is_set(ADCSRA, ADSC)) { }
  int16_t adc = ADC;
  // datasheet typical: 314 LSB at 25 degC, about 1.06 LSB per degC - uncalibrated, +-10 degC
  int32_t t = 250 + ((int32_t)(adc - 314) * 1000) / 106 + (int32_t)horus_temperature_offset * 10;
  if (t > 1023) t = 1023;
  if (t < -1023) t = -1023;
  return (int16_t)t;
}

int8_t horus_read_temperature(void)
{
  int16_t t = horus_read_temperature_x10();
  return (int8_t)(t / 10);
}
