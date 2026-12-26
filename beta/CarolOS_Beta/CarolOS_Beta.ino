#include <SPI.h>
#include <SD.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <WiFi.h>
#include <time.h>
#include <string.h>

#define CAROL_BG       0x0841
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

enum Screen {
  SCREEN_HOME,
  SCREEN_APP_GRID,
  SCREEN_FILE_MANAGER,
  SCREEN_SETTINGS,
  SCREEN_WIFI,
  SCREEN_SYSTEM,
  SCREEN_TERMINAL,
  SCREEN_GALLERY,
  SCREEN_READER,
  SCREEN_AMBIENT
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
bool appGridOpen = false;
bool touchWasPressed = false;
bool touchJustPressed = false;
bool touchJustReleased = false;
bool touchIsClick = false;

int selectedApp = -1;
Screen currentScreen = SCREEN_HOME;

Hitbox appGridButton = {10, 12, 28, 28};
Hitbox fileManagerButton = {57, 55, 72, 60};
Hitbox settingsButton    = {139, 55, 72, 60};
Hitbox wifiButton        = {221, 55, 72, 60};

Hitbox systemButton      = {57, 128, 72, 60};
Hitbox terminalButton    = {139, 128, 72, 60};
Hitbox galleryButton     = {221, 128, 72, 60};
Hitbox fileManagerBackButton = {250, 0, 65, 35};

const int MAX_VISIBLE_FOLDERS = 8;
Hitbox folderHitboxes[MAX_VISIBLE_FOLDERS];
char folderNames[MAX_VISIBLE_FOLDERS][64];
int visibleFolderCount = 0;
int fileManagerScrollOffset = 0;
bool fileManagerHasMoreEntries = false;

TouchPoint touchStartPosition;
TouchPoint touchCurrentPosition;



unsigned long lastClockUpdate = 0;

TFT_eSPI tft = TFT_eSPI();

TouchPoint convertTouch(int rawX, int rawY);

enum { MAX_VISIBLE_FILES=8 };
Hitbox systemBackButton={250,0,65,35}, moduleBackButton={250,0,65,35};
Hitbox settingsMinusButton={55,82,55,42},settingsPlusButton={210,82,55,42},settingsAmbientButton={55,145,210,42};
Hitbox wifiScanButton={15,45,115,30},wifiOffButton={190,45,115,30},ambientExitButton={245,5,68,28};
Hitbox fileHitboxes[MAX_VISIBLE_FILES];
char visibleFileNames[MAX_VISIBLE_FILES][64],selectedFilePath[128]="",selectedFileName[64]="";
int visibleFileCount=0,ambientTimeoutSeconds=120,wifiNetworkCount=0,aquariumFrame=0;
bool wifiScanDone = false;
bool ambientActive = false;
bool galleryOpenedFromFileManager = false;
unsigned long lastUserActivity=0,lastAmbientFrame=0,lastTelemetryFrame=0;
char serialCommandBuffer[96];uint8_t serialCommandLength=0;
void drawSystemDiagnostics();void updateSystemDiagnostics();void handleSystemTouch();
void drawSettings();void handleSettingsTouch();void loadCarolSettings();void saveCarolSettings();
void drawWifiManager();void handleWifiTouch();void scanWifiNetworks();
void drawTerminalInfo();void processSerialCommand(const char*);void handleBetaSerial();
void drawTextViewer(const char*);void handleTextViewerTouch();void drawGallery();void handleGalleryTouch();
void handleTerminalTouch();
void drawAquarium();void updateAquarium();void startAquarium();
void drawBmp24(const char*);bool hasExtension(const char*,const char*);void noteUserActivity();


void drawClock();
void listDirectory(const char* path);
void enterDirectory(const char* folderName);
void goBackDirectory();
void drawFileManager();
void drawHomeClock();
void drawBootScreen();
void drawHome();
void changeScreen(Screen screen);
void drawAppGrid();
void drawFileManagerIcon(int x, int y);
void drawSettingsIcon(int x, int y);
void drawTerminalIcon(int x, int y);
void drawWifiIcon(int x, int y);
void drawGalleryIcon(int x, int y);
void drawSystemIcon(int x, int y);
void selectApp(int app);
void handleHomeTouch();
void handleFileManagerTouch();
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
    loadCarolSettings();
    lastUserActivity=millis();

    // Initialize XPT2046 on its own pin mapping, then return VSPI to SD.
    pinMode(TOUCH_IRQ, INPUT);
    switchSPIToTouch();
    touch.begin(sharedSPI);
    touch.setRotation(3);
    switchSPIToSD();

    WiFi.mode(WIFI_OFF);
    Serial.println("USB TERMINAL READY - type HELP");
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
  fileManagerScrollOffset = 0;
  drawFileManager();
}

