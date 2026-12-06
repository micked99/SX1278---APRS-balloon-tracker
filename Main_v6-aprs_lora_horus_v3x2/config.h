#ifndef CONFIG_H_
#define CONFIG_H_


/*
 * aprs config
 */

 
 
  #define aprs_source_callsign "SA6BSS"
  #define aprs_source_ssid 10
  
  #define aprs_destination_callsign "APMON"
  #define aprs_digipeater "WIDE0"
  #define aprs_digipeater2 "WIDE2"
  #define aprs_digipeater_ssid 0
  #define aprs_symbol_overlay '/'
  #define aprs_symbol 'O'
  
  #define aprs_packet_delay 120      // aprs packet delay in seconds
 
  #define aprs_frequency_default     144.800  // aprs frequency default in MHz
  #define aprs_frequency_region1     144.800  // aprs frequency region1 in MHz
  #define aprs_frequency_region2     144.390  // aprs frequency region2 in MHz
  #define aprs_frequency_china       144.640  // aprs frequency china in MHz
  #define aprs_frequency_japan       144.660  // aprs frequency japan in MHz
  #define aprs_frequency_thailand    145.525  // aprs frequency thailand in MHz
  #define aprs_frequency_newzealand  144.575  // aprs frequency newzealand in MHz
  #define aprs_frequency_australia   145.175  // aprs frequency australia in MHz
  #define aprs_frequency_uk          433.500  // aprs frequency uk ism band in MHz
  #define aprs_frequency_brazil      145.570  // aprs frequency brazil in MHz
 
  #define additional_aprs_comment ":)" // Additional comment


/*
 * radio  config
 */
  #define sx1278_frequency_correction 0 // frequency offset in Hz // 10ppm xo 300hz low, cold will make the freq climb
  //#define sx1278_frequency_correction -82650 // frequency offset in Hz // 144.770Mhz
  //#define sx1278_frequency_correction -52650 // frequency offset in Hz // 10ppm xo
  #define sx1278_deviation 0x32  // 48-20Khz // default 32-15Khz  // 16-10Khz // 
  #define sx1278_radio_pwm_pin 6

/*
 * LoRa-APRS config (extra transmission, sent in the pause between the two AFSK bursts)
 * Standard LoRa-APRS: SF12 / BW125 / CR4:5 / sync word 0x12 / preamble 8 / CRC on
 * Frequencies:  433.775 MHz EU/world  |  434.855 MHz Poland (SF9, CR4:7)  |  439.9125 MHz UK
 */
  #define enable_lora_aprs                          // comment out to disable LoRa-APRS
  #define lora_frequency_hz           433775000UL   // LoRa-APRS frequency in Hz
  #define lora_frequency_correction   0             // frequency offset in Hz
  #define lora_spreading_factor       LORA_SF12
  #define lora_bandwidth              LORA_BW_125
  #define lora_coding_rate            LORA_CR_4_5
  #define lora_tx_power               17            // dBm (same PA path as the AFSK code uses)
  #define lora_destination_callsign   "APLRT1"      // tocall used by LoRa-APRS trackers
  #define lora_path                   ""            // digipeater path, "" = none // "WIDE1-1" 

/*
 * Horus Binary 4FSK config (V3, or V2) - also sent in the AFSK pause
 */
  // Horus Binary: enable ONE of V3 (recommended, no payload ID needed) or V2 (deprecated, needs a Horus payload ID)
  #define enable_horus_v3
  //#define enable_horus_v2
  #define horus_v3_callsign           "SA6BSS-H"    // V3 payload callsign, 1..15 chars of - / 0-9 A-Z a-z
  #define horus_frequency_hz          434200000UL   // check the Horus frequency plan for your area
  #define horus_frequency_correction  0             // frequency offset in Hz
  #define horus_payload_id            256           // V2 only: 256 = 4FSKTEST-V2, TEST ONLY - request your own ID!
  #define horus_baud                  100           // symbols per second
  #define horus_tone_spacing_steps    4             // tone spacing in SX1278 steps of 61.035 Hz (4 = 244 Hz)
  #define horus_tx_power              14            // dBm
  #define horus_repeat_count          2             // Horus transmissions back to back (same frame)
  #define horus_repeat_delay_ms       2000          // pause between them
  #define horus_temperature_offset    0             // degC added to the (uncalibrated) ATmega328 temperature
/*
 * gps  config
 */
  #define gps_baud_rate 9600 
  #define gps_timeout 1      // gps timeout in sec
  /*
 * serial  config
 */
  // #define enable_serial_debug
  #define serial_baud_rate 9600
  #endif /* CONFIG_H_ */
