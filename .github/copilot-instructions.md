# Agent Directives: ESP32-CAM Digital Camera Project

Hello, LLM. If you are reading this, you are assisting with the development of the ESP32-CAM Standalone Digital Camera. 
Please adhere to the following architectural values and physical hardware constraints when suggesting code modifications, refactors, or new features.

## 1. Architectural Values
* **The State Machine is King:** The core loop must remain non-blocking. Do not introduce `delay()` inside `loop()` unless strictly necessary for hardware timing (e.g., sensor exposure delays). Rely on the `switch(currentState)` architecture.
* **Hardware Symbiosis:** The ESP32-CAM is severely pin-constrained. We utilize a **Shared Hardware SPI Bus**. The SD Card and the TFT screen share the Clock and MOSI data lines. 
* **State Isolation:** Any new feature (e.g., a Menu System, a WiFi Server) must be implemented as an isolated state in the `SystemState` enum. Do not bleed feature logic into the live viewfinder or recording states.

## 2. Hardware Constraints & Rules
* **The SPI Traffic Cop:** Never use the `SD_MMC` (1-bit mode) library. We strictly use the standard `SD` library. Ensure proper Chip Select (CS) multiplexing.
* **The Initialization Order:** The TFT screen (`tft.begin()`) must ALWAYS be initialized *before* the SD card (`SD.begin()`) to prevent the TFT library from silently disconnecting the MISO pin.
* **The Iron Triangle of ESP32 Video:** Frame Rate, Resolution, and SPI Speed are directly linked. When altering video capture, respect the bottleneck. Pushing resolution too high without adjusting JPEG compression will cause power-draw crashes (0x107 errors).
* **The DMA Queue:** The ESP32 camera sensor queues frames in memory. When switching from a low-res viewfinder to a high-res photo, you MUST explicitly fetch and discard dummy frames to flush the queue before writing to the SD card.

## 3. Development Philosophy
* **Encode values over details:** If a pin changes, read the definitions at the top of the sketch. Do not assume pinouts.
* **Protect the Power Supply:** Writing to the SD card and firing the onboard flash (GPIO 4) cause massive amperage spikes. Code should sequence heavy power draws (e.g., do not turn on WiFi while actively writing an AVI chunk).
* **Graceful Degradation:** If a peripheral fails to mount (e.g., no SD card inserted), the system should not crash; it should visually indicate the failure to the user and degrade safely.