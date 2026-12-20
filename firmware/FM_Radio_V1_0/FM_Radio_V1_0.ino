#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <RDA5807.h>
#include <Preferences.h>
#include <string.h>

// ========================================
// FM RADIO V1.0 UA | FM РАДІО V1.0 UA
// Класичне FM + RDS PS / Classic FM + RDS PS
// Компактна іконка динаміка 16x9 / Compact speaker icon 16x9
// ========================================

// Підключення / Pin assignments

#define SDA_PIN 0
#define SCL_PIN 1
#define KEY_PIN 4

#define I2C_SPEED 100000
#define OLED_ADDRESS 0x3C
#define RDA_ADDRESS 0x10

// Звук / Audio

#define MAX_VOLUME 15
#define DEFAULT_VOLUME 1

// FM-діапазон / FM band

#define FM_MIN 8750
#define FM_MAX 10800
#define FM_STEP 10

#define MAX_STATIONS 60
#define SCAN_RSSI 35
#define SCAN_INTERVAL 120UL

// Налаштування RDS / RDS settings

#define RDS_INTERVAL 40UL
#define RDS_TUNE_DELAY 800UL

#define PS_TIMEOUT 120000UL
#define PS_COLLECT_TIMEOUT 10000UL
#define PS_CONFIRM_COUNT 2

#define PI_CONFIRM_COUNT 3
#define PI_CHANGE_CONFIRM 8
#define PI_MIN_INTERVAL 85UL

// Налаштування OLED / OLED settings

#define OLED_REFRESH_INTERVAL 10000UL

// Кнопки / Buttons

#define DEBOUNCE_TIME 25UL
#define LONG_PRESS_TIME 3000UL
#define VOLUME_TIMEOUT 2000UL

#define REPEAT_START 450UL
#define REPEAT_INTERVAL 130UL
#define SAVE_DELAY 1500UL

// ========================================
// ОБ'ЄКТИ / DEVICE OBJECTS
// ========================================

U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(
  U8G2_R0,
  U8X8_PIN_NONE,
  SCL_PIN,
  SDA_PIN
);

RDA5807 radio;
Preferences prefs;

// ========================================
// ОСНОВНІ ЗМІННІ / MAIN STATE
// ========================================

uint16_t stations[MAX_STATIONS];

uint8_t stationCount = 1;
uint8_t currentStation = 0;

uint16_t frequency = 10110;

uint8_t volume = DEFAULT_VOLUME;
uint8_t rssi = 0;

bool muted = false;
bool volumeScreen = false;
bool needSave = false;

bool redraw = true;
bool headerRedraw = false;

unsigned long volumeTimer = 0;
unsigned long saveTimer = 0;
unsigned long oledTimer = 0;

// ========================================
// НАЗВА СТАНЦІЇ / RDS PROGRAM SERVICE (PS)
// ========================================

char stationName[9] = "";
char psBuffer[9] = "";
char psCandidate[9] = "";

uint8_t psMask = 0;
uint8_t psConfirm = 0;

bool rdsAvailable = false;

uint16_t rdsPI = 0;
uint16_t piCandidate = 0;

uint8_t piConfirm = 0;

bool rdsHavePI = false;

unsigned long piTimer = 0;
unsigned long psLastValid = 0;
unsigned long psStartTimer = 0;
unsigned long rdsTimer = 0;
unsigned long rdsTuneTimer = 0;
unsigned long rdsLogTimer = 0;

uint32_t rdsGood = 0;
uint32_t rdsBad = 0;
uint32_t rdsI2CErrors = 0;
uint32_t rdsPIRejected = 0;
uint32_t rdsPIChanges = 0;

// ========================================
// КНОПКИ FOXEER / FOXEER KEYPAD
// ========================================

enum Key {
  NONE,
  UP,
  DOWN,
  LEFT,
  RIGHT,
  ENTER,
  UNKNOWN
};

Key rawKey = NONE;
Key stableKey = NONE;

unsigned long keyTimer = 0;
unsigned long pressTimer = 0;
unsigned long repeatTimer = 0;

bool longDone = false;

// ========================================
// АВТОПОШУК / AUTOMATIC STATION SCAN
// ========================================

bool scanning = false;
bool scanCanCancel = false;
bool scanFinishedScreen = false;
bool scanCancelled = false;

uint16_t scanFrequency = FM_MIN;
uint16_t foundStations[MAX_STATIONS];

uint8_t foundCount = 0;
uint8_t bestRSSI = 0;
uint8_t scanResult = 0;

uint16_t bestFrequency = 0;

bool signalRegion = false;

unsigned long scanTimer = 0;
unsigned long scanFinishedTimer = 0;

// ========================================
// МОНІТОР АКУМУЛЯТОРА / BATTERY MONITOR
// ========================================


// INA226: штатний R005, позитивний струм = розряд. / Stock R005 shunt; positive current = discharge.
#define INA_ADDRESS 0x40
const float BAT_CAPACITY_AH = 15.0f; // Вкажіть реальну сумарну ємність 1S, А·год / Set actual total 1S capacity in Ah
const float SHUNT_OHM = 0.005f;
bool batteryOK = false;
float batteryV = 0, batteryI = 0, batteryAvgI = 0, batteryAvgV = 0;
int batteryPercent = 0;
unsigned long batteryTimer = 0;
unsigned long batteryLogTimer = 0;
uint8_t batteryAnimation = 0;
bool batteryRedraw = false;

// Читання 16-бітних регістрів через Wire. / Read 16-bit registers via Wire.
bool inaRead(uint8_t reg, uint16_t &v) {
  Wire.beginTransmission(INA_ADDRESS);
  Wire.write(reg);
  if (Wire.endTransmission(true) != 0) return false;
  if (Wire.requestFrom((uint8_t)INA_ADDRESS, (size_t)2) != 2) return false;
  v = ((uint16_t)Wire.read() << 8) | Wire.read();
  return true;
}

