#pragma once
// =====================================================================
//  SassyBass Cam (build with -DSASSY_CAMERA)
//
//  - OV2640/OV3660/OV5640 on the Waveshare ESP32-S3-AUDIO-Board camera slot
//  - On-device detection with Espressif ESP-DL models (person, dog, cat, face),
//    ~120 ms per model on core 0 while Billy waits for his wake word.
//    Something you picked walks into view -> Billy starts a chat and greets it.
//  - Live view + detection boxes on the web page, and a "look" tool so Gemini
//    can see a snapshot when asked "what do you see?".
//  - Models (~0.5 MB each) are downloaded once from the GitHub Pages site
//    into flash storage (LittleFS), so they survive updates.
//
//  Settings live in personasDoc["camera"] (so they're in the backup file).
// =====================================================================
#ifdef SASSY_CAMERA
#include "esp_camera.h"
#include "img_converters.h"
#include <LittleFS.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include "base64.h"
#include "dl_model_base.hpp"
#include "dl_detect_base.hpp"
#include "dl_detect_espdet_postprocessor.hpp"
#include "dl_detect_pico_postprocessor.hpp"
#include "dl_image_preprocessor.hpp"
#include "dl_detect_msr_postprocessor.hpp"
#include "dl_detect_mnp_postprocessor.hpp"
#include "dl_feat_base.hpp"
#include "dl_feat_image_preprocessor.hpp"
#include "dl_feat_postprocessor.hpp"
#include "dl_recognition_database.hpp"
#include "persona.h"
#include "logtee.h"
#include "ota.h"
#include <Preferences.h>
extern Preferences prefs;

// Waveshare ESP32-S3-AUDIO-Board camera pins (from Waveshare's own camera demo).
// SCCB shares the board I2C bus (GPIO10/11) that Wire already runs on.
#define CAM_PIN_XCLK  43
#define CAM_PIN_PCLK  44
#define CAM_PIN_VSYNC 21
#define CAM_PIN_HREF  1
#define CAM_PIN_D0    2
#define CAM_PIN_D1    17
#define CAM_PIN_D2    18
#define CAM_PIN_D3    39
#define CAM_PIN_D4    45
#define CAM_PIN_D5    46
#define CAM_PIN_D6    47
#define CAM_PIN_D7    48
#define CAM_EXIO_PWDN 5     // TCA9555 EXIO5: LOW = camera powered
#define CAM_EXIO_SEL  6     // TCA9555 EXIO6: HIGH = GPIO43/44 routed to the camera

#ifndef MODELS_URL
#define MODELS_URL "https://snydergj.github.io/SassyBass/models/"
#endif

void tcaWrite(uint8_t reg, uint8_t val);
void wakeStop();
bool wakeStart();
bool billyChatting();
uint8_t tcaRead(uint8_t reg);

// ---------------------------------------------------------------- models
enum { K_PICO, K_ESPDET, K_FACE };
struct CamModel {
  const char *id, *label, *file, *file2;
  int kind;                        // pedestrian = Pico post-processor, dog/cat = ESPDet, face = MSR+MNP (gives eye/nose/mouth points for recognition)
  dl::detect::Detect *det;
};
CamModel camModels[] = {
  {"person", "person", "person.espdl",   nullptr,          K_PICO,   nullptr},
  {"dog",    "dog",    "dog.espdl",      nullptr,          K_ESPDET, nullptr},
  {"cat",    "cat",    "cat.espdl",      nullptr,          K_ESPDET, nullptr},
  {"face",   "face",   "face_msr.espdl", "face_mnp.espdl", K_FACE,   nullptr},
};
const int NUM_CAM_MODELS = sizeof(camModels) / sizeof(camModels[0]);
const int FACE_IDX = 3;
#define FACEID_FILE "faceid.espdl"
#define FACE_DB "/littlefs/faces.db"

static dl::Model *loadModelFile(const char *path) {
  dl::Model *m = new dl::Model(path, fbs::MODEL_LOCATION_IN_SDCARD);   // "SD card" = any file path (LittleFS here)
  m->minimize();
  return m;
}

