<template>
  <div class="mx-auto max-w-6xl space-y-5 py-6">
    <div class="flex flex-wrap items-start justify-between gap-3">
      <div>
        <h2 class="text-2xl font-bold">{{ mode === 'balance' ? 'Energiebilanz' : 'Stündliche PV-Prognose' }}</h2>
        <p class="text-sm text-slate-600">Messwerte und Prognosen aus der SQLite-Sammlung auf dem Raspberry Pi.</p>
      </div>
      <button v-if="apiUrl" type="button" class="rounded-xl bg-white px-4 py-2 text-sm font-semibold text-indigo-700 shadow-sm" @click="load">Aktualisieren</button>
    </div>

    <details class="rounded-xl border border-slate-200 bg-white p-4 text-sm" :open="!apiUrl || Boolean(error)">
      <summary class="cursor-pointer font-semibold">Pi-Datenverbindung {{ apiUrl ? '· ' + apiUrl : 'einrichten' }}</summary>
      <form class="mt-3 flex flex-wrap gap-2" @submit.prevent="saveUrl">
        <label class="min-w-60 flex-1">API-Adresse
          <input v-model.trim="urlInput" type="text" placeholder="http://raspi.local:8765" class="mt-1 w-full rounded-lg border border-slate-300 px-3 py-2" />
        </label>
        <button type="submit" class="self-end rounded-lg bg-indigo-600 px-4 py-2 font-semibold text-white">Verbinden</button>
      </form>
      <p class="mt-2 text-xs text-slate-500">Die Adresse wird nur in diesem Browser gespeichert.</p>
    </details>

    <p v-if="error" role="alert" class="rounded-xl bg-amber-50 p-4 text-sm text-amber-900">{{ error }}</p>
    <p v-else-if="loading && !overview" role="status" class="rounded-xl bg-white p-4">Lade Energiedaten …</p>

    <template v-if="overview && mode === 'balance'">
      <div class="flex flex-wrap items-center justify-between gap-2">
        <div class="flex rounded-xl bg-white p-1 shadow-sm" aria-label="Bilanzzeitraum">
          <button v-for="item in periods" :key="item.id" type="button" @click="period = item.id"
            :aria-pressed="period === item.id" class="rounded-lg px-4 py-2 text-sm font-semibold"
            :class="period === item.id ? 'bg-indigo-600 text-white' : 'text-slate-600'">{{ item.label }}</button>
        </div>
        <span class="text-xs text-slate-500">Stand: {{ dateTime(overview.generated_at_ms) }}</span>
      </div>
      <div class="grid grid-cols-2 gap-3 md:grid-cols-4">
        <div v-for="item in energyCards" :key="item.label" class="rounded-2xl bg-white p-4 shadow-sm">
          <div class="text-xs font-semibold uppercase text-slate-500">{{ item.label }}</div>
          <div class="mt-2 text-2xl font-bold text-slate-800">{{ item.covered ? number(item.value) : '–' }} <small v-if="item.covered" class="text-sm">kWh</small></div>
        </div>
      </div>
      <div class="grid gap-3 md:grid-cols-2">
        <div v-for="item in ratioCards" :key="item.label" class="rounded-2xl bg-white p-4 shadow-sm">
          <div class="text-sm font-semibold text-slate-700">{{ item.label }}</div>
          <div class="mt-2 text-3xl font-bold text-indigo-700">{{ item.value == null ? '–' : number(item.value) + ' %' }}</div>
          <p class="mt-1 text-xs text-slate-500">{{ item.hint }}</p>
        </div>
      </div>
      <details class="rounded-xl bg-white p-4 text-sm text-slate-600">
        <summary class="cursor-pointer font-semibold">Messabdeckung und Berechnung</summary>
        <p class="mt-2">Zähler: {{ percent(balance.coverage.meter) }} · PV: {{ percent(balance.coverage.pv) }} · Hauslast: {{ percent(balance.coverage.load) }}</p>
        <p class="mt-1">PV und Hauslast sind aus Leistungswerten geschätzt. Lücken und Zählerrücksetzungen werden nicht als Verbrauch gewertet. Quoten erscheinen erst bei mindestens 95 % Messabdeckung. Die Eigenverbrauchsquote setzt voraus, dass keine fremdbezogene Energie eingespeist wird.</p>
      </details>
      <details class="rounded-xl bg-white p-4 text-sm text-slate-600">
        <summary class="cursor-pointer font-semibold">Aktuelle Messquellen und Datenalter</summary>
        <div class="mt-2 grid gap-2 sm:grid-cols-2">
          <p>Smart Meter · {{ qualityText(overview.quality?.meter) }}</p>
          <p v-for="(item, key) in overview.quality?.values" :key="key">{{ qualityLabels[key] || key }} · {{ qualityText(item) }}</p>
        </div>
      </details>
    </template>

    <template v-if="overview && mode === 'forecast'">
      <p v-if="!overview.forecast.valid" class="rounded-xl bg-white p-5 text-slate-600">Keine aktuelle vollständige Prognose verfügbar.</p>
      <template v-else>
        <div class="flex flex-wrap gap-3 text-sm text-slate-600">
          <span class="rounded-xl bg-white px-4 py-2 shadow-sm">Ausgabe: {{ dateTime(overview.forecast.issued_at_s * 1000) }} · {{ overview.forecast.source }}</span>
          <span class="rounded-xl bg-white px-4 py-2 shadow-sm">{{ overview.forecast.hours.length }} Stunden · W je Stunde</span>
        </div>
        <div class="overflow-x-auto rounded-2xl bg-white p-5 shadow-sm">
          <div class="mb-3 flex gap-4 text-xs text-slate-600"><span>▇ Prognose</span><span class="text-emerald-700">▇ gemessener Stundenmittelwert, soweit vollständig</span></div>
          <div class="flex min-w-max items-end gap-2 border-b border-slate-200 pb-2">
            <div v-for="hour in overview.forecast.hours" :key="hour.target_end_s" class="w-12 text-center">
              <div class="flex h-36 items-end justify-center gap-1" :title="`${hourLabel(hour.target_end_s)}: ${hour.pv_power_w} W Prognose${hour.actual_pv_w == null ? '' : ', ' + hour.actual_pv_w + ' W Ist'}`">
                <div class="w-3 rounded-t bg-indigo-500" :style="{ height: barHeight(hour.pv_power_w) }"></div>
                <div v-if="hour.actual_pv_w != null" class="w-3 rounded-t bg-emerald-500" :style="{ height: barHeight(hour.actual_pv_w) }"></div>
              </div>
              <div class="mt-2 text-xs text-slate-500">{{ hourLabel(hour.target_end_s) }}</div>
            </div>
          </div>
        </div>
        <details class="rounded-xl bg-white p-4 text-sm text-slate-600">
          <summary class="cursor-pointer font-semibold">Stundenwerte ansehen</summary>
          <div class="mt-3 overflow-x-auto"><table class="w-full text-left"><thead><tr><th>Stunde bis</th><th>PV-Prognose</th><th>PV-Ist</th><th>Bewölkung</th><th>Temperatur</th></tr></thead>
            <tbody><tr v-for="hour in overview.forecast.hours" :key="hour.target_end_s" class="border-t border-slate-100"><td>{{ dateTime(hour.target_end_s * 1000) }}</td><td>{{ hour.pv_power_w }} W</td><td>{{ hour.actual_pv_w == null ? '–' : hour.actual_pv_w + ' W' }}</td><td>{{ hour.cloud_pct }} %</td><td>{{ hour.temperature_c }} °C</td></tr></tbody>
          </table></div>
        </details>
      </template>
    </template>
  </div>
