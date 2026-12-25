@echo off
rem Mosquitto'yu ve sunucuyu ayrı pencerelerde açar, sunucu hazır olunca paneli tarayıcıda gösterir.
rem Durdurmak için açılan pencerelerde Ctrl+C'ye basın ya da pencereleri kapatın.
chcp 65001 >nul
cd /d "%~dp0"

netstat -ano | findstr "LISTENING" | findstr ":1883 " >nul
if errorlevel 1 (
  start "Mosquitto" cmd /k ""C:\Program Files\mosquitto\mosquitto.exe" -c mosquitto/config/mosquitto.local.conf -v"
) else (
  echo Mosquitto zaten açık ya da 1883 portunu başka bir program kullanıyor.
)

netstat -ano | findstr "LISTENING" | findstr ":8080 " >nul
if errorlevel 1 (
  start "Sunucu" cmd /k dotnet run --project src/Iot26.Server -- --urls http://0.0.0.0:8080
) else (
  echo Sunucu zaten açık ya da 8080 portunu başka bir program kullanıyor.
)

echo Sunucunun hazır olması bekleniyor...
for /l %%i in (1,1,60) do (
  curl -s -m 1 http://localhost:8080/api/health 2>nul | findstr "mqtt_connected.:true" >nul && goto ready
  ping -n 2 127.0.0.1 >nul
)
echo Sunucu bir dakikada hazır olmadı. Sunucu ve Mosquitto pencerelerindeki hataya bakın.
pause
exit /b 1

:ready
start "" "http://localhost:8080/?device=esp32-01"
