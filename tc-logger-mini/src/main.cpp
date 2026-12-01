// Minimal 1-channel thermocouple data logger.
//   ESP32-S3 + MAX31856 + microSD, with a built-in web page for live data.
//
//   http://tc-logger.local/          live temperature + 5 minute trend
//   http://tc-logger.local/json      latest reading as JSON
//   http://tc-logger.local/log.csv   download the full SD log
//
// Logging never depends on WiFi or NTP: every sample is appended to the SD card
// (open, append, close) so a power cut loses at most the sample in flight.

#include <Arduino.h>
#include <cmath>
#include <ESPmDNS.h>
#include <SD.h>
#include <SPI.h>
#include <WebServer.h>
#include <WiFi.h>
#include <time.h>

#include <Adafruit_MAX31856.h>

#include "config.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy include/secrets.example.h to include/secrets.h and fill in your WiFi details."
#endif

// MAX31856 fault register bits (datasheet table 12).
static const uint8_t FAULT_CJ_RANGE = 0x80, FAULT_CJ_HIGH = 0x40, FAULT_CJ_LOW = 0x20,
                     FAULT_TC_HIGH = 0x10, FAULT_TC_LOW = 0x08, FAULT_TC_RANGE = 0x04,
                     FAULT_OVUV = 0x02, FAULT_OPEN = 0x01;

static Adafruit_MAX31856 tc(PIN_TC_CS);  // hardware SPI on the global SPI object
static WebServer server(80);

struct Reading {
  float tcC = NAN;
  float cjC = NAN;
  uint8_t fault = 0;
  bool ok = false;  // true when there is a trustworthy temperature
};

static Reading latest;
static bool haveReading = false;
static bool sdOk = false;
static bool apActive = false;
static bool ntpStarted = false;
static uint32_t lastSampleMs = 0;
static uint32_t lastSdTryMs = 0;
static uint32_t samplesLogged = 0;

// ---------------------------------------------------------------------------

static const char* faultText(uint8_t f) {
  if (f == 0) return "none";
  if (f & FAULT_OPEN) return "probe open/disconnected";
  if (f & FAULT_OVUV) return "input over/under voltage";
  if (f & (FAULT_TC_RANGE | FAULT_TC_HIGH | FAULT_TC_LOW)) return "thermocouple out of range";
  if (f & (FAULT_CJ_RANGE | FAULT_CJ_HIGH | FAULT_CJ_LOW)) return "cold junction out of range";
  return "unknown";
}

static bool timeSynced() { return time(nullptr) > 1700000000; }  // after Nov 2023

static void isoNow(char* out, size_t n) {
  out[0] = '\0';
  if (!timeSynced()) return;
  time_t t = time(nullptr);
  struct tm tmv;
  gmtime_r(&t, &tmv);
  strftime(out, n, "%Y-%m-%dT%H:%M:%SZ", &tmv);
}

// ---------------------------------------------------------------------------
// SD card

static bool sdMount() {
  SD.end();
  sdOk = SD.begin(PIN_SD_CS, SPI, SD_SPI_HZ);
  if (sdOk && SD.cardType() == CARD_NONE) sdOk = false;
  Serial.println(sdOk ? "SD: mounted" : "SD: no card (logging paused, live data still works)");
  return sdOk;
}

static void logSample(const Reading& r) {
  if (!sdOk) {
    if (millis() - lastSdTryMs < SD_RETRY_MS) return;
    lastSdTryMs = millis();
    if (!sdMount()) return;
  }

  bool isNew = !SD.exists(LOG_PATH);
  File f = SD.open(LOG_PATH, FILE_APPEND);
  if (!f) {
    Serial.println("SD: open failed");
    sdOk = false;
    return;
  }

  char iso[24];
  isoNow(iso, sizeof iso);
  char line[160];
  int n = 0;
  if (isNew) n += snprintf(line + n, sizeof line - n, "epoch_utc,iso_utc,uptime_s,temp_c,cj_c,fault\n");
  // Blank temperature when the reading isn't trustworthy, never a bogus number.
  char t[16] = "", cj[16] = "";
  if (r.ok) snprintf(t, sizeof t, "%.2f", r.tcC);
  if (!std::isnan(r.cjC)) snprintf(cj, sizeof cj, "%.2f", r.cjC);
  n += snprintf(line + n, sizeof line - n, "%lu,%s,%lu,%s,%s,0x%02X\n",
                timeSynced() ? (unsigned long)time(nullptr) : 0UL, iso,
                (unsigned long)(millis() / 1000), t, cj, r.fault);

  size_t wrote = f.write((const uint8_t*)line, n);
  f.close();  // close on every sample: flushes data + directory entry to the card
  if (wrote != (size_t)n) {
    Serial.println("SD: short write");
    sdOk = false;
    return;
  }
  samplesLogged++;
}

