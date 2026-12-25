# 07. İzleme Servisleri: `src/Iot26.Server/Monitoring/`

Belirli aralıklarla kendiliğinden çalışan iki arka plan servisi vardır:

- `OfflineMonitor.cs`: sessiz kalan cihazları çevrimdışı yapar.
- `RetentionWorker.cs`: saklama süresinden eski telemetriyi siler.

İkisi de aynı yapıdadır: bir `PeriodicTimer` ile bekler, her turda tek bir işlev çağırır, o işlevin hatasını loglayıp bir sonraki tura geçer. Zamanlayıcı `TimeProvider` ile oluşturulur. Tek bir turun işlevi `public` bırakıldı; testler zamanlayıcıyı beklemeden bu işlevi doğrudan çağırır.


## `OfflineMonitor`

**Ne zaman çalışır:** İki saniyede bir (`CheckInterval`).

**`CheckOnceAsync`:**
```csharp
long nowMs = timeProvider.GetUtcNow().ToUnixTimeMilliseconds();
long silentBeforeMs = nowMs - options.Value.OfflineAfterSeconds * 1000L;
return statusTracker.MarkSilentDevicesOfflineAsync(silentBeforeMs, cancellationToken);
```
`OfflineAfterSeconds` varsayılan olarak 10'dur (`MonitorOptions`). Son mesajı bundan eski olan çevrimiçi cihazlar çevrimdışı yapılır. İşin geri kalanını `DeviceStatusTracker.MarkSilentDevicesOfflineAsync` yapar (bkz. 04-MESAJ-ISLEME.md).

**Tespit süresi:** Cihaz sustuktan sonra en az 10, en fazla yaklaşık 12 saniye içinde (10 saniyelik sınır ve iki saniyelik denetim aralığı) çevrimdışı sayılır.

**Neden var:** Cihaz koptuğunda broker son vasiyet mesajını yayınlar, ama bunu ancak cihazın canlılık süresi dolunca fark eder. Ayrıca cihaz bağlantıyı düzgün kapatıp susarsa son vasiyet mesajı hiç gönderilmez. Bu servis iki durum için de yedektir. Simülatörün `dropout` senaryosu tam olarak ikinci durumu üretir.

**`MonitorOptions.OfflineAfterSeconds` aralığı:** 3 ile 3600 arası (`[Range(3, 3600)]`). Alt sınır 3 seçildi; denetim iki saniyede bir çalıştığı için daha kısa bir süre anlamsızdır.


## `RetentionWorker`

**Ne zaman çalışır:** Uygulama açılınca bir kez, sonra saatte bir (`CleanupInterval`). İlk temizlik açılışta yapılır; uygulama uzun süre kapalı kaldıysa eski veri bir saat beklemeden silinir. Bunun için döngü `do { ... } while (await timer.WaitForNextTickAsync(...))` biçiminde yazıldı.

**`CleanupOnceAsync`:**
```csharp
DateTimeOffset cutoff = timeProvider.GetUtcNow().AddDays(-options.Value.RetentionDays);
int deletedRows = await telemetry.DeleteOlderThanAsync(cutoff.ToUnixTimeMilliseconds(), cancellationToken);
```
Silinen satır sayısını ve sınır zamanını bilgi logu olarak yazar. Alarmlar ve komutlar silinmez.

**Silme hangi zamana göre yapılır:** `telemetry.ts` sütununa göre, yani ölçümün cihaz zamanına göre. Cihazın saati yanlışsa ölçüm erken ya da geç silinebilir. 2020'den eski zaman damgaları zaten alış zamanıyla değiştirildiği için 1970 tarihli bir ölçüm kaydedilmez.


## İncelerken bakılacaklar

- `OfflineMonitor`, sunucunun ya da broker'ın kapalı kaldığı süreyi cihazın sessizliği sayıyor. Sunucu yeniden açılınca çalışan cihazlar ilk ölçüm gelene kadar birkaç saniye "Çevrimdışı" görünüyor. Kalıcı bir kayıt oluşmuyor. Ayrıntı 13-ACIK-KONULAR.md içinde.
- Bilgisayar uykudayken de zaman ilerler. Uykudan dönünce son mesajı uykudan önce kalan bütün cihazlar, yeni bir ölçüm gelene kadar çevrimdışı sayılır.