void goBackDirectory() {
  // Na raiz do Carol-OS, BACK retorna à Home.
  if (strcmp(currentPath, "/CarolOS") == 0) {
    appGridOpen = false;
    changeScreen(SCREEN_HOME);
    return;
  }

  char* lastSlash = strrchr(currentPath, '/');

  if (lastSlash != nullptr && lastSlash != currentPath) {
    *lastSlash = '\0';

    // Nunca permite subir acima da pasta principal do sistema.
    if (strncmp(currentPath, "/CarolOS", 8) != 0) {
      strcpy(currentPath, "/CarolOS");
    }

    fileManagerScrollOffset = 0;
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


void drawAppGrid() {
  tft.fillScreen(TFT_BLACK);

  // Borda principal
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);

  // Barra lateral
  tft.fillRect(3, 3, 43, 234, TFT_BLACK);
  tft.drawFastVLine(46, 3, 234, CAROL_PURPLE);

  // Botão de aplicativos
  tft.drawRect(10, 12, 28, 28, CAROL_PURPLE);
  tft.drawFastHLine(16, 21, 16, TFT_WHITE);
  tft.drawFastHLine(16, 27, 16, TFT_WHITE);
  tft.drawFastHLine(16, 33, 16, TFT_WHITE);

  // Cabeçalho
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(57, 13);
  tft.print("APPLICATIONS");

  // Primeira linha de aplicativos
  int appX[] = {57, 139, 221};
  int appY[] = {55, 128};

  for (int row = 0; row < 2; row++) {
    for (int col = 0; col < 3; col++) {
      int x = appX[col];
      int y = appY[row];

      tft.drawRoundRect(x, y, 72, 60, 6, CAROL_PURPLE);
    }
  }

  // Nomes dos aplicativos
  // Ícone do File Manager
  drawFileManagerIcon(69, 57);
  // Ícone de configurações
  drawSettingsIcon(151, 57);
  // Icone do WiFi
  drawWifiIcon(233, 57);
  // Icone do terminal
  drawTerminalIcon(151, 130);
  // Icone da galeria
  drawGalleryIcon(233, 130);
  // Icone da sistem
  drawSystemIcon(69, 130);
  tft.setTextSize(1);
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);

  tft.setCursor(69, 105);
  tft.print("FILE MGR");

  tft.setCursor(159, 105);
  tft.print("SETTINGS");

  tft.setCursor(246, 105);
  tft.print("WI-FI");

  tft.setCursor(75, 174);
  tft.print("SYSTEM");

  tft.setCursor(157, 174);
  tft.print("TERMINAL");

  tft.setCursor(245, 174);
  tft.print("GALLERY");
}

void drawFileManagerIcon(int x, int y) {

  // Estrutura externa da pasta
  tft.drawRoundRect(x + 3, y + 12, 42, 32, 4, CAROL_PURPLE);

  // Parte superior
  tft.drawLine(x + 3, y + 12, x + 3, y + 7, CAROL_LILAC);
  tft.drawLine(x + 3, y + 7, x + 19, y + 7, CAROL_LILAC);
  tft.drawLine(x + 19, y + 7, x + 24, y + 12, CAROL_LILAC);

  // Reforço interno
  tft.drawRoundRect(x + 7, y + 17, 34, 22, 2, CAROL_LILAC);

  // Indicadores industriais
  tft.drawFastVLine(x + 12, y + 22, 12, CAROL_PURPLE);
  tft.drawFastHLine(x + 17, y + 27, 18, CAROL_PURPLE);
  tft.drawFastHLine(x + 17, y + 33, 12, CAROL_PURPLE);
}

void drawSettingsIcon(int x, int y) {

  // Corpo externo
  tft.drawCircle(x + 24, y + 23, 16, CAROL_PURPLE);
  tft.drawCircle(x + 24, y + 23, 13, CAROL_LILAC);

  // Dentes da engrenagem
  tft.fillRect(x + 21, y + 3, 6, 8, CAROL_PURPLE);
  tft.fillRect(x + 21, y + 35, 6, 8, CAROL_PURPLE);

  tft.fillRect(x + 4, y + 20, 8, 6, CAROL_PURPLE);
  tft.fillRect(x + 36, y + 20, 8, 6, CAROL_PURPLE);

  // Núcleo
  tft.drawCircle(x + 24, y + 23, 7, CAROL_PURPLE);
  tft.fillCircle(x + 24, y + 23, 3, CAROL_LILAC);

  // Marcas de orientação
  tft.drawPixel(x + 24, y + 13, TFT_WHITE);
  tft.drawPixel(x + 24, y + 33, TFT_WHITE);
  tft.drawPixel(x + 14, y + 23, TFT_WHITE);
  tft.drawPixel(x + 34, y + 23, TFT_WHITE);
}

void drawTerminalIcon(int x, int y) {

  // Estrutura externa
  tft.drawRoundRect(x + 3, y + 5, 42, 36, 3, CAROL_PURPLE);

  // Cabeçalho do terminal
  tft.drawFastHLine(x + 5, y + 13, 38, CAROL_LILAC);

  // Indicadores de sistema
  tft.fillCircle(x + 10, y + 9, 1, TFT_WHITE);
  tft.fillCircle(x + 16, y + 9, 1, CAROL_LILAC);
  tft.fillCircle(x + 22, y + 9, 1, CAROL_PURPLE);

  // Símbolo de comando
  tft.drawLine(x + 10, y + 19, x + 18, y + 25, CAROL_LILAC);
  tft.drawLine(x + 18, y + 25, x + 10, y + 31, CAROL_LILAC);

  // Linha de execução
  tft.drawFastHLine(x + 23, y + 31, 12, CAROL_PURPLE);
  tft.drawFastHLine(x + 23, y + 36, 17, CAROL_LILAC);
}