// Груба оцінка SOC для Li-ion 4.2 V, не лічильник заряду. / Rough voltage-based SOC, not coulomb counting.
int estimateSOC(float v) {
  const float volts[] = {3.0,3.3,3.5,3.6,3.7,3.8,3.9,4.0,4.1,4.2};
  const int pct[] = {0,3,10,20,35,50,65,80,90,100};
  if (v <= volts[0]) return 0;
  for (int i=1; i<10; i++) {
    if (v <= volts[i]) return (int)(pct[i-1]+(v-volts[i-1])*(pct[i]-pct[i-1])/(volts[i]-volts[i-1])+0.5f);
  }
  return 100;
}

// VBUS: 1.25 мВ/біт, шунт: 2.5 мкВ/біт (зі знаком). / VBUS: 1.25 mV/bit, shunt: 2.5 µV/bit (signed).
void handleBattery() {
  unsigned long now = millis();
  if (now - batteryTimer < 1000UL) return;
  batteryTimer = now;
  uint16_t sh, bus;
  Wire.setClock(50000); // швидкість, перевірена діагностикою / bus speed verified in diagnostics
  bool ok = inaRead(0x01, sh) && inaRead(0x02, bus);
  Wire.setClock(I2C_SPEED);
  if (!ok || bus*0.00125f < 2.0f || bus*0.00125f > 4.35f) {
    batteryOK = false;
    batteryRedraw = true;
    if (now-batteryLogTimer >= 5000UL) {
      batteryLogTimer=now; Serial.println("INA226: invalid reading");
    }
    return;
  }
  batteryV = bus*0.00125f;
  batteryI = (int16_t)sh*0.0000025f/SHUNT_OHM;
  if (!batteryOK) { batteryAvgI=batteryI; batteryAvgV=batteryV; }
  else { batteryAvgI += 0.15f*(batteryI-batteryAvgI); batteryAvgV += 0.15f*(batteryV-batteryAvgV); }
  batteryOK=true;
  batteryPercent=estimateSOC(batteryAvgV);
  batteryAnimation=(batteryAnimation+1)%5;
  batteryRedraw=true;
  if (now-batteryLogTimer >= 5000UL) {
    batteryLogTimer=now;
    Serial.printf("BAT: %.3f V | I: %+.3f A | P: %+.3f W | SOC~%d%% | %s\n",batteryV,batteryI,batteryV*batteryI,batteryPercent,batteryI < -0.02f ? "CHARGE" : batteryI > 0.02f ? "DISCHARGE" : "IDLE");
  }
}

// Клавіатура через ADC, зовнішня підтяжка 10 кОм до 3.3 В. / ADC keypad with external 10 kΩ pull-up to 3.3 V.
Key readKey() {

  uint32_t sum = 0;

  for (int i = 0; i < 16; i++) {
    sum += analogRead(KEY_PIN);
    delayMicroseconds(50);
  }

  // Пороги з вимірів прототипу; інший модуль потребує калібрування. / Prototype thresholds; recalibrate for other hardware.
  uint16_t adc = sum / 16;

  if (adc >= 3950)
    return NONE;

  if (adc <= 200)
    return DOWN;

  if (adc >= 1550 && adc <= 1950)
    return RIGHT;

  if (adc >= 2400 && adc <= 2800)
    return UP;

  if (adc >= 3000 && adc <= 3400)
    return LEFT;

  if (adc >= 3500 && adc <= 3850)
    return ENTER;

  return UNKNOWN;
}

// ========================================
// НАЛАШТУВАННЯ ЗВУКУ / AUDIO CONFIGURATION
// ========================================

void configureAudio() {

  radio.setMute(true);

  radio.setMono(true);
  radio.setBass(true);
  radio.setSoftmute(false);
  radio.setFmDeemphasis(1);
}

void applyVolume() {

  if (volume == 0 || muted || scanning) {

    radio.setMute(true);
    radio.setVolume(volume);

  } else {

    radio.setVolume(volume);
    radio.setMute(false);
  }
}

// ========================================
// ЗБЕРЕЖЕННЯ НАЛАШТУВАНЬ / SAVE SETTINGS
// ========================================

void saveSettings() {

  prefs.putUChar("volume", volume);
  prefs.putUChar("current", currentStation);
  prefs.putUShort("freq", frequency);

  needSave = false;

  Serial.println("Settings saved");
}

void requestSave() {

  needSave = true;
  saveTimer = millis();
}

void saveStations() {

  prefs.putBytes(
    "stations",
    stations,
    stationCount * sizeof(uint16_t)
  );

  prefs.putUChar("count", stationCount);

  saveSettings();
}

// ========================================
// ЗАВАНТАЖЕННЯ НАЛАШТУВАНЬ / LOAD SETTINGS
// ========================================

void loadSettings() {

  // Простір імен NVS для збереження налаштувань. / NVS namespace for persistent settings.
  prefs.begin("fmradio", false);

  volume = constrain(
    prefs.getUChar("volume", DEFAULT_VOLUME),
    0,
    MAX_VOLUME
  );

  frequency = prefs.getUShort(
    "freq",
    10110
  );

  if (frequency < FM_MIN || frequency > FM_MAX)
    frequency = 10110;

  stationCount = prefs.getUChar("count", 0);

  if (stationCount > MAX_STATIONS)
    stationCount = 0;

  size_t bytes =
    stationCount * sizeof(uint16_t);

  if (
    stationCount > 0 &&
    prefs.getBytesLength("stations") == bytes
  ) {

    prefs.getBytes(
      "stations",
      stations,
      bytes
    );

    for (int i = 0; i < stationCount; i++) {

      if (
        stations[i] < FM_MIN ||
        stations[i] > FM_MAX
      ) {

        stationCount = 0;
        break;
      }
    }

  } else {

    stationCount = 0;
  }

  currentStation =
    prefs.getUChar("current", 0);

  if (stationCount == 0) {

    stations[0] = frequency;

    stationCount = 1;
    currentStation = 0;
  }

  if (currentStation >= stationCount)
    currentStation = 0;

  frequency = stations[currentStation];
}