// Two-stage face detector from ESP-DL's human_face_detect (MSR finds candidates, MNP refines + 5 landmarks)
class FaceMSR : public dl::detect::DetectImpl {
public:
  FaceMSR(const char *path) {
    m_model = loadModelFile(path);
    m_image_preprocessor = new dl::image::ImagePreprocessor(m_model, {0, 0, 0}, {1, 1, 1}, true);
    m_postprocessor = new dl::detect::MSRPostprocessor(m_model, m_image_preprocessor, 0.5f, 0.5f, 10,
      {{8, 8, 9, 9, {{16, 16}, {32, 32}}}, {16, 16, 9, 9, {{64, 64}, {128, 128}}}});
  }
};
class FaceMNP {
public:
  dl::Model *m_model;
  dl::image::ImagePreprocessor *m_pre;
  dl::detect::MNPPostprocessor *m_post;
  FaceMNP(const char *path) {
    m_model = loadModelFile(path);
    m_pre = new dl::image::ImagePreprocessor(m_model, {0, 0, 0}, {1, 1, 1}, true);
    m_post = new dl::detect::MNPPostprocessor(m_model, m_pre, 0.5f, 0.5f, 10, {{1, 1, 0, 0, {{48, 48}}}});
  }
  ~FaceMNP() { delete m_model; delete m_pre; delete m_post; }
  std::list<dl::detect::result_t> &run(const dl::image::img_t &img, std::list<dl::detect::result_t> &cands) {
    m_post->clear_result();
    for (auto &c : cands) {
      int cx = (c.box[0] + c.box[2]) >> 1, cy = (c.box[1] + c.box[3]) >> 1;
      int side = std::max(c.box[2] - c.box[0], c.box[3] - c.box[1]);
      c.box[0] = cx - (side >> 1); c.box[1] = cy - (side >> 1);
      c.box[2] = c.box[0] + side;  c.box[3] = c.box[1] + side;
      c.limit_box(img.width, img.height);
      m_pre->preprocess(img, c.box);
      m_model->run();
      m_post->postprocess();
    }
    m_post->nms();
    return m_post->get_result(img.width, img.height);
  }
};
class FaceDet : public dl::detect::Detect {
  FaceMSR m_msr; FaceMNP m_mnp;
public:
  FaceDet(const char *p1, const char *p2) : m_msr(p1), m_mnp(p2) {}
  std::list<dl::detect::result_t> &run(const dl::image::img_t &img) override { return m_mnp.run(img, m_msr.run(img)); }
  dl::detect::Detect &set_score_thr(float t, int idx) override { if (idx == 0) m_msr.set_score_thr(t); else m_mnp.m_post->set_score_thr(t); return *this; }
  dl::detect::Detect &set_nms_thr(float t, int idx) override { if (idx == 0) m_msr.set_nms_thr(t); else m_mnp.m_post->set_nms_thr(t); return *this; }
  dl::Model *get_raw_model(int idx) override { return idx == 0 ? m_msr.get_raw_model() : m_mnp.m_model; }
};

// Face "fingerprint" model (MobileFaceNet) from ESP-DL's human_face_recognition
class FaceFeat : public dl::feat::FeatImpl {
public:
  FaceFeat(const char *path) {
    m_model = loadModelFile(path);
    m_image_preprocessor = new dl::image::FeatImagePreprocessor(m_model, {127.5, 127.5, 127.5}, {127.5, 127.5, 127.5}, true);
    m_postprocessor = new dl::feat::FeatPostprocessor(m_model);
  }
};
FaceFeat *camFeat = nullptr;
dl::recognition::DataBase *camFaceDb = nullptr;

class CamDetector : public dl::detect::DetectImpl {
public:
  CamDetector(const char *path, bool pico) {
    m_model = new dl::Model(path, fbs::MODEL_LOCATION_IN_SDCARD);   // "SD card" = any file path (LittleFS here)
    m_model->minimize();
    const std::vector<dl::detect::anchor_point_stage_t> anchors = {{8, 8, 4, 4}, {16, 16, 8, 8}, {32, 32, 16, 16}};
    if (pico) {
      m_image_preprocessor = new dl::image::ImagePreprocessor(m_model, {0, 0, 0}, {1, 1, 1});
      m_postprocessor = new dl::detect::PicoPostprocessor(m_model, m_image_preprocessor, 0.35f, 0.5f, 10, anchors);
    } else {
      m_image_preprocessor = new dl::image::ImagePreprocessor(m_model, {0, 0, 0}, {255, 255, 255});
      m_image_preprocessor->enable_letterbox({114, 114, 114});
      m_postprocessor = new dl::detect::ESPDetPostProcessor(m_model, m_image_preprocessor, 0.35f, 0.6f, 10, anchors);
    }
  }
};

static String modelPath(const char *file) { return String("/models/") + file; }
static String modelPath(const CamModel &m) { return modelPath(m.file); }
static bool modelHave(const CamModel &m) {
  return LittleFS.exists(modelPath(m.file)) && (!m.file2 || LittleFS.exists(modelPath(m.file2)));
}

// ---------------------------------------------------------------- state
bool camReady = false;
String camSensor = "none";
SemaphoreHandle_t camMutex = nullptr;
volatile bool camDetectAllowed = false;      // false while chatting
volatile bool camModelsDirty = true;          // settings changed: (un)load models
volatile const char *camTrigger = nullptr;    // set by the detect task, consumed by loop()
volatile uint32_t camLastChatEnd = 0;
volatile bool camDisarm = false;              // a chat just ended: wait for cooldown + absence
volatile uint32_t camLastViewer = 0;          // web live view polled recently
volatile float camFps = 0;
volatile bool camNeedDownload = false;
String camStatus = "";

struct CamBox { char label[24]; float score; int x0, y0, x1, y1; };
CamBox camBoxes[12];
volatile int camBoxCount = 0;
volatile uint32_t camBoxesAt = 0;

// Who the camera recognised last (detect task writes, loop reads)
char camSeenName[24] = "";
volatile uint32_t camSeenAt = 0;
volatile bool camEnrolling = false;

// id -> name table for the detect task (never reads personasDoc)
struct CamIdName { uint16_t id; char name[24]; };
CamIdName camIdNames[64];
volatile int camIdCount = 0;

