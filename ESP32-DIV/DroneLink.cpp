#include "DroneLink.h"

#include "DroneLinkSignatures.h"
#include "config.h"
#include "shared.h"
#include "utils.h"
#include "icon.h"

#include <WiFi.h>
#include <esp_wifi.h>
#include <ctype.h>
#include <string.h>

namespace DroneLink {
namespace {

constexpr uint8_t  kChanFirst = 1;
constexpr uint8_t  kChanLast  = 13;
constexpr uint32_t kHopMs     = 300;
constexpr uint32_t kRedrawMs  = 250;
constexpr uint8_t  kMaxLinks  = 8;

/* One control link on screen: an aircraft's soft AP and, once seen, the
 * controller associated to it. */
struct Link {
  uint8_t  bssid[6];
  char     ssid[33];
  char     vendor[12];
  uint8_t  chan;
  int8_t   rssi;
  bool     ouiMatch;
  bool     ssidMatch;
  bool     controllerSeen;
  uint8_t  controller[6];
  uint32_t firstMs;
  uint32_t lastMs;
  uint16_t frames;
  bool     used;
};

Link     s_link[kMaxLinks];
uint8_t  s_linkCount = 0;
uint8_t  s_chan      = kChanFirst;
uint32_t s_frames    = 0;        // drone-ish frames seen, not total frames
bool     s_running   = false;
bool     s_dirty     = true;
uint32_t s_lastHop   = 0;
uint32_t s_lastDraw  = 0;
bool     s_alerted   = false;

/* ── the queue between the promiscuous callback and the loop ───────────────
 *
 * Same split as DroneScan: the callback runs in the Wi-Fi task and does only
 * the cheap recognition needed to decide whether a frame is worth keeping,
 * then copies the addresses out. All the labelling happens in loop(). */
constexpr uint8_t kQueueSlots = 6;

struct Slot {
  uint8_t kind;        // 0 = beacon / probe response, 1 = data
  uint8_t fc1;         // frame-control byte 2, for a data frame's DS bits
  uint8_t a1[6], a2[6], a3[6];
  uint8_t ssid[32];
  uint8_t ssidLen;
  int8_t  rssi;
  uint8_t chan;
};

volatile uint8_t s_qHead = 0;
volatile uint8_t s_qTail = 0;
Slot s_queue[kQueueSlots];
volatile uint32_t s_qDropped = 0;

constexpr uint8_t kLinesPerRow = 4;
char s_shownRow[kMaxLinks][kLinesPerRow][64];
char s_shownHdr[2][64];

void forgetDrawn() {
  memset(s_shownRow, 0, sizeof(s_shownRow));
  memset(s_shownHdr, 0, sizeof(s_shownHdr));
}

/* ── signature matching, shared by the callback and the loop ───────────────
 * Both read the const tables in DroneLinkSignatures.h; neither writes. */

const char* ouiVendor(const uint8_t* mac) {
  for (size_t i = 0; i < kOuiSigCount; i++) {
    if (memcmp(mac, kOuiSigs[i].oui, 3) == 0) return kOuiSigs[i].vendor;
  }
  return nullptr;
}

bool ciPrefix(const uint8_t* ssid, uint8_t len, const char* prefix) {
  for (uint8_t i = 0; prefix[i] != '\0'; i++) {
    if (i >= len) return false;
    if (tolower(ssid[i]) != tolower((uint8_t)prefix[i])) return false;
  }
  return true;
}

const char* nameVendor(const uint8_t* ssid, uint8_t len) {
  if (len == 0) return nullptr;
  for (size_t i = 0; i < kNameSigCount; i++) {
    if (ciPrefix(ssid, len, kNameSigs[i].prefix)) return kNameSigs[i].vendor;
  }
  return nullptr;
}

/* ── Wi-Fi ─────────────────────────────────────────────────────────────── */

void IRAM_ATTR onPacket(void* buf, wifi_promiscuous_pkt_type_t type) {
  if (!s_running) return;

  const wifi_promiscuous_pkt_t* pkt = (const wifi_promiscuous_pkt_t*)buf;
  const uint16_t len = pkt->rx_ctrl.sig_len;
  const uint8_t* p = pkt->payload;
  if (len < 24) return;

  const uint8_t subtype = p[0];
  const bool isBeacon = (subtype == 0x80 || subtype == 0x50);  // beacon/probe-resp
  const bool isData   = ((p[0] & 0x0C) == 0x08);

  uint8_t next;

  if (isBeacon) {
    /* SSID is the first tagged element, after the 12 fixed beacon fields. */
    uint8_t ssid[32];
    uint8_t slen = 0;
    if (len >= 38 && p[36] == 0x00) {
      uint8_t n = p[37];
      if (n <= 32 && (size_t)(38 + n) <= len) {
        memcpy(ssid, p + 38, n);
        slen = n;
      }
    }
    const bool oui  = ouiVendor(p + 16) != nullptr;     // BSSID is addr3
    const bool name = nameVendor(ssid, slen) != nullptr;
    if (!oui && !name) return;

    next = (uint8_t)((s_qHead + 1) % kQueueSlots);
    if (next == s_qTail) { s_qDropped++; return; }
    Slot& s = s_queue[s_qHead];
    s.kind = 0;
    s.fc1 = p[1];
    memcpy(s.a1, p + 4, 6);
    memcpy(s.a2, p + 10, 6);
    memcpy(s.a3, p + 16, 6);
    memcpy(s.ssid, ssid, slen);
    s.ssidLen = slen;
    s.rssi = pkt->rx_ctrl.rssi;
    s.chan = s_chan;
    s_qHead = next;
    return;
  }

  if (isData) {
    /* Keep it only if one of the three addresses is a drone block; loop()
     * works out which is the BSSID. */
    if (!ouiVendor(p + 4) && !ouiVendor(p + 10) && !ouiVendor(p + 16)) return;

    next = (uint8_t)((s_qHead + 1) % kQueueSlots);
    if (next == s_qTail) { s_qDropped++; return; }
    Slot& s = s_queue[s_qHead];
    s.kind = 1;
    s.fc1 = p[1];
    memcpy(s.a1, p + 4, 6);
    memcpy(s.a2, p + 10, 6);
    memcpy(s.a3, p + 16, 6);
    s.ssidLen = 0;
    s.rssi = pkt->rx_ctrl.rssi;
    s.chan = s_chan;
    s_qHead = next;
    return;
  }
}

void hopChannel() {
  s_chan++;
  if (s_chan > kChanLast) s_chan = kChanFirst;
  wifiSetChannel(s_chan);
}

/* ── the table ─────────────────────────────────────────────────────────── */

Link* findOrAdd(const uint8_t* bssid) {
  for (uint8_t i = 0; i < s_linkCount; i++) {
    if (s_link[i].used && memcmp(s_link[i].bssid, bssid, 6) == 0) {
      return &s_link[i];
    }
  }
  if (s_linkCount < kMaxLinks) {
    Link* l = &s_link[s_linkCount++];
    memset(l, 0, sizeof(*l));
    l->used = true;
    l->firstMs = millis();
    l->rssi = -127;
    memcpy(l->bssid, bssid, 6);
    return l;
  }
  /* Full: replace the one heard from longest ago. */
  Link* oldest = &s_link[0];
  for (uint8_t i = 1; i < s_linkCount; i++) {
    if (s_link[i].lastMs < oldest->lastMs) oldest = &s_link[i];
  }
  memset(oldest, 0, sizeof(*oldest));
  oldest->used = true;
  oldest->firstMs = millis();
  oldest->rssi = -127;
  memcpy(oldest->bssid, bssid, 6);
  return oldest;
}

bool isGroupAddr(const uint8_t* mac) { return (mac[0] & 0x01) != 0; }

void ingestBeacon(const Slot& s) {
  const char* ov = ouiVendor(s.a3);
  const char* nv = nameVendor(s.ssid, s.ssidLen);
  if (!ov && !nv) return;

  s_frames++;
  Link* l = findOrAdd(s.a3);
  l->ouiMatch  = l->ouiMatch  || (ov != nullptr);
  l->ssidMatch = l->ssidMatch || (nv != nullptr);
  snprintf(l->vendor, sizeof(l->vendor), "%s", ov ? ov : nv);
  if (s.ssidLen) {
    uint8_t n = s.ssidLen < 32 ? s.ssidLen : 32;
    memcpy(l->ssid, s.ssid, n);
    l->ssid[n] = '\0';
  }
  l->chan = s.chan;
  l->rssi = s.rssi;
  l->lastMs = millis();
  l->frames++;
  s_dirty = true;
}

void ingestData(const Slot& s) {
  const uint8_t toDS   = s.fc1 & 0x01;
  const uint8_t fromDS = s.fc1 & 0x02;
  const uint8_t *bssid, *station;

  if (!toDS && !fromDS)      { bssid = s.a3; station = s.a2; }
  else if (!toDS && fromDS)  { bssid = s.a2; station = s.a1; }  // from the AP
  else if (toDS && !fromDS)  { bssid = s.a1; station = s.a2; }  // to the AP
  else                       { return; }                        // WDS

  const char* ov = ouiVendor(bssid);
  if (!ov) return;                       // the drone block was the station's

  s_frames++;
  Link* l = findOrAdd(bssid);
  l->ouiMatch = true;
  if (l->vendor[0] == '\0') snprintf(l->vendor, sizeof(l->vendor), "%s", ov);
  if (!isGroupAddr(station)) {
    l->controllerSeen = true;
    memcpy(l->controller, station, 6);
  }
  l->chan = s.chan;
  l->rssi = s.rssi;
  l->lastMs = millis();
  l->frames++;
  s_dirty = true;
}

/* Likely on one kind of evidence; Strong when an OUI and an SSID agree, or a
 * controller is associated. */
bool isStrong(const Link& l) {
  return (l.ouiMatch && l.ssidMatch) || l.controllerSeen;
}

/* ── the detection alert ───────────────────────────────────────────────────
 * Edge-triggered on the table going from empty to occupied, re-armed when it
 * empties. The same shape as DroneScan's, pared down. */
constexpr uint16_t kBeepMs    = 140;
constexpr uint16_t kBeepGapMs = 70;
constexpr uint32_t kAlertHoldMs = 2000;

void linkAlert(const Link& l) {
  const int mw = 200, mh = 200;
  const int x = (PUEO_SCREEN_W - mw) / 2;
  const int kBlockH = mh + 60;
  const int y = (PUEO_SCREEN_H - kBlockH) * 2 / 3;
  const int cx = PUEO_SCREEN_W / 2;

  tft.fillScreen(TFT_BLACK);
  tft.setTextFont(2);
  tft.setTextDatum(TC_DATUM);

  tft.drawBitmap(x, y, bitmap_pueo_drone, mw, mh, UI_WARN);
  tft.setTextColor(UI_WARN, TFT_BLACK);
  tft.drawString("DRONE LINK", cx, y + mh + 6);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);

