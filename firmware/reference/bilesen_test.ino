// IoT26proje02 - Bileşen test programı
// Seri Monitör: 115200 baud, "No line ending" veya "Newline" fark etmez.
// Tuşlar:
//   s : I2C taraması (MPU6050 0x68'de görünmeli)
//   m : MPU6050 kimlik + duruş testi (düz dururken Z ≈ +1 g)
//   v : 1 saniyelik titreşim ölçümü (RMS, g)
//   f : Fan testi (ileri %40/%70/%100, dur, geri %70, dur)
//   1 / 0 : Fanı %70 ileri çalıştır / durdur
//   z : Akım sensörü sıfır noktası (FAN KAPALIYKEN bas)
//   a : Akım ölçümü (ACS712, kaba test)
//   c : Sürekli mod: her saniye titreşim + akım (durdurmak için herhangi bir tuş)
//   l : LED testi (kart üstü programlanabilir LED GPIO23 + harici LED GPIO4)
//
// KART: ESP32-WROOM-32E "4 Relay Board" (AC/DC beslemeli).
// Bu kartta GPIO32, 33, 25, 26 rölelere, GPIO23 kart üstü LED'e bağlıdır.
// Bu yüzden fan pinleri 16/17'ye taşındı ve röleler açılışta kapalı tutulur.

#include <Wire.h>

// ---- Pinler (4 röleli karta göre) ----
const int PIN_SDA = 21;
const int PIN_SCL = 22;
const int PIN_INA = 16;   // L9110 INA
const int PIN_INB = 17;   // L9110 INB
const int PIN_ACS = 34;   // ACS712 OUT (ADS1115 gelene kadar kaba test)
const int PIN_LED = 4;    // Harici LED (220R ile) - isteğe bağlı
const int PIN_LED_ONBOARD = 23;  // Kartın programlanabilir LED'i
const int RELAY_PINS[] = {32, 33, 25, 26};  // Kullanılmıyor, kapalı tutulur

const uint8_t MPU_ADDR = 0x68;
const float ACC_LSB_PER_G = 8192.0;   // ±4 g aralığı
const float ACS_MV_PER_A = 66.0;      // ACS712 30A versiyonu

float acsZeroMv = -1;                 // 'z' ile ölçülür
int i2cErrors = 0;

// ---------------- MPU6050 (kütüphanesiz, klon kartlarla da çalışır) ----------------
bool mpuWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool mpuRead(uint8_t reg, uint8_t *buf, int n) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)MPU_ADDR, n) != n) return false;
  for (int i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

bool mpuInit() {
  bool ok = true;
  ok &= mpuWrite(0x6B, 0x00);  // uyandır
  delay(50);
  ok &= mpuWrite(0x1C, 0x08);  // ivme ±4 g
  ok &= mpuWrite(0x1A, 0x01);  // dijital filtre ~184 Hz (titreşimi kesmesin)
  return ok;
}

bool readAccel(float &ax, float &ay, float &az) {
  uint8_t b[6];
  if (!mpuRead(0x3B, b, 6)) { i2cErrors++; return false; }
  ax = (int16_t)(b[0] << 8 | b[1]) / ACC_LSB_PER_G;
  ay = (int16_t)(b[2] << 8 | b[3]) / ACC_LSB_PER_G;
  az = (int16_t)(b[4] << 8 | b[5]) / ACC_LSB_PER_G;
  return true;
}

void i2cRecover() {
  Wire.end();
  delay(10);
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(100000);
  mpuInit();
}

// 500 Hz'de 500 örnek -> ortalamadan sapmanın RMS'i (g)
float measureVibration(int &errors) {
  const int N = 500;
  static float x[N], y[N], z[N];
  int n = 0;
  errors = 0;
  uint32_t t = micros();
  for (int i = 0; i < N; i++) {
    while ((uint32_t)(micros() - t) < 2000) {}
    t += 2000;
    float ax, ay, az;
    if (readAccel(ax, ay, az)) { x[n] = ax; y[n] = ay; z[n] = az; n++; }
    else if (++errors >= 5) { i2cRecover(); }
  }
  if (n < N / 2) return NAN;
  double mx = 0, my = 0, mz = 0;
  for (int i = 0; i < n; i++) { mx += x[i]; my += y[i]; mz += z[i]; }
  mx /= n; my /= n; mz /= n;
  double s = 0;
  for (int i = 0; i < n; i++) {
    double dx = x[i] - mx, dy = y[i] - my, dz = z[i] - mz;
    s += dx * dx + dy * dy + dz * dz;
  }
  return sqrt(s / n);
}

// ---------------- Fan (L9110) ----------------
void fan(int percent, bool forward = true) {
  int duty = constrain(percent, 0, 100) * 255 / 100;
  analogWrite(PIN_INA, forward ? duty : 0);
  analogWrite(PIN_INB, forward ? 0 : duty);
}

// Yumuşak kalkış: kalkış akımını düşürür, beslemenin çökmesini önler
void fanSoftStart(int target, bool forward = true) {
  for (int p = 0; p <= target; p += 5) { fan(p, forward); delay(30); }
  fan(target, forward);
}

// ---------------- ACS712 ----------------
float readAcsMv() {
  uint32_t sum = 0;
  const int N = 1000;
  for (int i = 0; i < N; i++) sum += analogReadMilliVolts(PIN_ACS);
  return (float)sum / N;
}

float readCurrentMa() {
  if (acsZeroMv < 0) return NAN;
  return (readAcsMv() - acsZeroMv) / ACS_MV_PER_A * 1000.0;
}

// ---------------- Testler ----------------
void testScan() {
  Serial.println("\n[I2C taraması]");
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  Cihaz bulundu: 0x%02X", a);
      if (a == 0x68 || a == 0x69) Serial.print("  (MPU6050)");
      if (a >= 0x48 && a <= 0x4B) Serial.print("  (ADS1115)");
      Serial.println();
      found++;
    }
  }
  Serial.println(found ? "  Tamam." : "  HİÇ CİHAZ YOK: SDA=21, SCL=22, VCC, GND bağlantılarını kontrol et.");
}