void drawWifiIcon(int x, int y) {

  // Base da antena
  tft.drawRoundRect(x + 15, y + 29, 18, 12, 2, CAROL_PURPLE);
  tft.fillRect(x + 20, y + 33, 8, 4, CAROL_LILAC);

  // Haste central
  tft.drawFastVLine(x + 24, y + 19, 11, CAROL_LILAC);

  // Ondas de transmissão
  tft.drawArc(x + 24, y + 25, 20, 20, 225, 315, CAROL_PURPLE, TFT_BLACK);
  tft.drawArc(x + 24, y + 25, 13, 13, 225, 315, CAROL_LILAC, TFT_BLACK);

  // Indicador de sinal
  tft.fillCircle(x + 24, y + 18, 3, TFT_WHITE);

  // Marcas laterais
  tft.drawFastHLine(x + 5, y + 42, 8, CAROL_PURPLE);
  tft.drawFastHLine(x + 35, y + 42, 8, CAROL_PURPLE);
}

void drawGalleryIcon(int x, int y) {
  // Estrutura externa
  tft.drawRoundRect(x + 3, y + 5, 42, 36, 3, CAROL_PURPLE);

  // Moldura interna
  tft.drawRect(x + 8, y + 10, 32, 26, CAROL_LILAC);

  // Sol
  tft.fillCircle(x + 31, y + 17, 4, TFT_WHITE);

  // Montanhas
  tft.drawLine(x + 10, y + 33, x + 20, y + 21, CAROL_PURPLE);
  tft.drawLine(x + 20, y + 21, x + 27, y + 29, CAROL_LILAC);
  tft.drawLine(x + 27, y + 29, x + 33, y + 23, CAROL_PURPLE);
  tft.drawLine(x + 33, y + 23, x + 38, y + 33, CAROL_LILAC);

  // Indicador inferior
  tft.drawFastHLine(x + 14, y + 38, 20, CAROL_PURPLE);
}

void drawSystemIcon(int x, int y) {
  // Estrutura central
  tft.drawRoundRect(x + 5, y + 5, 38, 38, 4, CAROL_PURPLE);

  // Núcleo
  tft.drawRect(x + 15, y + 15, 18, 18, CAROL_LILAC);
  tft.fillRect(x + 21, y + 21, 6, 6, TFT_WHITE);

  // Conexões superiores e inferiores
  tft.drawFastVLine(x + 24, y, 5, CAROL_LILAC);
  tft.drawFastVLine(x + 24, y + 43, 5, CAROL_LILAC);

  // Conexões laterais
  tft.drawFastHLine(x, y + 24, 5, CAROL_LILAC);
  tft.drawFastHLine(x + 43, y + 24, 5, CAROL_LILAC);

  // Indicadores
  tft.fillCircle(x + 12, y + 12, 2, CAROL_LILAC);
  tft.fillCircle(x + 36, y + 12, 2, CAROL_LILAC);
  tft.fillCircle(x + 12, y + 36, 2, CAROL_LILAC);
  tft.fillCircle(x + 36, y + 36, 2, CAROL_LILAC);
}

void selectApp(int app) {
  selectedApp = app;

  switch (selectedApp) {
    case 0:
      Serial.println("APP SELECTED: FILE MANAGER");
      break;

    case 1:
      Serial.println("APP SELECTED: SETTINGS");
      break;

    case 2:
      Serial.println("APP SELECTED: WI-FI");
      break;

    case 3:
      Serial.println("APP SELECTED: SYSTEM");
      break;

    case 4:
      Serial.println("APP SELECTED: TERMINAL");
      break;

    case 5:
      Serial.println("APP SELECTED: GALLERY");
      break;
  }
}

void changeScreen(Screen screen) {
  currentScreen = screen;

  switch (currentScreen) {
    case SCREEN_HOME:
      drawHome();
      break;

    case SCREEN_APP_GRID:
      drawAppGrid();
      break;

    case SCREEN_FILE_MANAGER: drawFileManager(); break;
    case SCREEN_SETTINGS: drawSettings(); break;
    case SCREEN_WIFI: drawWifiManager(); break;
    case SCREEN_SYSTEM: drawSystemDiagnostics(); break;
    case SCREEN_TERMINAL: drawTerminalInfo(); break;
    case SCREEN_GALLERY: drawGallery(); break;
    case SCREEN_AMBIENT: drawAquarium(); break;
    case SCREEN_READER: drawTextViewer(selectedFilePath); break;
    default:
      break;
  }
}

void handleHomeTouch() {
  if (!touchIsClick || !touchJustReleased) {
    return;
  }

  if (isInsideHitbox(touchCurrentPosition, appGridButton)) {

    appGridOpen = !appGridOpen;

    if (appGridOpen) {
      changeScreen(SCREEN_APP_GRID);
    } else {
      changeScreen(SCREEN_HOME);
    }
  }

  else if (appGridOpen) {
    if (isInsideHitbox(touchCurrentPosition, fileManagerButton)) {
      selectApp(0);
      appGridOpen = false;
      changeScreen(SCREEN_FILE_MANAGER);
    }

    else if (isInsideHitbox(touchCurrentPosition, settingsButton)) {
      selectApp(1); appGridOpen=false; changeScreen(SCREEN_SETTINGS);
    }
    else if (isInsideHitbox(touchCurrentPosition, wifiButton)) {
      selectApp(2); appGridOpen=false; changeScreen(SCREEN_WIFI);
    }
    else if (isInsideHitbox(touchCurrentPosition, systemButton)) {
      selectApp(3); appGridOpen=false; changeScreen(SCREEN_SYSTEM);
    }
    else if (isInsideHitbox(touchCurrentPosition, terminalButton)) {
      selectApp(4); appGridOpen=false; changeScreen(SCREEN_TERMINAL);
    }
    else if (isInsideHitbox(touchCurrentPosition, galleryButton)) {
      selectApp(5);
      appGridOpen = false;
      galleryOpenedFromFileManager = false;
      changeScreen(SCREEN_GALLERY);
    }
  }
}


