# Derleme bağlamı depo kök klasörüdür (docker-compose.yml böyle ayarlar), çünkü sunucu
# Iot26.Contracts projesine ve kökteki Directory.Build.props dosyasına ihtiyaç duyar.

# 1. aşama: derle ve yayın klasörünü hazırla
FROM mcr.microsoft.com/dotnet/sdk:10.0 AS build
WORKDIR /source

# Önce yalnızca proje dosyaları kopyalanır ve paketler indirilir. Kod değişip proje dosyaları
# değişmediğinde Docker bu katmanı önbellekten kullanır ve paketleri yeniden indirmez.
COPY Directory.Build.props ./
COPY src/Iot26.Contracts/Iot26.Contracts.csproj src/Iot26.Contracts/
COPY src/Iot26.Server/Iot26.Server.csproj src/Iot26.Server/
RUN dotnet restore src/Iot26.Server/Iot26.Server.csproj

COPY src/Iot26.Contracts/ src/Iot26.Contracts/
COPY src/Iot26.Server/ src/Iot26.Server/
RUN dotnet publish src/Iot26.Server/Iot26.Server.csproj -c Release -o /app --no-restore

# 2. aşama: yalnızca çalışma ortamı, SDK yok
FROM mcr.microsoft.com/dotnet/aspnet:10.0
WORKDIR /app
COPY --from=build /app ./

ENV ASPNETCORE_HTTP_PORTS=8080
EXPOSE 8080

ENTRYPOINT ["dotnet", "Iot26.Server.dll"]
