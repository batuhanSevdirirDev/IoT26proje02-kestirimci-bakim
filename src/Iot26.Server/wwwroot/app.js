"use strict";

// Kestirimci bakım paneli.
// Açılışta cihaz listesi ve seçili cihazın son 5 dakikalık ölçümleri REST API'den yüklenir.
// Sonra /api/stream adresine EventSource ile bağlanılır ve gelen her olay grafiklere ve tablolara eklenir.
// Kullanıcı bir zaman aralığı seçerse grafikler canlı görünümden çıkar ve o aralığın kayıtlarını gösterir.

const WINDOW_MS = 5 * 60 * 1000;      // canlı görünümde gösterilen süre: son 5 dakika
const MAX_POINTS = 300;               // canlı görünümde grafik başına en fazla nokta sayısı
const MAX_LINE_GAP_MS = 3000;         // iki ölçüm arasında bundan uzun süre veri yoksa grafik çizgisi kesilir
const OFFLINE_NOTICE_AFTER_MS = 10000; // çevrimdışı bildirimi, son ölçümden bu kadar sonra görünür
const HEALTH_POLL_MS = 5000;          // MQTT göstergesinin yenilenme aralığı
const HOUR_MS = 60 * 60 * 1000;
const ZOOM_FACTOR = 5;                // yakınlaşınca aralık bu kadar kısalır, uzaklaşınca bu kadar uzar
const MIN_RANGE_MS = 60 * 1000;       // seçilebilecek en kısa aralık
const ALARM_MARGIN_MS = 60 * 1000;    // bir alarmın grafiği açılınca alarmın iki yanında gösterilen süre
const SELECTED_DEVICE_KEY = "iot26.selectedDevice";

const ALARM_TYPE_NAMES = {
  vibration: "Titreşim",
  current: "Akım",
  temperature: "Sıcaklık",
};

const STATE_BADGES = {
  normal: { text: "Normal", css: "badge-normal" },
  warning: { text: "Uyarı", css: "badge-warning" },
  alarm: { text: "Alarm", css: "badge-alarm" },
  calibrating: { text: "Kalibrasyon", css: "badge-calibrating" },
};

const SENSOR_FAULT_TEXT = "Sensör Arızası";
const END_UNKNOWN_TEXT = "Bitişi Bilinmiyor";

// Paneldeki anlık durum. Yalnızca seçili cihazın verisi tutulur.
const panel = {
  deviceId: null,
  devices: new Map(),        // cihaz kimliği -> /api/devices yanıtındaki cihaz
  lastState: null,           // son telemetrideki "state" değeri
  faultySensors: [],         // son telemetride ölçümü olmayan sensörlerin adları; boşsa hepsi çalışıyor
  lastMeasurementAt: null,   // son ölçümün zamanı; hiç ölçüm yoksa null
  range: null,               // grafiklerde gösterilen geçmiş aralığı { from, to, hours }; null ise canlı görünüm
  listedAlarms: [],          // alarm tablosundaki alarmlar
  alarmReloadTimer: null,
};

const elements = {
  deviceSelect: document.getElementById("device-select"),
  badge: document.getElementById("status-badge"),
  mqttIndicator: document.getElementById("mqtt-indicator"),
  liveIndicator: document.getElementById("live-indicator"),
  sensorFaultNotice: document.getElementById("sensor-fault-notice"),
  sensorFaultTitle: document.getElementById("sensor-fault-title"),
  offlineNotice: document.getElementById("offline-notice"),
  offlineNoticeText: document.getElementById("offline-notice-text"),
  chartSection: document.querySelector(".charts"),
  liveButton: document.getElementById("live-button"),
  hourButtons: [...document.querySelectorAll("[data-hours]")],
  rangeForm: document.getElementById("range-form"),
  rangeFrom: document.getElementById("range-from"),
  rangeTo: document.getElementById("range-to"),
  previousButton: document.getElementById("previous-button"),
  nextButton: document.getElementById("next-button"),
  zoomOutButton: document.getElementById("zoom-out-button"),
  rangeNote: document.getElementById("range-note"),
  calibrateButton: document.getElementById("calibrate-button"),
  pwmSlider: document.getElementById("pwm-slider"),
  pwmValue: document.getElementById("pwm-value"),
  tempThresholdInput: document.getElementById("temp-threshold-input"),
  tempThresholdButton: document.getElementById("temp-threshold-button"),
  activeAlarms: document.getElementById("active-alarms"),
  alarmTableTitle: document.getElementById("alarm-table-title"),
  alarmTableBody: document.getElementById("alarm-table-body"),
  toastArea: document.getElementById("toast-area"),
};

// ---------- grafikler ----------

function cssColor(name) {
  return getComputedStyle(document.documentElement).getPropertyValue(name).trim();
}

// Sayılar Türkçe biçimde yazılır (ondalık ayırıcı virgül), grafik eksenleriyle aynı görünsün diye.
function formatNumber(value, decimals) {
  return value.toLocaleString("tr-TR", { minimumFractionDigits: decimals, maximumFractionDigits: decimals });
}

function formatClock(ms) {
  return new Date(ms).toLocaleTimeString("tr-TR", { hour: "2-digit", minute: "2-digit", second: "2-digit" });
}

function formatDateTime(ms) {
  return new Date(ms).toLocaleString("tr-TR", {
    day: "2-digit", month: "2-digit", hour: "2-digit", minute: "2-digit", second: "2-digit",
  });
}

