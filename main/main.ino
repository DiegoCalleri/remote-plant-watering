// === Пины ===
#define RELAY_PIN  7
#define LED_PIN    13
#define SENSOR_PIN A0

// === Настройки ===
#define DEBUG true
#define RELAY_INVERTED true   // true: LOW = включено, HIGH = выключено
#define DIGITAL_PIN_MIN 1
#define DIGITAL_PIN_MAX 13
#define ANALOG_PIN_MAX 5      // A0..A5 на Nano

// Пороги влажности (0–1023): выше WET = ок, ниже DRY = поливать
#define MOISTURE_WET_THRESHOLD 600
#define MOISTURE_DRY_THRESHOLD 300
#define BLINK_SLOW_MS 800
#define BLINK_FAST_MS 200

// Состояния индикатора
enum LedState { LED_OFF, LED_SLOW_BLINK, LED_FAST_BLINK, LED_ON };

LedState g_ledState = LED_OFF;
unsigned long g_lastBlinkTime = 0;
bool g_ledBlinkOn = false;

// --- Инициализация ---
void setupPins() {
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  setRelay(0);
  setDigitalPin(LED_PIN, LOW);
}

void setup() {
  Serial.begin(9600);
  setupPins();
  logDebug("Ready");
}

// --- Логирование (только при DEBUG) ---
void logDebug(const char* msg) {
  if (DEBUG) {
    Serial.println(msg);
  }
}

void logDebugValue(const char* label, int value) {
  if (DEBUG) {
    Serial.print(label);
    Serial.println(value);
  }
}

// --- Управление пинами ---
void setDigitalPin(uint8_t pin, uint8_t value) {
  digitalWrite(pin, value ? HIGH : LOW);
}

void setRelay(uint8_t on) {
  uint8_t out = (RELAY_INVERTED ? !on : on) ? HIGH : LOW;
  digitalWrite(RELAY_PIN, out);
}

// --- Датчики ---
int readMoisture() {
  return analogRead(SENSOR_PIN);
}

// Сырое значение 0–1023 → влажность 0–100% (обратно: чем больше raw, тем меньше %)
int moistureRawToPercent(int raw) {
  return constrain(map(raw, 0, 1023, 100, 0), 0, 100);
}

// --- Отправка данных по Bluetooth ---
void sendSensorData(int moisture) {
  int percent = moistureRawToPercent(moisture);
  Serial.print("MOISTURE:");
  Serial.println(percent);
  logDebugValue("Sent MOISTURE %:", percent);
}

// --- Индикация по влажности: ярко = поливать, выкл = ок, промежуточно = мигание ---
LedState moistureToLedState(int moisture) {
  if (moisture >= MOISTURE_WET_THRESHOLD) return LED_OFF;
  if (moisture <= MOISTURE_DRY_THRESHOLD) return LED_ON;
  // Промежуточные зоны
  int range = MOISTURE_WET_THRESHOLD - MOISTURE_DRY_THRESHOLD;
  int level = moisture - MOISTURE_DRY_THRESHOLD;
  if (level < range / 2) return LED_FAST_BLINK;
  return LED_SLOW_BLINK;
}

void updateLedIndicator(int moisture) {
  LedState newState = moistureToLedState(moisture);
  g_ledState = newState;

  unsigned long now = millis();
  unsigned long period = (g_ledState == LED_SLOW_BLINK) ? BLINK_SLOW_MS : BLINK_FAST_MS;

  switch (g_ledState) {
    case LED_OFF:
      setDigitalPin(LED_PIN, LOW);
      break;
    case LED_ON:
      setDigitalPin(LED_PIN, HIGH);
      break;
    case LED_SLOW_BLINK:
    case LED_FAST_BLINK:
      if (now - g_lastBlinkTime >= period) {
        g_lastBlinkTime = now;
        g_ledBlinkOn = !g_ledBlinkOn;
        setDigitalPin(LED_PIN, g_ledBlinkOn ? HIGH : LOW);
      }
      break;
  }
}

// --- Обработка команд Bluetooth ---
// Цифровой пин: d + (0|1) + номер пина. Пример: d07 — выкл пин 7, d113 — вкл пин 13.
// Аналог: s + номер пина (0..5). Пример: s0 — считать A0.
int readDecimalFromSerial() {
  int num = -1;
  while (Serial.available() > 0 && isDigit(Serial.peek())) {
    if (num < 0) num = 0;
    num = num * 10 + (Serial.read() - '0');
  }
  return num;
}

void processBluetooth() {
  if (Serial.available() < 1) return;
  char prefix = Serial.read();

  if (prefix == 'd' || prefix == 'D') {
    if (Serial.available() < 1) return;
    char stateChar = Serial.read();
    if (stateChar != '0' && stateChar != '1') return;
    int pin = readDecimalFromSerial();
    if (pin < DIGITAL_PIN_MIN || pin > DIGITAL_PIN_MAX) return;
    uint8_t state = (stateChar == '1');
    if (pin == RELAY_PIN) {
      setRelay(state);
    } else {
      pinMode(pin, OUTPUT);
      setDigitalPin(pin, state);
    }
    logDebugValue("D pin:", pin);
    logDebugValue("  state:", state);
    return;
  }

  if (prefix == 's' || prefix == 'S') {
    int pin = readDecimalFromSerial();
    if (pin < 0 || pin > ANALOG_PIN_MAX) return;
    int raw = analogRead((int)A0 + pin);
    Serial.print("A");
    Serial.print(pin);
    Serial.print(":");
    Serial.println(pin == 0 ? moistureRawToPercent(raw) : raw);
    logDebugValue("A read pin:", pin);
    logDebugValue("  value:", raw);
    return;
  }
}

void loop() {
  int moisture = readMoisture();
  updateLedIndicator(moisture);
  processBluetooth();
  delay(50);
}
