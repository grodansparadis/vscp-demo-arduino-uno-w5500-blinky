#include <SPI.h>
#include <Ethernet.h>
#include <EthernetUdp.h>
#include "config.h"

// Uno RAM budget: one small VSCP event, one UDP datagram, no String objects.
static byte mac[] = {0x02,0x56,0x53,0x43,0x50,0x01};
static IPAddress localIP(192,168,1,90), serverIP(192,168,1,10);
static IPAddress multicastIP(224,0,23,158);
static byte guid[16] = {0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xfe,
                        0,0,0,0,0,0,0,1}; // CHANGE to a unique GUID
static EthernetUDP udp;
static EthernetClient tcp;
static uint8_t frame[46]; // 38 byte overhead + 8 data bytes
static char line[112];
static uint8_t lineLen=0;
static bool ledState=false, blinking=false, buttonPrev=false;
static uint32_t lastBlink=0,lastHeartbeat=0,lastConnect=0;

struct Event { uint16_t cls,type; uint8_t len,data[VSCP_MAX_DATA]; };
static void put16(uint8_t *p,uint16_t x) {p[0]=x>>8;p[1]=x;}
static uint16_t get16(const uint8_t *p) {return (uint16_t(p[0])<<8)|p[1];}
static uint16_t crc16(const uint8_t *p,size_t n) {
  uint16_t c=0xffff;
  while(n--) {c^=uint16_t(*p++)<<8;for(uint8_t i=0;i<8;i++)c=(c&0x8000)?(c<<1)^0x1021:c<<1;}
  return c;
}
static size_t encode(const Event &e) {
  if(e.len>VSCP_MAX_DATA)return 0;
  memset(frame,0,36);
  frame[0]=0x10; // GBP event format 1, no encryption
  put16(frame+1,0x0100); // VSCP header: frame type 1, priority 0
  put16(frame+14,e.cls);put16(frame+16,e.type);
  memcpy(frame+18,guid,16);put16(frame+34,e.len);
  memcpy(frame+36,e.data,e.len);
  uint16_t c=crc16(frame+1,35+e.len);
  put16(frame+36+e.len,c);
  return 38+e.len;
}
static bool decode(const uint8_t *p,size_t n,Event &e) {
  if(n<38||p[0]!=0x10)return false;
  uint16_t len=get16(p+34);
  if(len>VSCP_MAX_DATA||n!=size_t(38+len))return false;
  if(get16(p+36+len)!=crc16(p+1,35+len))return false;
  if(memcmp(p+18,guid,16)==0)return false; // ignore own events
  e.cls=get16(p+14);e.type=get16(p+16);e.len=len;
  memcpy(e.data,p+36,len);return true;
}
static void setLed(bool on) {ledState=on;digitalWrite(LED_PIN,on?HIGH:LOW);}
static void handle(const Event &e) {
  // Class 30 CONTROL: TURNON=5, TURNOFF=6, START=2, STOP=3.
  // Zone/subzone payloads and MDF-specific DM semantics need verification.
  if(e.cls!=30)return;
  if(e.type==5){blinking=false;setLed(true);}
  if(e.type==6){blinking=false;setLed(false);}
  if(e.type==2){blinking=true;lastBlink=millis();}
  if(e.type==3){blinking=false;setLed(false);}
}
static void printGuid(Print &out) {
  const char hex[]="0123456789ABCDEF";
  for(uint8_t i=0;i<16;i++) {out.write(hex[guid[i]>>4]);out.write(hex[guid[i]&15]);if(i!=15)out.write(':');}
}
static void sendTcp(const Event &e) {
  if(!tcp.connected())return;
  // Link SEND: head,class,type,obid,datetime,timestamp,guid,data...
  tcp.print(F("SEND 0,"));tcp.print(e.cls);tcp.write(',');tcp.print(e.type);
  tcp.print(F(",0,,0,"));printGuid(tcp);
  for(uint8_t i=0;i<e.len;i++){tcp.write(',');tcp.print(e.data[i]);}
  tcp.print(F("\r\n"));
}
static void sendEvent(const Event &e) {
#if VSCP_TRANSPORT == TRANSPORT_TCP
  sendTcp(e);
#else
  size_t n=encode(e);if(!n)return;
#if VSCP_TRANSPORT == TRANSPORT_UDP
  udp.beginPacket(serverIP,VSCP_UDP_PORT);
#else
  udp.beginPacket(multicastIP,VSCP_MULTICAST_PORT);
#endif
  udp.write(frame,n);udp.endPacket();
#endif
}
static void processTcpLine(char *s) {
  // VSCP Link receive lines may include +OK/-ERR and a CSV event.
  if(strncmp(s,"+OK",3)==0||strncmp(s,"-ERR",4)==0)return;
  // Parse first three decimal CSV fields: head,class,type.
  char *end;strtoul(s,&end,10);if(*end!=',')return;
  unsigned long cls=strtoul(end+1,&end,10);if(*end!=',')return;
  unsigned long typ=strtoul(end+1,&end,10);
  if(cls>65535||typ>65535)return;
  Event e={uint16_t(cls),uint16_t(typ),0,{0}};
  // Do not act on a TCP event without parsing its payload / destination.
  // This restricted demo accepts only zero-data control events.
  if(*end!=',')return;
  uint8_t commas=0;for(char *p=end;*p;p++)if(*p==',')commas++;
  if(commas!=4)return; // obid, datetime, timestamp, GUID; no data
  handle(e);
}
static void pollTcp() {
  if(!tcp.connected()) {
    if(millis()-lastConnect<5000)return;
    lastConnect=millis();tcp.stop();lineLen=0;
    if(!tcp.connect(serverIP,VSCP_TCP_PORT))return;
    tcp.print(F("USER " VSCP_TCP_USER "\r\n"));
    tcp.print(F("PASS " VSCP_TCP_PASSWORD "\r\n"));
    tcp.print(F("RCVLOOP\r\n"));
  }
  uint8_t budget=96;
  while(tcp.available()&&budget--) {
    char c=tcp.read();if(c=='\n'){line[lineLen]=0;processTcpLine(line);lineLen=0;}
    else if(c!='\r'){if(lineLen<sizeof(line)-1)line[lineLen++]=c;else lineLen=0;}
  }
}
static void pollUdp() {
  int n=udp.parsePacket();if(n<=0)return;
  if(n>(int)sizeof(frame)){while(udp.available())udp.read();return;}
  if(udp.read(frame,n)!=n)return;
  Event e;if(decode(frame,n,e))handle(e);
}
void setup() {
  pinMode(LED_PIN,OUTPUT);pinMode(BUTTON_PIN,INPUT_PULLUP);
  setLed(false);Ethernet.init(ETH_CS);Ethernet.begin(mac,localIP);
#if VSCP_TRANSPORT == TRANSPORT_UDP
  udp.begin(VSCP_UDP_PORT);
#elif VSCP_TRANSPORT == TRANSPORT_MULTICAST
  // Requires Ethernet library supporting EthernetUDP::beginMulticast.
  udp.beginMulticast(multicastIP,VSCP_MULTICAST_PORT);
#endif
  lastHeartbeat=millis();
}
void loop() {
#if VSCP_TRANSPORT == TRANSPORT_TCP
  pollTcp();
#else
  pollUdp();
#endif
  uint32_t now=millis();
  if(blinking&&now-lastBlink>=VSCP_BLINK_MS){lastBlink=now;setLed(!ledState);}
  bool down=digitalRead(BUTTON_PIN)==LOW;
  if(down!=buttonPrev){buttonPrev=down;
    Event e={30,uint16_t(down?2:3),0,{0}};sendEvent(e);
  }
  if(now-lastHeartbeat>=VSCP_HEARTBEAT_MS){lastHeartbeat=now;
    Event e={20,9,0,{0}};sendEvent(e);
  }
}