// Grafikteki veri dizileri. Son ikisi yalnızca uzun bir geçmiş aralığında doludur: her nokta birden fazla ölçümü
// özetlediğinde en düşük ve en yüksek değerin arası açık renkle boyanır.
const VALUES = 0;
const THRESHOLD = 1;
const LOWEST = 2;
const HIGHEST = 3;

// Bir önceki ve bir sonraki noktası boş olan nokta çizgiye bağlanamaz ve görünmezdi; yerine küçük bir daire çizilir.
function isolatedPointRadius(context) {
  const points = context.dataset.data;
  const hasValue = (point) => point !== undefined && point.y !== null;
  const isolated = hasValue(points[context.dataIndex])
    && !hasValue(points[context.dataIndex - 1]) && !hasValue(points[context.dataIndex + 1]);
  return isolated ? 2.5 : 0;
}

// Zaman ekseninin işaretlerini tam dakika, saat ya da güne denk getirir.
const TICK_STEPS_MS = [1, 2, 5, 10, 15, 30, 60, 120, 180, 360, 720, 1440].map((minutes) => minutes * 60 * 1000);

function buildTimeTicks(axis) {
  const span = axis.max - axis.min;
  const step = TICK_STEPS_MS.find((candidate) => span / candidate <= 6) ?? TICK_STEPS_MS.at(-1);
  const zoneOffset = new Date(axis.min).getTimezoneOffset() * 60 * 1000;
  axis.ticks = [];
  for (let tick = Math.ceil((axis.min - zoneOffset) / step) * step + zoneOffset; tick <= axis.max; tick += step) {
    axis.ticks.push({ value: tick });
  }
}

// Gün başında saat yerine o günün tarihi yazılır.
function formatAxisTime(ms) {
  const date = new Date(ms);
  return date.getHours() === 0 && date.getMinutes() === 0
    ? date.toLocaleDateString("tr-TR", { day: "2-digit", month: "2-digit" })
    : date.toLocaleTimeString("tr-TR", { hour: "2-digit", minute: "2-digit" });
}

function createChart(canvasId, label, unit, colorVar, decimals) {
  const color = cssColor(colorVar);
  const boundary = { data: [], borderWidth: 0, backgroundColor: `${color}80`, pointRadius: isolatedPointRadius, pointHitRadius: 0, tension: 0.2 };
  return new Chart(document.getElementById(canvasId), {
    type: "line",
    data: {
      datasets: [
        {
          label: `${label} (${unit})`,
          data: [],
          borderColor: color,
          backgroundColor: color,
          borderWidth: 2,
          pointRadius: isolatedPointRadius,
          tension: 0.2,
        },
        {
          label: "Eşik",
          data: [],
          borderColor: cssColor("--threshold"),
          borderWidth: 1.5,
          borderDash: [6, 5],
          backgroundColor: cssColor("--threshold"),
          pointRadius: isolatedPointRadius,
          fill: false,
        },
        { ...boundary, label: "En Düşük" },
        { ...boundary, label: "En Yüksek", fill: { target: LOWEST, above: `${color}40` } }, // 40: yaklaşık dörtte bir opaklık
      ],
    },
    options: {
      animation: false,
      maintainAspectRatio: false,
      parsing: false,
      normalized: true,
      interaction: { mode: "nearest", axis: "x", intersect: false },
      onClick: (event, _elements, chart) => zoomTo(chart.scales.x.getValueForPixel(event.x)),
      plugins: {
        legend: { display: false },
        tooltip: {
          callbacks: {
            title: (items) => (items.length ? formatDateTime(items[0].parsed.x) : ""),
            label: (item) => `${item.dataset.label}: ${formatNumber(item.parsed.y, decimals)} ${unit}`,
          },
        },
      },
      scales: {
        x: {
          type: "linear",
          afterBuildTicks: buildTimeTicks,
          ticks: { callback: formatAxisTime, autoSkip: false, maxRotation: 0, color: cssColor("--text-muted") },
          grid: { color: cssColor("--grid") },
        },
        y: {
          title: { display: true, text: unit, color: cssColor("--text-muted") },
          ticks: { color: cssColor("--text-muted") },
          grid: { color: cssColor("--grid") },
        },
      },
    },
  });
}

// Bir ölçüm kanalının paneldeki her şeyi: grafiği, kart başlığındaki anlık değeri, telemetrideki alanı ve eşiği.
function createChannel({ id, label, unit, decimals, colorVar, field }) {
  const reading = document.getElementById(`reading-${id}`);
  return {
    chart: createChart(`chart-${id}`, label, unit, colorVar, decimals),
    reading,
    card: reading.closest(".chart-card"),
    label,
    unit,
    decimals,
    field,
    threshold: null,
  };
}

const charts = {
  vib: createChannel({ id: "vib", label: "Titreşim", unit: "g", decimals: 4, colorVar: "--series-vib", field: "vib_rms_g" }),
  current: createChannel({ id: "current", label: "Akım", unit: "mA", decimals: 1, colorVar: "--series-current", field: "current_ma" }),
  temp: createChannel({ id: "temp", label: "Sıcaklık", unit: "°C", decimals: 1, colorVar: "--series-temp", field: "temp_c" }),
};

