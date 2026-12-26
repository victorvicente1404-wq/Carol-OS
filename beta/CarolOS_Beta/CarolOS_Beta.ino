#include <SPI.h>
#include <SD.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <WiFi.h>
#include <time.h>
#include <string.h>
#include <math.h>

// Carol-OS Beta - CYD ESP32-2432S028R
// Stable firmware remains in firmware/CarolOS.ino.
// This beta intentionally uses only the libraries already in the stable sketch.

#define CAROL_BG       0x0841
#define CAROL_PURPLE   0x781F
#define CAROL_LILAC    0xC5BF
#define CAROL_DARK     0x1082
#define CAROL_GREEN    0x07E0
#define CAROL_RED      0xF800
#define CAROL_WHITE    0xFFFF

#define SD_CS          5
#define TOUCH_CS       33
#define TOUCH_IRQ      36
#define TOUCH_SCK      25
#define TOUCH_MISO     39
#define TOUCH_MOSI     32

#define SCREEN_W       320
#define SCREEN_H       240
#define MAX_ENTRIES    32
#define MAX_TEXT_LINES 12
#define PATH_SIZE      96

// Leave these empty. Configure credentials locally; never commit passwords.
const char* WIFI_SSID = "";
const char* WIFI_PASSWORD = "";

SPIClass sharedSPI(VSPI);
TFT_eSPI tft = TFT_eSPI();
XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);

enum Screen {
  SCREEN_HOME,
  SCREEN_APPS,
  SCREEN_FILES,
  SCREEN_SETTINGS,
  SCREEN_WIFI,
  SCREEN_SYSTEM,
  SCREEN_TERMINAL,
  SCREEN_GALLERY,
  SCREEN_TEXT,
  SCREEN_AQUARIUM,
  SCREEN_AMBIENT
};

struct Point { int16_t x, y; };
struct Rect { int16_t x, y, w, h; };
struct Entry {
  char name[64];
  bool directory;
  uint32_t size;
};

Screen screenNow = SCREEN_HOME;
char currentPath[PATH_SIZE] = "/CarolOS";
char selectedFile[PATH_SIZE] = "";
char textLines[MAX_TEXT_LINES][48];
uint8_t textLineCount = 0;
uint8_t fileCount = 0;
uint8_t scrollOffset = 0;
Entry entries[MAX_ENTRIES];

bool sdReady = false;
bool touchDown = false;
bool clickReleased = false;
bool isClick = false;
Point touchStart = {0, 0};
Point touchNow = {0, 0};

uint8_t brightness = 220;
uint16_t ambientSeconds = 0; // 0 = disabled
bool ambientActive = false;
bool aquariumWasAmbient = false;
unsigned long lastActivity = 0;
unsigned long lastClock = 0;
unsigned long lastSystemRefresh = 0;
unsigned long lastAquariumFrame = 0;
unsigned long lastWiFiScan = 0;
int wifiCount = 0;
int wifiSelected = 0;
String wifiNames[12];

struct Fish {
  float x, y, speed;
  uint8_t size;
  bool right;
  uint16_t color;
};
Fish fish[4];
struct Bubble { float x, y, speed; };
Bubble bubbles[7];

const Rect appButton = {8, 8, 34, 30};
const Rect backButton = {250, 3, 66, 31};

void switchSPIToSD() {
  sharedSPI.end();
  sharedSPI.begin(18, 19, 23, SD_CS);
}
void switchSPIToTouch() {
  sharedSPI.end();
  sharedSPI.begin(TOUCH_SCK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
}

Point convertTouch(int rawX, int rawY) {
  Point p;
  p.x = constrain(map(rawX, 281, 3859, 0, 319), 0, 319);
  p.y = constrain(map(rawY, 386, 3645, 0, 239), 0, 239);
  return p;
}
bool inside(Point p, Rect r) {
  return p.x >= r.x && p.x <= r.x + r.w &&
         p.y >= r.y && p.y <= r.y + r.h;
}

void drawHeader(const char* title) {
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);
  tft.fillRect(3, 3, 314, 32, CAROL_BG);
  tft.setTextColor(CAROL_WHITE, CAROL_BG);
  tft.setTextSize(2);
  tft.setCursor(10, 11);
  tft.print(title);
  tft.setTextSize(1);
  tft.setTextColor(CAROL_LILAC, CAROL_BG);
  tft.setCursor(270, 14);
  tft.print("BACK");
}
void drawBoot() {
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(5, 5, 310, 230, CAROL_PURPLE);
  tft.setTextColor(CAROL_WHITE, TFT_BLACK);
  tft.setTextSize(3);
  tft.setCursor(25, 88);
  tft.print("CAROL-OS");
  tft.setTextSize(1);
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setCursor(80, 125);
  tft.print("BETA // SYSTEM INITIALIZING");
  tft.drawRect(40, 175, 240, 8, CAROL_PURPLE);
  for (int x = 42; x < 278; x += 12) {
    tft.fillRect(x, 177, 8, 4, CAROL_PURPLE);
    delay(12);
  }
}
void drawHome();
void drawApps();
void drawFiles();
void drawSettings();
void drawWiFi();
void drawSystem();
void drawTerminal();
void drawGallery();
void drawAquarium(bool ambient);
void openTextFile(const char* path);
void changeScreen(Screen next);

