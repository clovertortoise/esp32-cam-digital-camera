# ESP32-CAM Standalone Digital Camera

A fully functional, standalone point-and-shoot digital camera built on the $5 ESP32-CAM microcontroller. It features a shared hardware SPI bus to seamlessly manage a live TFT viewfinder and high-speed SD card writing without dropping frames or crashing.

## Current Features
* **Live Viewfinder:** High-speed, highly compressed QQVGA stream to a 1.54" ST7789 SPI TFT screen.
* **HD Photography:** On-the-fly resolution switching to capture 2MP (UXGA) JPEGs with queue-flushing for instant capture.
* **Smooth Video Recording:** Real-time MJPEG `.avi` chunking at 800x600 (SVGA) pushing ~20 FPS.
* **Smart File Management:** Automatic file-number tracking to prevent overwriting previous media on boot.
* **Non-Blocking Architecture:** Built on a strict state-machine to ensure button responsiveness during complex memory operations.

## Hardware Required
* **Microcontroller:** ESP32-CAM (with OV2640 2MP Sensor)
* **Display:** 1.54" SPI TFT ST7789 (Bare 7-pin module)
* **Power:** 3.7V LiPo Battery + TP4056 Type-C Charging Module
* **Input:** Standard 6x6mm tactile push button

## Wiring (Shared SPI Bus)
| ESP32-CAM Pin | Component Connection |
| :--- | :--- |
| **GPIO 14** | SD Card CLK & TFT SCL (Clock) |
| **GPIO 15** | SD Card CMD & TFT SDA (MOSI) |
| **GPIO 13** | SD Card CS (Chip Select) |
| **GPIO 12** | TFT CS (Chip Select) |
| **GPIO 2** | TFT DC (Data/Command) |
| **GPIO 3** | Shutter Button (to GND) |
| **3.3V** | TFT VCC, TFT RES, TFT BLK |

## Future Roadmap (Goals)
- [ ] **Flash Integration:** Trigger the onboard LED (GPIO 4) during photo capture.
- [ ] **On-Device UI:** Replace screen blanking with graphical overlays (Recording icons, saving text).
- [ ] **Menu System:** Utilize button double-clicks to open a settings menu.
- [ ] **Gallery Mode:** On-device photo playback directly from the SD card.
- [ ] **WiFi File Transfer:** A temporary web-server state to download files to a smartphone wirelessly.

## Credits & Acknowledgements
This project stands on the shoulders of open-source giants:
* **[RobotZero1](https://robotzero.one/)**: For the foundational AVI chunking logic and MJPEG header structuring.
* **[Bodmer (TFT_eSPI)](https://github.com/Bodmer/TFT_eSPI)**: For the incredibly optimized SPI display drivers.
* **[Mathertel (OneButton)](https://github.com/mathertel/OneButton)**: For the non-blocking button state management.