JsonObject camCfg() {
  JsonObject c = personasDoc["camera"];
  if (c.isNull()) {
    c = personasDoc["camera"].to<JsonObject>();
    c["trigger"] = true;
    c["classes"].to<JsonArray>().add("person");
    c["score"] = 60;          // % confidence needed
    c["cooldown"] = 300;      // s after a chat before the camera can start another
    c["rearm"] = 20;          // s the target must be gone before it can trigger again
    c["snapshot"] = true;     // send Gemini a picture with the greeting
    c["vflip"] = false;
    c["hmirror"] = false;
  }
  if (!c["people"].is<JsonArray>()) c["people"].to<JsonArray>();
  if (!c["sensor"].is<JsonObject>()) c["sensor"].to<JsonObject>();
  if (!c["match"].is<int>()) c["match"] = 50;   // face match: % similarity needed
  return c;
}
int camPeopleCount() { return camCfg()["people"].size(); }

bool camClassOn(const char *id) {          // loop()/web context only
  for (JsonVariant v : camCfg()["classes"].as<JsonArray>()) if (v == id) return true;
  return false;
}

// Plain copy of the settings for the detect task (it must never touch personasDoc,
// which the web handlers can rewrite at any time).
struct CamSettings { bool trigger = true; int score = 60, cooldown = 300, rearm = 20, match = 50; bool cls[4] = {true, false, false, false};
                     bool faceTrigger = false, recog = false; };
volatile CamSettings camSet;

// Face detection is needed for the "face" trigger and for recognising people.
bool camWantModel(int i) {
  if (i == FACE_IDX) return camClassOn("face") || camPeopleCount() > 0 || camEnrolling;
  return camClassOn(camModels[i].id);
}
bool camWantRecog() { return camPeopleCount() > 0 || camEnrolling; }

void camNeededFiles(std::vector<String> &out) {
  for (int i = 0; i < NUM_CAM_MODELS; i++) {
    if (!camWantModel(i)) continue;
    out.push_back(camModels[i].file);
    if (camModels[i].file2) out.push_back(camModels[i].file2);
  }
  if (camWantRecog()) out.push_back(FACEID_FILE);
}

// Delete model files nothing needs any more (the Cam build's storage is only 3 MB).
void camPruneModels() {
  std::vector<String> need; camNeededFiles(need);
  File dir = LittleFS.open("/models");
  if (!dir) return;
  std::vector<String> drop;
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    String n = f.name();
    bool keep = false;
    for (auto &x : need) if (n == x) keep = true;
    if (!keep) drop.push_back(n);
  }
  dir.close();
  for (auto &n : drop) { LittleFS.remove("/models/" + n); Log.printf("[cam] deleted unused model %s\n", n.c_str()); }
}

size_t storageFree() { return LittleFS.totalBytes() - LittleFS.usedBytes(); }
#define STORAGE_RESERVE (160 * 1024)    // always leave room for settings, personas, memory, faces

bool camModelsMissing() {
  std::vector<String> f; camNeededFiles(f);
  for (auto &n : f) if (!LittleFS.exists(modelPath(n.c_str()))) return true;
  return false;
}

void camApplySettings();