void handleFileManagerTouch() {
  if (!touchJustReleased) return;

  // Arrastar para cima/baixo percorre a lista sem abrir uma pasta.
  if (!touchIsClick) {
    const int deltaY = touchCurrentPosition.y - touchStartPosition.y;

    if (deltaY <= -25 && fileManagerHasMoreEntries) {
      fileManagerScrollOffset += 6;
      drawFileManager();
    } else if (deltaY >= 25 && fileManagerScrollOffset > 0) {
      fileManagerScrollOffset -= 6;
      if (fileManagerScrollOffset < 0) fileManagerScrollOffset = 0;
      drawFileManager();
    }

    return;
  }

  if (isInsideHitbox(touchCurrentPosition, fileManagerBackButton)) {
    goBackDirectory();
    return;
  }

  for (int i = 0; i < visibleFolderCount; i++) {
    if (isInsideHitbox(touchCurrentPosition, folderHitboxes[i])) {
      enterDirectory(folderNames[i]);
      return;
    }
  }

  for (int i = 0; i < visibleFileCount; i++) {
    if (!isInsideHitbox(touchCurrentPosition, fileHitboxes[i])) continue;

    snprintf(selectedFilePath, sizeof(selectedFilePath),
             "%s/%s", currentPath, visibleFileNames[i]);
    snprintf(selectedFileName, sizeof(selectedFileName),
             "%s", visibleFileNames[i]);

    if (hasExtension(selectedFileName, ".bmp")) {
      galleryOpenedFromFileManager = true;
      currentScreen = SCREEN_GALLERY;
      drawBmp24(selectedFilePath);
    } else if (
      hasExtension(selectedFileName, ".txt") ||
      hasExtension(selectedFileName, ".log") ||
      hasExtension(selectedFileName, ".csv") ||
      hasExtension(selectedFileName, ".ini") ||
      hasExtension(selectedFileName, ".cfg")
    ) {
      currentScreen = SCREEN_READER;
      drawTextViewer(selectedFilePath);
    } else {
      Serial.println("Unsupported file type.");
    }

    return;
  }
}

