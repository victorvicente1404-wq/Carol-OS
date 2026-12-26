#include <SPI.h>
#include <SD.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <WiFi.h>
#include <time.h>
#include <string.h>

#define CAROL_BG       0x0841
#define TFT_BLACK    0x2105
#define CAROL_PURPLE   0x781F
#define CAROL_LILAC    0xC5BF

struct TouchPoint {
  int x;
  int y;
};

struct Hitbox {
  int x;
  int y;
  int width;
  int height;
};

// Configure these locally. Never commit real Wi-Fi credentials.
const char* ssid = "";
const char* password = "";

const int SD_CS = 5;

// CYD 2.8" touch controller (XPT2046).
#define TOUCH_CS   33
#define TOUCH_IRQ  36
#define TOUCH_SCK  25
#define TOUCH_MISO 39
#define TOUCH_MOSI 32

// SD and touch share VSPI. We remap the same SPI host between devices.
// Never access the SD filesystem while the bus is mapped to the touch pins.
SPIClass sharedSPI(VSPI);
XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);

char currentPath[64] = "/CarolOS";
bool fileManagerOpen = true;
bool touchWasPressed = false;
bool touchJustPressed = false;
bool touchJustReleased = false;
bool touchIsClick = false;

TouchPoint touchStartPosition;
TouchPoint touchCurrentPosition;



unsigned long lastClockUpdate = 0;

TFT_eSPI tft = TFT_eSPI();

TouchPoint convertTouch(int rawX, int rawY);

void drawClock();
void listDirectory(const char* path);
void enterDirectory(const char* folderName);
void goBackDirectory();
void drawFileManager();
void drawHomeClock();
void drawBootScreen();
void drawHome();
void switchSPIToSD();
void switchSPIToTouch();
void readTouch();

bool isInsideHitbox(TouchPoint point, Hitbox area);

void switchSPIToSD() {
  sharedSPI.end();
  sharedSPI.begin(18, 19, 23, SD_CS);
}

