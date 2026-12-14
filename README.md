# Carol-OS

Website and future web installer for the **Carol-OS** project, designed around the ESP32-2432S028 CYD board.

## Current status

This repository currently contains the project's responsive landing page, navigation and motion details, and a visual preview of the future installer. The installer is **not functional yet**: it does not request USB access, identify a display controller, or write firmware.

## Project principles

- Start with the interface and mascot animations.
- Keep the website independent from the CYD firmware.
- Do not require a microSD card for boot or installation.
- Verify the display controller before selecting firmware.
- Never guess a controller when automatic identification fails.

## Run locally

Open `index.html` in a browser, or serve this folder with any static HTTP server.

## Publish with GitHub Pages

In the repository, open **Settings → Pages**, choose **Deploy from a branch**, select **main** and **/(root)**, then save. GitHub Pages will publish the static website.

## Planned work

1. Replace the current mascot illustration with a proper frame-by-frame pixel-art sprite set and connect its animation states.
2. Build the CYD firmware and a hardware diagnostic stage.
3. Add Web Serial support and a carefully validated firmware flashing flow.
4. Add optional phone companion features.

## License

Project source is provided for personal development and experimentation. Add a license before redistributing if you want to grant explicit reuse rights.