</template>

<script setup>
import { computed, onMounted, onUnmounted, ref, watch } from 'vue';

const props = defineProps({ mode: { type: String, required: true } });
const periods = [{ id: 'day', label: 'Heute' }, { id: 'month', label: 'Monat' }, { id: 'year', label: 'Jahr' }];
const period = ref('day');
const apiUrl = ref('');
const urlInput = ref('');
const overview = ref(null);
const error = ref('');
const loading = ref(false);
let timer;
let disposed = false;
const balance = computed(() => overview.value?.balance || { coverage: {} });
const number = value => Number(value).toLocaleString('de-AT', { maximumFractionDigits: 2 });
const percent = value => `${Math.round((value || 0) * 100)} %`;
const dateTime = ms => new Date(ms).toLocaleString('de-AT', { dateStyle: 'short', timeStyle: 'short' });
const hourLabel = end => new Date(end * 1000).toLocaleTimeString('de-AT', { hour: '2-digit', minute: '2-digit' });
const maxForecastW = computed(() => Math.max(1, ...(overview.value?.forecast?.hours || []).map(hour => Math.max(hour.pv_power_w, hour.actual_pv_w || 0))));
const barHeight = watts => `${Math.max(3, Math.round(watts / maxForecastW.value * 100))}%`;
const energyCards = computed(() => [
  { label: 'PV-Erzeugung', value: balance.value.pv_kwh, covered: balance.value.coverage.pv > 0 },
  { label: 'Hausverbrauch', value: balance.value.load_kwh, covered: balance.value.coverage.load > 0 },
  { label: 'Netzbezug', value: balance.value.import_kwh, covered: balance.value.coverage.meter > 0 },
  { label: 'Einspeisung', value: balance.value.export_kwh, covered: balance.value.coverage.meter > 0 },
]);
const ratioCards = computed(() => [
  { label: 'Autarkiegrad', value: balance.value.autonomy_pct, hint: 'Anteil des Hausverbrauchs ohne Netzbezug' },
  { label: 'Eigenverbrauchsquote', value: balance.value.self_consumption_pct, hint: 'Geschätzter Anteil der PV-Erzeugung ohne Einspeisung' },
]);
const qualityLabels = { grid_w: 'Netzleistung', load_w: 'Hauslast', pv_w: 'PV-Leistung', battery_w: 'Akkuleistung', soc_pct: 'Ladezustand' };
const qualityText = item => {
  if (!item?.received_at_ms) return 'kein Messwert';
  const age = Math.max(0, Math.round((overview.value.generated_at_ms - item.received_at_ms) / 1000));
  return `${item.source} · ${item.valid ? 'aktuell' : 'veraltet'} · ${age} s`;
};