// ========================================
// ОЧИЩЕННЯ RDS PS / RESET RDS PS
// ========================================

void clearPSCollector() {

  memset(psBuffer, 0, sizeof(psBuffer));
  memset(psCandidate, 0, sizeof(psCandidate));

  psMask = 0;
  psConfirm = 0;

  psStartTimer = millis();
}

void resetPS() {

  clearPSCollector();

  memset(stationName, 0, sizeof(stationName));

  rdsAvailable = false;
  psLastValid = millis();

  headerRedraw = true;
}

void resetRDS() {

  resetPS();

  rdsPI = 0;
  piCandidate = 0;
  piConfirm = 0;

  rdsHavePI = false;

  piTimer = millis();

  rdsGood = 0;
  rdsBad = 0;
  rdsI2CErrors = 0;
  rdsPIRejected = 0;
  rdsPIChanges = 0;

  rdsTimer = millis();
  rdsTuneTimer = millis();
  rdsLogTimer = millis();
}

void enableRDS() {

  radio.setRdsFifo(false);
  radio.setRDS(true);

  Wire.setClock(I2C_SPEED);

  resetRDS();
}

// ========================================
// ЧИТАННЯ РЕГІСТРІВ RDA5807M / RDA5807M REGISTER READ
// ========================================

bool readRDARegisters(uint16_t* regs) {

  Wire.setClock(I2C_SPEED);

  size_t received = Wire.requestFrom(
    (uint8_t)RDA_ADDRESS,
    (size_t)12
  );

  if (received != 12) {

    while (Wire.available())
      Wire.read();

    rdsI2CErrors++;

    return false;
  }

  for (int i = 0; i < 6; i++) {

    uint8_t hi = Wire.read();
    uint8_t lo = Wire.read();

    regs[i] =
      ((uint16_t)hi << 8) | lo;
  }

  return true;
}

// ========================================
// ФІЛЬТРАЦІЯ PI / PROGRAM IDENTIFICATION FILTER
// ========================================

bool acceptPI(uint16_t incomingPI) {

  unsigned long now = millis();

  if (
    incomingPI == 0 ||
    incomingPI == 0xFFFF
  ) {

    piConfirm = 0;
    rdsPIRejected++;

    return false;
  }

  if (
    rdsHavePI &&
    incomingPI == rdsPI
  ) {

    piCandidate = 0;
    piConfirm = 0;

    return true;
  }

  if (
    incomingPI != piCandidate ||
    piConfirm == 0 ||
    now - piTimer > 2000UL
  ) {

    piCandidate = incomingPI;
    piConfirm = 1;
    piTimer = now;

  } else if (
    now - piTimer >= PI_MIN_INTERVAL
  ) {

    if (piConfirm < 255)
      piConfirm++;

    piTimer = now;
  }

  uint8_t required =
    rdsHavePI
      ? PI_CHANGE_CONFIRM
      : PI_CONFIRM_COUNT;

  if (piConfirm < required) {

    rdsPIRejected++;

    return false;
  }

  if (rdsHavePI && rdsPI != incomingPI) {

    rdsPIChanges++;

    Serial.printf(
      "PI CHANGE: %04X -> %04X\n",
      rdsPI,
      incomingPI
    );

    resetPS();
  }

  rdsPI = incomingPI;
  rdsHavePI = true;

  piCandidate = 0;
  piConfirm = 0;

  Serial.printf(
    "PI CONFIRMED: %04X\n",
    rdsPI
  );

  return true;
}

// ========================================
// ПЕРЕВІРКА СИМВОЛІВ RDS / VALIDATE RDS CHARACTERS
// ========================================

bool validRDSChar(uint8_t c) {

  return c >= 32 && c <= 126;
}

void trimText(char* text) {

  int end = strlen(text);

  while (
    end > 0 &&
    text[end - 1] == ' '
  ) {

    text[end - 1] = '\0';
    end--;
  }

  int start = 0;

  while (text[start] == ' ')
    start++;

  if (start > 0) {

    memmove(
      text,
      text + start,
      strlen(text + start) + 1
    );
  }
}

// ========================================
// ПІДТВЕРДЖЕННЯ НАЗВИ СТАНЦІЇ / CONFIRM STATION NAME
// ========================================

void confirmPS() {

  psBuffer[8] = '\0';

  bool hasText = false;

  for (int i = 0; i < 8; i++) {

    if (!validRDSChar(psBuffer[i])) {

      psConfirm = 0;
      rdsBad++;

      return;
    }

    if (psBuffer[i] != ' ')
      hasText = true;
  }

  if (!hasText)
    return;

  if (
    memcmp(psBuffer, psCandidate, 8) == 0
  ) {

    if (psConfirm < 255)
      psConfirm++;

  } else {

    memcpy(psCandidate, psBuffer, 8);

    psCandidate[8] = '\0';
    psConfirm = 1;
  }

  if (psConfirm < PS_CONFIRM_COUNT)
    return;

  char cleanName[9];

  memcpy(cleanName, psCandidate, 9);

  trimText(cleanName);

  if (cleanName[0] == '\0')
    return;

  psLastValid = millis();

  if (
    !rdsAvailable ||
    strcmp(stationName, cleanName) != 0
  ) {

    strcpy(stationName, cleanName);

    rdsAvailable = true;
    headerRedraw = true;

    Serial.printf(
      "PS: %.1f MHz | %s\n",
      frequency / 100.0,
      stationName
    );
  }
}