void createSystemFolders() {
  SD.mkdir("/CarolOS");
  SD.mkdir("/CarolOS/Apps");
  SD.mkdir("/CarolOS/Assets");
  SD.mkdir("/CarolOS/Data");
  SD.mkdir("/CarolOS/Media");
  SD.mkdir("/CarolOS/Media/Images");
  SD.mkdir("/CarolOS/Media/GIFs");
  SD.mkdir("/CarolOS/Media/Videos");
  SD.mkdir("/CarolOS/Media/Aquariums");
  SD.mkdir("/CarolOS/Media/Playlists");

}

void setup() {
  Serial.begin(115200);
  delay(150);
  tft.init();
  tft.setRotation(3);
  tft.invertDisplay(true);
  tft.fillScreen(TFT_BLACK);
  drawBoot();
  setupLedc();

  pinMode(TOUCH_IRQ, INPUT);
  switchSPIToSD();
  sdReady = SD.begin(SD_CS, sharedSPI);
  if (sdReady) {
    createSystemFolders();
    loadSettings();
    ledcWrite(21, brightness);
    Serial.println("SD: OK");
  } else {
    Serial.println("SD: ERROR - booting with limited functions");
  }

  switchSPIToTouch();
  touch.begin(sharedSPI);
  touch.setRotation(3);
  switchSPIToSD();

  // Wi-Fi stays off unless credentials are configured by the owner.
  if (WIFI_SSID[0] && WIFI_PASSWORD[0]) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    unsigned long started = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - started < 8000) {
      delay(100);
    }
    if (WiFi.status() == WL_CONNECTED) {
      configTime(-10800, 0, "pool.ntp.org", "time.google.com");
    } else {
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
    }
  } else {
    WiFi.mode(WIFI_OFF);
  }

  randomSeed(esp_random());
  for (int i = 0; i < 4; i++) {
    fish[i].x = random(25, 290);
    fish[i].y = random(85, 190);
    fish[i].speed = 0.45f + (random(10) / 10.0f);
    fish[i].size = 5 + random(5);
    fish[i].right = random(2);
    fish[i].color = (i % 2) ? CAROL_LILAC : CAROL_PURPLE;
  }
  for (int i = 0; i < 7; i++) {
    bubbles[i].x = random(12, 308);
    bubbles[i].y = random(70, 220);
    bubbles[i].speed = 0.35f + random(10) / 20.0f;
  }

  lastActivity = millis();
  drawHome();
  Serial.println("Carol-OS Beta ready. Type HELP in Serial Monitor for terminal commands.");
}