// Sensör arızalıysa sunucu o ölçümü null gönderir. 0 geçerli bir ölçümdür (örneğin fan dururken akım).
function hasMeasurement(row, entry) {
  return row[entry.field] !== null && row[entry.field] !== undefined;
}

function findFaultySensors(row) {
  return Object.values(charts).filter((entry) => !hasMeasurement(row, entry)).map((entry) => entry.label);
}

function clearCharts() {
  clearChartPoints();
  for (const entry of Object.values(charts)) {
    entry.threshold = null;
    entry.chart.update("none");
  }
}

function clearChartPoints() {
  for (const entry of Object.values(charts)) {
    for (const dataset of entry.chart.data.datasets) {
      dataset.data = [];
    }
    // Fare grafiğin üstündeyken açılmış ipucu kutusu eski noktaya aittir; kapatılır.
    entry.chart.setActiveElements([]);
    entry.chart.tooltip.setActiveElements([], { x: 0, y: 0 });
    entry.reading.textContent = "–";
  }
}

// Noktayı ekler. Önceki ölçümden (previousTs) bu yana uzun süre veri gelmediyse araya boş bir nokta konur ve çizgi
// orada kesilir. Kesilmeseydi cihazın kapalı olduğu süre, ölçüm varmış gibi düz bir çizgiyle geçilirdi.
function appendPoint(points, previousTs, ts, value) {
  if (previousTs !== null && ts - previousTs > MAX_LINE_GAP_MS) {
    points.push({ x: previousTs + 1, y: null });
  }
  points.push({ x: ts, y: value });
}

// Bir ölçüm satırını canlı görünümdeki üç grafiğe ekler. Grafiği yeniden çizmek için redraw true verilmelidir.
function addTelemetryPoint(row, redraw) {
  for (const entry of Object.values(charts)) {
    const points = entry.chart.data.datasets[VALUES].data;
    // Ölçüm yoksa y null olur ve grafik çizgisi o noktada kesilir; eski değer düz çizgi olarak uzamaz.
    appendPoint(points, points.at(-1)?.x ?? null, row.ts, hasMeasurement(row, entry) ? row[entry.field] : null);
    if (points.length > MAX_POINTS) {
      points.splice(0, points.length - MAX_POINTS);
    }
  }
  if (redraw) {
    redrawCharts();
  }
}

// Canlı görünümde x ekseni her zaman "şimdi - 5 dakika" ile "şimdi" arasıdır. Pencerenin dışına düşen noktalar atılır,
// eşik çizgisi pencere boyunca yeniden çizilir. Geçmiş görünümünde eksen seçilen aralıkta sabit durur.
function redrawCharts() {
  const { from, to } = currentWindow();

  for (const entry of Object.values(charts)) {
    const datasets = entry.chart.data.datasets;
    if (!panel.range) {
      const points = datasets[VALUES].data;
      while (points.length > 0 && points[0].x < from) {
        points.shift();
      }

      datasets[THRESHOLD].data = entry.threshold === null
        ? []
        : [{ x: from, y: entry.threshold }, { x: to, y: entry.threshold }];
    }

    entry.chart.options.scales.x.min = from;
    entry.chart.options.scales.x.max = to;
    entry.chart.update("none");
  }
}

function applyCalibration(calib) {
  charts.vib.threshold = calib?.vib?.threshold ?? null;
  charts.current.threshold = calib?.current?.threshold ?? null;
  charts.temp.threshold = calib?.temp?.threshold ?? null;
  if (charts.temp.threshold !== null) {
    elements.tempThresholdInput.value = charts.temp.threshold;
  }
  redrawCharts();
}

function showReadings(row) {
  for (const entry of Object.values(charts)) {
    entry.reading.textContent = hasMeasurement(row, entry)
      ? `${formatNumber(row[entry.field], entry.decimals)} ${entry.unit}`
      : SENSOR_FAULT_TEXT;
  }
}

// ---------- durum rozeti ve sensör uyarısı ----------

function isDeviceOffline() {
  return panel.devices.get(panel.deviceId)?.status === "offline";
}

function updateStatusDisplay() {
  const offline = isDeviceOffline();
  // Çevrimdışı cihazın sensörlerinin şu an çalışıp çalışmadığı bilinmez. Uyarı ve kırmızı kart yalnızca bağlı cihazda
  // gösterilir; kartlarda ise son gelen değerler kalır.
  const sensorFault = !offline && panel.faultySensors.length > 0;

  let badge = { text: "Veri Yok", css: "badge-unknown" };
  if (offline) {
    badge = { text: "Çevrimdışı", css: "badge-offline" };
  } else if (sensorFault && panel.lastState === "normal") {
    // Bir ölçüm eksikken "Normal" yazılmaz. Alarm, uyarı ve kalibrasyon durumları ise olduğu gibi kalır;
    // cihazın üzerindeki LED de aynı sırayı izler.
    badge = { text: SENSOR_FAULT_TEXT, css: "badge-alarm" };
  } else if (panel.lastState && STATE_BADGES[panel.lastState]) {
    badge = STATE_BADGES[panel.lastState];
  }

  elements.badge.textContent = badge.text;
  elements.badge.className = `badge ${badge.css}`;

  for (const entry of Object.values(charts)) {
    // Geçmiş görünümünde kart eski kayıtları gösterir; şu anki arıza yalnızca üstteki uyarıda yazar.
    entry.card.classList.toggle("sensor-fault", sensorFault && !panel.range && panel.faultySensors.includes(entry.label));
  }
  elements.sensorFaultNotice.hidden = !sensorFault;
  elements.sensorFaultTitle.textContent = `${SENSOR_FAULT_TEXT}: ${panel.faultySensors.join(", ")}`;
  updateOfflineNotice();
}

