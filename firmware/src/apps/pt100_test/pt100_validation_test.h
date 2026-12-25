#pragma once

// MAX31865 ve PT100 doğrulama testi. Hiçbir adımda tuş beklemez.
//   1. SPI: çipe iki değer yazılıp geri okunur. Çip bulunana kadar yarım saniyede bir denenir.
//   2. Arıza denetimi: çip PT100 bağlantısını kendisi denetler.
//   3. Ham örnekler: ölçülen orandan modülün referans direnci (430 ya da 4300 ohm) bulunur.
//   4. Oda sıcaklığı: 30 ölçümün ortalaması ve oynaması.
//   5. Isıtma: prob elle tutulurken sıcaklığın arttığı denetlenir.
// Sıcaklık hesaplanabiliyorsa true döner; o durumda ana döngüde printPt100MonitorLine çağrılır.
// max31865Begin bu işlevden önce çağrılmış olmalıdır.
bool runPt100ValidationTest();

// Bir ölçüm yapar ve sıcaklığı ya da arızayı tek satırda yazdırır.
void printPt100MonitorLine();