// Called from loop() with the wake engine stopped (TLS needs the RAM).
bool camDownloadModels() {
  bool ok = true;
  LittleFS.mkdir("/models");
  camPruneModels();
  std::vector<String> files; camNeededFiles(files);
  for (auto &file : files) {
    if (LittleFS.exists(modelPath(file.c_str()))) continue;
    String url = String(MODELS_URL) + file;
    camStatus = "downloading " + file + "...";
    Log.printf("[cam] downloading %s\n", url.c_str());
    NetworkClientSecure client; secureClient(client);
    HTTPClient http;
    http.setTimeout(15000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (!http.begin(client, url)) { ok = false; continue; }
    int code = http.GET();
    int len = http.getSize();
    if (code != 200) { Log.printf("[cam] model download failed (%d)\n", code); http.end(); ok = false; continue; }
    if (len > 0 && (size_t)len + STORAGE_RESERVE > storageFree()) {
      Log.printf("[cam] not enough storage for %s (%d KB needed, %u KB free) - turn off some classes\n", file.c_str(),
                 len / 1024, (unsigned)(storageFree() / 1024));
      camStatus = "not enough storage for " + file + " - turn off dog or cat detection";
      http.end(); ok = false; continue;
    }
    String tmp = modelPath(file.c_str()) + ".part";
    File f = LittleFS.open(tmp, "w");
    int got = f ? http.writeToStream(&f) : -1;
    if (f) f.close();
    http.end();
    if (got <= 0 || (len > 0 && got != len)) {
      Log.printf("[cam] model download incomplete (%d of %d bytes)\n", got, len);
      LittleFS.remove(tmp); ok = false; continue;
    }
    LittleFS.rename(tmp, modelPath(file.c_str()));
    Log.printf("[cam] saved %s (%d bytes)\n", file.c_str(), got);
  }
  if (ok) camStatus = "";
  else if (!camStatus.startsWith("not enough")) camStatus = "model download failed - will retry";
  camApplySettings();
  return ok;
}

// ---------------------------------------------------------------- camera
static void exioPort0(uint8_t bit, bool high) {
  uint8_t out = tcaRead(0x02), cfg = tcaRead(0x06);
  out = high ? (out | (1 << bit)) : (out & ~(1 << bit));
  tcaWrite(0x02, out);
  tcaWrite(0x06, cfg & ~(1 << bit));       // make it an output
}

void camApplySettings() {
  JsonObject c = camCfg();
  camSet.trigger = c["trigger"] | true;
  camSet.score = c["score"] | 60;
  camSet.cooldown = c["cooldown"] | 300;
  camSet.rearm = c["rearm"] | 20;
  camSet.match = c["match"] | 50;
  for (int i = 0; i < NUM_CAM_MODELS; i++)
    camSet.cls[i] = camWantModel(i) && modelHave(camModels[i]);
  camSet.faceTrigger = camClassOn("face");
  camSet.recog = camWantRecog() && LittleFS.exists(modelPath(FACEID_FILE));
  // id -> name table for the detect task
  int n = 0;
  for (JsonObject p : c["people"].as<JsonArray>())
    for (JsonVariant id : p["ids"].as<JsonArray>())
      if (n < 64) { camIdNames[n].id = id.as<int>(); strlcpy(camIdNames[n].name, p["name"] | "someone", 24); n++; }
  camIdCount = n;
  camModelsDirty = true;
  sensor_t *s = esp_camera_sensor_get();
  if (!s) return;
  s->set_vflip(s, (c["vflip"] | false) ? 1 : 0);
  s->set_hmirror(s, (c["hmirror"] | false) ? 1 : 0);
  JsonObject q = c["sensor"];
  s->set_brightness(s, q["brightness"] | 0);
  s->set_contrast(s, q["contrast"] | 0);
  s->set_saturation(s, q["saturation"] | 0);
  s->set_special_effect(s, q["effect"] | 0);
  s->set_whitebal(s, (q["awb"] | true) ? 1 : 0);
  s->set_wb_mode(s, q["wb_mode"] | 0);
  s->set_exposure_ctrl(s, (q["aec"] | true) ? 1 : 0);
  s->set_ae_level(s, q["ae_level"] | 0);
  s->set_aec_value(s, q["aec_value"] | 300);
  s->set_gain_ctrl(s, (q["agc"] | true) ? 1 : 0);
  s->set_agc_gain(s, q["agc_gain"] | 0);
  s->set_gainceiling(s, (gainceiling_t)(q["gainceiling"] | 2));
  s->set_lenc(s, (q["lenc"] | true) ? 1 : 0);
}

bool camBegin() {
  exioPort0(CAM_EXIO_SEL, true);
  exioPort0(CAM_EXIO_PWDN, false);
  delay(60);

  camera_config_t cfg = {};
  cfg.ledc_channel = LEDC_CHANNEL_7;        // the motors' ledcAttach() takes the low channels
  cfg.ledc_timer = LEDC_TIMER_3;
  cfg.pin_d0 = CAM_PIN_D0; cfg.pin_d1 = CAM_PIN_D1; cfg.pin_d2 = CAM_PIN_D2; cfg.pin_d3 = CAM_PIN_D3;
  cfg.pin_d4 = CAM_PIN_D4; cfg.pin_d5 = CAM_PIN_D5; cfg.pin_d6 = CAM_PIN_D6; cfg.pin_d7 = CAM_PIN_D7;
  cfg.pin_xclk = CAM_PIN_XCLK; cfg.pin_pclk = CAM_PIN_PCLK;
  cfg.pin_vsync = CAM_PIN_VSYNC; cfg.pin_href = CAM_PIN_HREF;
  cfg.pin_sccb_sda = -1; cfg.pin_sccb_scl = -1;
  cfg.sccb_i2c_port = 0;                    // reuse the Wire bus
  cfg.pin_pwdn = -1; cfg.pin_reset = -1;
  cfg.xclk_freq_hz = 20000000;
  cfg.pixel_format = PIXFORMAT_RGB565;      // what the detectors want; JPEG made on demand
  cfg.frame_size = FRAMESIZE_QVGA;          // 320x240
  cfg.fb_count = 1;
  cfg.fb_location = CAMERA_FB_IN_PSRAM;
  cfg.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  esp_err_t err = esp_camera_init(&cfg);
  if (err != ESP_OK) {
    Log.printf("[cam] no camera found (0x%x) - camera features off\n", err);
    exioPort0(CAM_EXIO_PWDN, true);
    return false;
  }
  sensor_t *s = esp_camera_sensor_get();
  if (s) {
    camera_sensor_info_t *info = esp_camera_sensor_get_info(&s->id);
    camSensor = info ? info->name : "camera";
  }
  camMutex = xSemaphoreCreateMutex();
  camApplySettings();
  camReady = true;
  Log.printf("[cam] %s ready (320x240)\n", camSensor.c_str());
  return true;
}

// Grab a frame and JPEG it (live view / Gemini). quality 0-100.
bool camJpeg(uint8_t **jpg, size_t *len, int quality = 70) {
  if (!camReady) return false;
  if (xSemaphoreTake(camMutex, pdMS_TO_TICKS(1500)) != pdTRUE) return false;
  camera_fb_t *fb = esp_camera_fb_get();
  bool ok = false;
  if (fb) { ok = frame2jpg(fb, quality, jpg, len); esp_camera_fb_return(fb); }
  xSemaphoreGive(camMutex);
  return ok;
}

// Fresh snapshot as base64 JPEG (for the Gemini "look" tool / greeting).
bool camSnapshotB64(String &out) {
  if (!camReady) return false;
  if (xSemaphoreTake(camMutex, pdMS_TO_TICKS(1500)) == pdTRUE) {   // drop the stale buffered frame
    camera_fb_t *fb = esp_camera_fb_get(); if (fb) esp_camera_fb_return(fb);
    xSemaphoreGive(camMutex);
  }
  uint8_t *jpg = nullptr; size_t len = 0;
  if (!camJpeg(&jpg, &len, 80)) return false;
  out = base64::encode(jpg, len);
  free(jpg);
  return out.length() > 0;
}

// ---------------------------------------------------------------- detection task
volatile bool camInferring = false;

// Pause detection and wait for the current inference to finish (before (un)loading models).
void camPauseAndWait() {
  camDetectAllowed = false;
  for (int i = 0; i < 100 && camInferring; i++) delay(20);
}

// Only from loop()/setup() with detection paused and the wake engine stopped:
// opening a model file needs internal RAM the wake engine otherwise holds.
static size_t psramLargest() { return heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM); }
// Rough PSRAM needed to load each model (weights + working memory, which must be one contiguous block)
#define NEED_RECOG  (1100 * 1024)
#define NEED_DETECT (450 * 1024)
volatile bool camSafeMode = false;      // models crashed last boot: don't load any until settings change

