#pragma once

#include <stddef.h>
#include <stdint.h>

// Kalibrasyonun hesabı. Sunucu tarafındaki simülatörün FinishCalibrationAsync işleviyle aynıdır:
// eşik = ortalama + sigmaMultiplier × standart sapma. Eşik, yuvarlanmamış ortalama ve standart
// sapmadan hesaplanır; sonra üç değer de ayrı ayrı yuvarlanır.

// Bir kanalın kalibrasyon sonucu. Değerler yuvarlanmış hâliyle saklanır; eşik denetimi de
// yuvarlanmış eşikle yapılır. Sunucuya giden eşik böylece cihazın kullandığı eşiğin tam aynısıdır.
struct ChannelCalibration {
  double mean;
  double standardDeviation;
  double threshold;
};

// Titreşim ve akım kanallarının birlikte kalibrasyonu. Sıcaklık kalibre edilmez; sıcaklık eşiği
// ayrı tutulur.
struct CalibrationSet {
  ChannelCalibration vibration;
  ChannelCalibration current;
  // Kalibrasyonun yapıldığı fan gücü (yüzde). Fanın hızı değişince akım eşiği eski hıza göre kalır.
  uint8_t pwmPercent;
};

// Sonuçtaki değerlerin ondalık basamak sayıları.
struct CalibrationRounding {
  int meanDecimals;
  int standardDeviationDecimals;
  int thresholdDecimals;
};

// values dizisindeki count değerin ortalamasını ve standart sapmasını hesaplar. Standart sapma
// nüfus formülüyle bulunur: farkların karesinin ortalamasının karekökü, yani n'e bölünür, n-1'e değil.
// count 0 ise ikisi de 0 olur.
void meanAndStandardDeviation(const double* values, size_t count, double& mean,
                              double& standardDeviation);

// Eşiğin ortalamadan en az ne kadar yukarıda olacağı. İkisi de verilirse büyük olan geçerlidir.
struct MinimumMargin {
  // Kanalın biriminde sabit pay (örneğin 50 mA).
  double absolute;
  // Ortalamanın oranı olarak pay (0,10 = %10).
  double ratioOfMean;
};

// Verilen ortalama için geçerli olan en küçük pay, kanalın biriminde.
double effectiveMinimumMargin(const MinimumMargin& margin, double mean);

// Bir kanalın kalibrasyonunu hesaplar. Eşik en az ortalama + en küçük pay olur; böylece çok küçük
// bir standart sapma eşiği ortalamaya yapıştırmaz. Sahte veriyle çalışan hedeflerde iki pay da
// 0'dır ve sonuç simülatörle aynı çıkar.
ChannelCalibration calibrateChannel(const double* values, size_t count, double sigmaMultiplier,
                                    const MinimumMargin& minimumMargin,
                                    const CalibrationRounding& rounding);