  char line[48];
  snprintf(line, sizeof(line), "%s  %s", l.vendor,
           l.ssid[0] ? l.ssid : "(hidden SSID)");
  tft.drawString(line, cx, y + mh + 26);

  tft.setTextColor(UI_DIM_TEXT, TFT_BLACK);
  tft.drawString(l.controllerSeen ? "controller associated"
                                  : "no controller seen yet", cx, y + mh + 44);

  uiBeep(1800, kBeepMs);
  delay(kBeepGapMs);
  uiBeep(2600, kBeepMs);
  const uint32_t spent = 2u * kBeepMs + kBeepGapMs;
  if (kAlertHoldMs > spent) delay(kAlertHoldMs - spent);

  tft.setTextDatum(TL_DATUM);
  tft.setTextFont(1);
}

/* ── UI ────────────────────────────────────────────────────────────────── */

int contentBottom() {
  return featureHasTouchNavBar() ? (int)touchNavContentBottomY() : PUEO_SCREEN_H;
}

void drawHeader() {
  tft.setTextFont(1);
  tft.setTextSize(1);

  char buf[56];
  snprintf(buf, sizeof(buf), "ch %-2u  seen %-4lu  links %u",
           (unsigned)s_chan, (unsigned long)s_frames, (unsigned)s_linkCount);
  uiShowLine(s_shownHdr[0], sizeof(s_shownHdr[0]), buf,
             8, PUEO_STATUS_SHORT + 4, 11, UI_TEXT, TFT_BLACK);

  if (uiShowLine(s_shownHdr[1], sizeof(s_shownHdr[1]),
                 "WiFi link by OUI/SSID - not a licensed C2 link", 8,
                 PUEO_STATUS_SHORT + 16, 11, UI_DIM_TEXT, TFT_BLACK)) {
    tft.drawFastHLine(0, PUEO_STATUS_SHORT + 30, PUEO_SCREEN_W, UI_LINE);
  }
}

void drawList() {
  const int top = PUEO_STATUS_SHORT + 34;
  const int bottom = contentBottom();
  tft.setTextFont(1);
  tft.setTextSize(1);

  if (s_linkCount == 0) {
    uiShowLine(s_shownRow[0][0], sizeof(s_shownRow[0][0]), "listening...",
               8, top + 6, 11, UI_DIM_TEXT, TFT_BLACK);
    return;
  }

  const uint32_t now = millis();
  int y = top + 2;
  const int rowH = 36;
  uint8_t i = 0;

  for (; i < s_linkCount && y + rowH <= bottom; i++) {
    const Link& l = s_link[i];
    if (!l.used) continue;

    char line[64];
    const uint32_t ageS = (now - l.lastMs) / 1000u;
    const uint16_t colour = (ageS <= 5) ? UI_OK : UI_DIM_TEXT;

    /* Vendor, SSID and a Strong/Likely mark on the identity line. */
    snprintf(line, sizeof(line), "%s %s  %s", l.vendor,
             isStrong(l) ? "!" : "?", l.ssid[0] ? l.ssid : "(hidden)");
    const bool idRedrawn = uiShowLine(s_shownRow[i][0], sizeof(s_shownRow[i][0]),
                                      line, 8, y, 11, colour, TFT_BLACK);

    snprintf(line, sizeof(line), "ch%u %d", (unsigned)l.chan, (int)l.rssi);
    if (idRedrawn || strncmp(s_shownRow[i][3], line,
                             sizeof(s_shownRow[i][3]) - 1) != 0) {
      tft.setTextColor(UI_DIM_TEXT, TFT_BLACK);
      tft.drawString(line, PUEO_SCREEN_W - 70, y);
      snprintf(s_shownRow[i][3], sizeof(s_shownRow[i][3]), "%s", line);
    }

    snprintf(line, sizeof(line), "%02X:%02X:%02X:%02X:%02X:%02X",
             l.bssid[0], l.bssid[1], l.bssid[2], l.bssid[3], l.bssid[4], l.bssid[5]);
    uiShowLine(s_shownRow[i][1], sizeof(s_shownRow[i][1]), line,
               8, y + 11, 11, UI_TEXT, TFT_BLACK);

    if (l.controllerSeen) {
      snprintf(line, sizeof(line), "controller %02X:%02X:%02X  %us  %uf",
               l.controller[3], l.controller[4], l.controller[5],
               (unsigned)ageS, (unsigned)l.frames);
    } else {
      snprintf(line, sizeof(line), "no controller seen  %us  %uf",
               (unsigned)ageS, (unsigned)l.frames);
    }
    uiShowLine(s_shownRow[i][2], sizeof(s_shownRow[i][2]), line,
               8, y + 22, 11, UI_DIM_TEXT, TFT_BLACK);

    y += rowH;
  }

  for (; i < kMaxLinks && y + rowH <= bottom; i++) {
    if (s_shownRow[i][0][0] != 0) {
      tft.fillRect(0, y, PUEO_SCREEN_W, rowH, TFT_BLACK);
      memset(s_shownRow[i], 0, sizeof(s_shownRow[i]));
    }
    y += rowH;
  }
}

}  // namespace

