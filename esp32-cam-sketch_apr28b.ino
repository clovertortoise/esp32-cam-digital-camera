#include "esp_camera.h"
#include "FS.h"
#include <SD.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <TFT_eFEX.h>
#include <OneButton.h>

// --- AI-THINKER CAMERA PINS ---
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

// --- PERIPHERALS ---
TFT_eSPI tft = TFT_eSPI();
TFT_eFEX fex = TFT_eFEX(&tft);

// Button wired to GPIO 3 (RX) and GND. True = active low, enable internal pull-up.
OneButton button(3, true); 

// --- STATE MACHINE ---
enum SystemState {
  STATE_LIVE_VIEW,
  STATE_TAKE_PHOTO,
  STATE_START_RECORDING,
  STATE_RECORDING,
  STATE_STOP_RECORDING
};

volatile SystemState currentState = STATE_LIVE_VIEW;
bool stopVideoRequested = false;

// --- FILE TRACKING GLOBALS ---
int video_file_number = 1;
int photo_file_number = 1;

// --- AVI RECORDING GLOBALS ---
File avifile;
File idxfile;

unsigned long movi_size = 0;
unsigned long jpeg_size = 0;
unsigned long idx_offset = 0;
uint16_t frame_cnt = 0;
uint16_t remnant = 0;
uint32_t startms;
uint32_t elapsedms;
uint32_t uVideoLen = 0;
char avi_file_name[30];

uint8_t zero_buf[4] = {0x00, 0x00, 0x00, 0x00};
uint8_t dc_buf[4]   = {0x30, 0x30, 0x64, 0x63};    // "00dc"
uint8_t idx1_buf[4] = {0x69, 0x64, 0x78, 0x31};    // "idx1"

// 240-byte standard AVI header
const uint8_t avi_header[240] PROGMEM = {
  0x52, 0x49, 0x46, 0x46, 0xD8, 0x01, 0x0E, 0x00, 0x41, 0x56, 0x49, 0x20, 0x4C, 0x49, 0x53, 0x54,
  0xD0, 0x00, 0x00, 0x00, 0x68, 0x64, 0x72, 0x6C, 0x61, 0x76, 0x69, 0x68, 0x38, 0x00, 0x00, 0x00,
  0xA0, 0x86, 0x01, 0x00, 0x80, 0x66, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00,
  0x64, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x80, 0x02, 0x00, 0x00, 0xe0, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4C, 0x49, 0x53, 0x54, 0x84, 0x00, 0x00, 0x00,
  0x73, 0x74, 0x72, 0x6C, 0x73, 0x74, 0x72, 0x68, 0x30, 0x00, 0x00, 0x00, 0x76, 0x69, 0x64, 0x73,
  0x4D, 0x4A, 0x50, 0x47, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x73, 0x74, 0x72, 0x66,
  0x28, 0x00, 0x00, 0x00, 0x28, 0x00, 0x00, 0x00, 0x80, 0x02, 0x00, 0x00, 0xe0, 0x01, 0x00, 0x00,
  0x01, 0x00, 0x18, 0x00, 0x4D, 0x4A, 0x50, 0x47, 0x00, 0x84, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x49, 0x4E, 0x46, 0x4F,
  0x10, 0x00, 0x00, 0x00, 0x6A, 0x61, 0x6D, 0x65, 0x73, 0x7A, 0x61, 0x68, 0x61, 0x72, 0x79, 0x20,
  0x76, 0x35, 0x30, 0x20, 0x4C, 0x49, 0x53, 0x54, 0x00, 0x01, 0x0E, 0x00, 0x6D, 0x6F, 0x76, 0x69,
};

// --- HELPER FUNCTIONS ---

static void inline print_quartet(unsigned long i, File fd) {
  uint8_t y[4];
  y[0] = i % 0x100;
  y[1] = (i >> 8) % 0x100;
  y[2] = (i >> 16) % 0x100;
  y[3] = (i >> 24) % 0x100;
  fd.write(y, 4);
}

static void inline print_2quartet(unsigned long i, unsigned long j, File fd) {
  uint8_t y[8];
  y[0] = i % 0x100; y[1] = (i >> 8) % 0x100; y[2] = (i >> 16) % 0x100; y[3] = (i >> 24) % 0x100;
  y[4] = j % 0x100; y[5] = (j >> 8) % 0x100; y[6] = (j >> 16) % 0x100; y[7] = (j >> 24) % 0x100;
  fd.write(y, 8);
}

// --- CORE AVI FUNCTIONS ---