void drawHomeClock() {
  struct tm ti;
  tft.fillRect(65, 77, 230, 44, TFT_BLACK);
  if (getLocalTime(&ti, 5)) {
    char b[12];
    snprintf(b, sizeof(b), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
    tft.setTextColor(CAROL_WHITE, TFT_BLACK);
    tft.setTextSize(4);
    tft.setCursor(69, 82);
    tft.print(b);
  } else {
    tft.setTextColor(CAROL_LILAC, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(75, 91);
    tft.print("TIME NOT SET");
  }
}
void drawHome() {
  screenNow = SCREEN_HOME;
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);
  tft.drawFastVLine(46, 3, 234, CAROL_PURPLE);
  tft.drawRect(10, 12, 28, 28, CAROL_PURPLE);
  tft.drawFastHLine(16, 21, 16, CAROL_WHITE);
  tft.drawFastHLine(16, 27, 16, CAROL_WHITE);
  tft.drawFastHLine(16, 33, 16, CAROL_WHITE);
  tft.drawRect(10, 55, 28, 28, CAROL_PURPLE);
  tft.drawRect(10, 95, 28, 28, CAROL_PURPLE);
  tft.drawRect(10, 135, 28, 28, CAROL_PURPLE);
  tft.setTextColor(CAROL_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(58, 13);
  tft.print("HOME");
  tft.fillCircle(296, 20, 4, sdReady ? CAROL_GREEN : CAROL_RED);
  tft.drawRoundRect(57, 50, 245, 75, 8, CAROL_PURPLE);
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(70, 62);
  tft.print("LOCAL TIME");
  tft.drawRoundRect(57, 137, 245, 75, 8, CAROL_PURPLE);
  tft.setCursor(70, 148);
  tft.print("SYSTEM MEMORY");
  tft.setTextColor(CAROL_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(70, 170);
  tft.printf("%u KB FREE", ESP.getFreeHeap() / 1024);
  drawHomeClock();
}
void drawApps() {
  drawHeader("APPLICATIONS");
  const char* names[] = {"FILE MGR", "SETTINGS", "WI-FI", "SYSTEM", "TERMINAL", "GALLERY", "AQUARIUM"};
  const int xs[] = {15, 115, 215, 15, 115, 215, 115};
  const int ys[] = {52, 52, 52, 125, 125, 125, 190};
  for (int i = 0; i < 7; i++) {
    tft.drawRoundRect(xs[i], ys[i], 88, 52, 5, CAROL_PURPLE);
    tft.setTextColor(CAROL_LILAC, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(xs[i] + 8, ys[i] + 22);
    tft.print(names[i]);
  }
}
void changeScreen(Screen next) {
  screenNow = next;
  switch (next) {
    case SCREEN_HOME: drawHome(); break;
    case SCREEN_APPS: drawApps(); break;
    case SCREEN_FILES: drawFiles(); break;
    case SCREEN_SETTINGS: drawSettings(); break;
    case SCREEN_WIFI: drawWiFi(); break;
    case SCREEN_SYSTEM: drawSystem(); break;
    case SCREEN_TERMINAL: drawTerminal(); break;
    case SCREEN_GALLERY: drawGallery(); break;
    case SCREEN_AQUARIUM: drawAquarium(false); break;
    default: break;
  }
}

void drawFiles() {
  drawHeader("FILE MANAGER");
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(10, 42);
  tft.print(currentPath);
  fileCount = 0;
  if (!sdReady) {
    tft.setTextColor(CAROL_RED, TFT_BLACK);
    tft.setCursor(12, 80); tft.print("SD CARD UNAVAILABLE");
    return;
  }
  File dir = SD.open(currentPath);
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    tft.setTextColor(CAROL_RED, TFT_BLACK);
    tft.setCursor(12, 80); tft.print("DIRECTORY ERROR");
    return;
  }
  File f = dir.openNextFile();
  int y = 62, shown = 0, index = 0;
  while (f) {
    if (index >= scrollOffset && shown < 8 && fileCount < MAX_ENTRIES) {
      Entry &e = entries[fileCount++];
      const char* raw = f.name();
      const char* base = strrchr(raw, '/');
      base = base ? base + 1 : raw;
      snprintf(e.name, sizeof(e.name), "%s", base);
      e.directory = f.isDirectory();
      e.size = f.size();
      tft.setTextColor(e.directory ? CAROL_PURPLE : CAROL_WHITE, TFT_BLACK);
      tft.setCursor(12, y);
      tft.printf("%s %s", e.directory ? "[DIR] " : "[FILE]", e.name);
      y += 20;
      shown++;
    }
    index++;
    f.close();
    f = dir.openNextFile();
  }
  dir.close();
  if (!index) {
    tft.setTextColor(CAROL_LILAC, TFT_BLACK);
    tft.setCursor(12, 80); tft.print("EMPTY DIRECTORY");
  }
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setCursor(10, 222);
  tft.print("TAP ENTRY / SWIPE LIST / BACK");
}
void joinPath(char* out, size_t cap, const char* base, const char* name) {
  if (strcmp(base, "/") == 0) snprintf(out, cap, "/%s", name);
  else snprintf(out, cap, "%s/%s", base, name);
}
void enterSelectedEntry(uint8_t index) {
  if (index >= fileCount) return;
  char path[PATH_SIZE];
  joinPath(path, sizeof(path), currentPath, entries[index].name);
  if (entries[index].directory) {
    if (strlen(path) < sizeof(currentPath)) {
      strcpy(currentPath, path);
      scrollOffset = 0;
      drawFiles();
    }
  } else {
    const char* ext = strrchr(entries[index].name, '.');
    if (ext && (!strcasecmp(ext, ".txt") || !strcasecmp(ext, ".log") || !strcasecmp(ext, ".csv") || !strcasecmp(ext, ".ini"))) {
      openTextFile(path);
    } else if (ext && !strcasecmp(ext, ".bmp")) {
      strcpy(selectedFile, path);
      changeScreen(SCREEN_GALLERY);
    } else {
      Serial.print("Selected file: "); Serial.println(path);
      tft.fillRect(5, 60, 310, 150, TFT_BLACK);
      tft.setTextColor(CAROL_LILAC, TFT_BLACK);
      tft.setCursor(12, 75); tft.print("FILE TYPE NOT PREVIEWED");
      tft.setCursor(12, 95); tft.print("Path sent to Serial Monitor.");
    }
  }
}
void goBack() {
  if (screenNow == SCREEN_AMBIENT) { ambientActive = false; drawHome(); return; }
  if (screenNow == SCREEN_TEXT || screenNow == SCREEN_GALLERY) { drawFiles(); return; }
  if (screenNow == SCREEN_FILES) {
    if (!strcmp(currentPath, "/CarolOS")) { drawApps(); screenNow = SCREEN_APPS; return; }
    char* slash = strrchr(currentPath, '/');
    if (slash && slash != currentPath) *slash = '\0';
    if (strcmp(currentPath, "") == 0) strcpy(currentPath, "/CarolOS");
    scrollOffset = 0;
    drawFiles();
    return;
  }
  if (screenNow == SCREEN_AQUARIUM) { drawApps(); screenNow = SCREEN_APPS; return; }
  if (screenNow == SCREEN_APPS) { drawHome(); return; }
  drawApps(); screenNow = SCREEN_APPS;
}

void openTextFile(const char* path) {
  File f = SD.open(path, FILE_READ);
  if (!f) return;
  textLineCount = 0;
  while (f.available() && textLineCount < MAX_TEXT_LINES) {
    char line[48];
    size_t n = f.readBytesUntil('\n', line, sizeof(line) - 1);
    line[n] = '\0';
    if (n && line[n - 1] == '\r') line[n - 1] = '\0';
    snprintf(textLines[textLineCount++], sizeof(textLines[0]), "%s", line);
  }
  f.close();
  screenNow = SCREEN_TEXT;
  drawHeader("TEXT VIEWER");
  tft.setTextColor(CAROL_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  for (int i = 0; i < textLineCount; i++) {
    tft.setCursor(10, 45 + i * 14);
    tft.print(textLines[i]);
  }
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setCursor(10, 222); tft.print("FIRST 12 LINES // BACK");
}

void drawSettings() {
  drawHeader("SETTINGS");
  tft.setTextColor(CAROL_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(15, 55); tft.printf("BACKLIGHT: %u / 255", brightness);
  tft.drawRoundRect(15, 78, 135, 38, 5, CAROL_PURPLE);
  tft.setCursor(55, 94); tft.print("DIM -");
  tft.drawRoundRect(170, 78, 135, 38, 5, CAROL_PURPLE);
  tft.setCursor(213, 94); tft.print("BRIGHT +");
  tft.setCursor(15, 145); tft.printf("AMBIENT TIMEOUT: %u MIN", ambientSeconds / 60);
  tft.drawRoundRect(15, 168, 90, 35, 5, CAROL_PURPLE);
  tft.setCursor(42, 181); tft.print("OFF");
  tft.drawRoundRect(115, 168, 90, 35, 5, CAROL_PURPLE);
  tft.setCursor(145, 181); tft.print("5 MIN");
  tft.drawRoundRect(215, 168, 90, 35, 5, CAROL_PURPLE);
  tft.setCursor(242, 181); tft.print("10 MIN");
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setCursor(15, 218); tft.print("SETTINGS SAVED TO SD");
}
void saveSettings() {
  if (!sdReady) return;
  SD.remove("/CarolOS/Data/settings.cfg");
  File f = SD.open("/CarolOS/Data/settings.cfg", FILE_WRITE);
  if (!f) return;
  f.printf("%u\n%u\n", brightness, ambientSeconds);
  f.close();
}
void loadSettings() {
  if (!sdReady) return;
  File f = SD.open("/CarolOS/Data/settings.cfg", FILE_READ);
  if (!f) return;
  brightness = constrain(f.parseInt(), 20, 255);
  ambientSeconds = constrain(f.parseInt(), 0, 3600);
  f.close();
}

void drawWiFi() {
  drawHeader("WI-FI");
  tft.setTextColor(CAROL_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  if (WiFi.status() == WL_CONNECTED) {
    tft.setCursor(12, 48); tft.print("CONNECTED");
    tft.setCursor(12, 65); tft.print(WiFi.SSID());
    tft.setCursor(12, 82); tft.print(WiFi.localIP());
  } else {
    tft.setCursor(12, 48); tft.print("DISCONNECTED / RADIO OFF");
  }
  tft.drawRoundRect(12, 105, 140, 38, 5, CAROL_PURPLE);
  tft.setCursor(45, 120); tft.print("SCAN NETWORKS");
  tft.drawRoundRect(168, 105, 140, 38, 5, CAROL_PURPLE);
  tft.setCursor(198, 120); tft.print("DISCONNECT");
  for (int i = 0; i < wifiCount && i < 4; i++) {
    tft.setCursor(15, 158 + i * 15);
    tft.setTextColor(i == wifiSelected ? CAROL_LILAC : CAROL_WHITE, TFT_BLACK);
    tft.printf("%c %s", i == wifiSelected ? '>' : ' ', wifiNames[i].c_str());
  }
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setCursor(12, 222); tft.print("SERIAL: WIFI <SSID> <PASSWORD>");
}
void scanWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  wifiCount = WiFi.scanNetworks(false, true);
  if (wifiCount > 12) wifiCount = 12;
  for (int i = 0; i < wifiCount; i++) wifiNames[i] = WiFi.SSID(i);
  lastWiFiScan = millis();
  drawWiFi();
}
void connectWiFi(const char* name, const char* pass) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(name, pass);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) delay(100);
  if (WiFi.status() == WL_CONNECTED) configTime(-10800, 0, "pool.ntp.org", "time.google.com");
  drawWiFi();
}

void drawSystem() {
  drawHeader("SYSTEM STATUS");
  tft.setTextColor(CAROL_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(12, 48); tft.printf("FREE HEAP: %u KB", ESP.getFreeHeap() / 1024);
  tft.setCursor(12, 65); tft.printf("MIN FREE HEAP: %u KB", ESP.getMinFreeHeap() / 1024);
  tft.setCursor(12, 82); tft.printf("FLASH: %u MB", ESP.getFlashChipSize() / (1024 * 1024));
  tft.setCursor(12, 99); tft.printf("CPU: %u MHz", ESP.getCpuFreqMHz());
  tft.setCursor(12, 116); tft.print("CHIP: "); tft.print(ESP.getChipModel());
  tft.setCursor(12, 133); tft.printf("UPTIME: %lu SEC", millis() / 1000UL);
  tft.setCursor(12, 150); tft.printf("SD: %s", sdReady ? "MOUNTED" : "ERROR");
  tft.setCursor(12, 167); tft.printf("WIFI: %s", WiFi.status() == WL_CONNECTED ? "CONNECTED" : "OFFLINE");
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setCursor(12, 222); tft.print("REFRESHES EVERY 2 SECONDS");
}

void drawTerminal() {
  drawHeader("TERMINAL");
  tft.setTextColor(CAROL_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  const char* lines[] = {
    "LOCAL COMMAND CONSOLE",
    "Commands via USB Serial Monitor:",
    "HELP  - command list",
    "LS    - list current folder",
    "PWD   - show current path",
    "CD name / CD ..",
    "MEM   - heap diagnostics",
    "WIFI ssid password",
    "REBOOT - restart board",
    "This is not a Linux shell."
  };
  for (int i = 0; i < 10; i++) {
    tft.setCursor(12, 48 + i * 15);
    tft.print(lines[i]);
  }
}
// Terminal-only parent navigation. Unlike the UI BACK action, this does not change screens.
void goBackDirectory() {
  if (strcmp(currentPath, "/CarolOS") == 0) {
    Serial.println("Already at /CarolOS");
    return;
  }

  char* slash = strrchr(currentPath, '/');
  if (slash && slash != currentPath) {
    *slash = '\\0';
  } else {
    strcpy(currentPath, "/CarolOS");
  }

  // Keep terminal navigation inside the Carol-OS folder.
  if (strncmp(currentPath, "/CarolOS", 8) != 0) {
    strcpy(currentPath, "/CarolOS");
  }
  scrollOffset = 0;
  Serial.println(currentPath);
}

void terminalCommand(String command) {
  command.trim();
  String upper = command;
  upper.toUpperCase();
  if (upper == "HELP") {
    Serial.println("HELP, LS, PWD, CD <name>, CD .., MEM, WIFI <ssid> <password>, REBOOT");
  } else if (upper == "LS") {
    File d = SD.open(currentPath);
    if (!d) { Serial.println("Cannot open directory"); return; }
    File f = d.openNextFile();
    while (f) {
      Serial.printf("%s %s (%u)\n", f.isDirectory() ? "[DIR]" : "[FILE]", f.name(), (unsigned)f.size());
      f.close(); f = d.openNextFile();
    }
    d.close();
  } else if (upper == "PWD") {
    Serial.println(currentPath);
  } else if (upper == "MEM") {
    Serial.printf("Free heap: %u | minimum: %u | largest block: %u\n", ESP.getFreeHeap(), ESP.getMinFreeHeap(), ESP.getMaxAllocHeap());
  } else if (upper.startsWith("CD ")) {
    String target = command.substring(3); target.trim();
    if (target == "..") goBackDirectory();
    else {
      char path[PATH_SIZE]; joinPath(path, sizeof(path), currentPath, target.c_str());
      File d = SD.open(path);
      if (d && d.isDirectory() && strlen(path) < sizeof(currentPath)) {
        strcpy(currentPath, path); scrollOffset = 0; Serial.println(currentPath);
      } else Serial.println("Directory not found");
      if (d) d.close();
    }
  } else if (upper.startsWith("WIFI ")) {
    int split = command.indexOf(' ', 5);
    if (split < 0) Serial.println("Usage: WIFI <ssid> <password>");
    else connectWiFi(command.substring(5, split).c_str(), command.substring(split + 1).c_str());
  } else if (upper == "REBOOT") {
    ESP.restart();
  } else {
    Serial.println("Unknown command. Type HELP.");
  }
}

void drawGallery() {
  drawHeader("GALLERY / BMP");
  if (!selectedFile[0]) {
    tft.setTextColor(CAROL_LILAC, TFT_BLACK);
    tft.setCursor(12, 65); tft.print("Open a .BMP file from File Manager.");
    return;
  }
  File f = SD.open(selectedFile, FILE_READ);
  if (!f) { tft.setCursor(12, 65); tft.print("FILE OPEN ERROR"); return; }
  uint8_t header[54];
  if (f.read(header, 54) != 54 || header[0] != 'B' || header[1] != 'M') {
    f.close(); tft.setCursor(12, 65); tft.print("INVALID BMP"); return;
  }
  uint32_t offset = *(uint32_t*)&header[10];
  int32_t w = *(int32_t*)&header[18];
  int32_t h = *(int32_t*)&header[22];
  uint16_t depth = *(uint16_t*)&header[28];
  uint32_t compression = *(uint32_t*)&header[30];
  if (w <= 0 || h == 0 || depth != 24 || compression != 0 || w > 1600 || abs(h) > 1600) {
    f.close(); tft.setCursor(12, 65); tft.print("BMP NEEDS 24-BIT UNCOMPRESSED"); return;
  }
  int32_t rows = abs(h);
  int32_t drawW = min((int32_t)300, w);
  int32_t drawH = min((int32_t)180, rows);
  int32_t x0 = (320 - drawW) / 2;
  int32_t y0 = 45 + (180 - drawH) / 2;
  uint32_t rowBytes = (w * 3 + 3) & ~3;
  uint8_t pixel[3];
  for (int32_t y = 0; y < drawH; y++) {
    int32_t sourceY = (rows > drawH) ? (int64_t)y * rows / drawH : y;
    int32_t fileY = h > 0 ? rows - 1 - sourceY : sourceY;
    for (int32_t x = 0; x < drawW; x++) {
      int32_t sourceX = (w > drawW) ? (int64_t)x * w / drawW : x;
      f.seek(offset + (uint32_t)fileY * rowBytes + (uint32_t)sourceX * 3);
      if (f.read(pixel, 3) != 3) break;
      uint16_t color = tft.color565(pixel[2], pixel[1], pixel[0]);
      tft.drawPixel(x0 + x, y0 + y, color);
    }
  }
  f.close();
}

void drawAquarium(bool ambient) {
  screenNow = ambient ? SCREEN_AMBIENT : SCREEN_AQUARIUM;
  ambientActive = ambient;
  tft.fillScreen(0x0008);
  tft.fillRect(0, 35, 320, 205, 0x0010);
  tft.drawFastHLine(0, 35, 320, CAROL_PURPLE);
  if (!ambient) {
    tft.setTextColor(CAROL_LILAC, 0x0008);
    tft.setTextSize(1);
    tft.setCursor(8, 10); tft.print("CAROL AQUARIUM");
    tft.setCursor(270, 10); tft.print("BACK");
  }
  for (int x = 0; x < 320; x += 32) {
    tft.drawFastVLine(x, 38, 200, 0x0018);
  }
  for (int x = 0; x < 320; x += 18) {
    tft.drawPixel(x, 224 + (x % 3), 0x7BEF);
    tft.drawPixel(x + 5, 229, 0x7BEF);
  }
  for (int i = 0; i < 4; i++) {
    fish[i].x = random(30, 290);
    fish[i].y = random(70, 195);
  }
  lastAquariumFrame = 0;
}
void drawFish(const Fish &f) {
  int x = (int)f.x, y = (int)f.y, s = f.size;
  int dir = f.right ? 1 : -1;
  tft.fillTriangle(x - dir * s, y, x - dir * (s + 6), y - 5, x - dir * (s + 6), y + 5, f.color);
  tft.fillEllipse(x, y, s + 1, 5, f.color);
  tft.fillCircle(x + dir * 3, y - 1, 1, TFT_WHITE);
}
void updateAquarium() {
  if (millis() - lastAquariumFrame < 55) return;
  lastAquariumFrame = millis();
  // Small moving sprites are erased and redrawn; no framebuffer is allocated.
  for (int i = 0; i < 4; i++) {
    int oldX = (int)fish[i].x, oldY = (int)fish[i].y;
    tft.fillRect(oldX - 15, oldY - 8, 31, 17, 0x0010);
    fish[i].x += fish[i].right ? fish[i].speed : -fish[i].speed;
    if (fish[i].x > 305) fish[i].right = false;
    if (fish[i].x < 15) fish[i].right = true;
    fish[i].y += sinf((millis() / 700.0f) + i) * 0.35f;
    drawFish(fish[i]);
  }
  for (int i = 0; i < 7; i++) {
    tft.drawPixel((int)bubbles[i].x, (int)bubbles[i].y, 0x0010);
    bubbles[i].y -= bubbles[i].speed;
    if (bubbles[i].y < 42) {
      bubbles[i].y = 225;
      bubbles[i].x = random(8, 312);
    }
    tft.drawCircle((int)bubbles[i].x, (int)bubbles[i].y, 2, 0x7DFF);
  }
}

void drawAmbientOverlay() {
  // Minimal overlay only appears briefly after entering ambient mode.
  tft.setTextColor(CAROL_LILAC, 0x0008);
  tft.setTextSize(1);
  tft.setCursor(8, 10); tft.print("AMBIENT MODE // TAP TO EXIT");
}
void startAmbient() {
  aquariumWasAmbient = true;
  drawAquarium(true);
  drawAmbientOverlay();
  lastActivity = millis();
}
void handleTouch() {
  clickReleased = false;
  isClick = false;
  bool irq = digitalRead(TOUCH_IRQ) == LOW;
  if (!irq) {
    if (touchDown) {
      clickReleased = true;
      isClick = abs(touchNow.x - touchStart.x) < 13 && abs(touchNow.y - touchStart.y) < 13;
    }
    touchDown = false;
    switchSPIToSD();
    return;
  }
  switchSPIToTouch();
  if (touch.touched()) {
    TS_Point raw = touch.getPoint();
    touchNow = convertTouch(raw.x, raw.y);
    if (!touchDown) touchStart = touchNow;
    touchDown = true;
  }
  switchSPIToSD();
}
void onActivity() {
  lastActivity = millis();
  if (screenNow == SCREEN_AMBIENT) {
    ambientActive = false;
    drawHome();
  }
}
void handleClick() {
  if (!clickReleased) return;
  if (screenNow == SCREEN_AMBIENT) { onActivity(); return; }
  onActivity();
  Point p = touchNow;
  if (screenNow == SCREEN_HOME) {
    if (inside(p, appButton)) changeScreen(SCREEN_APPS);
    else if (p.x < 48 && p.y > 50 && p.y < 90) changeScreen(SCREEN_FILES);
    else if (p.x < 48 && p.y > 90 && p.y < 130) changeScreen(SCREEN_AQUARIUM);
    else if (p.x < 48 && p.y > 130 && p.y < 170) changeScreen(SCREEN_SETTINGS);
  } else if (screenNow == SCREEN_APPS) {
    if (inside(p, backButton)) { drawHome(); return; }
    if (p.y >= 45 && p.y < 115) {
      if (p.x < 105) changeScreen(SCREEN_FILES);
      else if (p.x < 210) changeScreen(SCREEN_SETTINGS);
      else changeScreen(SCREEN_WIFI);
    } else if (p.y >= 120 && p.y < 185) {
      if (p.x < 105) changeScreen(SCREEN_SYSTEM);
      else if (p.x < 210) changeScreen(SCREEN_TERMINAL);
      else changeScreen(SCREEN_GALLERY);
    } else if (p.y >= 185 && p.x > 90 && p.x < 220) changeScreen(SCREEN_AQUARIUM);
  } else if (screenNow == SCREEN_FILES) {
    if (inside(p, backButton)) { goBack(); return; }
    int row = (p.y - 60) / 20;
    if (row >= 0 && row < fileCount) enterSelectedEntry(row);
  } else if (screenNow == SCREEN_SETTINGS) {
    if (inside(p, backButton)) { goBack(); return; }
    if (p.y >= 75 && p.y <= 120) {
      brightness = p.x < 160 ? max(20, (int)brightness - 25) : min(255, (int)brightness + 25);
      ledcWrite(0, brightness); saveSettings(); drawSettings();
    } else if (p.y >= 165 && p.y <= 210) {
      ambientSeconds = p.x < 110 ? 0 : (p.x < 210 ? 300 : 600);
      saveSettings(); drawSettings();
    }
  } else if (screenNow == SCREEN_WIFI) {
    if (inside(p, backButton)) { goBack(); return; }
    if (p.y >= 100 && p.y <= 145 && p.x < 160) scanWiFi();
    else if (p.y >= 100 && p.y <= 145 && p.x >= 160) {
      WiFi.disconnect(true); WiFi.mode(WIFI_OFF); wifiCount = 0; drawWiFi();
    } else if (p.y >= 150 && p.y < 215 && wifiCount) {
      wifiSelected = constrain((p.y - 150) / 15, 0, min(3, wifiCount - 1));
      Serial.printf("Selected Wi-Fi: %s. Connect with Serial command WIFI <ssid> <password>\n", wifiNames[wifiSelected].c_str());
      drawWiFi();
    }
  } else if (screenNow == SCREEN_SYSTEM || screenNow == SCREEN_TERMINAL) {
    if (inside(p, backButton)) goBack();
  } else if (screenNow == SCREEN_GALLERY || screenNow == SCREEN_TEXT) {
    if (inside(p, backButton)) goBack();
  } else if (screenNow == SCREEN_AQUARIUM) {
    if (inside(p, backButton)) goBack();
  }
}
void handleSwipe() {
  if (!clickReleased || isClick) return;
  onActivity();
  if (screenNow == SCREEN_FILES) {
    int dy = touchNow.y - touchStart.y;
    if (dy < -20 && scrollOffset < 24) scrollOffset += 4;
    else if (dy > 20 && scrollOffset >= 4) scrollOffset -= 4;
    drawFiles();
  }
}

void setupLedc() {
  // ESP32 Arduino core 3.x LEDC API. TFT backlight is active-high on this CYD.
  ledcAttach(21, 5000, 8);
  ledcWrite(21, brightness);
}
void serialTask() {
  static String input;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (input.length()) { terminalCommand(input); input = ""; }
    } else if (input.length() < 160) input += c;
  }
}

void loop() {
  handleTouch();
  if (clickReleased) {
    if (isClick) handleClick();
    else handleSwipe();
  }
  serialTask();

  if (screenNow == SCREEN_HOME && millis() - lastClock >= 1000) {
    lastClock = millis();
    drawHomeClock();
    tft.fillRect(65, 170, 210, 25, TFT_BLACK);
    tft.setTextColor(CAROL_WHITE, TFT_BLACK);
    tft.setTextSize(2); tft.setCursor(70, 170);
    tft.printf("%u KB FREE", ESP.getFreeHeap() / 1024);
  }
  if (screenNow == SCREEN_SYSTEM && millis() - lastSystemRefresh >= 2000) {
    lastSystemRefresh = millis(); drawSystem();
  }
  if ((screenNow == SCREEN_AQUARIUM || screenNow == SCREEN_AMBIENT) && ambientActive || screenNow == SCREEN_AQUARIUM) {
    updateAquarium();
  }
  if (screenNow != SCREEN_AMBIENT && ambientSeconds && millis() - lastActivity >= (unsigned long)ambientSeconds * 1000UL) {
    startAmbient();
  }
  delay(8);
}
