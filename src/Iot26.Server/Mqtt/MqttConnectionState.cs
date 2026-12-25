using MQTTnet;

namespace Iot26.Server.Mqtt;

/// <summary>Sağlık uç noktasının MQTT bağlantısının açık olup olmadığını öğrenmek için kullandığı arayüz.</summary>
public interface IMqttConnectionState
{
    bool IsConnected { get; }
}

/// <summary>Uygulamadaki tek IMqttClient nesnesinin bağlantı durumunu okur.</summary>
public sealed class MqttConnectionState(IMqttClient client) : IMqttConnectionState
{
    public bool IsConnected => client.IsConnected;
}