void setup() {
  showFeatureMark(bitmap_pueo_drone, "Drone Link");

  memset(s_link, 0, sizeof(s_link));
  s_linkCount = 0;
  s_alerted = false;
  s_chan = kChanFirst;
  s_frames = 0;
  s_qHead = s_qTail = 0;
  s_qDropped = 0;
  s_dirty = true;

  setTouchButtonInputEnabled(true);
  setTouchNavLabels(nullptr, nullptr, "Exit", nullptr, nullptr);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(60);
  esp_wifi_set_promiscuous(false);
  {
    wifi_promiscuous_filter_t filt = {};
    filt.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA;
    esp_wifi_set_promiscuous_filter(&filt);
  }
  esp_wifi_set_promiscuous_rx_cb(&onPacket);
  esp_wifi_set_promiscuous(true);
  wifiSetChannel(s_chan);

  s_running = true;
  s_lastHop = millis();
  s_lastDraw = 0;

  forgetDrawn();

  tft.fillScreen(TFT_BLACK);
  setStatusBarHeight(PUEO_STATUS_SHORT);
  drawStatusBar(readBatteryVoltage(), true);
  drawHeader();
  drawList();
  redrawTouchButtonBar();
}

void loop() {
  const uint32_t now = millis();

  if ((uint32_t)(now - s_lastHop) >= kHopMs) {
    s_lastHop = now;
    hopChannel();
    s_dirty = true;
  }

  while (s_qTail != s_qHead) {
    const Slot& s = s_queue[s_qTail];
    if (s.kind == 0) ingestBeacon(s);
    else             ingestData(s);
    s_qTail = (uint8_t)((s_qTail + 1) % kQueueSlots);
  }

  if (s_linkCount > 0 && !s_alerted) {
    s_alerted = true;
    linkAlert(s_link[0]);
    forgetDrawn();
    tft.fillScreen(TFT_BLACK);
    drawStatusBar(readBatteryVoltage(), true);
    drawHeader();
    drawList();
    redrawTouchButtonBar();
    s_lastDraw = millis();
    s_dirty = false;
  } else if (s_linkCount == 0) {
    s_alerted = false;
  }

  if (s_dirty && (uint32_t)(now - s_lastDraw) >= kRedrawMs) {
    s_lastDraw = now;
    s_dirty = false;
    drawHeader();
    drawList();
  }

  delay(4);
}

void exit() {
  s_running = false;

  esp_wifi_set_promiscuous(false);
  esp_wifi_set_promiscuous_rx_cb(nullptr);

  WiFi.mode(WIFI_STA);
}

}  // namespace DroneLink
