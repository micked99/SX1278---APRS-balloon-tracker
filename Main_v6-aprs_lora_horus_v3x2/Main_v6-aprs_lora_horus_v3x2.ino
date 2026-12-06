//---BSS---
#include "config.h"
#include "aprs.h"
#include "gps.h"
#include "geofence.h"
#include "lora_aprs.h"
#include "horus.h"
#include <avr/power.h>
#include <AltSoftSerial.h>

AltSoftSerial mySerial;
aprs aprs_module;
gps gps_module;
geofence geofence_module;
float gps_latitude;
float gps_longitude;
float gps_altitude;
int gps_satellites;
int gps_speed;
String gps_latitude_DMH;
String gps_longitude_DMH;
int mcu_input_voltage;
int solar_input_voltage;
float ref_millis = float(aprs_packet_delay) * -1000;
int aprs_packet_counter = 1;
int gps_hour, gps_minute, gps_second;
String aprs_comment;

// one buffer shared by LoRa-APRS and Horus (they never transmit at the same time)
#define RADIO_BUFFER_SIZE 100
#if defined(enable_horus_v2) && defined(enable_horus_v3)
  #error Enable only one of enable_horus_v2 / enable_horus_v3
#endif
#if defined(enable_horus_v3) && (HORUS_V3_MAX_FRAME_LEN > RADIO_BUFFER_SIZE)
  #error RADIO_BUFFER_SIZE too small for Horus V3
#endif
#if defined(enable_horus_v2) && (HORUS_V2_FRAME_LEN > RADIO_BUFFER_SIZE)
  #error RADIO_BUFFER_SIZE too small for Horus V2
#endif
uint8_t radio_buffer[RADIO_BUFFER_SIZE];

void setup()
{
  pinMode(A1, OUTPUT); //GPS on
  pinMode(A2, OUTPUT);
  pinMode(A3, OUTPUT);
  pinMode(A4, OUTPUT);
  pinMode(A5, OUTPUT);
  digitalWrite(A1, HIGH);
  digitalWrite(A2, HIGH);
  digitalWrite(A3, HIGH);
  digitalWrite(A4, HIGH);
  digitalWrite(A5, HIGH);

  //clock_prescale_set(clock_div_2);

  // pinMode(7, OUTPUT); digitalWrite(7, LOW);delay (10);digitalWrite(7, HIGH); // resets sx1278
  // pinMode(A0, OUTPUT); digitalWrite(A0, HIGH);  // Make sure the GPS is on

   mySerial.begin(9600);
   delay(1200); mySerial.println("$PCAS04,1*18\r\n");    // Sets ATGM336 to GPS only
   mySerial.end;

  // turn serial debug on or off
  #ifdef enable_serial_debug
    Serial.begin(serial_baud_rate);
    #define DEBUG_PRINT(x)  Serial.print (x)
    #define DEBUG_PRINTLN(x)  Serial.println (x)
  #else
    #define DEBUG_PRINT(x)
    #define DEBUG_PRINTLN(x)
  #endif
  
  aprs_module.begin();  // begin sx1278 spi connection
  gps_module.m_pgps_serial->begin(gps_baud_rate);  // set serial baud of gps module
 }

void loop()
{
  while (gps_module.m_pgps_serial->available())
  {
    // read gnss position data
    if (gps_module.m_pgps_device->encode(gps_module.m_pgps_serial->read())) 
    {
      // valid gnss position-fix
      if (gps_module.m_pgps_device->location.isValid())
      {
       // DEBUG_PRINTLN(millis() - ref_millis);
        
        // no packet data rate limitation - send aprs paket
        if((millis() - ref_millis) > float(aprs_packet_delay) * 1000) 
        {
          send_aprs_packet();
          ref_millis = millis();
        }     
      }
        // no packet data rate limitation
     else 
      {
      //  DEBUG_PRINTLN("INVALID");
        
        // send aprs packet after gps timeout
        if(millis() >= float(gps_timeout) * 1000)
        {
         // DEBUG_PRINTLN(millis() - ref_millis);
        
          if((millis() - ref_millis) > float(aprs_packet_delay) * 1000)
          {
            send_aprs_packet();
           
            ref_millis = millis();
          }  
        }
      }
    }
  }
}


#if defined(enable_horus_v2) || defined(enable_horus_v3)
// send the (already encoded) Horus frame horus_repeat_count times with a pause in between
void horus_send_repeated(uint8_t len)
{
  for (uint8_t i = 0; i < horus_repeat_count; i++)
  {
    if (i) delay(horus_repeat_delay_ms);
    horus_v2_transmit(aprs_module.m_pSX1278, radio_buffer, len);
  }
}
#endif