// Cihaz çevrimdışıyken son ölçümün ne zaman alındığını yazar. Birkaç saniyelik kopmalarda bildirim görünüp kaybolmasın
// ve sayfa aşağı yukarı oynamasın diye son ölçümden sonra bir süre beklenir.
function updateOfflineNotice() {
  const silentMs = panel.lastMeasurementAt === null ? Infinity : Date.now() - panel.lastMeasurementAt;
  elements.offlineNotice.hidden = !isDeviceOffline() || silentMs < OFFLINE_NOTICE_AFTER_MS;
  elements.offlineNoticeText.textContent = panel.lastMeasurementAt === null
    ? "Bu cihazdan henüz ölçüm alınmadı."
    : `Son ölçüm ${formatDateTime(panel.lastMeasurementAt)}, ${formatDuration(silentMs)} önce.`;
}

function setIndicator(element, ok) {
  element.classList.toggle("ok", ok);
  element.classList.toggle("bad", !ok);
}

// ---------- veri yükleme ----------

async function fetchJson(url) {
  const response = await fetch(url);
  if (!response.ok) {
    throw new Error(`${url} isteği ${response.status} döndü`);
  }
  return response.json();
}

async function loadDevices() {
  const devices = await fetchJson("/api/devices");
  panel.devices = new Map(devices.map((device) => [device.id, device]));

  const select = elements.deviceSelect;
  select.innerHTML = "";
  if (devices.length === 0) {
    select.append(new Option("Cihaz bekleniyor…", ""));
    select.disabled = true;
    return;
  }

  for (const device of devices) {
    select.append(new Option(device.id, device.id));
  }
  select.disabled = false;

  // Seçili cihaz listede hâlâ varsa korunur. Yoksa sırasıyla adresteki ?device= değeri,
  // bu tarayıcıda son seçilen cihaz ve listedeki ilk cihaz denenir.
  let wanted = panel.deviceId;
  if (!wanted || !panel.devices.has(wanted)) {
    const fromAddress = new URLSearchParams(window.location.search).get("device");
    const remembered = readStoredDevice();
    if (panel.devices.has(fromAddress)) {
      wanted = fromAddress;
    } else if (panel.devices.has(remembered)) {
      wanted = remembered;
    } else {
      wanted = devices[0].id;
    }
  }
  select.value = wanted;
  if (wanted !== panel.deviceId) {
    await selectDevice(wanted);
  }
}

async function selectDevice(deviceId) {
  panel.deviceId = deviceId;
  storeDevice(deviceId);
  clearCharts();

  const device = panel.devices.get(deviceId);
  panel.lastState = device?.last_telemetry?.state ?? null;
  panel.faultySensors = device?.last_telemetry ? findFaultySensors(device.last_telemetry) : [];
  if (device?.last_telemetry?.pwm !== undefined && device.last_telemetry.pwm !== null) {
    elements.pwmSlider.value = device.last_telemetry.pwm;
    elements.pwmValue.textContent = device.last_telemetry.pwm;
  }
  panel.lastMeasurementAt = device?.last_telemetry?.ts ?? null;
  applyCalibration(device?.calib ?? null);
  updateStatusDisplay();
  if (!panel.range) {
    // Saat kutuları, seçilen cihazın son kayıtlarını gösterecek bir aralıkla hazır gelir.
    const lastRecordAt = panel.lastMeasurementAt ?? Date.now();
    fillRangeInputs(lastRecordAt - HOUR_MS, lastRecordAt);
  }

  await loadCharts();
}

// Grafikleri ve alarm tablosunu, seçili görünüme göre baştan doldurur.
async function loadCharts() {
  clearChartPoints();
  updateRangeControls();
  redrawCharts();
  await Promise.all([panel.range ? loadRange(panel.deviceId, panel.range) : loadLiveWindow(panel.deviceId), loadAlarms()]);
}

// Yanıt beklenirken başka bir cihaz ya da aralık seçildiyse gelen yanıt artık kullanılmaz.
function isStillShown(deviceId, range) {
  return deviceId === panel.deviceId && range === panel.range;
}

async function loadLiveWindow(deviceId) {
  const from = Date.now() - WINDOW_MS;
  const rows = await fetchJson(`/api/devices/${encodeURIComponent(deviceId)}/telemetry?from=${from}`);
  if (!isStillShown(deviceId, null) || rows.length === 0) {
    return;
  }

  // Yanıt beklenirken canlı akıştan ölçüm gelmiş olabilir. Grafikler yanıttaki satırlarla baştan doldurulur ve yanıttan
  // yeni olan noktalar sona eklenir; yoksa eski noktalar yenilerin arkasına düşerdi.
  const lastRow = rows[rows.length - 1];
  const datasets = Object.values(charts).map((entry) => entry.chart.data.datasets[VALUES]);
  const newerPoints = datasets.map((dataset) => dataset.data.filter((point) => point.x > lastRow.ts));
  datasets.forEach((dataset) => { dataset.data = []; });
  for (const row of rows) {
    addTelemetryPoint(row, false);
  }
  datasets.forEach((dataset, index) => dataset.data.push(...newerPoints[index]));

  if (newerPoints[0].length === 0) {
    panel.faultySensors = findFaultySensors(lastRow);
    showReadings(lastRow);
    updateStatusDisplay();
  }
  redrawCharts();
}

