/*
 * ESP32-C3 · GC9A01 左转+直行双显示
 * 无蓝牙红绿灯帧解码 -> 温湿度显示
 * 协议: {"t":"tfl","ls":1,"lsec":9,"ss":2,"ssec":12,"dist":86}
 * ls/ss: 0灭 1红 2绿 3黄 4黄闪
 */
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Wire.h>
#include <DHT20.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

TFT_eSPI tft = TFT_eSPI();
DHT20 dht20(&Wire);          // ★修复1: 必须传 Wire 指针

// ========== 引脚 ==========
#define PIN_SDA      1
#define PIN_SCL      0
#define PIN_BUZZ     20

#define BLE_DEVICE_NAME  "TflLamp"
#define NUS_SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX_UUID      "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_TX_UUID      "6E400005-B5A3-F393-E0A9-E50E24DCCA9E"

#define FRAME_TIMEOUT_MS 15000UL
#define BLINK_PERIOD_MS  1000UL
#define BLINK_ON_MS      500UL
#define YELLOW_FLASH_MS  400UL

#define COL_BLACK  0x0000
#define COL_RED    tft.color565(255, 0, 0)
#define COL_YELLOW tft.color565(255, 255, 0)
#define COL_GREEN  tft.color565(0, 255, 0)
#define COL_WHITE  tft.color565(255, 255, 255)
#define COL_GRAY   tft.color565(80, 80, 80)

struct Lamp { int state; int sec; };
Lamp leftLamp = {0, -1};
Lamp straightLamp = {0, -1};

static bool g_bleConnected = false;
static unsigned long g_lastFrameMs = 0;
static String g_rxBuf;
static float g_temp = 0.0f;
static float g_humi = 0.0f;
static unsigned long g_lastDhtRead = 0;
static unsigned long g_lastBeep = 0;
static unsigned long g_leftBlinkBase = 0;
static unsigned long g_straightBlinkBase = 0;
static int g_lastLeftSec = -99;
static int g_lastStraightSec = -99;

// ---------- 蜂鸣器兼容层 (★修复3: 新旧 arduino-esp32 通吃) ----------
static void buzzInit() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_BUZZ, 1000, 8);
#else
  ledcSetup(0, 1000, 8);
  ledcAttachPin(PIN_BUZZ, 0);
#endif
}
static void buzzTone(uint32_t freq) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  if (freq == 0) ledcWriteTone(PIN_BUZZ, 0);
  else           ledcWriteTone(PIN_BUZZ, freq);
#else
  ledcWriteTone(0, freq);
#endif
}
static void buzzStop() { buzzTone(0); }

// ---------- JSON 极简解析 ----------
static int jsonInt(const String &s, const char *key, int def) {
  String k = String("\"") + key + "\"";
  int p = s.indexOf(k);
  if (p < 0) return def;
  p = s.indexOf(':', p + k.length());
  if (p < 0) return def;
  p++;
  while (p < (int)s.length() && isspace((unsigned char)s[p])) p++;
  int sign = 1;
  if (p < (int)s.length() && s[p] == '-') { sign = -1; p++; }
  long v = 0; bool any = false;
  while (p < (int)s.length() && isdigit((unsigned char)s[p])) {
    v = v * 10 + (s[p] - '0'); p++; any = true;
  }
  return any ? (int)(sign * v) : def;
}

static void parseFrame(const String &line) {
  if (line.indexOf("\"tfl\"") < 0) return;
  leftLamp.state     = jsonInt(line, "ls", 0);
  leftLamp.sec       = jsonInt(line, "lsec", -1);
  straightLamp.state = jsonInt(line, "ss", 0);
  straightLamp.sec   = jsonInt(line, "ssec", -1);
  g_lastFrameMs = millis();
}

static uint16_t lampColor(int st) {
  if (st == 1) return COL_RED;
  if (st == 2) return COL_GREEN;
  if (st == 3 || st == 4) return COL_YELLOW;
  return COL_GRAY;
}

static bool lampVisible(const Lamp &l, unsigned long base) {
  if (l.state == 0) return false;
  if (l.state == 4) return (millis() / YELLOW_FLASH_MS) % 2 == 0;
  if (l.sec >= 1 && l.sec <= 3)
    return (millis() - base) % BLINK_PERIOD_MS < BLINK_ON_MS;
  return true;
}

// ---------- 绘图 ----------
static void drawLeftArrow(int x, int y, uint16_t c) {
  tft.fillRect(x + 2, y - 4, 14, 42, c);
  tft.fillRect(x - 26, y - 10, 34, 12, c);
  tft.fillTriangle(x - 34, y - 4, x - 12, y - 22, x - 12, y + 14, c);
}
static void drawStraightArrow(int x, int y, uint16_t c) {
  tft.fillRect(x - 11, y - 4, 22, 42, c);
  tft.fillTriangle(x, y - 26, x - 19, y - 6, x + 19, y - 6, c);
}

