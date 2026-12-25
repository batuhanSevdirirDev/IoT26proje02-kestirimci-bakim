#pragma once

// Fan ile MPU'yu birlikte sınayan test. Amaç, iki kart aynı yüzeye sabitlendiğinde fanın
// titreşiminin sensöre ulaşıp ulaşmadığını görmektir.
//
// Test sırası:
//   1. MPU bağlantısı ve ayarlar: mpuConfigure çağrılır; çip ailesi ve ayarlar yazılır.
//   2. Fan kapalı: titreşim ölçülür. Bu değer karşılaştırmanın temelidir.
//   3. Fan ileri %40: fan duruştan kalktığı için yumuşak kalkışla açılır.
//   4. Fan ileri %70.
//   5. Fan ileri %100.
//   6. Fan yeniden kapalı: titreşimin başlangıç düzeyine döndüğü denetlenir.
// Her kademede önce titreşimin oturması beklenir, sonra 50 ham ivme örneği ve beş tane
// 1 saniyelik titreşim ölçümü yazdırılır. En sonda her kademe 2. adımdaki değerle karşılaştırılır.
//
// MPU ayarlanamazsa fan hiç çalıştırılmaz ve false döner. Test başarıyla biterse true döner;
// o durumda ana döngüde printFanVibrationMonitorLine çağrılabilir.
// relaysBegin, fanBegin ve i2cBegin bu işlevden önce çağrılmış olmalıdır.
bool runFanVibrationTest();

// Fan kapalıyken 1 saniye boyunca titreşimi ölçer ve tek satır yazdırır.
void printFanVibrationMonitorLine();
