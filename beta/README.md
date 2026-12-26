# Carol-OS Beta

**Experimental sketch:** `beta/CarolOS_Beta/CarolOS_Beta.ino`

The stable firmware at `firmware/CarolOS.ino` is intentionally untouched. Do not promote this beta to `latest` until it has been compiled and tested on the physical CYD.

## Included in this beta

- Home screen, app grid and touch navigation.
- SD directory browser with directory entry, back navigation and swipe scrolling.
- Text preview for TXT, LOG, CSV and INI (first 12 lines).
- BMP viewer for uncompressed 24-bit BMP, scaled to fit the display.
- Settings for backlight and ambient-mode timeout, persisted in `/CarolOS/Data/settings.cfg`.
- Wi-Fi scan/status/disconnect UI. To connect, select a network and use the USB Serial Monitor command `WIFI <ssid> <password>`.
- System diagnostics: free/minimum heap, flash, CPU frequency, uptime, SD and Wi-Fi state.
- USB Serial terminal commands: `HELP`, `LS`, `PWD`, `CD <name>`, `CD ..`, `MEM`, `WIFI <ssid> <password>`, `REBOOT`.
- Procedural aquarium with fish and bubbles; it runs without external media.
- Ambient mode, entered after the configured idle timeout. Touch exits it.
- SD folder creation under `/CarolOS/Media/{Images, GIFs, Videos, Aquariums, Playlists}`.

## Important limitations (not falsely advertised as implemented)

This beta does **not yet** decode PNG, GIF, animated GIF, MJPEG or MP4. The gallery currently previews only 24-bit uncompressed BMP. The aquarium is procedural, not a video player. Those media decoders need dedicated libraries and a separate memory/streaming integration pass. MP4/H.264 playback is not a realistic target for this classic ESP32.

The Wi-Fi password is entered through USB Serial for this beta; it is not stored by the firmware. Do not put credentials into source code or commit them.

## Hardware assumptions

- ESP32-2432S028R / CYDDualUSB, 320x240 ILI9341 display.
- TFT_eSPI configured for the board's existing ILI9341_2 setup.
- XPT2046 touch: CS 33, IRQ 36, SCK 25, MISO 39, MOSI 32, rotation 3.
- SD: CS 5, SCK 18, MISO 19, MOSI 23.
- SD and touch share VSPI; firmware remaps the bus between the two devices.

## Build notes

Use the same Arduino IDE board/core and TFT_eSPI setup that currently compile the stable sketch. The sketch uses the ESP32 Arduino Core 3.x LEDC API (`ledcAttach(pin, frequency, resolution)`, `ledcWrite(pin, duty)`). If your installed ESP32 core is 2.x, the backlight helper needs the older LEDC API.

The source has not been compiled against your local Arduino libraries or tested on your physical board. Treat it as an experimental beta and report the first compiler error or runtime symptom before relying on it.