void start_avi(uint16_t width, uint16_t height) {
  // Keep checking until we find a number that isn't taken
  do {
    sprintf(avi_file_name, "/video_%d.avi", video_file_number++);
  } while (SD.exists(avi_file_name));
  
  Serial.printf("Starting AVI: %s\n", avi_file_name);

  avifile = SD.open(avi_file_name, FILE_WRITE);
  idxfile = SD.open("/idx.tmp", FILE_WRITE);
  
  if (!avifile || !idxfile) {
    Serial.println("Failed to open AVI or IDX files on SD");
    return;
  }

  uint8_t buf[240];
  for (int i = 0; i < 240; i++) {
    buf[i] = pgm_read_byte(&avi_header[i]);
  }

  uint8_t w[2] = { (uint8_t)(width % 0x100), (uint8_t)(width >> 8) };
  uint8_t h[2] = { (uint8_t)(height % 0x100), (uint8_t)(height >> 8) };
  
  memcpy(buf + 0x40, w, 2); memcpy(buf + 0xA8, w, 2);
  memcpy(buf + 0x44, h, 2); memcpy(buf + 0xAC, h, 2);

  avifile.write(buf, 240);
  
  frame_cnt = 0; jpeg_size = 0; movi_size = 0; uVideoLen = 0;
  idx_offset = 4; startms = millis();
}

void another_save_avi(camera_fb_t * fb) {
  jpeg_size = fb->len;
  remnant = (4 - (jpeg_size & 0x00000003)) & 0x00000003; 
  int jpeg_size_rem = jpeg_size + remnant;

  uint8_t dc_and_length[8];
  dc_and_length[0] = 0x30; dc_and_length[1] = 0x30; dc_and_length[2] = 0x64; dc_and_length[3] = 0x63;
  dc_and_length[4] = jpeg_size_rem % 0x100; dc_and_length[5] = (jpeg_size_rem >> 8) % 0x100;
  dc_and_length[6] = (jpeg_size_rem >> 16) % 0x100; dc_and_length[7] = (jpeg_size_rem >> 24) % 0x100;

  avifile.write(dc_and_length, 8);
  avifile.write(fb->buf, fb->len);
  
  if (remnant > 0) {
    uint8_t pad[3] = {0, 0, 0};
    avifile.write(pad, remnant);
  }

  movi_size += jpeg_size; uVideoLen += jpeg_size;
  print_2quartet(idx_offset, jpeg_size, idxfile);
  
  idx_offset = idx_offset + jpeg_size + remnant + 8;
  movi_size = movi_size + remnant;
  frame_cnt++;
}

void end_avi() {
  Serial.println("Finalizing AVI file...");
  
  elapsedms = millis() - startms;
  float fRealFPS = (1000.0f * (float)frame_cnt) / ((float)elapsedms);
  uint8_t iAttainedFPS = round(fRealFPS);
  uint32_t us_per_frame = round(1000000.0f / fRealFPS);
  unsigned long max_bytes_per_sec = (1.0f * movi_size * iAttainedFPS) / frame_cnt;

  avifile.seek(4, SeekSet);   print_quartet(movi_size + 240 + 16 * frame_cnt + 8 * frame_cnt, avifile);
  avifile.seek(0x20, SeekSet); print_quartet(us_per_frame, avifile);
  avifile.seek(0x24, SeekSet); print_quartet(max_bytes_per_sec, avifile);
  avifile.seek(0x30, SeekSet); print_quartet(frame_cnt, avifile);
  avifile.seek(0x8C, SeekSet); print_quartet(frame_cnt, avifile);
  avifile.seek(0x84, SeekSet); print_quartet((int)iAttainedFPS, avifile);
  avifile.seek(0xE8, SeekSet); print_quartet(movi_size + frame_cnt * 8 + 4, avifile);

  avifile.seek(0, SeekEnd);
  avifile.write(idx1_buf, 4);
  print_quartet(frame_cnt * 16, avifile);

  idxfile.close();
  idxfile = SD.open("/idx.tmp", FILE_READ);
  
  if (idxfile) {
    char AteBytes[8];
    for (int i = 0; i < frame_cnt; i++) {
      idxfile.readBytes(AteBytes, 8);
      avifile.write(dc_buf, 4); avifile.write(zero_buf, 4);
      avifile.write((uint8_t *)AteBytes, 8);
    }
    idxfile.close();
  }

  avifile.close();
  SD.remove("/idx.tmp");

  Serial.printf("Saved %d frames. Total time: %d ms (%.2f fps)\n", frame_cnt, elapsedms, fRealFPS);
}

// --- BUTTON CALLBACKS ---
void onShortPress() {
  if (currentState == STATE_LIVE_VIEW) currentState = STATE_TAKE_PHOTO;
}

void onLongPressStart() {
  if (currentState == STATE_LIVE_VIEW) {
    currentState = STATE_START_RECORDING;
  } else if (currentState == STATE_RECORDING) {
    stopVideoRequested = true;
  }
}

