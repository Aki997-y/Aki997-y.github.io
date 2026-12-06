/*
 * IrLightRemote — 用 iPhone 网页控制红外灯
 *
 * 硬件：ESP8266（推荐 Wemos D1 mini / NodeMCU）或 ESP32
 *   - 红外发射：GPIO4 (D1 mini 上是 D2) → 三极管 → 红外发射管
 *   - 红外接收：GPIO14 (D1 mini 上是 D5) ← VS1838B / TSOP38238 的 OUT 脚
 *
 * 依赖库（Arduino IDE「库管理器」里搜索安装）：
 *   - IRremoteESP8266  (作者 David Conran 等)
 *
 * 首次使用：
 *   1. 刷入后，手机连接 Wi-Fi 热点「IR-Remote-Setup」（密码 12345678），
 *      会自动弹出页面（没弹就打开 http://192.168.4.1），点「Wi-Fi 设置」填家里 Wi-Fi。
 *   2. 设备重启连上家里 Wi-Fi 后，iPhone 在同一个 Wi-Fi 下打开 http://irlight.local
 *   3. Safari「分享」→「添加到主屏幕」，就是一个 App 了。
 */

#include <Arduino.h>
#include <vector>
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRsend.h>
#include <IRutils.h>
#include <LittleFS.h>
#include <DNSServer.h>

#if defined(ESP8266)
  #include <ESP8266WiFi.h>
  #include <ESP8266WebServer.h>
  #include <ESP8266mDNS.h>
  ESP8266WebServer server(80);
#elif defined(ESP32)
  #include <WiFi.h>
  #include <WebServer.h>
  #include <ESPmDNS.h>
  WebServer server(80);
#else
  #error "只支持 ESP8266 / ESP32"
#endif

#include "webui.h"

// ===================== 可以按需修改的设置 =====================
const uint16_t IR_SEND_PIN = 4;    // D1 mini: D2
const uint16_t IR_RECV_PIN = 14;   // D1 mini: D5
const char*    HOSTNAME    = "irlight";            // → http://irlight.local
const char*    AP_SSID     = "IR-Remote-Setup";    // 配网热点名称
const char*    AP_PASS     = "12345678";           // 配网热点密码（至少 8 位）
const uint32_t LEARN_TIMEOUT_MS = 30000;
// ============================================================

const uint16_t kCaptureBufferSize = 1024;
const uint8_t  kTimeout = 50;       // 毫秒，足够长以捕获空调这类长码
const uint16_t kMinUnknownSize = 12;

IRrecv irrecv(IR_RECV_PIN, kCaptureBufferSize, kTimeout, true);
IRsend irsend(IR_SEND_PIN);
decode_results results;
DNSServer dns;
bool apMode = false;

struct IrCode {
  int type = decode_type_t::UNKNOWN;   // 已识别的协议；UNKNOWN 表示只用原始信号
  uint16_t bits = 0;
  uint64_t value = 0;
  std::vector<uint16_t> raw;           // 原始脉冲时长（微秒），作为兜底
};
struct IrButton {
  String id;
  String name;
  IrCode code;
};

std::vector<IrButton> buttons;
uint32_t nextId = 1;

enum LearnState { L_IDLE, L_WAITING, L_CAPTURED, L_TIMEOUT };
LearnState learnState = L_IDLE;
uint32_t learnStart = 0;
IrCode captured;

// ---------------------------------------------------------------- 存储
// /buttons.txt 每行：id \t name \t type \t bits \t valueHex \t raw1,raw2,...
String clean(String s) {
  s.replace("\t", " "); s.replace("\n", " "); s.replace("\r", " ");
  s.trim();
  if (s.length() > 80) s = s.substring(0, 80);
  return s;
}

void saveButtons() {
  File f = LittleFS.open("/buttons.txt", "w");
  if (!f) { Serial.println("写入失败"); return; }
  for (auto& b : buttons) {
    f.print(b.id); f.print('\t');
    f.print(b.name); f.print('\t');
    f.print(b.code.type); f.print('\t');
    f.print(b.code.bits); f.print('\t');
    f.print(uint64ToString(b.code.value, 16)); f.print('\t');
    for (size_t i = 0; i < b.code.raw.size(); i++) {
      if (i) f.print(',');
      f.print(b.code.raw[i]);
    }
    f.print('\n');
  }
  f.close();
}

void loadButtons() {
  buttons.clear();
  File f = LittleFS.open("/buttons.txt", "r");
  if (!f) return;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    if (line.length() < 3) continue;
    String part[6];
    int start = 0;
    for (int i = 0; i < 6; i++) {
      int tab = (i < 5) ? line.indexOf('\t', start) : -1;
      part[i] = (tab < 0) ? line.substring(start) : line.substring(start, tab);
      if (tab < 0) { start = line.length(); } else { start = tab + 1; }
    }
    IrButton b;
    b.id = part[0];
    b.name = part[1];
    b.code.type = part[2].toInt();
    b.code.bits = part[3].toInt();
    b.code.value = strtoull(part[4].c_str(), nullptr, 16);
    int p = 0;
    while (p < (int)part[5].length()) {
      int comma = part[5].indexOf(',', p);
      if (comma < 0) comma = part[5].length();
      b.code.raw.push_back(part[5].substring(p, comma).toInt());
      p = comma + 1;
    }
    uint32_t n = b.id.toInt();
    if (n >= nextId) nextId = n + 1;
    buttons.push_back(b);
  }
  f.close();
  Serial.printf("已载入 %u 个按键\n", (unsigned)buttons.size());
}