async function loadRange(deviceId, range) {
  const history = await fetchJson(
    `/api/devices/${encodeURIComponent(deviceId)}/history?from=${range.from}&to=${range.to}`);
  if (!isStillShown(deviceId, range)) {
    return;
  }

  for (const entry of Object.values(charts)) {
    const values = [];
    const lowest = [];
    const highest = [];
    let previousTs = null;
    for (const row of history.rows) {
      const summary = row[entry.field]; // sensör arızalıysa null
      appendPoint(values, previousTs, row.ts, summary?.avg ?? null);
      appendPoint(lowest, previousTs, row.ts, summary?.min ?? null);
      appendPoint(highest, previousTs, row.ts, summary?.max ?? null);
      previousTs = row.last_ts;
    }

    // Her nokta tek bir ölçümse en düşük, ortalama ve en yüksek değer aynıdır; boyanacak alan yoktur.
    const summarized = history.bucket_ms > 1000;
    const datasets = entry.chart.data.datasets;
    datasets[VALUES].data = values;
    datasets[LOWEST].data = summarized ? lowest : [];
    datasets[HIGHEST].data = summarized ? highest : [];

    const measured = highest.map((point) => point.y).filter((value) => value !== null);
    entry.reading.textContent = measured.length === 0
      ? "–"
      : `En Yüksek ${formatNumber(measured.reduce((a, b) => Math.max(a, b)), entry.decimals)} ${entry.unit}`;
  }

  range.rowCount = history.rows.length;
  range.bucketMs = history.bucket_ms;
  updateRangeNote();
  drawAlarmThresholds();
}

async function loadAlarms() {
  if (!panel.deviceId) {
    return;
  }
  const deviceId = panel.deviceId;
  const range = panel.range;
  const base = `/api/devices/${encodeURIComponent(deviceId)}/alarms`;
  const listQuery = range ? `?from=${range.from}&to=${range.to}&limit=200` : "?limit=20";
  const [devices, active, listed] = await Promise.all([
    fetchJson("/api/devices"), fetchJson(`${base}?active=true`), fetchJson(base + listQuery)]);
  if (!isStillShown(deviceId, range)) {
    return;
  }

  // Alarm etiketleri cihazın çevrimdışı olup olmadığına bağlıdır. Durum da bu yüzden alarmlarla birlikte alınır; canlı
  // akıştaki bir durum olayı kaçırılmışsa rozet de burada düzelir. Yeni cihazları ise loadDevices ekler.
  for (const device of devices) {
    if (panel.devices.has(device.id)) {
      panel.devices.set(device.id, device);
    }
  }
  noteMeasurementTime(panel.devices.get(deviceId)?.last_telemetry?.ts);
  updateStatusDisplay();

  panel.listedAlarms = listed;
  renderActiveAlarms(active, isDeviceOffline());
  renderAlarmTable(listed, isDeviceOffline());
  if (range) {
    drawAlarmThresholds();
  }
}

function noteMeasurementTime(ts) {
  if (ts !== undefined && (panel.lastMeasurementAt === null || ts > panel.lastMeasurementAt)) {
    panel.lastMeasurementAt = ts;
  }
}

// Arka arkaya gelen alarm ve durum olaylarında API'ye tek bir istek gitsin diye yeniden yükleme kısa bir süre ertelenir.
function scheduleAlarmReload() {
  clearTimeout(panel.alarmReloadTimer);
  panel.alarmReloadTimer = setTimeout(() => loadAlarms().catch(reportError), 300);
}

// ---------- zaman aralığı ----------
// Grafikler iki biçimde kullanılır. Canlı görünümde son 5 dakika gösterilir ve yeni ölçümler geldikçe grafik kayar.
// Geçmiş görünümünde seçilen aralık sabit durur; canlı ölçümler grafiğe eklenmez. Rozet, kontroller ve aktif alarmlar
// iki görünümde de cihazın şu anki durumunu gösterir.

function showLive() {
  panel.range = null;
  loadCharts().catch(reportError);
}

// hours yalnızca hazır düğmelerle seçilen aralıkta verilir; o düğme basılı görünür.
function showRange(from, to, hours = null) {
  const length = Math.max(to - from, MIN_RANGE_MS);
  panel.range = { from: Math.round(from), to: Math.round(from + length), hours, rowCount: null, bucketMs: null };
  fillRangeInputs(panel.range.from, panel.range.to);
  loadCharts().catch(reportError);
}

// Grafiklerde şu an gösterilen zaman aralığı.
function currentWindow() {
  const now = Date.now();
  return panel.range ?? { from: now - WINDOW_MS, to: now };
}

// direction -1 ise bir önceki, 1 ise bir sonraki aralık gösterilir. Aralığın uzunluğu değişmez.
function shiftRange(direction) {
  const { from, to } = currentWindow();
  showRange(from + direction * (to - from), to + direction * (to - from));
}

function zoomOut() {
  const { from, to } = currentWindow();
  const extra = ((to - from) * (ZOOM_FACTOR - 1)) / 2;
  showRange(from - extra, Math.min(to + extra, Date.now()));
}

