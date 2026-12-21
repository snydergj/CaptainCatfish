#pragma once
// ---------------------------------------------------------------------------
//  Servo support: PCA9685 16-channel PWM board on the shared I2C bus.
//
//  IMPORTANT: the PCA9685 defaults to address 0x40, which is the board's ES7210
//  mic chip. Bridge the A0 pad so it answers at 0x41 (the default here).
//
//  For now this is the setup/test tool on the web page (Billy tab -> Servos):
//  move each servo by angle, centre it before fitting the horn, and record the
//  head/tail limits. Settings live in personasDoc["servo"].
// ---------------------------------------------------------------------------
#include <Wire.h>
#include "persona.h"
#include "logtee.h"

#define PCA_MODE1    0x00
#define PCA_PRESCALE 0xFE
#define PCA_LED0     0x06
#define SERVO_MIN_US 500     // pulse width at 0 degrees  (SG90 / MG90S range)
#define SERVO_MAX_US 2500    // pulse width at 180 degrees

uint8_t pcaAddr = 0x41;
bool pcaOk = false;

JsonObject servoCfg() {
  JsonObject s = personasDoc["servo"];
  if (s.isNull()) {
    s = personasDoc["servo"].to<JsonObject>();
    s["addr"] = 0x41;
    JsonObject h = s["head"].to<JsonObject>(); h["ch"] = 0; h["rest"] = 30; h["out"] = 90;
    JsonObject t = s["tail"].to<JsonObject>(); t["ch"] = 1; t["rest"] = 155; t["out"] = 85;
  }
  return s;
}

static bool pcaWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(pcaAddr);
  Wire.write(reg); Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool servoBegin() {
  pcaAddr = servoCfg()["addr"] | 0x41;
  pcaOk = false;
  if (pcaAddr == 0x40) {                       // never poke the mic chip
    Log.println("[servo] address 0x40 is the mic chip - bridge A0 on the PCA9685 and use 0x41");
    return false;
  }
  Wire.beginTransmission(pcaAddr);
  if (Wire.endTransmission() != 0) {
    static bool said = false;           // log once, not on every retry
    if (!said) { said = true; Log.printf("[servo] no PCA9685 at 0x%02X (will keep checking)\n", pcaAddr); }
    return false;
  }
  // 50 Hz: prescale = round(25 MHz / (4096 * 50)) - 1 = 121
  pcaWrite(PCA_MODE1, 0x10);                   // sleep (needed to change the prescaler)
  pcaWrite(PCA_PRESCALE, 121);
  pcaWrite(PCA_MODE1, 0x20);                   // wake, auto-increment
  delay(2);
  pcaWrite(PCA_MODE1, 0xA0);                   // restart + auto-increment
  pcaOk = true;
  Log.printf("[servo] PCA9685 ready at 0x%02X (50 Hz)\n", pcaAddr);
  return true;
}

// Raw pulse on a channel; us = 0 turns the output off (servo goes limp).
bool servoPulse(int ch, int us) {
  if (!pcaOk || ch < 0 || ch > 15) return false;
  uint16_t off = us <= 0 ? 0 : (uint16_t)((uint32_t)us * 4096 / 20000);
  Wire.beginTransmission(pcaAddr);
  Wire.write(PCA_LED0 + 4 * ch);
  Wire.write(0); Wire.write(0);                               // ON at count 0
  Wire.write(off & 0xFF); Wire.write(us <= 0 ? 0x10 : (off >> 8));   // 0x10 = full off
  return Wire.endTransmission() == 0;
}

int servoAngleToUs(float deg) {
  deg = constrain(deg, 0.0f, 180.0f);
  return SERVO_MIN_US + (int)((SERVO_MAX_US - SERVO_MIN_US) * deg / 180.0f);
}
bool servoAngle(int ch, float deg) { return servoPulse(ch, servoAngleToUs(deg)); }
void servoLimp(int ch) { servoPulse(ch, 0); }

