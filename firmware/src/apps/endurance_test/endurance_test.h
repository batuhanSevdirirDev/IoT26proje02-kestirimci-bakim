#pragma once

// Uzun süreli test. Ürünün kalibrasyon ve alarm kurallarının gerçek sensörlerle, uzun sürede
// doğru çalıştığını gösterir. Ürünle aynı kodu kullanır: eşik lib/device_logic içindeki
// calibrateChannel ile, alarm kararı ThresholdDetector ile verilir.
//
// Test sırası (süreler include/config.h içindeki ENDURANCE_ ayarlarıyla değişir):
//   1. MPU bağlantısı ve ayarlar.
//   2. PT100 bağlantısı. Okunamıyorsa test durur.
//   3. Akım sensörünün sıfır noktası: fan kapalıyken ölçülür.
//   4. Başlangıç sıcaklığı: fan 5 dakika kapalı.
//   5. Isınma: fan %70'te 3 dakika çalışır. Akım okumasının açılıştan sonraki kayması ve fanın
//      ısınması bu sürede oturur.
//   6. Kalibrasyon: fan %70'te 10 geçerli pencere toplanır. Eşikler ürünle aynı kuralla hesaplanır:
//      titreşim μ+3σ; akım μ + (3σ ile 50 mA'den büyüğü).
//   7. Normal çalışma: fan %70'te 30 dakika. Bu sürede hiç alarm çıkmamalıdır.
//   8. Anomali denemeleri: 5 kez fan 30 saniye %100'e çıkar, sonra 60 saniye %70'e döner.
//      Her denemede iki kanalın alarmı da çalmalı ve fan normale dönünce kapanmalıdır.
//   9. Sürekli yüksek güç: fan 10 dakika %100'de. Isınma ve akımın değişimi izlenir.
//  10. Soğuma: fan 10 dakika kapalı.
// Sıcaklığı ayrı bir görev saniyede bir okur (temperature_monitor.h).
// Her pencere 1 saniyedir: 500 ivme örneği ve 1000 akım örneği (2 ms'de bir ivme, iki akım).
// Her saniye bir VERI satırı, her dakika bir ÖZET satırı yazılır. En sonda bütün denetimler sıralanır.
//
// relaysBegin, fanBegin, i2cBegin, currentSensorBegin ve max31865Begin bu işlevden önce çağrılmış olmalıdır.
// Test bitince ya da durunca fan kapatılır.
void runEnduranceTest();