// Geçmiş görünümünde grafikte tıklanan ana yakınlaşır. Canlı grafik sürekli kaydığı için orada tıklamanın etkisi yoktur.
function zoomTo(center) {
  if (!panel.range) {
    return;
  }
  const half = Math.max((panel.range.to - panel.range.from) / ZOOM_FACTOR, MIN_RANGE_MS) / 2;
  showRange(center - half, center + half);
}

// datetime-local kutusu yerel saati "2026-12-24T04:09:08" biçiminde ister.
function toInputValue(ms) {
  return new Date(ms - new Date(ms).getTimezoneOffset() * 60 * 1000).toISOString().slice(0, 19);
}

function fillRangeInputs(from, to) {
  elements.rangeFrom.value = toInputValue(from);
  elements.rangeTo.value = toInputValue(to);
}

function updateRangeControls() {
  elements.chartSection.classList.toggle("history", panel.range !== null);
  elements.liveButton.setAttribute("aria-pressed", String(panel.range === null));
  for (const button of elements.hourButtons) {
    button.setAttribute("aria-pressed", String(Number(button.dataset.hours) === panel.range?.hours));
  }
  elements.nextButton.disabled = panel.range === null || panel.range.to >= Date.now();
  elements.alarmTableTitle.textContent = panel.range ? "Seçilen Aralıktaki Alarmlar" : "Son Alarmlar";
  updateRangeNote();
}

function updateRangeNote() {
  const range = panel.range;
  if (!range) {
    const empty = charts.vib.chart.data.datasets[VALUES].data.length === 0;
    elements.rangeNote.textContent = empty
      ? "Son 5 dakikada ölçüm yok. Eski kayıtlar için bir aralık seçin."
      : "Son 5 dakika canlı gösteriliyor. Eski kayıtlar için bir aralık seçin.";
    return;
  }

  const interval = `${formatDateTime(range.from)} ile ${formatDateTime(range.to)} arası`;
  if (range.rowCount === null) {
    elements.rangeNote.textContent = `${interval} yükleniyor…`;
  } else if (range.rowCount === 0) {
    elements.rangeNote.textContent = `${interval}: kayıt yok.`;
  } else {
    const summary = range.bucketMs > 1000
      ? ` Çizgi ${formatBucket(range.bucketMs)} ortalamayı, açık renkli alan en düşük ve en yüksek değerin arasını gösterir.`
      : "";
    elements.rangeNote.textContent = `${interval}.${summary} Yakınlaşmak için grafiğe tıklayın.`;
  }
}

function formatBucket(ms) {
  if (ms < 60 * 1000) return `${ms / 1000} saniyelik`;
  if (ms < HOUR_MS) return `${ms / (60 * 1000)} dakikalık`;
  return `${ms / HOUR_MS} saatlik`;
}

// Geçmişteki eşikler saklanmaz; yalnızca alarm kayıtlarında alarmın eşiği yazılıdır. Bu yüzden geçmiş görünümünde eşik
// çizgisi yalnızca alarmların sürdüğü aralıklarda çizilir. Ölçümler ve alarmlar ayrı isteklerle geldiği için bu işlev
// ikisi yüklendiğinde de çağrılır.
function drawAlarmThresholds() {
  for (const entry of Object.values(charts)) {
    const measured = entry.chart.data.datasets[VALUES].data;
    const points = [];
    for (const alarm of panel.listedAlarms.filter((item) => ALARM_TYPE_NAMES[item.type] === entry.label).reverse()) {
      if (alarm.threshold === null) {
        continue;
      }
      let end = alarm.ended_at ?? Date.now();
      if (alarm.end_unknown) {
        end = Math.min(end, lastMeasurementWithoutGap(measured, alarm.started_at));
      }
      points.push({ x: alarm.started_at, y: alarm.threshold });
      if (end > alarm.started_at) {
        points.push({ x: end, y: alarm.threshold });
      }
      points.push({ x: end + 1, y: null });
    }
    entry.chart.data.datasets[THRESHOLD].data = points;
  }
  redrawCharts();
}

// Bitişi bilinmeyen alarmın sürdüğü, en geç verinin ilk kesildiği yere kadar bilinir.
function lastMeasurementWithoutGap(points, from) {
  let last = from;
  for (const point of points) {
    if (point.x < from) {
      continue;
    }
    if (point.y === null) {
      break;
    }
    last = point.x;
  }
  return last;
}

elements.liveButton.addEventListener("click", showLive);
elements.previousButton.addEventListener("click", () => shiftRange(-1));
elements.nextButton.addEventListener("click", () => shiftRange(1));
elements.zoomOutButton.addEventListener("click", zoomOut);

for (const button of elements.hourButtons) {
  button.addEventListener("click", () => {
    // Aralık son ölçümde biter. Cihaz kapalıyken "şimdi" ile bitseydi grafik boş kalabilirdi.
    const to = panel.lastMeasurementAt ?? Date.now();
    const hours = Number(button.dataset.hours);
    showRange(to - hours * HOUR_MS, to, hours);
  });
}

elements.rangeForm.addEventListener("submit", (event) => {
  event.preventDefault();
  const from = new Date(elements.rangeFrom.value).getTime();
  const to = new Date(elements.rangeTo.value).getTime();
  if (!(from < to)) {
    showToast("Başlangıç, bitişten önce olmalı.", true);
    return;
  }
  showRange(from, to);
});

