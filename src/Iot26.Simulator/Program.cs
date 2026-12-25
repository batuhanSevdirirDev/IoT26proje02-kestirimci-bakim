using Iot26.Contracts;
using Iot26.Simulator;

// Kullanım:
//   dotnet run --project src/Iot26.Simulator -- --device esp32-sim --scenario normal --pass <şifre>
// Şifre --pass ile verilmezse MQTT_ESP32_PASS ortam değişkeninden okunur.

const string Usage = """
    Kullanım: Iot26.Simulator [seçenekler]
      --device <kimlik>     Cihaz kimliği (varsayılan: esp32-sim)
      --scenario <ad>       normal | imbalance | overload | dropout | sensor-fault (varsayılan: normal)
      --host <adres>        Broker adresi (varsayılan: localhost)
      --port <port>         Broker portu (varsayılan: 1883)
      --user <kullanıcı>    MQTT kullanıcı adı (varsayılan: esp32)
      --pass <şifre>        MQTT şifresi (verilmezse MQTT_ESP32_PASS ortam değişkeni okunur)
    """;

string deviceId = "esp32-sim";
string scenarioName = "normal";
string host = "localhost";
int port = 1883;
string username = "esp32";
string? password = Environment.GetEnvironmentVariable("MQTT_ESP32_PASS");

// Seçenekler "--ad değer" çiftleri olarak okunur.
for (int index = 0; index < args.Length; index++)
{
    string name = args[index];
    if (name is "--help" or "-h")
    {
        Console.WriteLine(Usage);
        return 0;
    }

    if (index + 1 >= args.Length)
    {
        Console.Error.WriteLine($"'{name}' seçeneğinin değeri eksik.\n\n{Usage}");
        return 1;
    }

    string value = args[++index];
    switch (name)
    {
        case "--device": deviceId = value; break;
        case "--scenario": scenarioName = value; break;
        case "--host": host = value; break;
        case "--port" when int.TryParse(value, out int parsedPort): port = parsedPort; break;
        case "--user": username = value; break;
        case "--pass": password = value; break;
        default:
            Console.Error.WriteLine($"Tanınmayan seçenek ya da geçersiz değer: {name} {value}\n\n{Usage}");
            return 1;
    }
}

if (!Topics.IsValidDeviceId(deviceId))
{
    Console.Error.WriteLine($"Geçersiz cihaz kimliği: '{deviceId}'. Yalnızca küçük harf, rakam ve tire; 3-32 karakter.");
    return 1;
}

if (!Scenarios.TryParse(scenarioName, out ScenarioKind scenario))
{
    Console.Error.WriteLine($"Bilinmeyen senaryo: '{scenarioName}'.\n\n{Usage}");
    return 1;
}

if (string.IsNullOrEmpty(password))
{
    Console.Error.WriteLine("MQTT şifresi verilmedi. --pass seçeneğini ya da MQTT_ESP32_PASS ortam değişkenini kullanın.");
    return 1;
}

// Ctrl+C programı hemen sonlandırmaz; iptal isteği gönderir, simülatör "offline" yayınlayıp düzgün kapanır.
using var cancellation = new CancellationTokenSource();
Console.CancelKeyPress += (_, eventArgs) =>
{
    eventArgs.Cancel = true;
    cancellation.Cancel();
};

Console.WriteLine($"Simülatör başlıyor: cihaz {deviceId}, senaryo {scenario}, broker {host}:{port}, kullanıcı {username}");

var simulator = new DeviceSimulator(new SimulatorOptions(deviceId, scenario, host, port, username, password));
await simulator.RunAsync(cancellation.Token);
return 0;
