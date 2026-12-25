#pragma once

// Röle pinlerini çıkış yapar ve bütün röleleri kapatır.
// Pin ayarı başarısız olamadığı için her zaman true döner.
bool relaysBegin();

// Bütün röleleri kapatır (pinleri LOW yapar).
void relaysOff();