int findButton(const String& id) {
  for (size_t i = 0; i < buttons.size(); i++) if (buttons[i].id == id) return i;
  return -1;
}

// ---------------------------------------------------------------- 红外
bool sendCode(const IrCode& c) {
  bool ok = false;
  if (c.type != decode_type_t::UNKNOWN && c.bits > 0) {
    ok = irsend.send((decode_type_t)c.type, c.value, c.bits);
  }
  if (!ok && !c.raw.empty()) {
    irsend.sendRaw(c.raw.data(), c.raw.size(), 38);
    ok = true;
  }
  return ok;
}

void handleIrInput() {
  if (!irrecv.decode(&results)) return;
  if (learnState == L_WAITING && !results.repeat && !results.overflow) {
    IrCode c;
    decode_type_t t = results.decode_type;
    if (t != decode_type_t::UNKNOWN && !hasACState(t)) {
      c.type = t;
      c.bits = results.bits;
      c.value = results.value;
    }
    uint16_t* arr = resultToRawArray(&results);
    uint16_t len = getCorrectedRawLength(&results);
    c.raw.assign(arr, arr + len);
    delete[] arr;
    if (c.raw.size() >= 6) {
      captured = c;
      learnState = L_CAPTURED;
      Serial.printf("学到：%s bits=%u value=0x%s raw=%u\n", typeToString(t).c_str(),
                    c.bits, uint64ToString(c.value, 16).c_str(), (unsigned)c.raw.size());
    }
  } else if (learnState == L_WAITING && results.overflow) {
    Serial.println("信号太长，缓冲区溢出");
  }
  irrecv.resume();
}

// ---------------------------------------------------------------- HTTP
String jsonEscape(const String& s) {
  String o; o.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char ch = s[i];
    if (ch == '"' || ch == '\\') { o += '\\'; o += ch; }
    else if ((uint8_t)ch < 0x20) { char buf[8]; snprintf(buf, sizeof(buf), "\\u%04x", ch); o += buf; }
    else o += ch;
  }
  return o;
}

void sendJson(const String& body, int code = 200) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", body);
}
void ok() { sendJson("{\"ok\":true}"); }
void fail(const String& msg, int code = 400) { sendJson("{\"error\":\"" + jsonEscape(msg) + "\"}", code); }

String protoName(int t) { return typeToString((decode_type_t)t); }

void handleButtons() {
  String o = "[";
  for (size_t i = 0; i < buttons.size(); i++) {
    if (i) o += ',';
    o += "{\"id\":\"" + jsonEscape(buttons[i].id) + "\",\"name\":\"" + jsonEscape(buttons[i].name) +
         "\",\"proto\":\"" + protoName(buttons[i].code.type) + "\"}";
  }
  sendJson(o + "]");
}

void handleSend() {
  String id = server.arg("id");
  if (id == "_captured") {
    if (learnState != L_CAPTURED) return fail("还没有学到信号");
    sendCode(captured);
    return ok();
  }
  int i = findButton(id);
  if (i < 0) return fail("按键不存在", 404);
  if (!sendCode(buttons[i].code)) return fail("发送失败", 500);
  ok();
}

void handleLearnStart() {
  learnState = L_WAITING;
  learnStart = millis();
  irrecv.resume();
  ok();
}

void handleLearnStatus() {
  switch (learnState) {
    case L_WAITING: return sendJson("{\"state\":\"waiting\"}");
    case L_TIMEOUT: learnState = L_IDLE; return sendJson("{\"state\":\"timeout\"}");
    case L_CAPTURED:
      return sendJson("{\"state\":\"captured\",\"proto\":\"" + protoName(captured.type) +
                      "\",\"bits\":" + String(captured.bits) +
                      ",\"value\":\"0x" + uint64ToString(captured.value, 16) +
                      "\",\"rawLen\":" + String(captured.raw.size()) + "}");
    default: return sendJson("{\"state\":\"idle\"}");
  }
}

void handleLearnSave() {
  if (learnState != L_CAPTURED) return fail("还没有学到信号");
  String name = clean(server.arg("name"));
  if (name.isEmpty()) return fail("名称不能为空");
  IrButton b;
  b.id = String(nextId++);
  b.name = name;
  b.code = captured;
  buttons.push_back(b);
  saveButtons();
  learnState = L_IDLE;
  sendJson("{\"ok\":true,\"id\":\"" + b.id + "\"}");
}

void handleLearnCancel() { learnState = L_IDLE; ok(); }