void switchSPIToTouch() {
  sharedSPI.end();
  sharedSPI.begin(TOUCH_SCK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
}

TouchPoint convertTouch(int rawX, int rawY) {
  TouchPoint point;

  point.x = map(rawX, 281, 3859, 0, 319);
  point.y = map(rawY, 386, 3645, 0, 239);

  point.x = constrain(point.x, 0, 319);
  point.y = constrain(point.y, 0, 239);

  return point;
}

bool isInsideHitbox(TouchPoint point, Hitbox area) {

  if (point.x >= area.x &&
      point.x <= area.x + area.width &&
      point.y >= area.y &&
      point.y <= area.y + area.height) {
    return true;
  }

  return false;
}

void setup() {
  Serial.begin(115200);
  delay(200);

  tft.init();
  tft.invertDisplay(true);
  tft.setRotation(3);
  tft.fillScreen(TFT_BLACK);
  drawBootScreen();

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

  // Start the shared VSPI on the SD pins and mount the card once.
  sharedSPI.begin(18, 19, 23, SD_CS);

  if (SD.begin(SD_CS, sharedSPI)) {
    Serial.println("SD CARD OK");

    if (!SD.exists("/CarolOS")) {
      SD.mkdir("/CarolOS");
    }

    SD.mkdir("/CarolOS/Apps");
    SD.mkdir("/CarolOS/Assets");
    SD.mkdir("/CarolOS/Data");

    strcpy(currentPath, "/CarolOS");
    drawHome();

    // Initialize XPT2046 on its own pin mapping, then return VSPI to SD.
    pinMode(TOUCH_IRQ, INPUT);
    switchSPIToTouch();
    touch.begin(sharedSPI);
    touch.setRotation(3);
    switchSPIToSD();

    Serial.println("TOUCH CONTROLLER INITIALIZED");
    Serial.println("Tap the screen to print raw touch coordinates.");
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

void drawHomeClock() {
  struct tm timeInfo;

  if (!getLocalTime(&timeInfo, 10)) {
    return;
  }

  char clockText[9];

  snprintf(clockText, sizeof(clockText),
           "%02d:%02d:%02d",
           timeInfo.tm_hour,
           timeInfo.tm_min,
           timeInfo.tm_sec);
          


  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(4);
  tft.setCursor(70, 82);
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

void drawBootScreen() {

  tft.fillScreen(TFT_BLACK);

  // Moldura externa
  tft.drawRect(5, 5, 310, 230, TFT_PURPLE);

  // Linhas decorativas superiores
  tft.drawFastHLine(20, 35, 60, TFT_PURPLE);
  tft.drawFastHLine(240, 35, 60, TFT_PURPLE);

  // Pequenos indicadores
  tft.fillCircle(25, 20, 3, TFT_PURPLE);
  tft.fillCircle(35, 20, 3, TFT_BLACK);
  tft.fillCircle(45, 20, 3, TFT_BLACK);

  // Nome principal
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(3);

  tft.setCursor(25, 90);
  tft.print("CAROL-OS");

  // Subtítulo
  tft.setTextColor(TFT_PURPLE, TFT_BLACK);
  tft.setTextSize(1);

  tft.setCursor(91, 125);
  tft.print("SYSTEM INITIALIZING");

  // Barra de progresso vazia
  tft.drawRect(40, 175, 240, 8, TFT_PURPLE);

  // Rodapé
  tft.setTextColor(TFT_BLACK, TFT_BLACK);
  tft.setCursor(40, 200);
  tft.print("CAROL SYSTEMS // ESP32");

}

void drawHome() {
  tft.fillScreen(TFT_BLACK);

  // Borda principal
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);

  // Barra lateral
  tft.fillRect(3, 3, 43, 234, TFT_BLACK);

  // Divisor da barra lateral
  tft.drawFastVLine(46, 3, 234, CAROL_PURPLE);

  // Botão de aplicativos
  tft.drawRect(10, 12, 28, 28, CAROL_PURPLE);

  tft.drawFastHLine(16, 21, 16, TFT_WHITE);
  tft.drawFastHLine(16, 27, 16, TFT_WHITE);
  tft.drawFastHLine(16, 33, 16, TFT_WHITE);

  // Atalhos de aplicativos recentes

  tft.drawRect(10, 55, 28, 28, CAROL_PURPLE);
  tft.drawRect(10, 95, 28, 28, CAROL_PURPLE);
  tft.drawRect(10, 135, 28, 28, CAROL_PURPLE);

  // Cabeçalho principal
  tft.fillRect(47, 3, 270, 35, TFT_BLACK);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(57, 13);
  tft.print("HOME");

  // Indicador de sistema
  tft.fillCircle(296, 20, 4, TFT_GREEN);

  // Cabeçalho
  tft.fillRect(3, 3, 314, 32, TFT_BLACK);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(12, 12);
  tft.print("CAROL-OS");

  // Widget de relógio
  tft.fillRoundRect(57, 50, 245, 75, 8, TFT_BLACK);

  tft.setTextColor(CAROL_PURPLE, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(70, 62);
  tft.print("LOCAL TIME");

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(4);
  tft.setCursor(70, 82);

  // Widget de sistema
  tft.fillRoundRect(57, 137, 245, 75, 8, TFT_BLACK);

  tft.setTextColor(CAROL_PURPLE, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(70, 148);
  tft.print("SYSTEM MEMORY");

  uint32_t freeRAM = ESP.getFreeHeap();

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(70, 170);
  tft.print(freeRAM / 1024);
  tft.print(" KB FREE");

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

void readTouch() {

  touchJustPressed = false;
  touchJustReleased = false;
  touchIsClick = false;

  // IRQ is active-low. Avoid remapping SPI when nobody is touching.
  const bool irqPressed = digitalRead(TOUCH_IRQ) == LOW;
  static int lastX = -1;
  static int lastY = -1;

  if (!irqPressed) {
    if (touchWasPressed) {
      Serial.println("TOUCH UP");
      touchJustReleased = true;

      int deltaX = touchCurrentPosition.x - touchStartPosition.x;
      int deltaY = touchCurrentPosition.y - touchStartPosition.y;

    if (abs(deltaX) <= 12 && abs(deltaY) <= 12) {
      touchIsClick = true;
    }

    if (touchIsClick) {
      Serial.println("GESTURE: CLICK");
    } else {
      Serial.println("GESTURE: DRAG");
    }

      lastX = -1;
      lastY = -1;
    }

    touchWasPressed = false;
    switchSPIToSD();
    return;
  }

  switchSPIToTouch();
  const bool pressed = touch.touched();

  if (pressed) {
    TS_Point point = touch.getPoint();
    TouchPoint position = convertTouch(point.x, point.y);
    touchCurrentPosition = position;

    static unsigned long lastRawPrint = 0;

    if (millis() - lastRawPrint >= 150) {
      lastRawPrint = millis();

      Serial.print("X: ");
      Serial.print(point.x);
      Serial.print(" | Y: ");
      Serial.println(point.y);
    }

    Serial.print("RAW X: ");
    Serial.print(point.x);

    Serial.print(" | RAW Y: ");
    Serial.println(point.y);

    if (!touchWasPressed) {
      lastX = point.x;
      lastY = point.y;
      touchStartPosition = position;

      Serial.println("TOUCH DOWN");
      touchJustPressed = true;
    } 
    else {
      
      int deltaX = position.x - touchStartPosition.x;
      int deltaY = position.y - touchStartPosition.y;

      if (abs(deltaX) >= 12 || abs(deltaY) >= 12) {
        Serial.print("TOUCH MOVE | DX: ");
        Serial.print(deltaX);
        Serial.print(" | DY: ");
        Serial.println(deltaY);
      }

      lastX = point.x;
      lastY = point.y;
    }
  }

  touchWasPressed = pressed;
  switchSPIToSD();
}

void loop() {
  readTouch();

  if (!fileManagerOpen &&
      millis() - lastClockUpdate >= 1000) {
    lastClockUpdate = millis();
    drawClock();
  }

  delay(20);

  static unsigned long lastHomeClockUpdate = 0;

  if (millis() - lastHomeClockUpdate >= 1000) {
    lastHomeClockUpdate = millis();
    drawHomeClock();
  }
}