// ========================================
// ОБРОБКА ГРУП RDS 0A / 0B / PROCESS RDS GROUPS 0A AND 0B
// ========================================

void processPS(
  uint16_t blockB,
  uint16_t blockD
) {

  unsigned long now = millis();

  uint8_t segment = blockB & 0x03;

  uint8_t c1 = (blockD >> 8) & 0xFF;
  uint8_t c2 = blockD & 0xFF;

  if (
    !validRDSChar(c1) ||
    !validRDSChar(c2)
  ) {

    rdsBad++;

    return;
  }

  if (
    psMask != 0 &&
    now - psStartTimer > PS_COLLECT_TIMEOUT
  ) {

    clearPSCollector();
  }

  if (psMask == 0) {

    memset(psBuffer, 0, sizeof(psBuffer));

    psStartTimer = now;
  }

  uint8_t position = segment * 2;
  uint8_t bit = 1U << segment;

  if (
    (psMask & bit) &&
    (
      psBuffer[position] != (char)c1 ||
      psBuffer[position + 1] != (char)c2
    )
  ) {

    clearPSCollector();
  }

  psBuffer[position] = (char)c1;
  psBuffer[position + 1] = (char)c2;

  psBuffer[8] = '\0';

  psMask |= bit;

  if (psMask == 0x0F) {

    confirmPS();

    psMask = 0;
  }
}

// ========================================
// ІНДИКАТОР СИГНАЛУ / SIGNAL LEVEL
// ========================================

int signalBars(uint8_t signal) {

  return constrain(
    map(signal, 0, 65, 0, 5),
    0,
    5
  );
}

// ========================================
// ОСНОВНА ОБРОБКА RDS / MAIN RDS HANDLER
// ========================================

void handleRDS() {

  if (scanning)
    return;

  unsigned long now = millis();

  if (
    rdsAvailable &&
    now - psLastValid >= PS_TIMEOUT
  ) {

    resetPS();

    Serial.println("PS TIMEOUT");
  }

  if (now - rdsTuneTimer < RDS_TUNE_DELAY)
    return;

  if (now - rdsTimer < RDS_INTERVAL)
    return;

  rdsTimer = now;

  uint16_t regs[6];

  if (!readRDARegisters(regs))
    return;

  uint16_t status = regs[0];
  uint16_t errors = regs[1];

  uint16_t blockA = regs[2];
  uint16_t blockB = regs[3];
  uint16_t blockD = regs[5];

  // RSSI без окремого I2C-запиту. / RSSI from the same I2C read.

  uint8_t newRSSI =
    (errors >> 9) & 0x7F;

  if (newRSSI < 127) {

    int oldBars = signalBars(rssi);
    int newBars = signalBars(newRSSI);

    rssi = newRSSI;

    if (oldBars != newBars)
      headerRedraw = true;
  }

  // Готовність RDS / RDS ready.

  if ((status & 0x8000) == 0)
    return;

  // Синхронізація RDS / RDS synchronized.

  if ((status & 0x1000) == 0) {

    piConfirm = 0;

    return;
  }

  // Помилки блоків A та B. / Block A and B errors.

  uint8_t errorA = (errors >> 2) & 0x03;
  uint8_t errorB = errors & 0x03;

  if (errorA != 0 || errorB != 0) {

    rdsBad++;
    piConfirm = 0;

    return;
  }

  if (!acceptPI(blockA))
    return;

  // Тільки назва станції. / Station name only.
  // RadioText та Clock Time ігноруються. / RadioText and Clock Time are ignored.

  uint8_t groupType =
    (blockB >> 12) & 0x0F;

  if (groupType != 0)
    return;

  rdsGood++;

  processPS(
    blockB,
    blockD
  );
}

// ========================================
// ДІАГНОСТИКА / DIAGNOSTICS
// ========================================

void logRDS() {

  if (scanning)
    return;

  if (millis() - rdsLogTimer < 10000UL)
    return;

  rdsLogTimer = millis();

  Serial.println("------------------------");

  Serial.printf(
    "FM: %.1f | RSSI: %u | PI: %04X\n",
    frequency / 100.0,
    rssi,
    rdsPI
  );

  Serial.printf(
    "PS: %s\n",
    rdsAvailable ? stationName : "---"
  );

  Serial.printf(
    "GOOD: %lu | BAD: %lu | I2C ERR: %lu\n",
    (unsigned long)rdsGood,
    (unsigned long)rdsBad,
    (unsigned long)rdsI2CErrors
  );

  Serial.printf(
    "PI REJECT: %lu | PI CHANGE: %lu\n",
    (unsigned long)rdsPIRejected,
    (unsigned long)rdsPIChanges
  );

  Serial.println("------------------------");
}

// ========================================
// ШРИФТИ / FONTS
// ========================================

void smallFont() {

  oled.setFont(
    u8g2_font_6x13_t_cyrillic
  );
}

void asciiFont() {

  oled.setFont(
    u8g2_font_6x13_tr
  );
}

void bigFont() {

  oled.setFont(
    u8g2_font_logisoso24_tn
  );
}

void centered(
  const char* text,
  int y
) {

  int width = oled.getUTF8Width(text);

  int x = (128 - width) / 2;

  if (x < 0)
    x = 0;

  oled.drawUTF8(x, y, text);
}

// ========================================
// ІНДИКАТОР РІВНЯ СИГНАЛУ / SIGNAL STRENGTH BARS
// ========================================

