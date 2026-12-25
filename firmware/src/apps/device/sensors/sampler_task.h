#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <stdint.h>

// Örnekleme görevi. Her 2 ms'de bir uyanır, titreşim ve akım kaynaklarına bir örnek aldırır.
// 500 uyanışta bir, yani her saniye pencereyi kapatır: titreşim ve akımın pencere sonucunu, son
// okunan sıcaklığı, pencerenin bitiş anını ve fanın o anki gücünü bir Measurement yapısında
// toplar ve measurementQueue kuyruğuna koyar. Kuyruk doluysa ölçüm atılır ve sayaç artar.
// Görev ayrıdır, çünkü ölçüm ritmi ağ işlerinden ve JSON üretiminden etkilenmemelidir.

// Görevi başlatır. Görev oluşturulamazsa false döner.
bool samplerTaskStart(QueueHandle_t measurementQueue);

// Durum satırında yazılan sayaçlar. Açılıştan beri toplamdır.
uint32_t samplerDroppedMeasurementCount();
uint32_t samplerLateTickCount();
// Art arda iki uyanış arasında görülen en uzun süre (µs). Okununca sıfırlanır.
uint32_t samplerTakeLongestTickIntervalUs();