void handleDelete() {
  int i = findButton(server.arg("id"));
  if (i < 0) return fail("按键不存在", 404);
  buttons.erase(buttons.begin() + i);
  saveButtons();
  ok();
}

void handleRename() {
  int i = findButton(server.arg("id"));
  String name = clean(server.arg("name"));
  if (i < 0) return fail("按键不存在", 404);
  if (name.isEmpty()) return fail("名称不能为空");
  buttons[i].name = name;
  saveButtons();
  ok();
}

void handleMove() {
  int i = findButton(server.arg("id"));
  int j = i + server.arg("dir").toInt();
  if (i < 0) return fail("按键不存在", 404);
  if (j >= 0 && j < (int)buttons.size()) {
    std::swap(buttons[i], buttons[j]);
    saveButtons();
  }
  ok();
}

void handleInfo() {
  String ip = apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  sendJson(String("{\"mode\":\"") + (apMode ? "ap" : "sta") + "\",\"ip\":\"" + ip +
           "\",\"host\":\"" + (apMode ? "" : String(HOSTNAME) + ".local") + "\"}");
}

void handleWifi() {
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  if (ssid.isEmpty()) return fail("Wi-Fi 名称不能为空");
  File f = LittleFS.open("/wifi.txt", "w");
  if (!f) return fail("保存失败", 500);
  f.print(ssid); f.print('\n'); f.print(pass); f.print('\n');
  f.close();
  ok();
  delay(500);
  ESP.restart();
}

void handleIndex() {
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}
void handleIcon() {
  server.sendHeader("Cache-Control", "max-age=604800");
  server.send_P(200, "image/png", (PGM_P)ICON_PNG, sizeof(ICON_PNG));
}
void handleManifest() { server.send_P(200, "application/manifest+json", MANIFEST_JSON); }

void handleNotFound() {
  // 配网模式下把所有请求引导到首页（手机会自动弹出配网页面）
  if (apMode) {
    server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
    server.send(302, "text/plain", "");
  } else {
    server.send(404, "text/plain", "Not found");
  }
}

// ---------------------------------------------------------------- Wi-Fi
bool connectWifi() {
  File f = LittleFS.open("/wifi.txt", "r");
  if (!f) return false;
  String ssid = f.readStringUntil('\n');
  String pass = f.readStringUntil('\n');
  f.close();
  if (ssid.isEmpty()) return false;

  WiFi.mode(WIFI_STA);
#if defined(ESP8266)
  WiFi.hostname(HOSTNAME);
#else
  WiFi.setHostname(HOSTNAME);
#endif
  WiFi.begin(ssid.c_str(), pass.c_str());
  Serial.printf("连接 Wi-Fi「%s」", ssid.c_str());
  uint32_t t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < 20000) { delay(300); Serial.print('.'); }
  Serial.println();
  return WiFi.status() == WL_CONNECTED;
}

void startAP() {
  apMode = true;
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  dns.start(53, "*", WiFi.softAPIP());
  Serial.printf("配网热点：%s  密码：%s  地址：http://%s\n", AP_SSID, AP_PASS,
                WiFi.softAPIP().toString().c_str());
}

// ---------------------------------------------------------------- main
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nIrLightRemote 启动");

#if defined(ESP8266)
  LittleFS.begin();
#else
  LittleFS.begin(true);   // ESP32：第一次自动格式化
#endif
  loadButtons();

  irsend.begin();
  irrecv.setUnknownThreshold(kMinUnknownSize);
  irrecv.enableIRIn();

  if (connectWifi()) {
    Serial.printf("已连接，IP：%s  →  http://%s.local\n", WiFi.localIP().toString().c_str(), HOSTNAME);
    if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
  } else {
    startAP();
  }

  server.on("/", HTTP_GET, handleIndex);
  server.on("/icon.png", HTTP_GET, handleIcon);
  server.on("/manifest.json", HTTP_GET, handleManifest);
  server.on("/api/info", HTTP_GET, handleInfo);
  server.on("/api/buttons", HTTP_GET, handleButtons);
  server.on("/api/send", HTTP_POST, handleSend);
  server.on("/api/learn/start", HTTP_POST, handleLearnStart);
  server.on("/api/learn/status", HTTP_GET, handleLearnStatus);
  server.on("/api/learn/save", HTTP_POST, handleLearnSave);
  server.on("/api/learn/cancel", HTTP_POST, handleLearnCancel);
  server.on("/api/delete", HTTP_POST, handleDelete);
  server.on("/api/rename", HTTP_POST, handleRename);
  server.on("/api/move", HTTP_POST, handleMove);
  server.on("/api/wifi", HTTP_POST, handleWifi);
  server.onNotFound(handleNotFound);
  server.begin();
}

void loop() {
  server.handleClient();
  handleIrInput();
  if (apMode) dns.processNextRequest();
#if defined(ESP8266)
  if (!apMode) MDNS.update();
#endif
  if (learnState == L_WAITING && millis() - learnStart > LEARN_TIMEOUT_MS) learnState = L_TIMEOUT;

  // 家里 Wi-Fi 断了会自动重连（ESP 默认行为），这里不用额外处理
}