// Called from aprs::send() during the pause between the two AFSK bursts
void extra_modes_hook()
{
  #ifdef enable_lora_aprs
    lora_aprs_send(aprs_module.m_pSX1278, radio_buffer, RADIO_BUFFER_SIZE,
                   gps_latitude_DMH.c_str(), gps_longitude_DMH.c_str(), aprs_comment.c_str());
  #endif

  #ifdef enable_horus_v3
  {
    static long last_alt = 0;
    static unsigned long last_ms = 0;
    static bool have_last = false;

    horus_v3_data d;
    d.callsign     = horus_v3_callsign;
    d.sequence     = (uint16_t)aprs_packet_counter;
    d.time_of_day  = (long)gps_hour * 3600L + (long)gps_minute * 60L + gps_second;
    d.latitude_e5  = (long)(gps_latitude * 100000.0);
    d.longitude_e5 = (long)(gps_longitude * 100000.0);
    d.altitude_m   = (long)gps_altitude;
    d.has_speed    = true;  d.speed_kmh = gps_speed < 0 ? 0 : gps_speed;
    d.has_sats     = true;  d.sats = gps_satellites > 31 ? 31 : gps_satellites;
    d.has_temp     = true;  d.temp_x10 = horus_read_temperature_x10();
    d.has_battery  = true;  d.battery_mv = horus_read_vcc_mv();
    // ascent rate from the altitude change since the previous cycle
    unsigned long now = millis();
    d.has_ascent   = have_last && (now - last_ms) > 1000UL;
    d.ascent_cms   = d.has_ascent ? ((d.altitude_m - last_alt) * 100000L) / (long)(now - last_ms) : 0;
    last_alt = d.altitude_m; last_ms = now; have_last = true;

    uint8_t len = horus_v3_encode_frame(radio_buffer, &d);
    if (len) horus_send_repeated(len);
  }
  #endif

  #ifdef enable_horus_v2
  {
    horus_v2_packet *pkt = (horus_v2_packet *)(radio_buffer + HORUS_V2_PAYLOAD_OFFSET);
    long alt = (long)gps_altitude;
    if (alt < 0) alt = 0;
    if (alt > 65535L) alt = 65535L;
    int spd = (gps_speed > 255) ? 255 : gps_speed;
    int sats = (gps_satellites > 255) ? 255 : gps_satellites;

    pkt->payload_id  = horus_payload_id;
    pkt->counter     = (uint16_t)aprs_packet_counter;
    pkt->hours       = gps_hour;
    pkt->minutes     = gps_minute;
    pkt->seconds     = gps_second;
    pkt->latitude    = gps_latitude;
    pkt->longitude   = gps_longitude;
    pkt->altitude    = (uint16_t)alt;
    pkt->speed       = (uint8_t)spd;
    pkt->sats        = (uint8_t)sats;
    pkt->temperature = horus_read_temperature();
    pkt->battery     = (uint8_t)(((uint32_t)horus_read_vcc_mv() * 255UL) / 5000UL);   // 0..5 V in 255 steps
    memset(pkt->custom, 0, sizeof(pkt->custom));
    pkt->checksum    = horus_crc16((const uint8_t *)pkt, HORUS_V2_PACKET_LEN - 2);

    uint8_t len = horus_v2_encode_frame(radio_buffer);
    horus_send_repeated(len);
  }
  #endif
}

void send_aprs_packet()
{

  // get gps location,altitude and satellite data
  gps_latitude = gps_module.m_pgps_device->location.lat();
  gps_longitude = gps_module.m_pgps_device->location.lng();
  gps_altitude = gps_module.m_pgps_device->altitude.meters();
  gps_satellites = gps_module.m_pgps_device->satellites.value();
  gps_speed = int (gps_module.m_pgps_device->speed.kmph());
  gps_hour = gps_module.m_pgps_device->time.hour();
  gps_minute = gps_module.m_pgps_device->time.minute();
  gps_second = gps_module.m_pgps_device->time.second();
  //gps_course = int (gps_module.m_pgps_device->course.deg());  
  
  gps_module.m_pgps_serial->end();   // needed for aprs to properly work

  // get aprs frequency using geofence
  float freq = geofence_module.get_aprs_frequency(gps_latitude, gps_longitude);
  
  // convert gps coordinates to DMH format needed for aprs
  gps_module.convert_gps_coordinates_to_DMH(gps_latitude, gps_longitude, &gps_latitude_DMH, &gps_longitude_DMH);
  
  // print out gps data
  //DEBUG_PRINTLN(gps_latitude);
  //DEBUG_PRINTLN(gps_longitude);
  //DEBUG_PRINTLN(gps_altitude);
  //DEBUG_PRINTLN(gps_satellites);

  // create aprs comment with payload data
  aprs_comment = aprs_module.create_comment(gps_altitude, aprs_packet_counter, gps_speed, gps_satellites, additional_aprs_comment); 
  
  #if defined(enable_lora_aprs) || defined(enable_horus_v2) || defined(enable_horus_v3)
  aprs_module.send(gps_latitude_DMH, gps_longitude_DMH, aprs_comment, freq, extra_modes_hook);
  #else
  aprs_module.send(gps_latitude_DMH, gps_longitude_DMH, aprs_comment, freq);
  #endif

  // increase aprs packet counter by one
  aprs_packet_counter = aprs_packet_counter + 1;
  
  gps_module.m_pgps_serial->begin(gps_baud_rate);   // needed for aprs to properly work
}