// ---------------------------------------------------------------- animation
// Head and tail servos are eased by a small task (so delays in loop() don't
// freeze them) and go limp once they're back at rest, so they don't hum.
struct ServoPart {
  int ch = -1;
  float rest = 90, out = 90;     // calibrated angles (web page "Servo setup")
  float cur = -1, target = -1;   // degrees; cur < 0 = position unknown
  float speed = 4;               // degrees per 20 ms step
  uint32_t backAt = 0;           // flick: return to rest at this time
  uint32_t limpAt = 0;           // go limp at this time (only when at rest)
  uint32_t outSince = 0;         // when it left rest (hold-time limit)
  bool powered = false;
};
volatile uint32_t servoMaxHoldMs = 8000;   // never hold a pose longer than this (servo burn-out guard)
ServoPart svHead, svTail;
volatile bool servoAnimOk = false;      // board found + head/tail calibrated
SemaphoreHandle_t servoLock = nullptr;

void servoLoadCfg() {                   // loop() context: copy settings for the task
  JsonObject c = servoCfg();
  auto load = [&](ServoPart &p, const char *k) {
    p.ch = c[k]["ch"] | -1; p.rest = c[k]["rest"] | 90.0f; p.out = c[k]["out"] | 90.0f;
  };
  if (servoLock) xSemaphoreTake(servoLock, portMAX_DELAY);
  load(svHead, "head"); load(svTail, "tail");
  servoMaxHoldMs = (uint32_t)(c["maxhold"] | 8) * 1000;
  servoAnimOk = pcaOk && svHead.ch >= 0 && svTail.ch >= 0 && (svHead.rest != svHead.out || svTail.rest != svTail.out);
  if (servoLock) xSemaphoreGive(servoLock);
}

static void svSet(ServoPart &p, float deg, float speed, uint32_t backAfterMs = 0) {
  if (p.ch < 0) return;
  xSemaphoreTake(servoLock, portMAX_DELAY);
  if (deg != p.rest && p.target != p.rest) { xSemaphoreGive(servoLock); return; }   // already out: keep the hold timer running
  p.target = deg; p.speed = speed; p.limpAt = 0;
  p.backAt = backAfterMs ? millis() + backAfterMs : 0;
  xSemaphoreGive(servoLock);
}

// Degrees per 20 ms: head ~0.3 s for its full swing, tail snappier
void servoHeadOut()  { svSet(svHead, svHead.out,  fabsf(svHead.out - svHead.rest) / 15 + 1); }
void servoHeadIn()   { svSet(svHead, svHead.rest, fabsf(svHead.out - svHead.rest) / 18 + 1); }
void servoTailOut()  { svSet(svTail, svTail.out,  fabsf(svTail.out - svTail.rest) / 7 + 1); }
void servoTailIn()   { svSet(svTail, svTail.rest, fabsf(svTail.out - svTail.rest) / 9 + 1); }
void servoTailFlick(uint32_t holdMs = 120) { svSet(svTail, svTail.out, fabsf(svTail.out - svTail.rest) / 7 + 1, holdMs + 150); }
void servoRelax()    { servoHeadIn(); servoTailIn(); }
extern bool motorsOn;

static void servoStep(ServoPart &p, uint32_t now) {
  if (p.ch < 0 || p.target < 0) return;
  if (p.backAt && now >= p.backAt) { p.backAt = 0; p.target = p.rest; }
  // Hold-time guard: anything away from rest too long goes back and relaxes
  if (p.target != p.rest) { if (!p.outSince) p.outSince = now; }
  else p.outSince = 0;
  if (p.outSince && now - p.outSince > servoMaxHoldMs) {
    p.target = p.rest; p.backAt = 0; p.outSince = 0;
    p.speed = fabsf(p.out - p.rest) / 18 + 1;
  }
  if (p.cur < 0) {                      // position unknown (boot): go straight there
    p.cur = p.target;
    if (motorsOn) servoAngle(p.ch, p.cur);
    p.powered = true;
    if (p.target == p.rest) p.limpAt = now + 600;
  } else if (p.cur != p.target) {
    float d = p.target - p.cur;
    p.cur = fabsf(d) <= p.speed ? p.target : p.cur + (d > 0 ? p.speed : -p.speed);
    if (motorsOn) servoAngle(p.ch, p.cur);
    p.powered = true;
    if (p.cur == p.target && p.target == p.rest) p.limpAt = now + 350;   // let it settle, then relax
  } else if (p.powered && p.limpAt && now >= p.limpAt) {
    servoLimp(p.ch);                    // resting: no signal = no hum
    p.powered = false; p.limpAt = 0;
  }
}

