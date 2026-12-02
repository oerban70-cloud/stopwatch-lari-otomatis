# Stopwatch Lari Otomatis — ESP32 + 2 Sensor IR KY-032 + LCD I2C

Lari 10 meter diukur pakai stopwatch tangan selalu meleset: waktu reaksi
manusia terhadap rangsang visual rata-rata sekitar 0,25 detik, jadi
pencet tombol start dan stop tidak pernah tepat di garis. Alat ini
mengganti tangan manusia dengan dua gerbang inframerah: gerbang START
di garis awal, gerbang FINISH 10 meter di depannya. Begitu badan pelari
memutus sinar gerbang pertama, ESP32 mulai menghitung; begitu sinar
gerbang kedua terputus, timer berhenti dan LCD menampilkan waktu sampai
seperseratus detik plus kecepatan rata-rata dalam meter per detik.

> 🎥 **Video demo (YouTube Shorts):** https://www.youtube.com/shorts/CPwYRoZC6ro

## Angka yang dipakai alat ini

- Sensor KY-032: modul IR obstacle avoidance, keluaran digital **AKTIF
  LOW** saat ada halangan di depan sensor; jarak deteksi bisa diatur
  **2–30 cm** lewat trimpot di modul; catu 3,3–5 V.
- ESP32 `micros()`: resolusi **1 mikrodetik**, meluap setelah sekitar
  **71,5 menit** — pengurangan `unsigned long` tetap benar melewati
  luapan, jadi selisih waktu selalu tepat.
- Waktu reaksi manusia terhadap rangsang visual rata-rata sekitar
  **0,25 detik** — itulah sumber melesetnya stopwatch tangan saat
  mengukur lari jarak pendek.
- Rekor dunia lari 100 meter: **9,58 detik** (Usain Bolt, Berlin 2009),
  kecepatan rata-rata 10,44 meter per detik; 10 meter pertama ditempuh
  sekitar 1,85 detik. Pelari amatir menempuh 10 meter sekitar 2 detik —
  kecepatan sekitar 5 meter per detik.
- Gerbang dipasang **10 meter** berjarak; waktu tampil sampai
  **seperseratus detik (0,01 detik)** dan kecepatan dalam meter per detik.

## Cara kerja

Kedua sensor KY-032 keluarannya digital AKTIF LOW — pin OUT turun ke LOW
saat ada halangan di depan sensor. Kedua pin dipasang interupsi FALLING:
ISR start mencatat `micros()` dan mengubah status menjadi BERLARI, ISR
finish mencatat `micros()` dan mengubah status menjadi SELESAI. Selisih
`micros()` adalah waktu tempuh. Supaya satu lintasan tidak memicu dua
kali (sensor bergetar saat badan lewat), tiap gerbang dikunci 300
milidetik setelah memicu. Tombol RESET mengembalikan alat ke status SIAP.
Buzzer berbunyi sekali saat start, dua kali saat finish. Selama berlari,
LCD diperbarui tiap 50 milidetik; setelah selesai LCD menampilkan waktu
akhir dan kecepatan rata-rata (jarak 10 meter dibagi waktu tempuh).
Semua pengaturan dan ambang ada di bagian atas sketch, tanpa magic
number.

## Wiring

| Komponen | Pin modul | ESP32 / lain |
|---|---|---|
| Sensor IR KY-032 (START) | OUT | GPIO32 |
| Sensor IR KY-032 (START) | VCC | 3V3 |
| Sensor IR KY-032 (START) | GND | GND |
| Sensor IR KY-032 (FINISH) | OUT | GPIO33 |
| Sensor IR KY-032 (FINISH) | VCC | 3V3 |
| Sensor IR KY-032 (FINISH) | GND | GND |
| LCD 16x2 I2C (0x27) | SDA | GPIO21 |
| LCD 16x2 I2C (0x27) | SCL | GPIO22 |
| LCD 16x2 I2C (0x27) | VCC | 5V |
| LCD 16x2 I2C (0x27) | GND | GND |
| Buzzer aktif 5V | + | GPIO25 |
| Buzzer aktif 5V | - | GND |
| Tombol RESET | kaki 2 | GPIO26 |
| Tombol RESET | kaki 1 | GND |
| ESP32 | USB | Adaptor USB 5V |

**Perhatian:** GPIO32 dan GPIO33 adalah pin RTC/ADC1 — bisa dipakai
sebagai interupsi digital biasa. Jangan tukar dengan GPIO34–39
(input-only, tidak punya pull-up internal). Modul LCD dicatu 5V supaya
backlight terang; logika I2C tetap 3V3 lewat backpack PCF8574, jadi
SDA/SCL aman ke GPIO21/22.

Skema lengkap: [`schematic.png`](schematic.png)

## Konfigurasi

Semua pengaturan ada di bagian atas sketch
[`StopwatchLariOtomatis/StopwatchLariOtomatis.ino`](StopwatchLariOtomatis/StopwatchLariOtomatis.ino):

- `PIN_START = 32`, `PIN_FINISH = 33` — interupsi FALLING kedua gerbang IR
- `PIN_LCD_SDA = 21`, `PIN_LCD_SCL = 22` — I2C LCD (pin default)
- `PIN_BUZZER = 25` — buzzer aktif (HIGH = bunyi)
- `PIN_RESET = 26` — tombol reset (INPUT_PULLUP, tekan = LOW)
- `JARAK_METER = 10,0` — jarak antar gerbang, dipakai menghitung kecepatan
- `LCD_ALAMAT = 0x27`, `LCD_KOLOM = 16`, `LCD_BARIS = 2`
- `KUNCI_GERBANG_MS = 300` — kunci anti-pantul tiap gerbang
- `BUNYI_START_MS = 150`, `BUNYI_FINISH_MS = 120` — durasi bunyi buzzer
- `INTERVAL_TAMPIL_MS = 50` — interval tampil ulang waktu berjalan di LCD

## Verifikasi compile

Sketch terverifikasi compile dengan Arduino CLI 1.6.0, ESP32 core 4.0.0:

- Sketch memakai **319.189 byte (24%)** dari program storage
- Variabel global memakai **25.128 byte (7%)** dari dynamic memory
- Library: LiquidCrystal_I2C 1.1.2 (lihat folder `libraries/`)

## Library yang dipakai

- LiquidCrystal_I2C 1.1.2 — lihat `libraries/LiquidCrystal_I2C.zip`