void drawFileManager() {
  visibleFolderCount = 0;
  visibleFileCount = 0;

  tft.fillScreen(TFT_BLACK);
  tft.fillRect(0, 0, 320, 35, TFT_PURPLE);
  tft.setTextColor(TFT_WHITE, TFT_PURPLE);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.print("FILE MANAGER");
  tft.setCursor(260, 10);
  tft.print("BACK");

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
  int entryCount = 0;
  int visibleEntryCount = 0;
  fileManagerHasMoreEntries = false;

  while (file) {
    const bool isDirectory = file.isDirectory();
    const char* entryName = file.name();
    const char* separator = strrchr(entryName, '/');
    const char* displayName = separator ? separator + 1 : entryName;

    if (entryCount >= fileManagerScrollOffset && visibleEntryCount < 8) {
      tft.setCursor(15, y);

      if (isDirectory) {
        tft.setTextColor(TFT_PURPLE, TFT_BLACK);
        tft.print("[DIR] ");

        if (visibleFolderCount < MAX_VISIBLE_FOLDERS) {
          snprintf(folderNames[visibleFolderCount],
                   sizeof(folderNames[visibleFolderCount]),
                   "%s", displayName);
          folderHitboxes[visibleFolderCount] = {5, y, 310, 18};
          visibleFolderCount++;
        }
      } else {
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.print("[FILE] ");

        if (visibleFileCount < MAX_VISIBLE_FILES) {
          snprintf(visibleFileNames[visibleFileCount],
                   sizeof(visibleFileNames[visibleFileCount]),
                   "%s", displayName);
          fileHitboxes[visibleFileCount] = {5, y, 310, 18};
          visibleFileCount++;
        }
      }

      tft.println(displayName);
      y += 20;
      visibleEntryCount++;
    }

    entryCount++;
    file.close();
    file = root.openNextFile();
  }

  fileManagerHasMoreEntries = entryCount > fileManagerScrollOffset + 8;

  if (entryCount == 0) {
    tft.setTextColor(CAROL_LILAC, TFT_BLACK);
    tft.setCursor(15, 75);
    tft.print("EMPTY DIRECTORY");
  } else if (fileManagerScrollOffset > 0 || fileManagerHasMoreEntries) {
    tft.setTextColor(CAROL_LILAC, TFT_BLACK);
    tft.setCursor(190, 222);
    tft.print("SWIPE TO SCROLL");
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
/* BETA 02 FEATURE PACK
   Additive modules. The stable firmware remains untouched.
*/

// -----------------------------------------------------------------------------
// Shared helpers and persistent settings
// -----------------------------------------------------------------------------

bool hasExtension(const char* name, const char* extension) {
  if (name == nullptr || extension == nullptr) return false;

  const size_t nameLength = strlen(name);
  const size_t extensionLength = strlen(extension);
  if (nameLength < extensionLength) return false;

  for (size_t i = 0; i < extensionLength; i++) {
    char a = name[nameLength - extensionLength + i];
    char b = extension[i];
    if (a >= 'A' && a <= 'Z') a += 32;
    if (b >= 'A' && b <= 'Z') b += 32;
    if (a != b) return false;
  }

  return true;
}

void noteUserActivity() {
  // Activity resets the idle timer. Aquarium exits only through its EXIT area.
  lastUserActivity = millis();
}

void loadCarolSettings() {
  File file = SD.open("/CarolOS/Data/settings.cfg", FILE_READ);
  if (!file) return;

  while (file.available()) {
    String line = file.readStringUntil('\n');
    line.trim();
    if (line.startsWith("ambient_timeout=")) {
      const int value = line.substring(16).toInt();
      if (value >= 30 && value <= 1800) ambientTimeoutSeconds = value;
    }
  }

  file.close();
}

void saveCarolSettings() {
  SD.remove("/CarolOS/Data/settings.cfg");
  File file = SD.open("/CarolOS/Data/settings.cfg", FILE_WRITE);
  if (!file) {
    Serial.println("SETTINGS SAVE ERROR");
    return;
  }

  file.print("ambient_timeout=");
  file.println(ambientTimeoutSeconds);
  file.close();
}

// -----------------------------------------------------------------------------
// Settings
// -----------------------------------------------------------------------------

void drawSettings() {
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);
  tft.fillRect(3, 3, 314, 32, CAROL_PURPLE);

  tft.setTextColor(TFT_WHITE, CAROL_PURPLE);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.print("SETTINGS");
  tft.setCursor(260, 10);
  tft.print("BACK");

  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(18, 55);
  tft.print("AMBIENT MODE DELAY");

  tft.drawRoundRect(55, 82, 55, 42, 5, CAROL_PURPLE);
  tft.drawRoundRect(210, 82, 55, 42, 5, CAROL_PURPLE);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(75, 94);
  tft.print("-");
  tft.setCursor(230, 94);
  tft.print("+");
  tft.setCursor(125, 94);
  tft.print(ambientTimeoutSeconds / 60);
  tft.print(" MIN");

  tft.drawRoundRect(55, 145, 210, 42, 5, CAROL_PURPLE);
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setCursor(77, 159);
  tft.print("START AQUARIUM");

  tft.setTextSize(1);
  tft.setCursor(18, 210);
  tft.print("CONFIGURATION SAVED TO SD");
}

void handleSettingsTouch() {
  if (!touchJustReleased || !touchIsClick) return;

  if (isInsideHitbox(touchCurrentPosition, moduleBackButton)) {
    changeScreen(SCREEN_HOME);
    return;
  }

  if (isInsideHitbox(touchCurrentPosition, settingsMinusButton)) {
    if (ambientTimeoutSeconds > 60) ambientTimeoutSeconds -= 60;
    saveCarolSettings();
    drawSettings();
  } else if (isInsideHitbox(touchCurrentPosition, settingsPlusButton)) {
    if (ambientTimeoutSeconds < 1800) ambientTimeoutSeconds += 60;
    saveCarolSettings();
    drawSettings();
  } else if (isInsideHitbox(touchCurrentPosition, settingsAmbientButton)) {
    startAquarium();
  }
}

// -----------------------------------------------------------------------------
// Wi-Fi manager
// -----------------------------------------------------------------------------

void drawWifiManager() {
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);
  tft.fillRect(3, 3, 314, 32, CAROL_PURPLE);

  tft.setTextColor(TFT_WHITE, CAROL_PURPLE);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.print("WI-FI MANAGER");
  tft.setCursor(260, 10);
  tft.print("BACK");

  tft.drawRoundRect(15, 45, 115, 30, 4, CAROL_PURPLE);
  tft.drawRoundRect(190, 45, 115, 30, 4, CAROL_PURPLE);

  tft.setTextSize(1);
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setCursor(38, 56);
  tft.print("SCAN NETWORKS");
  tft.setCursor(220, 56);
  tft.print("DISABLE");
  tft.setCursor(15, 91);

  if (WiFi.status() == WL_CONNECTED) {
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.print("CONNECTED ");
    tft.print(WiFi.localIP());
  } else {
    tft.setTextColor(CAROL_LILAC, TFT_BLACK);
    tft.print("RADIO OFF / NOT CONNECTED");
  }

  if (!wifiScanDone) {
    tft.setCursor(15, 130);
    tft.print("Radio activates only when scanning.");
    return;
  }

  if (wifiNetworkCount <= 0) {
    tft.setCursor(15, 120);
    tft.print("NO NETWORKS FOUND");
    return;
  }

  const int visibleNetworks = wifiNetworkCount < 6 ? wifiNetworkCount : 6;
  for (int i = 0; i < visibleNetworks; i++) {
    tft.setCursor(15, 115 + i * 17);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.print(i + 1);
    tft.print(". ");
    tft.print(WiFi.SSID(i));
    tft.print(" ");
    tft.print(WiFi.RSSI(i));
    tft.print(" dBm");
  }
}