static void servoTask(void *) {
  for (;;) {
    if (servoAnimOk) {
      uint32_t now = millis();
      xSemaphoreTake(servoLock, portMAX_DELAY);
      servoStep(svHead, now);
      servoStep(svTail, now);
      xSemaphoreGive(servoLock);
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void servoStartTask() {
  if (!servoLock) servoLock = xSemaphoreCreateMutex();
  servoLoadCfg();
  static bool started = false;
  if (!started) { started = true; xTaskCreatePinnedToCore(servoTask, "servo", 3072, NULL, 2, NULL, 1); }
  if (servoAnimOk) {
    Log.printf("[servo] animating head (ch %d, %g-%g) and tail (ch %d, %g-%g)\n", svHead.ch, svHead.rest, svHead.out,
               svTail.ch, svTail.rest, svTail.out);
    svHead.cur = svTail.cur = -1;
    servoRelax();                       // park both at rest, then they go limp
  }
}

void servoStateJson(JsonObject o) {
  o["ok"] = pcaOk;
  o["animating"] = (bool)servoAnimOk;
  o["cfg"] = servoCfg();
}

void servoRegisterWeb(WebServer &web) {
  // move: {"ch":0,"angle":90}  or  {"ch":0,"us":1500}  or  {"ch":0,"off":true}
  web.on("/api/servo/move", HTTP_POST, [&web] {
    PDoc in;
    if (deserializeJson(in, web.arg("plain"))) { web.send(400, "text/plain", "bad json"); return; }
    if (!pcaOk && !servoBegin()) { web.send(503, "text/plain", "servo board not found - check wiring and the A0 address pad"); return; }
    int ch = in["ch"] | 0;
    bool ok;
    if (in["off"] | false) ok = servoPulse(ch, 0);
    else if (in["us"].is<int>()) ok = servoPulse(ch, constrain(in["us"].as<int>(), 400, 2600));
    else ok = servoAngle(ch, in["angle"] | 90.0f);
    if (!ok) pcaOk = false;
    web.send(ok ? 200 : 500, "text/plain", ok ? "ok" : "I2C write failed");
  });
  // settings: {"addr":65,"head":{"ch":0,"rest":30,"out":120},"tail":{...}}
  web.on("/api/servo/cfg", HTTP_POST, [&web] {
    PDoc in;
    if (deserializeJson(in, web.arg("plain"))) { web.send(400, "text/plain", "bad json"); return; }
    JsonObject s = servoCfg();
    if (in["addr"].is<int>()) s["addr"] = constrain(in["addr"].as<int>(), 0x41, 0x7F);
    if (in["maxhold"].is<int>()) s["maxhold"] = constrain(in["maxhold"].as<int>(), 2, 30);
    for (const char *part : {"head", "tail"}) {
      if (!in[part].is<JsonObject>()) continue;
      for (JsonPair kv : in[part].as<JsonObject>()) s[part][kv.key()] = kv.value();
    }
    if (!savePersonas()) { web.send(507, "text/plain", "Couldn't save: Billy's storage is full"); return; }
    servoBegin();
    servoLoadCfg();
    web.send(200, "text/plain", pcaOk ? "ok" : "saved, but no servo board found at that address");
  });
}