void drawSignal() {

  int bars = signalBars(rssi);

  for (int i = 0; i < 5; i++) {

    int h = 3 + i * 2;
    int x = 103 + i * 5;
    int y = 13 - h;

    if (i < bars) {

      oled.drawBox(x, y, 4, h);

    } else {

      oled.drawFrame(x, y, 4, h);
    }
  }
}

// ========================================
// КОМПАКТНА ІКОНКА ДИНАМІКА / COMPACT SPEAKER ICON
// РОЗМІР 16x9 ПІКСЕЛІВ / SIZE 16x9 PIXELS
// ========================================

void drawSpeaker(int x, int y) {

  // Корпус динаміка. / Speaker body.

  oled.drawBox(
    x,
    y + 3,
    3,
    3
  );

  oled.drawTriangle(
    x + 2, y + 3,
    x + 6, y,
    x + 6, y + 8
  );

  // MUTE або нульова гучність. / Mute or zero volume.

  if (volume == 0 || muted) {

    oled.drawLine(
      x + 9, y + 2,
      x + 13, y + 6
    );

    oled.drawLine(
      x + 13, y + 2,
      x + 9, y + 6
    );

    return;
  }

  // Перша хвиля: 1–15. / First wave: 1–15.

  oled.drawLine(
    x + 8, y + 2,
    x + 10, y + 4
  );

  oled.drawLine(
    x + 10, y + 4,
    x + 8, y + 6
  );

  // Друга хвиля: 6–15. / Second wave: 6–15.

  if (volume >= 6) {

    oled.drawLine(
      x + 11, y + 1,
      x + 13, y + 4
    );

    oled.drawLine(
      x + 13, y + 4,
      x + 11, y + 7
    );
  }

  // Третя хвиля: 11–15. / Third wave: 11–15.

  if (volume >= 11) {

    oled.drawVLine(
      x + 15,
      y,
      9
    );
  }
}

// ========================================
// ПОВНЕ ОНОВЛЕННЯ OLED / FULL OLED REFRESH
// ========================================

void sendOLED() {

  Wire.setClock(I2C_SPEED);

  oled.sendBuffer();

  oledTimer = millis();
}

// ========================================
// ВЕРХНЯ ЧАСТИНА ЕКРАНА / SCREEN HEADER
// ========================================

void drawHeader() {

  char text[32];

  if (
    rdsAvailable &&
    stationName[0] != '\0'
  ) {

    asciiFont();

    oled.drawStr(
      0,
      12,
      stationName
    );

  } else {

    smallFont();

    snprintf(
      text,
      sizeof(text),
      "Станція %02d",
      currentStation + 1
    );

    oled.drawUTF8(
      0,
      12,
      text
    );
  }

  drawSignal();

  oled.drawHLine(
    0,
    16,
    128
  );
}

// ========================================
// НИЖНЯ ЧАСТИНА ЕКРАНА / SCREEN FOOTER
// ========================================

// Під час заряджання показуємо +модуль струму, у Serial заряд має від'ємний знак. / Display charging magnitude with +; Serial uses negative current for charging.
void drawBatteryRow() {
  oled.setFont(u8g2_font_5x7_tr);
  if (!batteryOK) { oled.drawStr(0, 53, "INA226 --"); return; }
  char text[32];
  oled.drawFrame(0, 46, 15, 8);
  oled.drawBox(15, 48, 2, 4);
  int fill = batteryI < -0.02f ? batteryAnimation*3 : (batteryPercent*13+99)/100;
  if (fill>0) oled.drawBox(1,47,fill,6);
  snprintf(text,sizeof(text),"%d%% %.2fV",batteryPercent,batteryV);
  oled.drawStr(19,53,text);
  if (batteryI < -0.02f) snprintf(text,sizeof(text),"+%.2fA",-batteryI);
  else snprintf(text,sizeof(text),"%.2fA",batteryI>0.0f?batteryI:0.0f);
  oled.drawStr(128-oled.getStrWidth(text),53,text);
}

// Залишок часу приблизний для всього виміряного навантаження. / Runtime is an estimate for the total measured load.
void drawFooter() {
  char text[24];
  asciiFont();
  drawSpeaker(0,55);
  snprintf(text,sizeof(text),"%02d",muted?0:volume);
  oled.drawStr(19,63,text);
  snprintf(text,sizeof(text),"%02d/%02d",currentStation+1,stationCount);
  oled.drawStr(128-oled.getStrWidth(text),63,text);
  oled.setFont(u8g2_font_5x7_tr);
  if (batteryOK && batteryI < -0.02f) strcpy(text,"CHG");
  else if (batteryOK && batteryV < 3.3f) strcpy(text,"LOW");
  else if (batteryOK && batteryI > 0.02f && batteryAvgI > 0.02f && BAT_CAPACITY_AH > 0) {
    float hours=BAT_CAPACITY_AH*batteryPercent/100.0f/batteryAvgI;
    snprintf(text,sizeof(text),"~%.1fh",hours);
  } else strcpy(text,"--h");
  oled.drawStr((128-oled.getStrWidth(text))/2,63,text);
}

void updateBatteryOnly() {
  oled.setDrawColor(0);
  oled.drawBox(0,40,128,24);
  oled.setDrawColor(1);
  drawBatteryRow();
  drawFooter();
  Wire.setClock(I2C_SPEED);
  oled.updateDisplayArea(0,5,16,3);
}

// ========================================
// ГОЛОВНИЙ ЕКРАН / MAIN SCREEN
// ========================================

void drawMain() {

  oled.clearBuffer();

  oled.setDrawColor(1);
  oled.setFontMode(1);

  drawHeader();

  // Частота по центру. / Centered frequency.

  char text[16];

  bigFont();

  snprintf(
    text,
    sizeof(text),
    "%.1f",
    frequency / 100.0
  );

  centered(text, 40);

  drawBatteryRow();
  drawFooter();

  sendOLED();
}