// ---------------------------------------------------------------------------
// Thermocouple

static void sampleThermocouple() {
  Reading r;
  r.fault = tc.readFault();
  r.tcC = tc.readThermocoupleTemperature();
  r.cjC = tc.readCJTemperature();
  r.ok = (r.fault == 0) && !std::isnan(r.tcC);
  latest = r;
  haveReading = true;

  Serial.printf("TC %.2f C (%.2f F)  CJ %.2f C  fault 0x%02X (%s)  SD %s  WiFi %s\n", r.tcC,
                r.tcC * 9.0f / 5.0f + 32.0f, r.cjC, r.fault, faultText(r.fault), sdOk ? "ok" : "--",
                WiFi.status() == WL_CONNECTED ? "ok" : "--");
  logSample(r);
}

// ---------------------------------------------------------------------------
// Web UI

static const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>TC Logger</title>
<style>
 :root{color-scheme:light dark;font-family:system-ui,sans-serif}
 body{margin:0;padding:16px;max-width:480px;margin-inline:auto}
 #temp{font-size:4.5rem;font-weight:700;line-height:1.1}
 #sub{opacity:.7;margin:.25rem 0 1rem}
 canvas{width:100%;height:90px;border:1px solid #8884;border-radius:6px}
 .row{display:flex;justify-content:space-between;padding:.35rem 0;border-bottom:1px solid #8883}
 #err{color:#c0392b;font-weight:600;min-height:1.4em}
 a{color:inherit}
</style></head><body>
<h2 style="margin:0 0 .5rem">Thermocouple logger</h2>
<div id="temp">--</div>
<div id="sub">&nbsp;</div>
<div id="err"></div>
<canvas id="c" width="480" height="90"></canvas>
<div class="row"><span>Cold junction</span><span id="cj">--</span></div>
<div class="row"><span>SD card</span><span id="sd">--</span></div>
<div class="row"><span>Samples logged</span><span id="n">--</span></div>
<div class="row"><span>Uptime</span><span id="up">--</span></div>
<div class="row"><span>WiFi</span><span id="wifi">--</span></div>
<p><a href="/log.csv">Download log.csv</a></p>
<script>
const pts=[],MAX=150;
const $=id=>document.getElementById(id);
function draw(){
  const c=$('c'),g=c.getContext('2d');g.clearRect(0,0,c.width,c.height);
  if(pts.length<2)return;
  const lo=Math.min(...pts),hi=Math.max(...pts),span=Math.max(hi-lo,1);
  g.strokeStyle='#2980b9';g.lineWidth=2;g.beginPath();
  pts.forEach((v,i)=>{const x=i/(MAX-1)*c.width,y=c.height-6-(v-lo)/span*(c.height-12);
    i?g.lineTo(x,y):g.moveTo(x,y)});
  g.stroke();
}
async function tick(){
  try{
    const r=await (await fetch('/json',{cache:'no-store'})).json();
    $('temp').textContent=r.tc_f==null?'--':r.tc_f.toFixed(1)+' °F';
    $('sub').textContent=r.tc_c==null?'':r.tc_c.toFixed(2)+' °C';
    $('err').textContent=r.fault_code?('Fault: '+r.fault):'';
    $('cj').textContent=r.cj_c==null?'--':r.cj_c.toFixed(1)+' °C';
    $('sd').textContent=r.sd?'ok':'NO CARD';
    $('n').textContent=r.logged;
    const s=r.uptime_s;$('up').textContent=Math.floor(s/3600)+'h '+Math.floor(s%3600/60)+'m';
    $('wifi').textContent=r.ap?'access-point mode':r.rssi+' dBm';
    if(r.tc_c!=null){pts.push(r.tc_c);if(pts.length>MAX)pts.shift();draw();}
  }catch(e){$('err').textContent='Lost connection to logger';}
}
tick();setInterval(tick,2000);
</script></body></html>)HTML";

static void handleRoot() { server.send_P(200, "text/html", PAGE); }

static void handleJson() {
  char tcC[16] = "null", tcF[16] = "null", cj[16] = "null";
  if (haveReading && latest.ok) {
    snprintf(tcC, sizeof tcC, "%.2f", latest.tcC);
    snprintf(tcF, sizeof tcF, "%.2f", latest.tcC * 9.0f / 5.0f + 32.0f);
  }
  if (haveReading && !std::isnan(latest.cjC)) snprintf(cj, sizeof cj, "%.2f", latest.cjC);

  char iso[24];
  isoNow(iso, sizeof iso);
  char body[360];
  snprintf(body, sizeof body,
           "{\"tc_c\":%s,\"tc_f\":%s,\"cj_c\":%s,\"fault_code\":%u,\"fault\":\"%s\","
           "\"sd\":%s,\"logged\":%lu,\"uptime_s\":%lu,\"time_utc\":\"%s\","
           "\"rssi\":%d,\"ap\":%s}",
           tcC, tcF, cj, (unsigned)latest.fault, faultText(latest.fault), sdOk ? "true" : "false",
           (unsigned long)samplesLogged, (unsigned long)(millis() / 1000), iso,
           WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0, apActive ? "true" : "false");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", body);
}

static void handleLog() {
  if (!sdOk) {
    server.send(503, "text/plain", "SD card not available");
    return;
  }
  File f = SD.open(LOG_PATH, FILE_READ);
  if (!f) {
    server.send(404, "text/plain", "No log yet");
    return;
  }
  server.sendHeader("Content-Disposition", "attachment; filename=log.csv");
  server.streamFile(f, "text/csv");
  f.close();
}

// ---------------------------------------------------------------------------
// WiFi

static void startFallbackAp() {
  WiFi.mode(WIFI_AP_STA);  // keep trying the real network in the background
  WiFi.softAP(AP_SSID, AP_PASS);
  apActive = true;
  Serial.printf("WiFi: fallback AP '%s' at http://%s/\n", AP_SSID, WiFi.softAPIP().toString().c_str());
}

static void manageWifi() {
  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && apActive) {  // real network is back: drop the fallback AP
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apActive = false;
    Serial.println("WiFi: connected, fallback AP off");
  }
  if (connected && !ntpStarted) {
    configTime(0, 0, "pool.ntp.org", "time.google.com");  // UTC; sntp keeps it fresh
    ntpStarted = true;
    Serial.printf("WiFi: connected, http://%s/ (and http://%s.local/)\n",
                  WiFi.localIP().toString().c_str(), HOSTNAME);
  }
}