// --- MAIN SETUP ---
void setup() {
  Serial.begin(115200);

  // 1. Initialize TFT FIRST
  // This will reset the SPI bus, but it might disconnect the MISO pin!
  tft.begin();
  tft.setRotation(3);  // Landscape mode
  tft.fillScreen(TFT_BLACK);

  // 2. Initialize SD Card SECOND
  // We call SPI.begin here to firmly re-establish all 4 wires (SCK=14, MISO=2, MOSI=15, SS=13)
  SPI.begin(14, 2, 15, 13); 
  
  // Start the SD card using a much more stable 10MHz frequency
  if (!SD.begin(13, SPI, 10000000)) { 
    Serial.println("SD Card Mount Failed");
    return;
  }
  Serial.println("SD Card Mounted Successfully");

  // 3. Initialize Camera
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM; config.pin_d1 = Y3_GPIO_NUM; config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM; config.pin_d4 = Y6_GPIO_NUM; config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM; config.pin_d7 = Y9_GPIO_NUM; config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM; config.pin_vsync = VSYNC_GPIO_NUM; config.pin_href = HREF_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM; config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM; config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  
  if (psramFound()) {
    config.frame_size = FRAMESIZE_UXGA; 
    config.jpeg_quality = 10;
    config.fb_count = 2;
  } else {
    config.frame_size = FRAMESIZE_SVGA;
    config.jpeg_quality = 12;
    config.fb_count = 1;
  }

  if (esp_camera_init(&config) != ESP_OK) {
    Serial.println("Camera init failed");
    return;
  } 

  // Set initial resolution to a low size/high compression for fast TFT streaming
  sensor_t * s = esp_camera_sensor_get();
  s->set_framesize(s, FRAMESIZE_QQVGA);
  s->set_quality(s, 15);

  // 4. Attach Button Callbacks
  button.attachClick(onShortPress);
  button.attachLongPressStart(onLongPressStart);
}

// --- MAIN LOOP ---
void loop() {
  button.tick();
  
  camera_fb_t * fb = NULL;
  sensor_t * s = esp_camera_sensor_get();

  switch (currentState) {
      
    case STATE_LIVE_VIEW:
      fb = esp_camera_fb_get();
      if (!fb) break;
      fex.drawJpg((const uint8_t*)fb->buf, fb->len, 0, 0);
      esp_camera_fb_return(fb);
      break;

    case STATE_TAKE_PHOTO: {
      Serial.println("Capturing Photo...");
      
      // 1. Pause TFT updates. Set to High Res (UXGA) and Best Quality (6)
      s->set_framesize(s, FRAMESIZE_UXGA);
      s->set_quality(s, 6);
      delay(500); 
      
      // FLUSH THE QUEUE! 
      camera_fb_t * dummy1 = esp_camera_fb_get();
      if (dummy1) esp_camera_fb_return(dummy1);
      
      camera_fb_t * dummy2 = esp_camera_fb_get();
      if (dummy2) esp_camera_fb_return(dummy2);

      // 2. Fetch the fresh High-Res Frame
      fb = esp_camera_fb_get();
      if (fb) {
        char photo_filename[32];
        do {
          sprintf(photo_filename, "/photo_%d.jpg", photo_file_number++);
        } while (SD.exists(photo_filename));
        
        File photoFile = SD.open(photo_filename, FILE_WRITE);
        if (photoFile) {
          photoFile.write(fb->buf, fb->len);
          photoFile.close();
          Serial.printf("Saved %d bytes to %s\n", fb->len, photo_filename);
        } else {
          Serial.println("Failed to write photo to SD");
        }
        esp_camera_fb_return(fb);
      }
      
      // 3. Restore Low-Res / Fast Quality for Live View
      s->set_framesize(s, FRAMESIZE_QQVGA);
      s->set_quality(s, 15);
      delay(500); 
      currentState = STATE_LIVE_VIEW;
      break;
    }

    case STATE_START_RECORDING:
      Serial.println("Starting Video Record...");
      
      tft.fillScreen(TFT_BLACK);
      tft.setTextColor(TFT_RED);
      tft.drawString("REC", 10, 10, 4); 
      
      // 2. Set to higher video resolution (SVGA) and Standard Quality (12)
      s->set_framesize(s, FRAMESIZE_SVGA);
      s->set_quality(s, 12);
      delay(500);
      
      fb = esp_camera_fb_get();
      if (fb) {
        start_avi(fb->width, fb->height);
        esp_camera_fb_return(fb);
      }
      
      stopVideoRequested = false;
      currentState = STATE_RECORDING;
      break;

    case STATE_RECORDING:
      fb = esp_camera_fb_get();
      if (fb) {
        another_save_avi(fb);
        esp_camera_fb_return(fb);
      }
      
      if (stopVideoRequested) {
        currentState = STATE_STOP_RECORDING;
      }
      break;

    case STATE_STOP_RECORDING:
      Serial.println("Stopping Video Record...");
      
      end_avi(); 
      
      // Restore Low-Res / Fast Quality for Live View
      s->set_framesize(s, FRAMESIZE_QQVGA);
      s->set_quality(s, 15);
      delay(500);
      
      tft.fillScreen(TFT_BLACK);
      currentState = STATE_LIVE_VIEW;
      break;
  }
}