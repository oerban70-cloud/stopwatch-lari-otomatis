// StopwatchLariOtomatis — Stopwatch lari otomatis dengan 2 sensor IR
// KY-032 + LCD I2C 16x2 (ESP32)
// ---------------------------------------------------------------------------
// Lari 10 meter diukur pakai stopwatch tangan selalu meleset: waktu reaksi
// manusia terhadap rangsang visual rata-rata sekitar 0,25 detik, jadi
// pencet tombol start dan stop tidak pernah tepat di garis. Alat ini
// mengganti tangan manusia dengan dua gerbang inframerah: gerbang START
// di garis awal, gerbang FINISH 10 meter di depannya. Begitu badan pelari
// memutus sinar gerbang pertama, ESP32 mulai menghitung; begitu sinar
// gerbang kedua terputus, timer berhenti dan LCD menampilkan waktu sampai
// seperseratus detik plus kecepatan rata-rata dalam meter per detik.
//
// Cara kerja: kedua sensor KY-032 keluarannya digital AKTIF LOW — pin
// OUT turun ke LOW saat ada halangan di depan sensor. Kedua pin dipasang
// interupsi FALLING: ISR start mencatat micros() dan mengubah status
// menjadi BERLARI, ISR finish mencatat micros() dan mengubah status
// menjadi SELESAI. Selisih micros() adalah waktu tempuh (resolusi 1
// mikrodetik; pengurangan unsigned long tetap benar melewati luapan
// micros() setelah ~71,5 menit). Supaya satu lintasan tidak memicu
// dua kali (sensor bergetar saat badan lewat), tiap gerbang dikunci
// 300 milidetik setelah memicu. Tombol RESET mengembalikan alat ke
// status SIAP. Buzzer berbunyi sekali saat start, dua kali saat finish.
//
// Status di LCD:
//   SIAP 10m      belum ada pelari — gerbang menunggu
//   BERLARI 1.23  waktu berjalan, diperbarui tiap 50 milidetik
//   2.03 dtk      waktu akhir + kecepatan (mis. 4.93 m/dtk)
//   tekan RST     petunjuk reset setelah selesai
//
// Wiring (lihat schematic.png):
//   Sensor IR KY-032 (START)  OUT -> GPIO32, VCC -> 3V3, GND -> GND
//   Sensor IR KY-032 (FINISH) OUT -> GPIO33, VCC -> 3V3, GND -> GND
//   LCD 16x2 I2C (0x27)  SDA -> GPIO21, SCL -> GPIO22, VCC -> 5V, GND -> GND
//   Buzzer aktif 5V  (+) -> GPIO25 lewat transistor / modul buzzer,
//                  (-) -> GND  (modul buzzer aktif: HIGH = bunyi)
//   Tombol RESET  satu kaki -> GPIO26, kaki lain -> GND
//                 (INPUT_PULLUP internal, tekan = LOW)
//   ESP32 dicatu USB 5V.
//   PERHATIAN: GPIO32 dan GPIO33 adalah pin RTC/ADC1 — bisa dipakai
//   sebagai interupsi digital biasa. Jangan tukar dengan GPIO34-39
//   (input-only, tidak punya pull-up internal).
//
// Library yang dipakai:
//   LiquidCrystal_I2C 1.1.2 (lihat folder libraries/)
// ---------------------------------------------------------------------------

#include <LiquidCrystal_I2C.h>
#include <Wire.h>

// ------------------------- Konfigurasi -------------------------------------
// Pin interupsi kedua gerbang IR (keluaran KY-032 AKTIF LOW).
constexpr uint8_t PIN_START  = 32;  // gerbang START (garis awal)
constexpr uint8_t PIN_FINISH = 33;  // gerbang FINISH (10 m kemudian)

// Pin I2C LCD (pin default Wire ESP32).
constexpr uint8_t PIN_LCD_SDA = 21;
constexpr uint8_t PIN_LCD_SCL = 22;

// Buzzer aktif (HIGH = bunyi) dan tombol reset (tekan = LOW).
constexpr uint8_t PIN_BUZZER = 25;
constexpr uint8_t PIN_RESET  = 26;

// Jarak antar gerbang, dalam meter — dipakai menghitung kecepatan.
constexpr float JARAK_METER = 10.0f;

// LCD 16x2 I2C, alamat 0x27 (sebagian modul memakai 0x3F).
constexpr uint8_t LCD_ALAMAT = 0x27;
constexpr uint8_t LCD_KOLOM  = 16;
constexpr uint8_t LCD_BARIS  = 2;

// Kunci anti-pantul gerbang: abaikan pemicu ulang dalam 300 ms.
constexpr uint32_t KUNCI_GERBANG_MS = 300;

// Bunyi buzzer: 150 ms sekali (start), dua kali 120 ms (finish).
constexpr uint16_t BUNYI_START_MS  = 150;
constexpr uint16_t BUNYI_FINISH_MS = 120;

// Interval tampil ulang waktu berjalan di LCD.
constexpr uint16_t INTERVAL_TAMPIL_MS = 50;

// ------------------------- State -------------------------------------------
enum class Status { SIAP, BERLARI, SELESAI };

LiquidCrystal_I2C lcd(LCD_ALAMAT, LCD_KOLOM, LCD_BARIS);

