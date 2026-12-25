#!/bin/sh
# .env dosyasındaki kullanıcı adları ve şifrelerle mosquitto/config/passwd dosyasını üretir.
# mosquitto_passwd programı Docker konteynerinin içinde çalışır; bilgisayara Mosquitto kurmak gerekmez.
# Kullanım (depo kök klasöründen ya da herhangi bir yerden):  sh scripts/make_passwd.sh
set -eu

# Betik nereden çağrılırsa çağrılsın depo kök klasörüne geçilir.
cd "$(dirname "$0")/.."

if [ ! -f .env ]; then
  echo "HATA: .env dosyası bulunamadı. Önce 'cp .env.example .env' çalıştırıp şifreleri değiştirin." >&2
  exit 1
fi

# .env içindeki "AD=değer" satırının değer kısmını yazar. Windows satır sonundaki \r karakteri atılır.
read_env() {
  grep -E "^$1=" .env | tail -n 1 | cut -d '=' -f 2- | tr -d '\r'
}

BACKEND_USER=$(read_env Mqtt__Username)
BACKEND_PASS=$(read_env Mqtt__Password)
ESP32_USER=$(read_env MQTT_ESP32_USER)
ESP32_PASS=$(read_env MQTT_ESP32_PASS)

if [ -z "$BACKEND_USER" ] || [ -z "$BACKEND_PASS" ] || [ -z "$ESP32_USER" ] || [ -z "$ESP32_PASS" ]; then
  echo "HATA: .env içinde Mqtt__Username, Mqtt__Password, MQTT_ESP32_USER ve MQTT_ESP32_PASS dolu olmalı." >&2
  exit 1
fi

if [ "$BACKEND_PASS" = "change-me" ] || [ "$ESP32_PASS" = "change-me" ]; then
  echo "UYARI: .env içindeki şifrelerden biri hâlâ 'change-me'. Gerçek kullanımdan önce değiştirin." >&2
fi

# Şifreler komut satırına yazılmaz, ortam değişkeniyle konteynere aktarılır.
# Böylece makinedeki işlem listesinde görünmezler.
export BACKEND_USER BACKEND_PASS ESP32_USER ESP32_PASS

docker run --rm \
  -e BACKEND_USER -e BACKEND_PASS -e ESP32_USER -e ESP32_PASS \
  -v "$(pwd)/mosquitto/config:/mosquitto/config" \
  eclipse-mosquitto:2 \
  sh -c 'rm -f /mosquitto/config/passwd \
    && mosquitto_passwd -b -c /mosquitto/config/passwd "$BACKEND_USER" "$BACKEND_PASS" \
    && mosquitto_passwd -b /mosquitto/config/passwd "$ESP32_USER" "$ESP32_PASS" \
    && chown mosquitto:mosquitto /mosquitto/config/passwd \
    && chmod 0700 /mosquitto/config/passwd'

echo "mosquitto/config/passwd üretildi. Kullanıcılar: $BACKEND_USER, $ESP32_USER"