// ---------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nTC logger starting");

  // Deselect both SPI devices before the bus comes up.
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_TC_CS, OUTPUT);
  digitalWrite(PIN_TC_CS, HIGH);
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);

  tc.begin();
  tc.setThermocoupleType(TC_TYPE);
  tc.setNoiseFilter(MAINS_FILTER);
  tc.setConversionMode(MAX31856_CONTINUOUS);
  if (tc.getThermocoupleType() != TC_TYPE) {
    Serial.println("!! MAX31856 not responding - check wiring (CS/SDI/SDO/SCK, 3V3, GND)");
  }

  sdMount();

  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_CONNECT_MS) delay(250);
  if (WiFi.status() != WL_CONNECTED) startFallbackAp();
  if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);

  server.on("/", handleRoot);
  server.on("/json", handleJson);
  server.on("/log.csv", handleLog);
  server.begin();

  delay(300);  // let the first continuous conversion finish
  lastSampleMs = millis() - SAMPLE_INTERVAL_S * 1000UL;  // sample immediately
}

void loop() {
  server.handleClient();
  manageWifi();

  if (millis() - lastSampleMs >= SAMPLE_INTERVAL_S * 1000UL) {
    lastSampleMs = millis();  // no catch-up bursts after a slow download
    sampleThermocouple();
  }
  delay(2);
}