// ---------- alarm görünümü ----------
// Bir alarmın bittiğini cihaz bildirir. Bu bilgi yoksa alarm "Sürüyor" diye değil, gri renkte "Bitişi Bilinmiyor" diye
// gösterilir. İki durumda böyledir:
// - Cihaz çevrimdışı. Bitiş mesajı ancak cihaz geri gelince ulaşabilir.
// - Sunucu, bitiş mesajının hiç gelmeyeceğini anlayıp alarmı kapattı (end_unknown). Örneğin cihaz alarm sürerken
//   yeniden başladı.
function isEndUnknown(alarm, deviceOffline) {
  return alarm.end_unknown || (alarm.ended_at === null && deviceOffline);
}

// Süre yalnızca cihazın bitişini bildirdiği alarmlarda yazılır. Süren ya da bitişi bilinmeyen alarmda çizgi görünür.
function formatAlarmDuration(alarm) {
  return alarm.ended_at === null || alarm.end_unknown ? "–" : formatDuration(alarm.ended_at - alarm.started_at);
}

function createTag(text, cssClass) {
  const tag = document.createElement("span");
  tag.className = `tag ${cssClass}`;
  tag.textContent = text;
  return tag;
}

// Alarmın başlangıç saati. Tıklanınca grafikler alarmın olduğu aralığı gösterir.
function createChartLink(alarm) {
  const link = document.createElement("button");
  link.type = "button";
  link.className = "link-button";
  link.title = "Grafikte Göster";
  link.textContent = formatDateTime(alarm.started_at);
  link.addEventListener("click", () => {
    showRange(alarm.started_at - ALARM_MARGIN_MS, (alarm.ended_at ?? Date.now()) + ALARM_MARGIN_MS);
    elements.chartSection.scrollIntoView({ behavior: "smooth" });
  });
  return link;
}

function formatPeak(alarm) {
  if (alarm.peak_value === null || alarm.peak_value === undefined) {
    return "–";
  }
  switch (alarm.type) {
    case "vibration": return `${formatNumber(alarm.peak_value, 4)} g`;
    case "current": return `${formatNumber(alarm.peak_value, 1)} mA`;
    case "temperature": return `${formatNumber(alarm.peak_value, 1)} °C`;
    default: return String(alarm.peak_value);
  }
}

function formatDuration(ms) {
  const totalSeconds = Math.max(0, Math.round(ms / 1000));
  const hours = Math.floor(totalSeconds / 3600);
  const minutes = Math.floor((totalSeconds % 3600) / 60);
  const seconds = totalSeconds % 60;
  if (hours > 0) return `${hours} sa ${minutes} dk`;
  if (minutes > 0) return `${minutes} dk ${seconds} sn`;
  return `${seconds} sn`;
}

function renderActiveAlarms(alarms, deviceOffline) {
  const list = elements.activeAlarms;
  list.innerHTML = "";
  if (alarms.length === 0) {
    const empty = document.createElement("li");
    empty.className = "empty";
    empty.textContent = "Aktif alarm yok.";
    list.append(empty);
    return;
  }

  for (const alarm of alarms) {
    const item = document.createElement("li");
    if (deviceOffline) {
      item.classList.add("end-unknown"); // gri görünüm
    }

    const title = document.createElement("div");
    title.className = "alarm-title";
    title.textContent = ALARM_TYPE_NAMES[alarm.type] ?? alarm.type;

    const detail = document.createElement("div");
    detail.className = "alarm-detail";
    detail.textContent = [
      `Başlangıç ${formatClock(alarm.started_at)}`,
      deviceOffline ? END_UNKNOWN_TEXT : `Süre ${formatDuration(Date.now() - alarm.started_at)}`,
      `Tepe ${formatPeak(alarm)}`,
    ].join(" · ");

    item.append(title, detail);
    list.append(item);
  }
}

function renderAlarmTable(alarms, deviceOffline) {
  const body = elements.alarmTableBody;
  body.innerHTML = "";
  if (alarms.length === 0) {
    const row = body.insertRow();
    const cell = row.insertCell();
    cell.colSpan = 5;
    cell.className = "empty";
    cell.textContent = panel.range ? "Bu aralıkta alarm yok." : "Kayıt yok.";
    return;
  }

  for (const alarm of alarms) {
    const row = body.insertRow();
    row.insertCell().textContent = ALARM_TYPE_NAMES[alarm.type] ?? alarm.type;
    row.insertCell().append(createChartLink(alarm));

    const endCell = row.insertCell();
    if (isEndUnknown(alarm, deviceOffline)) {
      endCell.append(createTag(END_UNKNOWN_TEXT, "tag-unknown"));
    } else if (alarm.ended_at === null) {
      endCell.append(createTag("Sürüyor", "tag-active"));
    } else {
      endCell.textContent = formatDateTime(alarm.ended_at);
    }

    row.insertCell().textContent = formatAlarmDuration(alarm);
    row.insertCell().textContent = formatPeak(alarm);
  }
}

// ---------- canlı akış ----------