void scanWifiNetworks() {
  tft.fillRect(8, 82, 304, 145, TFT_BLACK);
  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setCursor(15, 105);
  tft.print("SCANNING...");

  WiFi.mode(WIFI_STA);
  wifiNetworkCount = WiFi.scanNetworks(false, true);
  wifiScanDone = true;
  drawWifiManager();

  WiFi.scanDelete();
  WiFi.mode(WIFI_OFF);
}

void handleWifiTouch() {
  if (!touchJustReleased || !touchIsClick) return;

  if (isInsideHitbox(touchCurrentPosition, moduleBackButton)) {
    changeScreen(SCREEN_HOME);
    return;
  }

  if (isInsideHitbox(touchCurrentPosition, wifiScanButton)) {
    scanWifiNetworks();
    return;
  }

  if (isInsideHitbox(touchCurrentPosition, wifiOffButton)) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    wifiScanDone = false;
    wifiNetworkCount = 0;
    drawWifiManager();
  }
}

// -----------------------------------------------------------------------------
// USB serial terminal
// -----------------------------------------------------------------------------

void drawTerminalInfo() {
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);
  tft.fillRect(3, 3, 314, 32, CAROL_PURPLE);

  tft.setTextColor(TFT_WHITE, CAROL_PURPLE);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.print("USB TERMINAL");
  tft.setCursor(260, 10);
  tft.print("BACK");

  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(15, 55);
  tft.print("USB SERIAL // 115200 BAUD");
  tft.setCursor(15, 78);
  tft.print("Type HELP in Serial Monitor.");
  tft.setCursor(15, 110);
  tft.print("help  status  ls  cat /path");
  tft.setCursor(15, 130);
  tft.print("wifi  ambient  reboot");
  tft.setCursor(15, 190);
  tft.print("Carol-OS command console,");
  tft.setCursor(15, 205);
  tft.print("not a Linux shell.");
}

void processSerialCommand(const char* command) {
  if (strcmp(command, "help") == 0) {
    Serial.println("help | status | ls | cat /path | wifi | ambient | reboot");
  } else if (strcmp(command, "status") == 0) {
    Serial.printf(
      "Heap %u | CPU %u MHz | uptime %lu s\n",
      ESP.getFreeHeap(), ESP.getCpuFreqMHz(), millis() / 1000UL
    );
  } else if (strcmp(command, "ls") == 0) {
    listDirectory(currentPath);
  } else if (strncmp(command, "cat ", 4) == 0) {
    File file = SD.open(command + 4, FILE_READ);
    if (!file) {
      Serial.println("FILE NOT FOUND");
      return;
    }

    while (file.available()) Serial.write(file.read());
    Serial.println();
    file.close();
  } else if (strcmp(command, "wifi") == 0) {
    WiFi.mode(WIFI_STA);
    const int count = WiFi.scanNetworks();

    if (count < 0) {
      Serial.println("WIFI SCAN FAILED");
    } else {
      for (int i = 0; i < count; i++) {
        Serial.printf(
          "%d %s %d dBm\n", i + 1, WiFi.SSID(i).c_str(), WiFi.RSSI(i)
        );
      }
    }

    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
  } else if (strcmp(command, "ambient") == 0) {
    Serial.println("Use SETTINGS > START AQUARIUM.");
  } else if (strcmp(command, "reboot") == 0) {
    Serial.println("Restarting");
    delay(100);
    ESP.restart();
  } else if (command[0] != '\0') {
    Serial.println("Unknown command; type HELP.");
  }
}

void handleBetaSerial() {
  while (Serial.available()) {
    const char character = Serial.read();
    if (character == '\r') continue;

    if (character == '\n') {
      serialCommandBuffer[serialCommandLength] = '\0';
      processSerialCommand(serialCommandBuffer);
      serialCommandLength = 0;
    } else if (serialCommandLength < sizeof(serialCommandBuffer) - 1) {
      serialCommandBuffer[serialCommandLength++] = character;
    }
  }
}

// -----------------------------------------------------------------------------
// Text reader
// -----------------------------------------------------------------------------

void drawTextViewer(const char* path) {
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);
  tft.fillRect(3, 3, 314, 32, CAROL_PURPLE);

  tft.setTextColor(TFT_WHITE, CAROL_PURPLE);
  tft.setTextSize(1);
  tft.setCursor(8, 14);
  tft.print(selectedFileName);
  tft.setCursor(275, 14);
  tft.print("BACK");

  File file = SD.open(path, FILE_READ);
  if (!file) {
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.setCursor(12, 55);
    tft.print("FILE OPEN ERROR");
    return;
  }

  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  int y = 48;
  int length = 0;
  char line[48];

  while (file.available() && y < 225) {
    const char character = file.read();
    if (character == '\r') continue;

    if (character == '\n' || length >= 46) {
      line[length] = '\0';
      tft.setCursor(10, y);
      tft.print(line);
      y += 17;
      length = 0;
    } else if (character >= 32) {
      line[length++] = character;
    }
  }

  if (length > 0 && y < 225) {
    line[length] = '\0';
    tft.setCursor(10, y);
    tft.print(line);
  }

  file.close();
}

void handleTextViewerTouch() {
  if (touchJustReleased && touchIsClick &&
      isInsideHitbox(touchCurrentPosition, moduleBackButton)) {
    changeScreen(SCREEN_FILE_MANAGER);
  }
}

// -----------------------------------------------------------------------------
// BMP image viewer
// -----------------------------------------------------------------------------

