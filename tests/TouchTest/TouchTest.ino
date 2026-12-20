#include <SPI.h>
#include <XPT2046_Touchscreen.h>

// CYD 2.8" XPT2046 pins.
#define TOUCH_CS   33
#define TOUCH_IRQ  36
#define TOUCH_SCK  25
#define TOUCH_MISO 39
#define TOUCH_MOSI 32

// This is a standalone diagnostic sketch.
// Do not initialize the SD card in this test: both use the ESP32 VSPI
// peripheral, but the board routes them to different GPIO pin groups.
SPIClass touchSPI(VSPI);
XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);

bool wasTouched = false;

void setup() {
  Serial.begin(115200);
  delay(300);

  touchSPI.begin(TOUCH_SCK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
  touch.begin(touchSPI);
  touch.setRotation(3);

  Serial.println("XPT2046 TOUCH TEST READY");
  Serial.println("Touch the display to print raw coordinates.");
}

void loop() {
  const bool isTouched = touch.touched();

  if (isTouched && !wasTouched) {
    TS_Point point = touch.getPoint();

    Serial.print("X: ");
    Serial.print(point.x);
    Serial.print(" | Y: ");
    Serial.print(point.y);
    Serial.print(" | Z: ");
    Serial.println(point.z);
  }

  wasTouched = isTouched;
  delay(20);
}