static void drawTraffic() {
  tft.fillScreen(COL_BLACK);
  tft.drawLine(120, 12, 120, 228, COL_GRAY);

  if (leftLamp.sec >= 1 && leftLamp.sec <= 3 && leftLamp.sec != g_lastLeftSec)
    g_leftBlinkBase = millis();
  g_lastLeftSec = leftLamp.sec;

  if (straightLamp.sec >= 1 && straightLamp.sec <= 3 && straightLamp.sec != g_lastStraightSec)
    g_straightBlinkBase = millis();
  g_lastStraightSec = straightLamp.sec;

  uint16_t lc = lampColor(leftLamp.state);
  if (lampVisible(leftLamp, g_leftBlinkBase)) {
    drawLeftArrow(66, 78, lc);
    tft.setTextColor(lc, COL_BLACK);
    tft.setTextSize(4);
    tft.setCursor(38, 142);
    if (leftLamp.sec >= 0) tft.printf("%02d", leftLamp.sec);
    else tft.print("--");
  }

  uint16_t sc = lampColor(straightLamp.state);
  if (lampVisible(straightLamp, g_straightBlinkBase)) {
    drawStraightArrow(180, 78, sc);
    tft.setTextColor(sc, COL_BLACK);
    tft.setTextSize(4);
    tft.setCursor(150, 142);
    if (straightLamp.sec >= 0) tft.printf("%02d", straightLamp.sec);
    else tft.print("--");
  }
}

static void drawEnv() {
  tft.fillScreen(COL_BLACK);
  tft.setTextColor(COL_WHITE, COL_BLACK);
  tft.setTextSize(2);
  tft.setCursor(52, 48);  tft.print("NO SIGNAL");
  tft.setTextSize(3);
  tft.setCursor(34, 100); tft.printf("T:%.1f C", g_temp);
  tft.setCursor(34, 158); tft.printf("H:%.1f %%", g_humi);
  tft.setTextSize(2);
  tft.setCursor(46, 210); tft.print("DHT20");
}

static void handleBuzzer(bool active) {
  if (!active) { buzzStop(); return; }
  bool yellow = (leftLamp.state == 3 || leftLamp.state == 4 ||
                 straightLamp.state == 3 || straightLamp.state == 4);
  if (yellow) { buzzTone(1100); return; }

  int minSec = 99;
  if (leftLamp.sec >= 0 && leftLamp.sec < minSec)   minSec = leftLamp.sec;
  if (straightLamp.sec >= 0 && straightLamp.sec < minSec) minSec = straightLamp.sec;

  if (minSec >= 1 && minSec <= 5) {
    unsigned long interval = 300 + (unsigned long)minSec * 90;
    if (millis() - g_lastBeep >= interval) {
      buzzTone(1000);
      delay(60);
      buzzStop();
      g_lastBeep = millis();
    }
  } else buzzStop();
}

// ---------- BLE ----------
class RxCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *pChar) {
    String v = pChar->getValue().c_str();   // ★修复2: 不再是 std::string
    for (int i = 0; i < (int)v.length(); ++i) {
      char ch = v[i];
      if (ch == '\n') {
        if (g_rxBuf.length() > 0) { parseFrame(g_rxBuf); g_rxBuf = ""; }
      } else {
        g_rxBuf += ch;
        if (g_rxBuf.length() > 512) g_rxBuf = "";
      }
    }
  }
};

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *s) {
    g_bleConnected = true;
    Serial.println("BLE connected");
  }
  void onDisconnect(BLEServer *s) {
    g_bleConnected = false;
    g_lastFrameMs = 0;
    g_rxBuf = "";
    buzzStop();
    Serial.println("BLE disconnected");
    BLEDevice::startAdvertising();
  }
};

void setup() {
  Serial.begin(115200);
  delay(200);

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(COL_BLACK);

  buzzInit();
  buzzStop();

  Wire.begin(PIN_SDA, PIN_SCL);
  // ★修复1: 不再调 dht20.begin()，DHT20(&Wire) 已完成初始化

  BLEDevice::init(BLE_DEVICE_NAME);
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());

  BLEService *svc = server->createService(NUS_SERVICE_UUID);
  BLECharacteristic *rx = svc->createCharacteristic(
      NUS_RX_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  rx->setCallbacks(new RxCallbacks());
  BLECharacteristic *tx = svc->createCharacteristic(
      NUS_TX_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  tx->addDescriptor(new BLE2902());
  svc->start();

  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(NUS_SERVICE_UUID);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
}

void loop() {
  unsigned long now = millis();

  if (now - g_lastDhtRead >= 2000) {
    g_lastDhtRead = now;
    g_temp = dht20.getTemperature();   // ★内部自带一次读取
    g_humi = dht20.getHumidity();
  }

  bool noSignal = !g_bleConnected || (g_lastFrameMs == 0) ||
                  (now - g_lastFrameMs > FRAME_TIMEOUT_MS);
  if (noSignal) {
    drawEnv();
    handleBuzzer(false);
  } else {
    drawTraffic();
    handleBuzzer(true);
  }
  delay(50);
}