// ========================================
// ЧАСТКОВЕ ОНОВЛЕННЯ ВЕРХУ / PARTIAL HEADER UPDATE
// ========================================

void updateHeaderOnly() {

  oled.setDrawColor(0);

  oled.drawBox(
    0,
    0,
    128,
    16
  );

  oled.setDrawColor(1);
  oled.setFontMode(1);

  drawHeader();

  Wire.setClock(I2C_SPEED);

  // 256 байтів замість 1024. / 256 bytes instead of 1024.

  oled.updateDisplayArea(
    0,
    0,
    16,
    2
  );
}

// ========================================
// ЕКРАН ГУЧНОСТІ / VOLUME SCREEN
// ========================================

void drawVolume() {

  oled.clearBuffer();

  oled.setDrawColor(1);
  oled.setFontMode(1);

  // Компактна іконка по центру. / Centered compact icon.

  drawSpeaker(56, 5);

  char text[8];

  bigFont();

  snprintf(
    text,
    sizeof(text),
    "%02d",
    muted ? 0 : volume
  );

  centered(text, 43);

  // Шкала гучності. / Volume bar.

  for (int i = 0; i < 15; i++) {

    int x = 4 + i * 8;

    if (i < volume && !muted) {

      oled.drawBox(
        x,
        50,
        6,
        12
      );

    } else {

      oled.drawFrame(
        x,
        50,
        6,
        12
      );
    }
  }

  sendOLED();
}

// ========================================
// ЕКРАН ПОШУКУ / SCAN SCREEN
// ========================================

void drawScan() {

  oled.clearBuffer();

  oled.setDrawColor(1);

  smallFont();

  centered(
    "ПОШУК СТАНЦІЙ",
    12
  );

  char text[32];

  bigFont();

  snprintf(
    text,
    sizeof(text),
    "%.1f",
    scanFrequency / 100.0
  );

  centered(text, 38);

  oled.drawFrame(
    4,
    43,
    120,
    9
  );

  int progress = constrain(
    map(
      scanFrequency,
      FM_MIN,
      FM_MAX,
      0,
      116
    ),
    0,
    116
  );

  if (progress > 0) {

    oled.drawBox(
      6,
      45,
      progress,
      5
    );
  }

  smallFont();

  snprintf(
    text,
    sizeof(text),
    "Знайдено: %02d",
    foundCount
  );

  centered(text, 63);

  sendOLED();
}

// ========================================
// РЕЗУЛЬТАТ ПОШУКУ / SCAN RESULT
// ========================================

void drawScanResult() {

  oled.clearBuffer();

  oled.setDrawColor(1);

  smallFont();

  centered(
    scanCancelled
      ? "ПОШУК СКАСОВАНО"
      : "ПОШУК ЗАВЕРШЕНО",
    14
  );

  char text[8];

  bigFont();

  snprintf(
    text,
    sizeof(text),
    "%02d",
    scanResult
  );

  centered(text, 44);

  smallFont();

  centered(
    "Знайдено станцій",
    61
  );

  sendOLED();
}

// ========================================
// ПЕРЕМИКАННЯ СТАНЦІЙ / SWITCH STATIONS
// ========================================

void tuneStation() {

  frequency =
    stations[currentStation];

  radio.setMute(true);

  radio.setRDS(false);

  radio.setFrequency(frequency);

  enableRDS();

  applyVolume();

  volumeScreen = false;
  scanFinishedScreen = false;

  rssi = radio.getRssi();

  redraw = true;

  requestSave();

  Serial.printf(
    "Station %02d: %.1f MHz\n",
    currentStation + 1,
    frequency / 100.0
  );
}

void nextStation() {

  currentStation =
    (currentStation + 1) % stationCount;

  tuneStation();
}

void previousStation() {

  if (currentStation == 0) {

    currentStation =
      stationCount - 1;

  } else {

    currentStation--;
  }

  tuneStation();
}

// ========================================
// РЕГУЛЮВАННЯ ГУЧНОСТІ / VOLUME CONTROL
// ========================================

void changeVolume(int delta) {

  uint8_t newVolume = constrain(
    (int)volume + delta,
    0,
    MAX_VOLUME
  );

  bool changed =
    newVolume != volume;

  bool wasMuted = muted;

  if (changed) {

    volume = newVolume;

    requestSave();
  }

  muted = false;

  if (changed || wasMuted)
    applyVolume();

  scanFinishedScreen = false;

  volumeScreen = true;
  volumeTimer = millis();

  redraw = true;

  Serial.printf(
    "Volume: %d / %d\n",
    volume,
    MAX_VOLUME
  );
}

// ========================================
// ВИМКНЕННЯ ЗВУКУ / MUTE
// ========================================

void toggleMute() {

  if (volume == 0) {

    muted = false;

  } else {

    muted = !muted;
  }

  applyVolume();

  volumeScreen = false;
  scanFinishedScreen = false;

  redraw = true;

  Serial.printf(
    "Mute: %s\n",
    (muted || volume == 0)
      ? "ON"
      : "OFF"
  );
}

// ========================================
// ДОДАВАННЯ ЗНАЙДЕНОЇ СТАНЦІЇ / ADD FOUND STATION
// ========================================

void addFoundStation() {

  if (!signalRegion)
    return;

  if (
    foundCount < MAX_STATIONS &&
    bestFrequency >= FM_MIN &&
    bestFrequency <= FM_MAX
  ) {

    foundStations[foundCount++] =
      bestFrequency;

    Serial.printf(
      "Found: %.1f MHz | RSSI: %d\n",
      bestFrequency / 100.0,
      bestRSSI
    );
  }

  signalRegion = false;

  bestRSSI = 0;
  bestFrequency = 0;
}