uint16_t bmpRead16(File& file) {
  uint16_t value = file.read();
  value |= (uint16_t)file.read() << 8;
  return value;
}

uint32_t bmpRead32(File& file) {
  uint32_t value = file.read();
  value |= (uint32_t)file.read() << 8;
  value |= (uint32_t)file.read() << 16;
  value |= (uint32_t)file.read() << 24;
  return value;
}

void drawBmp24(const char* path) {
  File file = SD.open(path, FILE_READ);
  if (!file) {
    Serial.println("BMP OPEN ERROR");
    return;
  }

  if (bmpRead16(file) != 0x4D42) {
    file.close();
    Serial.println("NOT BMP");
    return;
  }

  bmpRead32(file);
  bmpRead32(file);

  const uint32_t pixelOffset = bmpRead32(file);
  const uint32_t headerSize = bmpRead32(file);
  const int32_t width = (int32_t)bmpRead32(file);
  int32_t height = (int32_t)bmpRead32(file);
  const uint16_t planes = bmpRead16(file);
  const uint16_t bitsPerPixel = bmpRead16(file);
  const uint32_t compression = bmpRead32(file);

  if (headerSize < 40 || width <= 0 || height == 0 ||
      width > 320 || height > 240 || height < -240 ||
      planes != 1 || bitsPerPixel != 24 || compression != 0) {
    file.close();
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.setCursor(10, 100);
    tft.print("24-BIT BMP / MAX 320x240");
    return;
  }

  const bool topDown = height < 0;
  if (topDown) height = -height;

  const uint32_t rowStride = ((uint32_t)width * 3 + 3) & ~3UL;
  static uint16_t row[320];

  tft.fillScreen(TFT_BLACK);

  for (int y = 0; y < height; y++) {
    const int sourceY = topDown ? y : height - 1 - y;
    const uint32_t rowOffset =
      pixelOffset + (uint32_t)sourceY * rowStride;

    if (!file.seek(rowOffset)) {
      Serial.println("BMP READ ERROR");
      break;
    }

    bool rowValid = true;
    for (int x = 0; x < width; x++) {
      const int blue = file.read();
      const int green = file.read();
      const int red = file.read();

      if (blue < 0 || green < 0 || red < 0) {
        rowValid = false;
        break;
      }

      row[x] = tft.color565(red, green, blue);
    }

    if (!rowValid) {
      Serial.println("BMP DATA TRUNCATED");
      break;
    }

    for (uint32_t padding = (uint32_t)width * 3;
         padding < rowStride; padding++) {
      if (file.read() < 0) {
        rowValid = false;
        break;
      }
    }

    if (!rowValid) {
      Serial.println("BMP ROW PADDING ERROR");
      break;
    }

    tft.pushImage(
      (320 - width) / 2, y + (240 - height) / 2, width, 1, row
    );
  }

  file.close();
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);
  tft.fillRect(245, 3, 72, 24, CAROL_PURPLE);
  tft.setTextColor(TFT_WHITE, CAROL_PURPLE);
  tft.setTextSize(1);
  tft.setCursor(258, 11);
  tft.print("BACK");
}

void drawGallery() {
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);
  tft.fillRect(3, 3, 314, 32, CAROL_PURPLE);

  tft.setTextColor(TFT_WHITE, CAROL_PURPLE);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.print("GALLERY / BMP");
  tft.setCursor(260, 10);
  tft.print("BACK");

  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(15, 55);
  tft.print("Tap BMP files in File Manager.");
  tft.setCursor(15, 78);
  tft.print("24-bit uncompressed BMP supported.");
  tft.setCursor(15, 96);
  tft.print("Maximum dimensions: 320 x 240.");
  tft.setCursor(15, 145);
  tft.print("Store images in /CarolOS/Assets");
}

void handleGalleryTouch() {
  if (!touchJustReleased || !touchIsClick ||
      !isInsideHitbox(touchCurrentPosition, moduleBackButton)) return;

  if (galleryOpenedFromFileManager) {
    galleryOpenedFromFileManager = false;
    changeScreen(SCREEN_FILE_MANAGER);
  } else {
    changeScreen(SCREEN_HOME);
  }
}

void handleTerminalTouch() {
  if (touchJustReleased && touchIsClick &&
      isInsideHitbox(touchCurrentPosition, moduleBackButton)) {
    changeScreen(SCREEN_HOME);
  }
}

// -----------------------------------------------------------------------------
// Aquarium / ambient mode
// -----------------------------------------------------------------------------

void drawAquarium() {
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);
  tft.fillRect(3, 3, 314, 22, 0x100A);

  tft.setTextColor(CAROL_LILAC, 0x100A);
  tft.setTextSize(1);
  tft.setCursor(10, 10);
  tft.print("CAROL AQUARIUM");
  tft.setCursor(260, 10);
  tft.print("EXIT");

  tft.drawFastHLine(5, 220, 310, 0x3DDF);
  tft.drawFastHLine(5, 224, 310, 0x3DDF);

  for (int i = 0; i < 6; i++) {
    const int x = (i * 53 + aquariumFrame * 2) % 300 + 10;
    const int y = 50 + ((i * 31 + aquariumFrame * 3) % 150);
    tft.drawCircle(x, y, 2 + (i % 2), CAROL_LILAC);
  }

  tft.fillEllipse(145, 125, 22, 10, CAROL_PURPLE);
  tft.fillCircle(132, 123, 3, CAROL_LILAC);
  tft.fillCircle(158, 123, 3, CAROL_LILAC);
  tft.drawFastHLine(130, 135, 30, CAROL_LILAC);
}

