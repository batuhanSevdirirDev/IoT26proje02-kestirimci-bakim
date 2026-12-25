#pragma once

// PWM ve akım örnekleme deneyi.
//
// Soru: Akım, fanın PWM'iyle aynı saate bağlı olarak örneklenince ortalaması yanlış mı çıkıyor?
// Bu deney, ürünün PWM frekansının 1000 Hz'ten 1050 Hz'e alınma kararının dayanağıdır. Deneyin
// 1. bloğu çekirdeğin varsayılanı olan 1000 Hz'i bilerek kullanır.
// 1000 Hz'te periyot 1000 µs'dir. Ürün akımı her 2000 µs'de, yani tam iki PWM
// periyodunda bir örnekler. İkisi de aynı kristalden saydığı için örnekler her seferinde PWM'in
// hemen hemen aynı anına düşebilir. Bu durumda ortalama gerçek ortalama akımı değil, o andaki
// akımı verir.
//
// Her fan kademesinde üç yöntem aynı çalıştırma içinde, sırayla ve birkaç kez kullanılır:
//   A: eşzamanlı (ürünle aynı): her 2000 µs'de art arda iki örnek.
//   B: rastgele kaydırmalı: A ile aynı, ama her adımda örneklerden önce 0-999 µs rastgele bekleme.
//      Örnekler PWM periyodunun her anına eşit sıklıkta düşer.
//   C: serbest (referans): 1 saniye boyunca beklemeden art arda örnek. Bir örnek yaklaşık 190 µs
//      sürdüğü için örnekler PWM'e bağlı değildir.
//   D: açık kısımda: faz taramasından PWM'in açık kısmının ortası bulunur, her adımda tek örnek o
//      anda alınır. Bu, açık kısım akımını verir; ortalama = açık kısım akımı × doluluk.
//   E: uyumsuz frekans: PWM 1050 Hz'e alınır, örnekleme A ile aynıdır. 2000 / 952,4 = 2,10
//      olduğu için faz her adımda periyodun onda biri kadar ilerler ve pencerede periyodun 10
//      noktası eşit sayıda örneklenir.
// Her kademe iki bloktur: 1. blok varsayılan frekansta (faz taraması, A-B-C-D, ikinci tarama),
// 2. blok 1050 Hz'te (E ve aynı frekansta C). E, D'nin tekrarları arasına konmaz: frekans
// değiştirmek PWM zamanlayıcısını yeniden ayarlar ve D'nin bulduğu fazı bozar.
// A, D, E ve faz taraması her blokta bir kez kurulan tek bir 2 ms'lik zaman çizelgesine bağlıdır.
// Faz taraması: tek örnek, her adımın başından 0, 100, ..., 900 µs sonra alınır. PWM'in açık ve
// kapalı olduğu anlar akımda doğrudan görünür. Tarama tekrarlardan önce (D'nin kullanacağı anı
// bulmak için) ve sonra (fazın kayıp kaymadığını görmek için) yapılır.
//
// fanBegin ve currentSensorBegin bu işlevden önce çağrılmış olmalıdır. Deney bitince fan kapanır.
void runPwmSamplingExperiment();