// ========================================
// ПОЧАТОК АВТОПОШУКУ / START SCAN
// ========================================

void startScan() {

  if (scanning)
    return;

  Serial.println("Scan started");

  scanning = true;
  scanCanCancel = false;
  scanFinishedScreen = false;
  scanCancelled = false;

  scanFrequency = FM_MIN;

  foundCount = 0;
  bestRSSI = 0;
  bestFrequency = 0;

  signalRegion = false;
  volumeScreen = false;

  radio.setMute(true);
  radio.setRDS(false);

  resetRDS();

  radio.setFrequency(
    scanFrequency
  );

  scanTimer = millis();

  redraw = true;
}

// ========================================
// ЗАВЕРШЕННЯ АВТОПОШУКУ / FINISH SCAN
// ========================================

void finishScan(bool cancelled) {

  scanning = false;
  scanCancelled = cancelled;

  if (!cancelled) {

    addFoundStation();

    if (foundCount > 0) {

      stationCount = foundCount;

      for (int i = 0; i < stationCount; i++) {

        stations[i] =
          foundStations[i];
      }

      currentStation = 0;

      frequency = stations[0];

      saveStations();
    }
  }

  radio.setFrequency(frequency);

  enableRDS();

  applyVolume();

  rssi = radio.getRssi();

  scanResult = foundCount;

  scanFinishedScreen = true;
  scanFinishedTimer = millis();

  volumeScreen = false;

  redraw = true;

  Serial.printf(
    "%s. Found: %d\n",
    cancelled
      ? "Scan cancelled"
      : "Scan completed",
    foundCount
  );
}

// ========================================
// ОБРОБКА АВТОПОШУКУ / SCAN HANDLER
// ========================================

void handleScan() {

  if (!scanning)
    return;

  if (millis() - scanTimer < SCAN_INTERVAL)
    return;

  uint8_t signal = radio.getRssi();

  if (
    signal >= SCAN_RSSI &&
    signal < 127
  ) {

    signalRegion = true;

    if (signal > bestRSSI) {

      bestRSSI = signal;
      bestFrequency = scanFrequency;
    }

  } else if (signalRegion) {

    addFoundStation();
  }

  if (
    scanFrequency >= FM_MAX ||
    foundCount >= MAX_STATIONS
  ) {

    finishScan(false);

    return;
  }

  scanFrequency += FM_STEP;

  radio.setFrequency(scanFrequency);

  scanTimer = millis();

  redraw = true;
}

// ========================================
// НАТИСКАННЯ КНОПОК / KEY PRESS ACTIONS
// ========================================

void onKeyPress(Key key) {

  if (scanning) {

    if (
      key == ENTER &&
      scanCanCancel
    ) {

      finishScan(true);

      longDone = true;
    }

    return;
  }

  switch (key) {

    case UP:

      changeVolume(1);

      break;

    case DOWN:

      changeVolume(-1);

      break;

    case LEFT:

      previousStation();

      break;

    case RIGHT:

      nextStation();

      break;

    default:

      break;
  }
}

// ========================================
// ОБРОБКА КНОПОК / BUTTON HANDLER
// ========================================

void handleButtons() {

  unsigned long now = millis();

  Key key = readKey();

  if (key != rawKey) {

    rawKey = key;
    keyTimer = now;
  }

  if (rawKey == UNKNOWN)
    return;

  if (
    rawKey != stableKey &&
    now - keyTimer >= DEBOUNCE_TIME
  ) {

    Key oldKey = stableKey;

    stableKey = rawKey;

    if (stableKey == NONE) {

      if (scanning) {

        scanCanCancel = true;

      } else if (
        oldKey == ENTER &&
        !longDone
      ) {

        toggleMute();
      }

    } else {

      pressTimer = now;
      repeatTimer = now;

      longDone = false;

      onKeyPress(stableKey);
    }
  }

  if (scanning)
    return;

  // Довге натискання ENTER. / Long press ENTER.

  if (
    stableKey == ENTER &&
    rawKey == ENTER &&
    !longDone &&
    now - pressTimer >= LONG_PRESS_TIME
  ) {

    longDone = true;

    startScan();

    return;
  }

  // Автоповтор гучності. / Volume key auto-repeat.

  if (
    (stableKey == UP || stableKey == DOWN) &&
    rawKey == stableKey &&
    now - pressTimer >= REPEAT_START &&
    now - repeatTimer >= REPEAT_INTERVAL
  ) {

    repeatTimer = now;

    changeVolume(
      stableKey == UP ? 1 : -1
    );
  }
}

// ========================================
// ОНОВЛЕННЯ OLED / DISPLAY UPDATE
// ========================================

void updateDisplay() {

  // Періодичне повне оновлення. / Periodic full refresh.

  if (
    !scanning &&
    millis() - oledTimer >= OLED_REFRESH_INTERVAL
  ) {

    redraw = true;
  }

  if (redraw) {

    redraw = false;
    headerRedraw = false;
    batteryRedraw = false;

    if (scanning) {

      drawScan();

    } else if (scanFinishedScreen) {

      drawScanResult();

    } else if (volumeScreen) {

      drawVolume();

    } else {

      drawMain();
    }

    return;
  }

  // Часткове оновлення назви та сигналу. / Partial update of name and signal.

  if (
    headerRedraw &&
    !scanning &&
    !volumeScreen &&
    !scanFinishedScreen
  ) {

    headerRedraw = false;

    updateHeaderOnly();
  }
  if (batteryRedraw && !scanning && !volumeScreen && !scanFinishedScreen) {
    batteryRedraw=false;
    updateBatteryOnly();
  }
}

// ========================================
// ІНІЦІАЛІЗАЦІЯ / SETUP
// ========================================

