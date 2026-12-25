#pragma once

// PT100 teşhis testi. Fan NOISE_TEST_LEVELS_PERCENT kademelerinde çalışırken:
//   1. Çipe değer yazılıp iki kez geri okunur (1 MHz ve 100 kHz). Bozulan yazma ve okuma sayılır.
//   2. max31865Read ile aynı sırayla sıcaklık okunur; her okumada çipin ayarları da geri okunur.
// Bozuk okumalar SPI, çipin sıfırlanması ve prob girişi olarak üç gruba ayrılır.
// max31865Begin ve fanBegin önce çağrılmış olmalıdır. Test bitince fan kapatılır.
void runNoiseTest();
