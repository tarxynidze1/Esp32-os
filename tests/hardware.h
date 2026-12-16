#pragma once
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
using byte = uint8_t;
using std::max;
using std::min;
using std::abs;
using std::isfinite;
using std::isnan;
#define F(x) x
#define PROGMEM
#define pgm_read_byte(x) (*(x))
#define PI M_PI
enum {LOW, INPUT_PULLUP, SSD1306_WHITE=1, SSD1306_BLACK=0, SSD1306_INVERSE=2, SSD1306_SWITCHCAPVCC,
      ESP_LE_AUTH_BOND, ESP_IO_CAP_NONE, ESP_BLE_ENC_KEY_MASK, ESP_BLE_ID_KEY_MASK,
      WIFI_AUTH_OPEN, HTTP_GET, HTTP_POST, WL_CONNECTED, WIFI_SCAN_RUNNING=-1, WIFI_SCAN_FAILED=-2};
struct String : std::string {
  String(const char* s=""):std::string(s){}
  String(const std::string& s):std::string(s){}
  explicit String(char c):std::string(1,c){}
  explicit String(int n):std::string(std::to_string(n)){}
  String substring(size_t i,size_t end=npos) const { return substr(i,end-i); }
};
uint32_t tick;
uint32_t millis(){return tick;}
long random(long n){return rand()%n;}
long random(long a,long b){return a+random(b-a);}
int map(int v,int a,int b,int c,int d){return c+(v-a)*(d-c)/(b-a);}
int constrain(int v,int lo,int hi){return max(lo,min(v,hi));}
#define NOOP(name) template<class... A> void name(A...) {}
NOOP(randomSeed) NOOP(setCpuFrequencyMhz) NOOP(pinMode) NOOP(delay) NOOP(yield)
NOOP(sntp_set_time_sync_notification_cb)
unsigned gpioPressed=0;
int digitalRead(int pin){return (gpioPressed & (1u<<pin)) ? LOW : 1;}
int analogRead(int){return 0;}
unsigned esp_random(){return (unsigned)rand()+32572356u;}
struct { NOOP(begin) NOOP(println) } Serial;
struct {
  byte data[512]{},committed[512]{};
  bool commitOK=true;
  bool begin(int){return true;}
  bool commit(){
    if(commitOK)memcpy(committed,data,sizeof(data));
    return commitOK;
  }
  template<class T> void get(int pos,T& v){memcpy(&v,data+pos,sizeof(v));}
  template<class T> void put(int pos,const T& v){memcpy(data+pos,&v,sizeof(v));}
  byte read(int pos){return data[pos];}
} EEPROM;
struct {
  byte data[6]{};
  int pos=0, count=6, error=0, writes=0;
  NOOP(begin) NOOP(setClock) NOOP(beginTransmission) NOOP(write)
  int endTransmission(bool stop=true){if(stop)writes++;return error;}
  int requestFrom(int,int,bool){pos=0;return count;}
  int read(){return data[pos++];}
} Wire;
#ifdef SIM_DISPLAY
#include "../sim/display.h"
#else
struct Adafruit_SSD1306 {
  byte buffer[1024];
  Adafruit_SSD1306(int,int,void*,int,int,int){}
  bool begin(int,int,bool,bool){return true;}
  byte* getBuffer(){return buffer;}
  void getTextBounds(String s,int,int,int16_t*,int16_t*,uint16_t* w,uint16_t* h){*w=s.size()*6;*h=8;}
  NOOP(dim) NOOP(clearDisplay) NOOP(display) NOOP(drawBitmap) NOOP(drawCircle) NOOP(drawCircleHelper)
  NOOP(drawLine) NOOP(drawPixel) NOOP(drawRect) NOOP(drawRoundRect) NOOP(fillCircle)
  NOOP(drawFastHLine) NOOP(drawFastVLine)
  NOOP(fillRect) NOOP(fillRoundRect) NOOP(invertDisplay) NOOP(print) NOOP(setCursor)
  NOOP(setRotation) NOOP(setTextColor) NOOP(setTextSize) NOOP(setTextWrap)
};
#endif
struct IP {String toString(){return "192.0.2.12";}};
struct {
  int result=0;
  const char* const* names=nullptr;
  bool joinBlocked=false;
  String network="test";
  int link=WL_CONNECTED;
  uint32_t scanAt=0;
  void begin(String name,String){ network=name; link=joinBlocked?0:WL_CONNECTED; }
  void disconnect(){link=0;}
  NOOP(scanDelete) NOOP(softAPdisconnect)
  bool softAP(String,String){return true;}
  int softAPIP(){return 1;}
  IP localIP(){return {};}
  int scanNetworks(bool){scanAt=tick;return WIFI_SCAN_RUNNING;}
  int scanComplete(){return scanAt && tick-scanAt<800?WIFI_SCAN_RUNNING:result;}
  String SSID(int i=-1){
    if(i<0)return network;
    if(names && i<result)return names[i];
    return i==0?"Studio":i==1?"Wokwi-GUEST":"Demo Net";
  }
  int encryptionType(int i){return i==1?WIFI_AUTH_OPEN:99;}
  int RSSI(int i=0){return -45-17*i;}
  int status(){return link;}
} WiFi;
int syncRequests;
void configTzTime(String,String){++syncRequests;}
struct WebServer {
  WebServer(int){}
  NOOP(begin) NOOP(stop) NOOP(on) NOOP(handleClient)
  int code=0;
  void send(int c,String,String){code=c;}
  WebServer& client(){return *this;}
  int localIP(){return 1;}
  String arg(String k){return k=="h"?"23":"59";}
};
struct BLECharacteristic {
  byte report[4]{};
  unsigned clicks=0,scrolls=0;
  void setValue(const byte* b,size_t n){
    assert(n==4);
    if((b[0]&1) && !(report[0]&1))clicks++;
    if(b[3])scrolls++;
    memcpy(report,b,n);
  }
  void setValue(String){}
  NOOP(notify)
};
struct BLEAdvertising {NOOP(setAppearance) NOOP(addServiceUUID)};
struct BLEServer {NOOP(setCallbacks) BLEAdvertising* getAdvertising(){static BLEAdvertising a;return &a;}};
struct BLEServerCallbacks {virtual void onConnect(BLEServer*){} virtual void onDisconnect(BLEServer*){}};
struct BLESecurity {NOOP(setAuthenticationMode) NOOP(setCapability) NOOP(setInitEncryptionKey)};
struct BLEHIDDevice {
  BLEHIDDevice(BLEServer*){}
  BLECharacteristic* inputReport(int){static BLECharacteristic report;return &report;}
  BLECharacteristic* manufacturer(){return inputReport(0);}
  BLEHIDDevice* hidService(){return this;}
  int getUUID(){return 0;}
  NOOP(pnp) NOOP(hidInfo) NOOP(setBatteryLevel) NOOP(reportMap) NOOP(startServices)
};
namespace BLEDevice {NOOP(init) NOOP(startAdvertising) BLEServer* createServer(){static BLEServer s;return &s;}}
