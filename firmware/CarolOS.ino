#include <SPI.h>
#include <SD.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <time.h>
#include <string.h>

// Configure these locally. Never commit real Wi-Fi credentials.
const char* ssid = "";
const char* password = "";

const int SD_CS = 5;

char currentPath[64] = "/CarolOS";
bool fileManagerOpen = true;
unsigned long lastClockUpdate = 0;

TFT_eSPI tft = TFT_eSPI();

void drawClock();
void listDirectory(const char* path);
void enterDirectory(const char* folderName);
void goBackDirectory();
void drawFileManager();

void setup() {
  Serial.begin(115200);
  delay(200);

  tft.init();
  tft.invertDisplay(true);
  tft.setRotation(3);
  tft.fillScreen(TFT_BLACK);

  tft.drawRect(5, 5, 310, 230, TFT_PURPLE);
  tft.fillRect(10, 10, 300, 30, TFT_PURPLE);
  tft.setTextColor(TFT_WHITE, TFT_PURPLE);
  tft.setTextSize(2);
  tft.setCursor(20, 17);
  tft.println("CAROL-OS");

  // Wi-Fi is optional; the firmware must still boot without it.
  if (ssid[0] != '\0' && password[0] != '\0') {
    WiFi.begin(ssid, password);
    const unsigned long wifiStart = millis();

    while (WiFi.status() != WL_CONNECTED &&
           millis() - wifiStart < 15000) {
      delay(500);
      Serial.println("Connecting to Wi-Fi...");
    }

    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("WIFI CONNECTED");
      Serial.println(WiFi.localIP());

      configTime(-10800, 0, "pool.ntp.org");
      struct tm timeInfo;

      if (getLocalTime(&timeInfo, 5000)) {
        Serial.println("TIME SYNC OK");
      } else {
        Serial.println("TIME SYNC FAILED");
      }
    } else {
      Serial.println("WIFI TIMEOUT - continuing offline");
      WiFi.disconnect(true);
    }
  } else {
    Serial.println("Wi-Fi credentials not configured - offline mode");
  }

  Serial.println("CAROL-OS HARDWARE DIAGNOSTICS");
  Serial.print("Free heap: ");
  Serial.println(ESP.getFreeHeap());
  Serial.print("PSRAM: ");
  Serial.println(ESP.getPsramSize());
  Serial.print("Flash: ");
  Serial.println(ESP.getFlashChipSize());

  // SD card uses the default VSPI pins remapped to the CYD SD connector.
  SPI.begin(18, 19, 23, SD_CS);

  if (SD.begin(SD_CS)) {
    Serial.println("SD CARD OK");

    if (!SD.exists("/CarolOS")) {
      SD.mkdir("/CarolOS");
    }

    SD.mkdir("/CarolOS/Apps");
    SD.mkdir("/CarolOS/Assets");
    SD.mkdir("/CarolOS/Data");

    strcpy(currentPath, "/CarolOS");
    drawFileManager();
  } else {
    Serial.println("SD CARD ERROR");
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(15, 70);
    tft.println("SD CARD ERROR");
  }
}

void drawClock() {
  struct tm timeInfo;
  if (!getLocalTime(&timeInfo)) {
    return;
  }

  char clockText[9];
  snprintf(clockText, sizeof(clockText), "%02d:%02d:%02d",
           timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_sec);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(4);
  tft.setCursor(30, 85);
  tft.print(clockText);
}

void listDirectory(const char* path) {
  File root = SD.open(path);

  if (!root || !root.isDirectory()) {
    Serial.println("DIRECTORY ERROR");
    if (root) root.close();
    return;
  }

  File file = root.openNextFile();

  while (file) {
    if (file.isDirectory()) {
      Serial.print("[DIR] ");
    } else {
      Serial.print("[FILE] ");
    }

    Serial.println(file.name());
    file.close();
    file = root.openNextFile();
  }

  root.close();
}

void enterDirectory(const char* folderName) {
  char nextPath[sizeof(currentPath)];

  const int written = snprintf(nextPath, sizeof(nextPath),
                               "%s/%s", currentPath, folderName);

  if (written < 0 || written >= (int)sizeof(nextPath)) {
    Serial.println("PATH TOO LONG");
    return;
  }

  File candidate = SD.open(nextPath);
  if (!candidate || !candidate.isDirectory()) {
    Serial.println("DIRECTORY NOT FOUND");
    if (candidate) candidate.close();
    return;
  }

  candidate.close();
  strcpy(currentPath, nextPath);
  drawFileManager();
}

void goBackDirectory() {
  char* lastSlash = strrchr(currentPath, '/');

  if (lastSlash != nullptr && lastSlash != currentPath) {
    *lastSlash = '\0';
    drawFileManager();
  }
}

void drawFileManager() {
  tft.fillScreen(TFT_BLACK);

  tft.fillRect(0, 0, 320, 35, TFT_PURPLE);
  tft.setTextColor(TFT_WHITE, TFT_PURPLE);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.print("FILE MANAGER");

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(10, 50);
  tft.print(currentPath);

  tft.drawRect(5, 5, 310, 230, TFT_PURPLE);

  File root = SD.open(currentPath);
  if (!root || !root.isDirectory()) {
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.setCursor(15, 70);
    tft.print("DIRECTORY ERROR");
    if (root) root.close();
    return;
  }

  File file = root.openNextFile();
  int y = 65;

  // The display has room for only a limited number of rows.
  while (file && y <= 215) {
    const bool directory = file.isDirectory();

    tft.setCursor(15, y);
    if (directory) {
      tft.setTextColor(TFT_PURPLE, TFT_BLACK);
      tft.print("[DIR] ");
    } else {
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.print("[FILE] ");
    }

    tft.println(file.name());
    file.close();
    file = root.openNextFile();
    y += 20;
  }

  if (file) {
    file.close();
  }

  root.close();
}

void loop() {
  if (!fileManagerOpen &&
      millis() - lastClockUpdate >= 1000) {
    lastClockUpdate = millis();
    drawClock();
  }

  delay(10);
}
