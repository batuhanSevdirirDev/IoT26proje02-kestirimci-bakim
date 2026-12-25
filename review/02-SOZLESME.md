# 02. Sözleşme: `Iot26.Contracts`

Bu proje, sunucu ile simülatörün ortak kullandığı tek koddur. MQTT konu adlarını ve JSON mesaj tiplerini tanımlar. ESP32 ile paylaşılan mesaj biçimi tek bir yerde durur; sunucu ve simülatör konu adlarını ve alan adlarını kendileri yazmaz, buradan alır.

Üç dosya vardır: `Topics.cs`, `Payloads.cs`, `Json.cs`. Hiçbir NuGet paketine bağımlı değildir.


## `Topics.cs`

**`MessageKind` (enum):** Konunun son seviyesindeki mesaj türü: `Telemetry`, `Alarm`, `Status`, `Calib`, `Command`.

**`Topics` sınıfının sabitleri:**
- `Root = "iot26/p02"`: bütün konuların kökü.
- `ServerStatus = "iot26/p02/_server/status"`: sunucunun kendi durumunu yayınladığı konu. `_server` alt çizgi içerdiği için geçerli bir cihaz kimliği değildir, hiçbir cihazla karışmaz.
- `ServerSubscriptions`: sunucunun abone olduğu dört filtre (`+/telemetry`, `+/alarm`, `+/status`, `+/calib`).

**`IsValidDeviceId(deviceId)`:** Cihaz kimliğini şu düzenli ifadeyle denetler:
```csharp
new Regex("^[a-z0-9-]{3,32}\\z", RegexOptions.CultureInvariant);
```
Şartnamedeki ifade `$` ile bitiyordu. Burada `\z` kullanıldı, çünkü `$` metnin sonunda bir satır sonu karakterine izin verir; `"esp32-01\n"` geçerli sayılırdı. `TopicTests.IsValidDeviceId_RejectsTrailingNewline` testi bunu denetler.

**`Build(deviceId, kind)`:** Konu metnini üretir. Örnek: `Build("esp32-01", MessageKind.Command)` sonucu `iot26/p02/esp32-01/cmd`. Kimlik geçersizse `ArgumentException` fırlatır.

**`TryParse(topic, out deviceId, out kind)`:** Konuyu `/` karakterinden böler ve şunları denetler:
1. Tam olarak dört parça var mı?
2. İlk iki parça `iot26` ve `p02` mi?
3. Üçüncü parça geçerli bir cihaz kimliği mi?
4. Dördüncü parça tanınan bir tür mü (`telemetry`, `alarm`, `status`, `calib`, `cmd`)?

Hepsi sağlanırsa `true` döner. Herhangi biri sağlanmazsa `false` döner ve `deviceId` boş kalır. Hiçbir durumda istisna fırlatmaz.

**`KindToSuffix` ve `TrySuffixToKind`:** Enum değeri ile konu sonundaki metin arasında iki yönlü çeviri.


## `Payloads.cs`

JSON mesajlarının C# karşılıkları. Hepsi `record` tipidir ve özellikleri `init` ile yalnızca oluşturulurken atanabilir.

**Cihazdan gelen mesajlardaki alanlar bilerek boş bırakılabilir (`double?`, `string?`) tanımlandı.** Alan `double` olsaydı, JSON'da eksik olan bir alan sessizce `0` değerini alırdı ve sıcaklığı 0 °C olan bir ölçüm gibi kaydedilirdi. Boş bırakılabilir olunca eksik alan `null` kalır ve `PayloadValidator` bunu görüp mesajı reddeder.

- **`TelemetryPayload`:** `Seq`, `Ts`, `VibRmsG`, `CurrentMa`, `TempC`, `Pwm`, `State`, `SensorFaults`. Son alan (JSON'da `sensor_faults`), o ölçümde geçerli değer veremeyen sensörlerin adlarını taşır. Listedeki sensörün değer alanı mesajda bulunmaz; `PayloadValidator` yalnızca bu durumda eksik değeri kabul eder. Arıza yoksa alan gönderilmez.
- **`AlarmPayload`:** `Ts`, `Type`, `Event`, `Value`, `Threshold`.
- **`CalibPayload`:** `Ts` ve üç kanal: `Vib`, `Current`, `Temp`. Her kanal bir `CalibChannel` nesnesidir (`Mean`, `Std`, `Threshold`). Sıcaklık için yalnızca eşik gönderilir.
- **`CommandPayload`:** Sunucudan cihaza giden komut. `Id` ve `Cmd` alanları `required` işaretlidir; simülatör eksik alanlı bir komutu okumaya çalışırsa JSON okuyucu hata verir. `Params` bir `IReadOnlyDictionary<string, double>`; parametresiz komutta JSON'a hiç yazılmaz.

**Sabit değer sınıfları:** Kodun hiçbir yerinde `"vibration"` gibi metinler elle yazılmaz, bu sabitler kullanılır.
- `TelemetryStates`: `calibrating`, `normal`, `warning`, `alarm` ve hepsini içeren `All` kümesi.
- `AlarmTypes`: `vibration`, `current`, `temperature` ve hepsini içeren `All` kümesi.
- `SensorNames`: `vibration`, `current`, `temperature`. `sensor_faults` listesinde kullanılır; o sensörün alarm türüyle aynı addır.
- `AlarmEvents`: `start`, `end`.
- `StatusValues`: `online`, `offline`.
- `CommandNames`: `calibrate`, `set_threshold`, `set_pwm`.


## `Json.cs`

`Json.Options`: MQTT mesajlarını JSON'a çevirirken ve JSON'dan okurken kullanılan ortak ayarlar.

- `PropertyNamingPolicy = JsonNamingPolicy.SnakeCaseLower`: C# tarafındaki `VibRmsG` özelliği JSON'da `vib_rms_g` olarak yazılır ve okunur. Bu yüzden `Payloads.cs` içinde alan adı eşlemesi elle yazılmadı.
- `DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull`: değeri olmayan alanlar JSON'a yazılmaz.
- `NumberHandling = JsonNumberHandling.Strict`: tırnak içindeki sayılar (`"31.6"`) kabul edilmez. Yanlış tipteki alan JSON okuyucunun hata vermesine, dolayısıyla mesajın reddedilmesine yol açar.
- `MakeReadOnly(populateMissingResolver: true)`: ayarlar oluşturulduktan sonra değiştirilemez hâle gelir. Programın bir yerinde yanlışlıkla değiştirilmesi böylece engellenir.

Not: REST API yanıtları bu ayarı değil, `Program.cs` içinde `ConfigureHttpJsonOptions` ile verilen ayrı bir ayarı kullanır. İkisi de snake_case yazar. Farkı, API yanıtlarında boş alanların `null` olarak yazılmasıdır (örneğin süren bir alarmda `"ended_at": null`).


## İncelerken bakılacaklar

- Konu biçimini değiştirmek ESP32 firmware'ini de değiştirmeyi gerektirir. Bu dosyalardaki sabitler şartnamenin MQTT sözleşmesiyle birebir aynı olmalı.
- `TryParse` dört seviyeden fazla ya da az parçalı konuları reddeder. Joker karakterli (`+`) bir konu da cihaz kimliği denetiminden geçemediği için reddedilir.
