# .env dosyasındaki kullanıcı adları ve şifrelerle mosquitto\config\passwd dosyasını üretir.
# Docker kuruluysa mosquitto_passwd programı Docker konteynerinin içinde çalışır.
# Docker yoksa bilgisayara kurulu Mosquitto'nun mosquitto_passwd.exe programı kullanılır.
# Kullanım:  powershell -ExecutionPolicy Bypass -File scripts\make_passwd.ps1

$ErrorActionPreference = 'Stop'

# Betik nereden çağrılırsa çağrılsın depo kök klasörü kullanılır.
$repoRoot = Split-Path -Parent $PSScriptRoot
$envFile = Join-Path $repoRoot '.env'
$configDir = Join-Path $repoRoot 'mosquitto\config'
$passwdFile = Join-Path $configDir 'passwd'

if (-not (Test-Path $envFile)) {
    Write-Error ".env dosyası bulunamadı. Önce '.env.example' dosyasını '.env' adıyla kopyalayıp şifreleri değiştirin."
}

# .env içindeki "AD=değer" satırının değer kısmını döndürür. Aynı ad birden fazla varsa sonuncusu geçerlidir.
function Read-EnvValue([string]$name) {
    $value = $null
    foreach ($line in Get-Content -Path $envFile -Encoding UTF8) {
        if ($line -match "^$([regex]::Escape($name))=(.*)$") {
            $value = $Matches[1].Trim()
        }
    }
    return $value
}

$backendUser = Read-EnvValue 'Mqtt__Username'
$backendPass = Read-EnvValue 'Mqtt__Password'
$esp32User = Read-EnvValue 'MQTT_ESP32_USER'
$esp32Pass = Read-EnvValue 'MQTT_ESP32_PASS'

foreach ($pair in @(@('Mqtt__Username', $backendUser), @('Mqtt__Password', $backendPass), @('MQTT_ESP32_USER', $esp32User), @('MQTT_ESP32_PASS', $esp32Pass))) {
    if ([string]::IsNullOrEmpty($pair[1])) {
        Write-Error ".env içinde $($pair[0]) boş ya da eksik."
    }
}

if ($backendPass -eq 'change-me' -or $esp32Pass -eq 'change-me') {
    Write-Warning ".env içindeki şifrelerden biri hâlâ 'change-me'. Gerçek kullanımdan önce değiştirin."
}

if (Get-Command docker -ErrorAction SilentlyContinue) {
    # Şifreler komut satırına yazılmaz, ortam değişkeniyle konteynere aktarılır.
    $env:BACKEND_USER = $backendUser
    $env:BACKEND_PASS = $backendPass
    $env:ESP32_USER = $esp32User
    $env:ESP32_PASS = $esp32Pass

    $shellCommand = 'rm -f /mosquitto/config/passwd && mosquitto_passwd -b -c /mosquitto/config/passwd "$BACKEND_USER" "$BACKEND_PASS" && mosquitto_passwd -b /mosquitto/config/passwd "$ESP32_USER" "$ESP32_PASS" && chown mosquitto:mosquitto /mosquitto/config/passwd && chmod 0700 /mosquitto/config/passwd'
    docker run --rm -e BACKEND_USER -e BACKEND_PASS -e ESP32_USER -e ESP32_PASS -v "${configDir}:/mosquitto/config" eclipse-mosquitto:2 sh -c $shellCommand
    if ($LASTEXITCODE -ne 0) { Write-Error "docker run başarısız oldu (çıkış kodu $LASTEXITCODE)." }

    Remove-Item Env:BACKEND_USER, Env:BACKEND_PASS, Env:ESP32_USER, Env:ESP32_PASS
}
else {
    $passwdTool = Get-Command mosquitto_passwd -ErrorAction SilentlyContinue
    $passwdExe = if ($passwdTool) { $passwdTool.Source } else { 'C:\Program Files\mosquitto\mosquitto_passwd.exe' }
    if (-not (Test-Path $passwdExe)) {
        Write-Error "Ne Docker ne de mosquitto_passwd.exe bulundu. Docker Desktop'ı ya da Mosquitto'yu kurun."
    }

    Write-Host "Docker bulunamadı, yerel program kullanılıyor: $passwdExe"
    if (Test-Path $passwdFile) { Remove-Item $passwdFile }

    & $passwdExe -b -c $passwdFile $backendUser $backendPass
    if ($LASTEXITCODE -ne 0) { Write-Error "mosquitto_passwd başarısız oldu (çıkış kodu $LASTEXITCODE)." }
    & $passwdExe -b $passwdFile $esp32User $esp32Pass
    if ($LASTEXITCODE -ne 0) { Write-Error "mosquitto_passwd başarısız oldu (çıkış kodu $LASTEXITCODE)." }
}

Write-Host "mosquitto\config\passwd üretildi. Kullanıcılar: $backendUser, $esp32User"