function connectLiveStream() {
  // EventSource bağlantı koparsa birkaç saniye sonra kendisi yeniden bağlanır.
  const source = new EventSource("/api/stream");

  source.onopen = () => setIndicator(elements.liveIndicator, true);
  source.onerror = () => setIndicator(elements.liveIndicator, false);

  source.addEventListener("telemetry", (event) => {
    const message = JSON.parse(event.data);
    if (!panel.devices.has(message.device_id)) {
      loadDevices().catch(reportError); // ilk kez görülen cihaz listeye eklenir
      return;
    }
    if (message.device_id !== panel.deviceId) {
      return;
    }
    const row = message.data;
    panel.lastState = row.state;
    panel.faultySensors = findFaultySensors(row);
    noteMeasurementTime(row.ts);
    if (!panel.range) {
      addTelemetryPoint(row, true);
      showReadings(row);
    }
    updateStatusDisplay();
  });

  source.addEventListener("status", (event) => {
    const message = JSON.parse(event.data);
    const device = panel.devices.get(message.device_id);
    if (!device) {
      loadDevices().catch(reportError);
      return;
    }
    device.status = message.data.status;
    if (message.device_id === panel.deviceId) {
      updateStatusDisplay();
      scheduleAlarmReload(); // alarm etiketleri cihazın durumuna bağlıdır
    }
  });

  source.addEventListener("alarm", (event) => {
    const message = JSON.parse(event.data);
    if (message.device_id === panel.deviceId) {
      scheduleAlarmReload();
    }
  });

  source.addEventListener("calib", (event) => {
    const message = JSON.parse(event.data);
    const device = panel.devices.get(message.device_id);
    if (device) {
      device.calib = message.data;
    }
    if (message.device_id === panel.deviceId) {
      applyCalibration(message.data);
      showToast("Kalibrasyon güncellendi.");
    }
  });
}

async function pollHealth() {
  try {
    const health = await fetchJson("/api/health");
    setIndicator(elements.mqttIndicator, health.mqtt_connected);
  } catch {
    setIndicator(elements.mqttIndicator, false);
  }
}

// ---------- komutlar ----------

async function sendCommand(cmd, params) {
  if (!panel.deviceId) {
    showToast("Önce bir cihaz seçin.", true);
    return;
  }

  const body = params ? { cmd, params } : { cmd };
  try {
    const response = await fetch(`/api/devices/${encodeURIComponent(panel.deviceId)}/commands`, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(body),
    });

    if (response.status === 202) {
      const result = await response.json();
      showToast(`Komut gönderildi (${result.id}).`);
      return;
    }

    // Hata yanıtları ProblemDetails biçimindedir: "title" ve "detail" alanları vardır.
    let detail = `HTTP ${response.status}`;
    try {
      const problem = await response.json();
      detail = problem.detail || problem.title || detail;
    } catch {
      // gövde JSON değilse durum kodu gösterilir
    }
    showToast(`Komut gönderilemedi: ${detail}`, true);
  } catch (error) {
    showToast(`Komut gönderilemedi: ${error.message}`, true);
  }
}

elements.calibrateButton.addEventListener("click", () => sendCommand("calibrate"));

elements.pwmSlider.addEventListener("input", () => {
  elements.pwmValue.textContent = elements.pwmSlider.value;
});

// "change" olayı kaydırıcı bırakılınca bir kez tetiklenir; sürüklerken her adımda komut gitmez.
elements.pwmSlider.addEventListener("change", () => {
  sendCommand("set_pwm", { pwm: Number(elements.pwmSlider.value) });
});

elements.tempThresholdButton.addEventListener("click", () => {
  const value = Number(elements.tempThresholdInput.value);
  if (!Number.isFinite(value) || value < 20 || value > 100) {
    showToast("Sıcaklık eşiği 20 ile 100 °C arasında olmalı.", true);
    return;
  }
  sendCommand("set_threshold", { temp: value });
});

elements.deviceSelect.addEventListener("change", () => {
  selectDevice(elements.deviceSelect.value).catch(reportError);
});

// ---------- yardımcılar ----------

function showToast(text, isError = false) {
  const toast = document.createElement("div");
  toast.className = isError ? "toast error" : "toast";
  toast.textContent = text;
  elements.toastArea.append(toast);
  setTimeout(() => toast.remove(), 4000);
}

function reportError(error) {
  console.error(error);
  showToast(error.message, true);
}

// Tarayıcı depolaması gizli pencerede ya da kapalıyken hata verebilir; panel o durumda da çalışır.
function readStoredDevice() {
  try {
    return localStorage.getItem(SELECTED_DEVICE_KEY);
  } catch {
    return null;
  }
}

function storeDevice(deviceId) {
  try {
    localStorage.setItem(SELECTED_DEVICE_KEY, deviceId);
  } catch {
    // depolama kullanılamıyor; seçim yalnızca bu sayfa açıkken geçerli olur
  }
}

// ---------- başlangıç ----------

async function start() {
  setIndicator(elements.liveIndicator, false);
  connectLiveStream();
  pollHealth();
  setInterval(pollHealth, HEALTH_POLL_MS);

  // Veri gelmese de kayan pencere ilerlesin, çevrimdışı süresi ve aktif alarm süreleri güncellensin.
  setInterval(() => {
    if (!panel.range) {
      redrawCharts();
      updateRangeNote();
    }
    updateOfflineNotice();
  }, 1000);
  setInterval(() => loadAlarms().catch(() => {}), 10000);

  try {
    await loadDevices();
  } catch (error) {
    reportError(error);
  }
}

start();