void camLoadModels() {
  camModelsDirty = false;
  if (camSafeMode) return;
  // Recognition first: its working memory needs the biggest single block of PSRAM
  if (camSet.recog && !camFeat) {
    if (psramLargest() < NEED_RECOG) {
      Log.printf("[cam] not enough free PSRAM for face recognition (largest block %u KB) - turn off some camera classes\n",
                 (unsigned)(psramLargest() / 1024));
      camStatus = "not enough memory for face recognition - turn off dog/cat detection";
      camSet.recog = false;
    } else {
      Log.println("[cam] loading face recognition model");
      heap_caps_malloc_extmem_enable(0);
      camFeat = new FaceFeat((String("/littlefs") + modelPath(FACEID_FILE)).c_str());
      camFaceDb = new dl::recognition::DataBase(FACE_DB, camFeat->get_feat_len());
      heap_caps_malloc_extmem_enable(2048);
      Log.printf("[cam] face recognition ready, %d face photos (PSRAM largest block now %u KB)\n", camFaceDb->get_num_feats(),
                 (unsigned)(psramLargest() / 1024));
    }
  } else if (!camSet.recog && camFeat) {
    delete camFeat; camFeat = nullptr;
    delete camFaceDb; camFaceDb = nullptr;
  }
  for (int i = 0; i < NUM_CAM_MODELS; i++) {
    CamModel &m = camModels[i];
    bool want = camSet.cls[i];
    if (want && !m.det && psramLargest() < NEED_DETECT) {
      Log.printf("[cam] not enough free PSRAM for the %s model (largest block %u KB) - skipped\n", m.label, (unsigned)(psramLargest() / 1024));
      camStatus = String("not enough memory for the ") + m.label + " model - turn off some classes";
      camSet.cls[i] = false;
      continue;
    }
    if (want && !m.det) {
      String p = String("/littlefs") + modelPath(m);
      Log.printf("[cam] loading %s model (internal free %u)\n", m.label, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
      heap_caps_malloc_extmem_enable(0);      // the model's hundreds of small objects -> PSRAM, not internal RAM
      if (m.kind == K_FACE) m.det = new FaceDet(p.c_str(), (String("/littlefs") + modelPath(m.file2)).c_str());
      else m.det = new CamDetector(p.c_str(), m.kind == K_PICO);
      heap_caps_malloc_extmem_enable(2048);
      Log.printf("[cam] %s model loaded (internal free %u)\n", m.label, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    } else if (!want && m.det) {
      delete m.det; m.det = nullptr;
      Log.printf("[cam] unloaded %s model\n", m.label);
    }
  }
}

// Crash guard for model loading (like the wake word's): a panic while loading -> next boot skips them.
void camLoadModelsGuarded() {
  prefs.begin("billy", false);
  bool crashed = prefs.getBool("camtry", false) && esp_reset_reason() == ESP_RST_PANIC;
  if (crashed) {
    camSafeMode = true;
    camStatus = "camera models crashed the Captain last boot - detection is off. Turn off some classes (or save any camera setting) to try again.";
    Log.println("!! camera models crashed last boot - not loading them (save a camera setting to retry)");
  }
  prefs.putBool("camtry", true);
  prefs.end();
  camLoadModels();
  prefs.begin("billy", false); prefs.putBool("camtry", false); prefs.end();
}

static const char *camNameForId(uint16_t id) {
  int n = camIdCount;
  for (int i = 0; i < n; i++) if (camIdNames[i].id == id) return camIdNames[i].name;
  return nullptr;
}

// Identify the biggest face in a detection result. Returns name or nullptr.
static const char *camRecognize(const dl::image::img_t &img, const std::list<dl::detect::result_t> &faces, float *sim = nullptr) {
  if (!camFeat || !camFaceDb || faces.empty() || camFaceDb->get_num_feats() == 0) return nullptr;
  auto big = std::max_element(faces.begin(), faces.end(),
                              [](const dl::detect::result_t &a, const dl::detect::result_t &b) { return a.box_area() < b.box_area(); });
  if (big->keypoint.size() < 10) return nullptr;
  auto *feat = camFeat->run(img, big->keypoint);
  auto res = camFaceDb->query_feat(feat, camSet.match / 100.0f, 1);
  if (res.empty()) return nullptr;
  if (sim) *sim = res[0].similarity;
  return camNameForId(res[0].id);
}

static void camDetectTask(void *) {
  uint8_t *frame = (uint8_t *)ps_malloc(320 * 240 * 2);
  uint32_t lastSeen = 0, armedAfter = millis() + 10000;   // let things settle after boot
  int hits = 0;
  bool armed = true;
  uint32_t tFps = millis(); int nFps = 0;
  for (;;) {
    bool trig = camSet.trigger;
    bool viewer = millis() - camLastViewer < 4000;
    if (!camDetectAllowed || (!trig && !viewer)) { camBoxCount = 0; vTaskDelay(pdMS_TO_TICKS(250)); continue; }

    if (camModelsDirty) { vTaskDelay(pdMS_TO_TICKS(200)); continue; }   // loop() is about to reload
    camInferring = true;
    bool any = false;
    for (auto &m : camModels) if (m.det) any = true;
    if (!any || !camDetectAllowed) { camInferring = false; vTaskDelay(pdMS_TO_TICKS(500)); continue; }

    // copy the frame out so the live view isn't blocked while the models run
    int w = 0, h = 0;
    if (xSemaphoreTake(camMutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
      camera_fb_t *fb = esp_camera_fb_get();
      if (fb && fb->format == PIXFORMAT_RGB565 && fb->len <= 320 * 240 * 2) {
        memcpy(frame, fb->buf, fb->len); w = fb->width; h = fb->height;
      }
      if (fb) esp_camera_fb_return(fb);
      xSemaphoreGive(camMutex);
    }
    if (!w) { camInferring = false; vTaskDelay(pdMS_TO_TICKS(200)); continue; }

    dl::image::img_t img = {frame, (uint16_t)w, (uint16_t)h, dl::image::DL_IMAGE_PIX_TYPE_RGB565BE};
    float thr = camSet.score / 100.0f;
    CamBox boxes[12]; int nb = 0;
    const char *best = nullptr; float bestScore = 0;
    static uint32_t lastRecog = 0;
    for (int i = 0; i < NUM_CAM_MODELS; i++) {
      CamModel &m = camModels[i];
      if (!m.det || !camDetectAllowed) continue;
      auto &res = m.det->run(img);
      const char *who = nullptr;
      if (m.kind == K_FACE && camSet.recog && !res.empty() && millis() - lastRecog > 700) {
        lastRecog = millis();
        float sim = 0;
        who = camRecognize(img, res, &sim);
        if (who) { strlcpy(camSeenName, who, sizeof camSeenName); camSeenAt = millis(); }
      }
      for (auto &r : res) {
        if (r.score < thr || r.box.size() < 4) continue;
        if (nb < 12) {
          CamBox &b = boxes[nb++];
          strlcpy(b.label, (m.kind == K_FACE && who && res.size() == 1) ? who : m.label, sizeof b.label);
          b.score = r.score; b.x0 = r.box[0]; b.y0 = r.box[1]; b.x1 = r.box[2]; b.y1 = r.box[3];
        }
        bool counts = m.kind != K_FACE || camSet.faceTrigger;   // face model may only be running for recognition
        if (counts && r.score > bestScore) { bestScore = r.score; best = m.label; }
      }
    }
    camInferring = false;
    memcpy(camBoxes, boxes, sizeof(CamBox) * nb);
    camBoxCount = nb; camBoxesAt = millis();
    nFps++;
    if (millis() - tFps > 2000) { camFps = nFps * 1000.0f / (millis() - tFps); nFps = 0; tFps = millis(); }

    // ---- trigger: seen twice in a row, after it was gone for a while and the cooldown passed
    uint32_t now = millis();
    if (best) { hits++; lastSeen = now; } else hits = 0;
    if (camDisarm) { camDisarm = false; armed = false; }   // any chat (wake word, button or camera) resets it
    uint32_t cooldown = (uint32_t)camSet.cooldown * 1000, rearm = (uint32_t)camSet.rearm * 1000;
    if (!armed && now - lastSeen > rearm && now - camLastChatEnd > cooldown) armed = true;
    if (trig && armed && now > armedAfter && hits >= 2 && camDetectAllowed && !camTrigger) {
      camTrigger = best;   // labels are string literals, safe to hand over
      armed = false; hits = 0;
      Log.printf("[cam] spotted a %s (%.0f%%) - waking the Captain\n", best, bestScore * 100);
    }
    vTaskDelay(pdMS_TO_TICKS(30));
  }
}

void camStartTask() {
  if (camReady) xTaskCreatePinnedToCore(camDetectTask, "camdet", 12288, NULL, 1, NULL, 0);
}

void camSetDetecting(bool on) {
  camDetectAllowed = on;
  if (!on) camBoxCount = 0;
}
void camChatEnded() { camLastChatEnd = millis(); camDisarm = true; }

// ---------------------------------------------------------------- Gemini helpers
static String camPersonNotes(const char *name) {
  for (JsonObject p : camCfg()["people"].as<JsonArray>())
    if (strcasecmp(p["name"] | "", name) == 0) return p["notes"] | "";
  return "";
}

// What Billy is told when the camera wakes him.
String camGreeting(const char *what, bool snapshot) {
  String w = strcmp(what, "face") == 0 ? "person" : what;
  String who = (millis() - camSeenAt < 6000 && camSeenName[0]) ? String(camSeenName) : String("");
  String custom = activePersona()["camgreet"] | "";      // persona-specific camera greeting (e.g. "burglar alarm")
  custom.trim();
  if (custom.length()) {
    String s = "(Your camera just spotted a " + w + (who.length() ? " - it's " + who : String("")) + ". " + custom;
    if (snapshot) s += " You can use what you see in the picture.";
    return s + ")";
  }
  String s = "(Your camera just spotted ";
  if (who.length()) {
    s += who + " - you recognise them";
    String n = camPersonNotes(who.c_str());
    if (n.length()) s += " (" + n + ")";
    s += ". Greet " + who + " by name in one short sentence, in character, personalised to what you know about them";
  } else {
    s += "a " + w + " in front of you" + (w == "person" ? String("") : String(" - an animal, so talk to it like you would a pet")) +
         ". Nobody said anything yet. Greet them in one short sentence, in character";
  }
  if (snapshot) s += ", and you can comment on something you see in the picture";
  return s + ".)";
}

// Called by the look tool during a chat (detect task is paused then): who's in frame right now?
String camWhoIsHere() {
  if (!camFeat || !camModels[FACE_IDX].det || !camReady) return "";
  uint8_t *frame = (uint8_t *)ps_malloc(320 * 240 * 2);
  if (!frame) return "";
  int w = 0, h = 0;
  if (xSemaphoreTake(camMutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (fb && fb->format == PIXFORMAT_RGB565 && fb->len <= 320 * 240 * 2) { memcpy(frame, fb->buf, fb->len); w = fb->width; h = fb->height; }
    if (fb) esp_camera_fb_return(fb);
    xSemaphoreGive(camMutex);
  }
  String out;
  if (w) {
    dl::image::img_t img = {frame, (uint16_t)w, (uint16_t)h, dl::image::DL_IMAGE_PIX_TYPE_RGB565BE};
    auto &faces = camModels[FACE_IDX].det->run(img);
    const char *who = camRecognize(img, faces);
    if (who) out = who;
  }
  free(frame);
  return out;
}

// Added to the system instructions so Gemini knows the people Billy can recognise.
String camPeopleInstructions() {
  JsonArray ps = camCfg()["people"];
  if (ps.size() == 0) return "";
  String s = "\n\nPeople your camera can recognise (when the camera or the look tool tells you one of them is here, "
             "use their name and what you know about them):\n";
  for (JsonObject p : ps) {
    s += String("- ") + (p["name"] | "someone");
    String n = p["notes"] | "";
    if (n.length()) s += ": " + n;
    s += "\n";
  }
  return s;
}

// ---------------------------------------------------------------- web
String camBoxesJson() {
  String s = "[";
  int n = camBoxCount;
  for (int i = 0; i < n; i++) {
    char b[96];
    snprintf(b, sizeof b, "%s{\"l\":\"%s\",\"s\":%d,\"b\":[%d,%d,%d,%d]}", i ? "," : "", camBoxes[i].label,
             (int)(camBoxes[i].score * 100), camBoxes[i].x0, camBoxes[i].y0, camBoxes[i].x1, camBoxes[i].y1);
    s += b;
  }
  return s + "]";
}

void camStateJson(JsonObject o) {
  o["sensor"] = camSensor;
  o["detecting"] = (bool)camDetectAllowed;
  o["fps"] = (int)(camFps * 10) / 10.0;
  o["status"] = camStatus.length() ? camStatus : (camModelsMissing() ? String("models will download shortly") : String(""));
  o["cfg"] = camCfg();
  JsonArray ms = o["models"].to<JsonArray>();
  for (auto &m : camModels) {
    JsonObject x = ms.add<JsonObject>();
    x["id"] = m.id; x["have"] = modelHave(m); x["loaded"] = m.det != nullptr;
  }
  o["recog"] = camFeat != nullptr;
  o["storage"] = String((LittleFS.usedBytes()) / 1024) + " of " + String(LittleFS.totalBytes() / 1024) + " KB used";
  o["seen"] = (millis() - camSeenAt < 5000) ? camSeenName : "";
}

// Enroll the biggest face in view as `name`. Runs in loop() context (web handler).
String camEnroll(const String &name, const String &notes) {
  if (billyChatting()) return "The Captain is chatting - try again when he's done";
  wakeStop(); camPauseAndWait();
  camEnrolling = true;
  if (camModelsMissing()) camDownloadModels();
  camApplySettings();
  camLoadModelsGuarded();
  String result;
  if (!camFeat || !camModels[FACE_IDX].det) result = "face models aren't available (download failed?)";
  else {
    uint8_t *frame = (uint8_t *)ps_malloc(320 * 240 * 2);
    int w = 0, h = 0;
    if (frame && xSemaphoreTake(camMutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
      camera_fb_t *fb = esp_camera_fb_get(); if (fb) esp_camera_fb_return(fb);   // drop the stale frame
      fb = esp_camera_fb_get();
      if (fb && fb->format == PIXFORMAT_RGB565 && fb->len <= 320 * 240 * 2) { memcpy(frame, fb->buf, fb->len); w = fb->width; h = fb->height; }
      if (fb) esp_camera_fb_return(fb);
      xSemaphoreGive(camMutex);
    }
    if (!w) result = "couldn't grab a camera frame";
    else {
      dl::image::img_t img = {frame, (uint16_t)w, (uint16_t)h, dl::image::DL_IMAGE_PIX_TYPE_RGB565BE};
      auto &faces = camModels[FACE_IDX].det->run(img);
      if (faces.empty()) result = "no face found - look straight at the Captain in good light, 2-4 feet away";
      else {
        auto big = std::max_element(faces.begin(), faces.end(),
          [](const dl::detect::result_t &a, const dl::detect::result_t &b) { return a.box_area() < b.box_area(); });
        auto *feat = camFeat->run(img, big->keypoint);
        if (camFaceDb->enroll_feat(feat) != ESP_OK) result = "couldn't save the face";
        else {
          auto q = camFaceDb->query_feat(feat, 0.9f, 1);
          int id = q.empty() ? camFaceDb->get_num_feats() : q[0].id;
          JsonArray ps = camCfg()["people"];
          JsonObject person;
          for (JsonObject p : ps) if (name.equalsIgnoreCase(p["name"] | "")) person = p;
          if (person.isNull()) { person = ps.add<JsonObject>(); person["name"] = name; person["ids"].to<JsonArray>(); }
          if (notes.length()) person["notes"] = notes;
          person["ids"].add(id);
          savePersonas();
          result = "ok";
          Log.printf("[cam] enrolled %s (face #%d, %u photos)\n", name.c_str(), id, (unsigned)person["ids"].size());
        }
      }
    }
    free(frame);
  }
  camEnrolling = false;
  camApplySettings();
  camLoadModelsGuarded();
  wakeStart(); camSetDetecting(true);
  return result;
}

String camForget(const String &name) {
  wakeStop(); camPauseAndWait();
  JsonArray ps = camCfg()["people"];
  for (size_t i = 0; i < ps.size(); i++) {
    JsonObject p = ps[i];
    if (!name.equalsIgnoreCase(p["name"] | "")) continue;
    if (camFaceDb) for (JsonVariant id : p["ids"].as<JsonArray>()) camFaceDb->delete_feat(id.as<int>());
    ps.remove(i);
    break;
  }
  savePersonas();
  camApplySettings();
  camLoadModelsGuarded();
  wakeStart(); camSetDetecting(true);
  return "ok";
}

void camRegisterWeb(WebServer &web) {
  web.on("/cam.jpg", HTTP_GET, [&web] {
    camLastViewer = millis();
    if (!camDetectAllowed) {     // chatting: don't let JPEG encoding + Wi-Fi sends starve the Gemini connection
      web.sendHeader("Retry-After", "2");
      web.send(503, "text/plain", "paused while the Captain is chatting");
      return;
    }
    uint8_t *jpg = nullptr; size_t len = 0;
    if (!camJpeg(&jpg, &len, 60)) { web.send(503, "text/plain", "no camera frame"); return; }
    web.sendHeader("Cache-Control", "no-store");
    web.sendHeader("X-Det", camBoxesJson());
    web.sendHeader("X-Det-Age", String(millis() - camBoxesAt));
    web.setContentLength(len);
    web.send(200, "image/jpeg", "");
    web.sendContent((const char *)jpg, len);
    free(jpg);
  });
  web.on("/api/cam", HTTP_POST, [&web] {
    PDoc in;
    if (deserializeJson(in, web.arg("plain"))) { web.send(400, "text/plain", "bad json"); return; }
    JsonObject c = camCfg();
    for (const char *k : {"trigger", "snapshot", "vflip", "hmirror"})
      if (in[k].is<bool>()) c[k] = in[k].as<bool>();
    for (const char *k : {"score", "cooldown", "rearm", "match"})
      if (in[k].is<int>()) c[k] = in[k].as<int>();
    if (in["sensor"].is<JsonObject>()) {
      JsonObject q = c["sensor"];
      for (JsonPair kv : in["sensor"].as<JsonObject>()) q[kv.key()] = kv.value();
    }
    if (in["classes"].is<JsonArray>()) {
      JsonArray a = c["classes"].to<JsonArray>();
      for (JsonVariant v : in["classes"].as<JsonArray>())
        for (auto &m : camModels) if (v == m.id) a.add(m.id);
    }
    c["score"] = constrain((int)(c["score"] | 60), 20, 95);
    if (!savePersonas()) { web.send(507, "text/plain", "Couldn't save: the Captain's storage is full"); return; }
    camSafeMode = false;
    camStatus = "";
    camApplySettings();
    if (camModelsMissing()) camNeedDownload = true;
    web.send(200, "text/plain", "ok");
  });
  web.on("/api/cam/enroll", HTTP_POST, [&web] {
    PDoc in;
    if (deserializeJson(in, web.arg("plain"))) { web.send(400, "text/plain", "bad json"); return; }
    String name = in["name"] | ""; name.trim();
    if (name.isEmpty() || name.length() > 23) { web.send(400, "text/plain", "enter a name (up to 23 letters)"); return; }
    String r = camEnroll(name, in["notes"] | "");
    web.send(r == "ok" ? 200 : 400, "text/plain", r);
  });
  web.on("/api/cam/forget", HTTP_POST, [&web] {
    PDoc in;
    if (deserializeJson(in, web.arg("plain"))) { web.send(400, "text/plain", "bad json"); return; }
    web.send(200, "text/plain", camForget(in["name"] | ""));
  });
  web.on("/api/cam/notes", HTTP_POST, [&web] {
    PDoc in;
    if (deserializeJson(in, web.arg("plain"))) { web.send(400, "text/plain", "bad json"); return; }
    for (JsonObject p : camCfg()["people"].as<JsonArray>())
      if (String(in["name"] | "").equalsIgnoreCase(p["name"] | "")) p["notes"] = in["notes"] | "";
    savePersonas();
    web.send(200, "text/plain", "ok");
  });
}
#endif  // SASSY_CAMERA