void startAquarium() {
  ambientActive = true;
  currentScreen = SCREEN_AMBIENT;
  lastAmbientFrame = 0;
  drawAquarium();
}

void updateAquarium() {
  if (touchJustReleased && touchIsClick &&
      isInsideHitbox(touchCurrentPosition, ambientExitButton)) {
    ambientActive = false;
    changeScreen(SCREEN_HOME);
    return;
  }

  if (millis() - lastAmbientFrame >= 180) {
    lastAmbientFrame = millis();
    aquariumFrame++;
    if (aquariumFrame % 5 == 0) drawAquarium();
  }
}

// -----------------------------------------------------------------------------
// System diagnostics
// -----------------------------------------------------------------------------

void drawSystemDiagnostics() {
  tft.fillScreen(TFT_BLACK);
  tft.drawRect(2, 2, 316, 236, CAROL_PURPLE);
  tft.fillRect(3, 3, 314, 32, CAROL_PURPLE);

  tft.setTextColor(TFT_WHITE, CAROL_PURPLE);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.print("SYSTEM STATUS");
  tft.setCursor(260, 10);
  tft.print("BACK");

  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(15, 48);
  tft.print("CHIP");
  tft.setCursor(15, 75);
  tft.print("CPU FREQUENCY");
  tft.setCursor(15, 102);
  tft.print("FLASH");
  tft.setCursor(15, 129);
  tft.print("FREE HEAP");
  tft.setCursor(15, 156);
  tft.print("UPTIME");

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(15, 61);
  tft.print(ESP.getChipModel());

  updateSystemDiagnostics();

  tft.setTextColor(CAROL_LILAC, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(15, 205);
  tft.print("LIVE HARDWARE TELEMETRY");
}

void updateSystemDiagnostics() {
  char value[32];

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(1);

  tft.fillRect(150, 75, 155, 16, TFT_BLACK);
  tft.setCursor(150, 75);
  snprintf(value, sizeof(value), "%u MHz", (unsigned)ESP.getCpuFreqMHz());
  tft.print(value);

  tft.fillRect(150, 102, 155, 16, TFT_BLACK);
  tft.setCursor(150, 102);
  snprintf(value, sizeof(value), "%u MB",
           (unsigned)(ESP.getFlashChipSize() / 1048576UL));
  tft.print(value);

  tft.fillRect(150, 129, 155, 16, TFT_BLACK);
  tft.setCursor(150, 129);
  snprintf(value, sizeof(value), "%u KB",
           (unsigned)(ESP.getFreeHeap() / 1024UL));
  tft.print(value);

  const unsigned long seconds = millis() / 1000UL;
  tft.fillRect(150, 156, 155, 16, TFT_BLACK);
  tft.setCursor(150, 156);
  snprintf(value, sizeof(value), "%02lu:%02lu:%02lu",
           seconds / 3600UL, (seconds / 60UL) % 60UL, seconds % 60UL);
  tft.print(value);
}

void handleSystemTouch() {
  if (touchJustReleased && touchIsClick &&
      isInsideHitbox(touchCurrentPosition, systemBackButton)) {
    changeScreen(SCREEN_HOME);
  }
}

// -----------------------------------------------------------------------------
// End of beta feature pack
// -----------------------------------------------------------------------------

ition,systemBackButton))changeScreen(SCREEN_HOME);}

void loop() {
  readTouch();

  if (touchJustReleased) {
    noteUserActivity();
  }

  handleBetaSerial();

  if (currentScreen == SCREEN_FILE_MANAGER) {
    handleFileManagerTouch();
  } else if (currentScreen == SCREEN_HOME ||
             currentScreen == SCREEN_APP_GRID) {
    handleHomeTouch();
  } else if (currentScreen == SCREEN_SYSTEM) {
    handleSystemTouch();
  } else if (currentScreen == SCREEN_SETTINGS) {
    handleSettingsTouch();
  } else if (currentScreen == SCREEN_WIFI) {
    handleWifiTouch();
  } else if (currentScreen == SCREEN_READER) {
    handleTextViewerTouch();
  } else if (currentScreen == SCREEN_GALLERY) {
    handleGalleryTouch();
  } else if (currentScreen == SCREEN_TERMINAL) {
    handleTerminalTouch();
  } else if (currentScreen == SCREEN_AMBIENT) {
    updateAquarium();
  }

  if (currentScreen == SCREEN_SYSTEM &&
      millis() - lastTelemetryFrame >= 1000) {
    lastTelemetryFrame = millis();
    updateSystemDiagnostics();
  }

  if (currentScreen == SCREEN_HOME &&
      ambientTimeoutSeconds > 0 &&
      millis() - lastUserActivity >=
        (unsigned long)ambientTimeoutSeconds * 1000UL) {
    startAquarium();
  }

  static unsigned long lastHomeClockUpdate = 0;
  if (currentScreen == SCREEN_HOME &&
      millis() - lastHomeClockUpdate >= 1000) {
    lastHomeClockUpdate = millis();
    drawHomeClock();
  }

  delay(20);
}
