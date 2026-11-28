#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ===== Pin lama (tidak diubah) =====
#define TRIG_PIN 5
#define ECHO_PIN 18
#define BUZZER_PIN 21

// ===== Konfigurasi Pin RGB LED (1 Lampu 4 Pin: GND, R, G, B - Common Cathode) =====
#define RGB_RED_PIN   22
#define RGB_GREEN_PIN 19
#define RGB_BLUE_PIN  23

#define LED_RED    RGB_RED_PIN
#define LED_GREEN  RGB_GREEN_PIN
#define LED_BLUE   RGB_BLUE_PIN

// Fungsi pengatur warna RGB LED (Common Cathode: 0 = mati, 255 = maksimal)
void setRgbColor(uint8_t red, uint8_t green, uint8_t blue) {
  analogWrite(RGB_RED_PIN, red);
  analogWrite(RGB_GREEN_PIN, green);
  analogWrite(RGB_BLUE_PIN, blue);
}

// ===== Pin baru =====
// OLED I2C (pakai pin custom karena GPIO 21 & 22 sudah dipakai buzzer & LED)
#define OLED_SDA 25
#define OLED_SCL 26

// ===== Koordinat Stasiun Pemantau Tetap (Kampus 2 UPN "Veteran" Yogyakarta) =====
const float STATION_LAT = -7.782197;
const float STATION_LNG = 110.414625;
const char* STATION_NAME = "UPN Kampus 2";

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_ADDRESS 0x3C   // kalau tidak nyala, coba 0x3D

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

long duration;
float distance;
const char* status = "AMAN";

// Nada untuk melodi alarm
int melody[] = {
  1000, 1200, 1500, 1200,
  1000, 1500, 1800, 1500
};

int noteDuration[] = {
  120, 120, 120, 120,
  120, 120, 120, 250
};

int noteIndex = 0;
unsigned long lastNoteTime = 0;
bool playingNote = false;

// Untuk update OLED
unsigned long lastOledTime = 0;

void setup() {
  Serial.begin(115200);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  pinMode(RGB_RED_PIN, OUTPUT);
  pinMode(RGB_GREEN_PIN, OUTPUT);
  pinMode(RGB_BLUE_PIN, OUTPUT);
  setRgbColor(0, 0, 255); // BIRU saat booting

  // OLED
  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setClock(400000);  // I2C lebih cepat supaya layar tidak mengganggu buzzer
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
    Serial.println("OLED tidak ditemukan, cek kabel / alamat");
  }
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Sistem Banjir");
  display.println("Memulai...");
  display.display();
}

void updateOLED() {
  // Update tiap 500 ms saja
  if (millis() - lastOledTime < 500) return;
  lastOledTime = millis();

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  // Jarak (huruf besar)
  display.setTextSize(2);
  display.setCursor(0, 0);
  if (distance >= 999) {
    display.print("---");
  } else {
    display.print(distance, 1);
  }
  display.print(" cm");

  // Status (huruf besar)
  display.setCursor(0, 20);
  display.print(status);

  // Info stasiun tetap (huruf kecil)
  display.setTextSize(1);
  display.setCursor(0, 44);
  display.print("Pos: UPN Kampus 2");
  display.setCursor(0, 54);
  display.print("Stasiun Tetap");

  display.display();
}

// Buffer filter glitch dan penolakan outlier jarak
float lastValidDistance = 17.0;
int consecutiveTimeouts = 0;

float measureSingleDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long dur = pulseIn(ECHO_PIN, HIGH, 25000);
  if (dur == 0) return -1.0;
  float cm = (float)dur * 0.0343 / 2.0;
  if (cm < 1.0 || cm > 400.0) return -1.0;
  return cm;
}

float getFilteredDistance() {
  float samples[3];
  int validCount = 0;

  for (int i = 0; i < 3; i++) {
    float s = measureSingleDistance();
    if (s > 0) {
      samples[validCount++] = s;
    }
    if (i < 2) delay(6);
  }

  if (validCount > 0) {
    for (int i = 0; i < validCount - 1; i++) {
      for (int j = i + 1; j < validCount; j++) {
        if (samples[i] > samples[j]) {
          float tmp = samples[i];
          samples[i] = samples[j];
          samples[j] = tmp;
        }
      }
    }
    float median = samples[validCount / 2];
    lastValidDistance = median;
    consecutiveTimeouts = 0;
    return median;
  }

  consecutiveTimeouts++;
  if (consecutiveTimeouts < 5) {
    return lastValidDistance;
  }
  return 999.0;
}

void loop() {
  // Membaca sensor ultrasonik dengan filter anti-glitch
  distance = getFilteredDistance();

  Serial.print("Jarak: ");
  Serial.print(distance, 1);
  Serial.println(" cm");

  // Kondisi aman
  if (distance > 15) {
    status = "AMAN";
    setRgbColor(0, 255, 0); // HIJAU

    noTone(BUZZER_PIN);

    noteIndex = 0;
    playingNote = false;
    updateOLED();
    delay(100);
  }

  // Kondisi waspada (beeping adaptif makin cepat 15 -> 13 cm)
  else if (distance > 13) {
    status = "WASPADA";
    setRgbColor(255, 180, 0); // KUNING

    int interval = map((long)(distance * 10), 110, 150, 50, 450);
    interval = constrain(interval, 50, 450);

    updateOLED();
    tone(BUZZER_PIN, 2400);
    delay(60);
    noTone(BUZZER_PIN);
    delay(interval);
  }

  // Kondisi bahaya (beeping makin cepat lagi 13 -> 11 cm)
  else if (distance > 11) {
    status = "BAHAYA";
    setRgbColor(255, 0, 0); // MERAH

    int interval = map((long)(distance * 10), 110, 150, 50, 450);
    interval = constrain(interval, 50, 450);

    updateOLED();
    tone(BUZZER_PIN, 2400);
    delay(60);
    noTone(BUZZER_PIN);
    delay(interval);
  }

  // Kondisi kritis (jarak <= 11 cm): alarm beeping extremely fast
  else {
    status = "KRITIS";
    setRgbColor(255, 0, 0); // MERAH

    updateOLED();
    tone(BUZZER_PIN, 2800);
    delay(35);
    tone(BUZZER_PIN, 3300);
    delay(35);
  }

  // Kondisi sangat dekat: memainkan melodi
  else {
    status = "KRITIS";
    setRgbColor(255, 0, 0); // MERAH

    updateOLED();

    unsigned long currentTime = millis();

    if (!playingNote) {
      tone(BUZZER_PIN, melody[noteIndex]);
      lastNoteTime = currentTime;
      playingNote = true;
    }

    if (playingNote &&
        currentTime - lastNoteTime >= noteDuration[noteIndex]) {

      noTone(BUZZER_PIN);

      noteIndex++;

      if (noteIndex >= 8) {
        noteIndex = 0;
      }

      playingNote = false;
    }
  }
}