function normalizedUrl(text) {
  const url = new URL(/^https?:\/\//i.test(text) ? text : `http://${text}`);
  if (!['http:', 'https:'].includes(url.protocol) || url.username || url.password) throw new Error('HTTP(S)-Adresse ohne Zugangsdaten eingeben.');
  return url.origin;
}
function saveUrl() {
  try {
    apiUrl.value = normalizedUrl(urlInput.value);
    localStorage.setItem('hemsApiUrl', apiUrl.value);
    error.value = '';
    load();
  } catch { error.value = 'Bitte eine gültige Pi-API-Adresse eingeben.'; }
}
async function load() {
  if (!apiUrl.value || disposed) return;
  loading.value = true;
  try {
    const response = await fetch(`${apiUrl.value}/api/v1/energy/overview?period=${period.value}`, { cache: 'no-store' });
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    const result = await response.json();
    if (result.version !== 1 || !result.balance || !result.forecast) throw new Error('Unbekanntes Antwortformat');
    if (disposed) return;
    overview.value = result;
    error.value = '';
  } catch (reason) {
    if (!disposed) { overview.value = null; error.value = `Pi-Daten nicht erreichbar: ${reason.message}. API-Adresse, Dienst und Browserfreigabe prüfen.`; }
  } finally { if (!disposed) loading.value = false; }
}
watch(period, () => { overview.value = null; load(); });
onMounted(async () => {
  const saved = localStorage.getItem('hemsApiUrl');
  if (saved) apiUrl.value = saved;
  else {
    try {
      const response = await fetch('/getSetup');
      const host = (await response.json()).result?.mqtt_server_ip;
      if (host) apiUrl.value = normalizedUrl(`${host}:8765`);
    } catch { /* The address can be entered manually. */ }
  }
  if (disposed) return;
  urlInput.value = apiUrl.value;
  load();
  timer = setInterval(load, props.mode === 'forecast' ? 3_600_000 : 60_000);
});
onUnmounted(() => { disposed = true; clearInterval(timer); });
</script>