volatile Status status = Status::SIAP;
volatile uint32_t waktuStartUs  = 0;  // micros() saat gerbang START terputus
volatile uint32_t waktuFinishUs = 0;  // micros() saat gerbang FINISH terputus
volatile uint32_t kunciStartMs  = 0;  // millis() pemicu START terakhir
volatile uint32_t kunciFinishMs = 0;  // millis() pemicu FINISH terakhir
volatile bool mintaBunyiStart  = false;  // ISR minta bunyi start
volatile bool mintaBunyiFinish = false;  // ISR minta bunyi finish

// ------------------------- Interupsi gerbang -------------------------------
// ISR harus singkat: hanya mencatat waktu dan mengubah status.
// Bunyi buzzer dan tampilan LCD dikerjakan di loop() (bukan di ISR).
void IRAM_ATTR isrStart() {
  const uint32_t sekarangMs = millis();
  if (status != Status::SIAP) {
    return;  // sudah berlari / sudah selesai — abaikan
  }
  if (sekarangMs - kunciStartMs < KUNCI_GERBANG_MS) {
    return;  // anti-pantul: abaikan pemicu ulang yang terlalu cepat
  }
  kunciStartMs = sekarangMs;
  waktuStartUs = micros();
  status = Status::BERLARI;
  mintaBunyiStart = true;
}

void IRAM_ATTR isrFinish() {
  const uint32_t sekarangMs = millis();
  if (status != Status::BERLARI) {
    return;  // belum start — abaikan
  }
  if (sekarangMs - kunciFinishMs < KUNCI_GERBANG_MS) {
    return;  // anti-pantul: abaikan pemicu ulang yang terlalu cepat
  }
  kunciFinishMs = sekarangMs;
  waktuFinishUs = micros();
  status = Status::SELESAI;
  mintaBunyiFinish = true;
}

// ------------------------- Buzzer ------------------------------------------
void bunyiSekali(uint16_t durasiMs) {
  digitalWrite(PIN_BUZZER, HIGH);
  delay(durasiMs);
  digitalWrite(PIN_BUZZER, LOW);
}

// ------------------------- Hitung & tampil ---------------------------------
// Waktu tempuh dalam detik (float) dari selisih micros().
// Pengurangan unsigned long tetap benar melewati luapan micros().
float hitungWaktuDetik() {
  const uint32_t selisihUs = waktuFinishUs - waktuStartUs;
  return (float)selisihUs / 1000000.0f;
}

// Waktu berjalan (saat masih BERLARI) dalam detik.
float hitungWaktuBerjalanDetik() {
  const uint32_t selisihUs = micros() - waktuStartUs;
  return (float)selisihUs / 1000000.0f;
}

void tampilkanSiap() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("SIAP  10m");
  lcd.setCursor(0, 1);
  lcd.print("Lewati gerbang 1");
}

void tampilkanBerlari(float waktuDetik) {
  lcd.setCursor(0, 0);
  lcd.print("BERLARI ");
  lcd.print(waktuDetik, 2);
  lcd.print("  ");
  lcd.setCursor(0, 1);
  lcd.print("Menuju gerbang 2 ");
}

void tampilkanSelesai(float waktuDetik) {
  const float kecepatan = JARAK_METER / waktuDetik;  // meter per detik
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(waktuDetik, 2);
  lcd.print(" dtk");
  lcd.setCursor(0, 1);
  lcd.print(kecepatan, 2);
  lcd.print(" m/dtk RST");
  Serial.print("Waktu: ");
  Serial.print(waktuDetik, 2);
  Serial.print(" dtk, kecepatan: ");
  Serial.print(kecepatan, 2);
  Serial.println(" m/dtk");
}

// ------------------------- Setup & loop ------------------------------------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_START, INPUT_PULLUP);
  pinMode(PIN_FINISH, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_RESET, INPUT_PULLUP);

  Wire.begin(PIN_LCD_SDA, PIN_LCD_SCL);
  lcd.init();
  lcd.backlight();
  tampilkanSiap();

  attachInterrupt(digitalPinToInterrupt(PIN_START),
                  isrStart, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_FINISH),
                  isrFinish, FALLING);
  Serial.println("Stopwatch lari siap — lewati gerbang START.");
}

void loop() {
  // Bunyi buzzer yang diminta ISR (dikerjakan di loop, bukan di ISR).
  if (mintaBunyiStart) {
    mintaBunyiStart = false;
    bunyiSekali(BUNYI_START_MS);
  }
  if (mintaBunyiFinish) {
    mintaBunyiFinish = false;
    bunyiSekali(BUNYI_FINISH_MS);
    delay(100);
    bunyiSekali(BUNYI_FINISH_MS);
    tampilkanSelesai(hitungWaktuDetik());
  }

  // Selama berlari, perbarui waktu berjalan di LCD tiap 50 ms.
  static uint32_t tampilBerikutMs = 0;
  if (status == Status::BERLARI && millis() >= tampilBerikutMs) {
    tampilkanBerlari(hitungWaktuBerjalanDetik());
    tampilBerikutMs = millis() + INTERVAL_TAMPIL_MS;
  }

  // Tombol RESET ditekan (LOW, pull-up internal): kembali ke SIAP.
  // Debounce sederhana: tunggu tombol dilepas dulu.
  if (digitalRead(PIN_RESET) == LOW) {
    delay(50);
    if (digitalRead(PIN_RESET) == LOW) {
      status = Status::SIAP;
      tampilkanSiap();
      Serial.println("Reset — siap lagi.");
      while (digitalRead(PIN_RESET) == LOW) {
        delay(10);
      }
    }
  }
}