// Wi-Fi Keep Alive: локальна точка доступу без інтернету. / Local AP without internet access.
// Імпульс 3000 мс, період 4000 мс. / 3000 ms pulse, 4000 ms period; no explicit delay in the handler.
// Експеримент, не гарантує утримання SW6206 увімкненим. / Experimental; does not guarantee SW6206 stays on.
// У публічній версії вимкнено за замовчуванням. / Disabled by default for the public build.
const bool WIFI_KEEP_ALIVE = false;
const uint32_t KA_PERIOD_MS = 4000;
const uint32_t KA_ON_MS = 3000;
static bool kaActive = false;
static uint32_t kaStarted = 0;
static uint32_t kaLast = 0;

void startKeepAlive() {
  kaLast = millis();
  if (!WiFi.mode(WIFI_AP) || !WiFi.softAP("FM-KeepAlive", "RadioKA2026", 1, 1, 1)) {
    WiFi.mode(WIFI_OFF);
    Serial.println("KeepAlive: WiFi start failed");
    return;
  }
  kaStarted = millis();
  kaActive = true;
  Serial.println("KeepAlive: WiFi ON");
}

void handleKeepAlive() {
  if (!WIFI_KEEP_ALIVE) return;
  uint32_t now = millis();
  if (kaActive) {
    if (now - kaStarted >= KA_ON_MS) {
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_OFF);
      kaActive = false;
      Serial.println("KeepAlive: WiFi OFF");
    }
  } else if (now - kaLast >= KA_PERIOD_MS) {
    startKeepAlive();
  }
}

void setup() {

  Serial.begin(115200);

  delay(300);

  // Кнопки. / Buttons.

  pinMode(KEY_PIN, INPUT);

  analogReadResolution(12);

  analogSetPinAttenuation(
    KEY_PIN,
    ADC_11db
  );

  // Шина I2C. / I2C bus.

  Wire.begin(
    SDA_PIN,
    SCL_PIN
  );

  Wire.setClock(I2C_SPEED);

  Wire.setTimeOut(50);

  // Екран OLED. / OLED display.

  oled.setI2CAddress(
    OLED_ADDRESS * 2
  );

  oled.setBusClock(I2C_SPEED);

  oled.begin();

  oled.enableUTF8Print();

  oled.setPowerSave(0);

  oled.setDrawColor(1);
  oled.setFontMode(1);

  oled.clearBuffer();

  smallFont();

  centered("FM РАДІО", 20);
  centered("Версія 1.0 UA", 37);
  centered("Завантаження...", 55);

  sendOLED();

  // Завантаження пам'яті. / Load saved state.

  loadSettings();

  // Перевірка RDA5807M. / Check RDA5807M.

  Wire.beginTransmission(0x11);

  if (Wire.endTransmission() != 0) {

    oled.clearBuffer();

    smallFont();

    centered("ПОМИЛКА", 15);
    centered("RDA5807M", 34);
    centered("Не знайдено", 54);

    sendOLED();

    Serial.println("RDA5807M not found");

    while (true)
      delay(1000);
  }

  // Налаштування радіо. / Configure radio.

  radio.setup();

  Wire.setClock(I2C_SPEED);

  configureAudio();

  radio.setRDS(false);

  radio.setFrequency(frequency);

  enableRDS();

  applyVolume();

  delay(200);

  rssi = radio.getRssi();

  // Діагностика запуску. / Startup diagnostics.

  Serial.println("========================");
  Serial.println("FM Radio V1.0 UA");
  Serial.println("FM CLASSIC + RDS PS");
  Serial.println("I2C: 100 kHz");
  Serial.println("RDS PS: ON");
  Serial.println("RDS FIFO: OFF");
  Serial.println("RadioText: OFF");
  Serial.println("Clock Time: OFF");
  Serial.println("OLED PARTIAL UPDATE: ON");
  Serial.println("Speaker icon: 16x9");
  Serial.println("Bass Boost: ON");
  Serial.println("Soft Mute: OFF");
  Serial.println("Mono: ON");

  Serial.printf(
    "Frequency: %.1f MHz\n",
    frequency / 100.0
  );

  Serial.printf(
    "Volume: %d / %d\n",
    volume,
    MAX_VOLUME
  );

  Serial.printf(
    "Stations: %d\n",
    stationCount
  );

  Serial.println("INA226: 0x40 | R005 | + discharge / - charge");
  Serial.printf("WiFi KeepAlive: %s | %lu ms / %lu ms\n", WIFI_KEEP_ALIVE ? "ON" : "OFF", (unsigned long)KA_ON_MS, (unsigned long)KA_PERIOD_MS);
  Serial.println("Radio ready");
  Serial.println("========================");

  redraw = true;

  updateDisplay();
  if (WIFI_KEEP_ALIVE) startKeepAlive();
}

// ========================================
// ОСНОВНИЙ ЦИКЛ / LOOP
// ========================================

void loop() {

  handleKeepAlive();

  handleButtons();

  handleScan();

  unsigned long now = millis();

  // Повернення з екрана гучності. / Return from volume screen.

  if (
    volumeScreen &&
    now - volumeTimer >= VOLUME_TIMEOUT
  ) {

    volumeScreen = false;

    redraw = true;
  }

  // Повернення з результатів пошуку. / Return from scan results.

  if (
    scanFinishedScreen &&
    now - scanFinishedTimer >= 1800UL
  ) {

    scanFinishedScreen = false;

    redraw = true;
  }

  // Збереження налаштувань. / Save settings.

  if (
    !scanning &&
    needSave &&
    now - saveTimer >= SAVE_DELAY
  ) {

    saveSettings();
  }

  // RDS — тільки назва станції. / RDS station name only.

  if (!scanning) {

    handleRDS();
  }

  handleBattery();
  updateDisplay();

  logRDS();

  delay(1);
}