void testMpu() {
  Serial.println("\n[MPU6050 testi]");
  uint8_t who = 0;
  if (!mpuRead(0x75, &who, 1)) {
    Serial.println("  OKUNAMADI: Önce 's' ile I2C taramasını dene.");
    return;
  }
  Serial.printf("  WHO_AM_I = 0x%02X %s\n", who,
                who == 0x68 ? "(orijinal MPU6050)" : "(klon/benzer çip, ham okuma yine çalışır)");
  mpuInit();
  for (int i = 0; i < 5; i++) {
    float ax, ay, az;
    if (readAccel(ax, ay, az)) {
      float mag = sqrt(ax * ax + ay * ay + az * az);
      Serial.printf("  X=%+.3f  Y=%+.3f  Z=%+.3f  |a|=%.3f g\n", ax, ay, az, mag);
    } else {
      Serial.println("  Okuma hatası");
    }
    delay(300);
  }
  Serial.println("  Beklenen: Kart düz dururken Z ≈ +1.00, X ve Y ≈ 0, |a| ≈ 1.00 (±0.05).");
  Serial.println("  Kartı ters çevirip tekrar 'm' bas: Z ≈ -1.00 olmalı.");
}

void testVibration() {
  int err;
  float rms = measureVibration(err);
  if (isnan(rms)) Serial.println("\n[Titreşim] Ölçülemedi (çok fazla I2C hatası).");
  else Serial.printf("\n[Titreşim] RMS = %.4f g   (I2C hata: %d)\n", rms, err);
}

void testFan() {
  Serial.println("\n[Fan testi]");
  const int steps[] = {40, 70, 100};
  for (int p : steps) {
    Serial.printf("  İleri %%%d ...\n", p);
    if (p == steps[0]) fanSoftStart(p, true); else fan(p, true);
    delay(3000);
  }
  Serial.println("  Dur");
  fan(0);
  delay(2000);
  Serial.println("  Geri %70 ...");
  fanSoftStart(70, false);
  delay(3000);
  fan(0);
  Serial.println("  Bitti. Hız kademeli artmalı ve geride yön değişmeli.");
  Serial.println("  %40'ta dönmüyorsa sorun değil; küçük motorlar düşük PWM'de kalkamaz.");
}

void testAcsZero() {
  fan(0);
  delay(500);
  acsZeroMv = readAcsMv();
  Serial.printf("\n[Akım sıfır noktası] %.1f mV  (beklenen ≈ 2500 mV, 2300-2700 arası normal)\n", acsZeroMv);
}

void testAcs() {
  if (acsZeroMv < 0) { Serial.println("\n[Akım] Önce fan kapalıyken 'z' bas."); return; }
  float mv = readAcsMv();
  Serial.printf("\n[Akım] OUT = %.1f mV, fark = %+.1f mV, tahmini akım = %+.0f mA\n",
                mv, mv - acsZeroMv, (mv - acsZeroMv) / ACS_MV_PER_A * 1000.0);
  Serial.println("  Not: ADS1115 gelene kadar bu ölçüm kabadır (±50 mA oynayabilir).");
}

void testContinuous() {
  Serial.println("\n[Sürekli mod] Durdurmak için herhangi bir tuşa bas.");
  while (Serial.available()) Serial.read();
  while (!Serial.available()) {
    int err;
    float rms = measureVibration(err);
    float ma = readCurrentMa();
    Serial.printf("  vib=%.4f g   akım=%s   I2C hata=%d\n", rms,
                  isnan(ma) ? "('z' basılmadı)" : String(ma, 0).c_str(), err);
  }
  while (Serial.available()) Serial.read();
}

void testLed() {
  Serial.println("\n[LED testi] 3 kez yanıp sönecek.");
  for (int i = 0; i < 3; i++) {
    digitalWrite(PIN_LED, HIGH); digitalWrite(PIN_LED_ONBOARD, HIGH); delay(300);
    digitalWrite(PIN_LED, LOW);  digitalWrite(PIN_LED_ONBOARD, LOW);  delay(300);
  }
}

void printMenu() {
  Serial.println("\n===== BİLEŞEN TESTİ =====");
  Serial.println(" s: I2C tarama   m: MPU duruş   v: titreşim   c: sürekli");
  Serial.println(" f: fan testi    1: fan aç      0: fan kapat");
  Serial.println(" z: akım sıfır   a: akım ölç    l: LED");
}

void setup() {
  // Röleler kullanılmıyor: açılışta kapalı tut (tıklamasınlar, akım çekmesinler)
  for (int r : RELAY_PINS) { pinMode(r, OUTPUT); digitalWrite(r, LOW); }
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_LED_ONBOARD, OUTPUT);
  fan(0);
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(100000);
  mpuInit();
  printMenu();
}

void loop() {
  if (!Serial.available()) return;
  char c = Serial.read();
  switch (c) {
    case 's': testScan(); break;
    case 'm': testMpu(); break;
    case 'v': testVibration(); break;
    case 'f': testFan(); break;
    case '1': fanSoftStart(70); Serial.println("\nFan %70 ileri."); break;
    case '0': fan(0);  Serial.println("\nFan durdu."); break;
    case 'z': testAcsZero(); break;
    case 'a': testAcs(); break;
    case 'c': testContinuous(); break;
    case 'l': testLed(); break;
    case '\n': case '\r': return;
    default: printMenu(); return;
  }
}
