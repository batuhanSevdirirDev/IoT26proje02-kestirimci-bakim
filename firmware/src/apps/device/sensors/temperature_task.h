#pragma once

#include "sensor_types.h"

// Sıcaklık görevi. Saniyede bir sıcaklık kaynağını okur ve son değeri saklar.
// Ayrı bir görevdir, çünkü gerçek sıcaklık sensörünün kütüphanesi her okumada onlarca ms
// bekleyebilir; bu bekleme örnekleme görevinin içinde olsaydı 2 ms'lik ritim bozulurdu.
// Okunan değer -50 ile 250 °C arasında değilse OutOfRange sayılır.

// Görevi başlatır. Görev oluşturulamazsa false döner.
bool temperatureTaskStart();

// Son okunan sıcaklık. Henüz okuma yapılmadıysa durumu NotStarted'dır.
// Birden fazla görevden çağrılabilir.
SensorReading latestTemperatureReading();
