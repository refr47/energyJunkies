<template>
  <div class="min-h-screen bg-slate-50 px-4 pt-4 pb-24 md:pb-4 md:px-8">
    <StatusToast :message="statusMsg" :type="statusClass" @close="statusMsg = ''" />
    <div class="max-w-7xl mx-auto">

      <div class="flex flex-col sm:flex-row justify-between items-start sm:items-end gap-4 mb-10">
        <div>
          <h1 class="text-3xl font-black text-slate-800 tracking-tight">System-Stammdaten</h1>
          <p class="text-slate-500 font-medium">Harvester v3.0 Konfigurationspanel</p>
        </div>
        <button @click="pushToESP" :disabled="saving"
          class="w-full sm:w-auto bg-emerald-600 hover:bg-emerald-700 text-white px-6 py-3 rounded-2xl shadow-lg sticky bottom-4 z-30 sm:static shadow-emerald-200 transition-all font-bold flex items-center gap-2">
          <span>💾 Konfiguration speichern</span>
        </button>
      </div>

      <div v-if="validationErrors.length" role="alert" class="mb-6 rounded-xl bg-rose-50 p-4 text-rose-800">
        <p class="font-bold">Nicht gespeichert. Bitte folgende Angaben korrigieren:</p>
        <ul class="list-disc pl-5">
          <li v-for="(error, index) in validationErrors" :key="index">
            <button type="button" class="text-left underline underline-offset-2 hover:text-rose-950" @click="showError(error.field)">
              {{ error.field }}: {{ error.message }}<span v-if="error.maxLength"> (max. {{ error.maxLength }} Bytes)</span>
            </button>
          </li>
        </ul>
      </div>
      <div class="mb-4 text-sm text-slate-600" role="status" aria-live="polite">
        {{ applyMessage }}
        <span v-if="setup.mqtt_enabled"> · MQTT: {{ runtimeState.mqttConnected ? 'verbunden' : 'nicht verbunden' }}</span>
        <span v-if="setup.influx_enabled"> · Influx: {{ runtimeState.influxConnected ? 'verbunden' : 'nicht verbunden' }}</span>
      </div>
      <div class="mb-6 overflow-x-auto border-b border-slate-200" role="tablist" aria-label="Setup-Bereiche">
        <div class="flex min-w-max gap-2">
          <button v-for="tab in tabs" :key="tab.id" :id="`setup-tab-${tab.id}`" type="button" role="tab"
            :aria-selected="activeTab === tab.id" :aria-controls="`setup-panel-${tab.id}`"
            :tabindex="activeTab === tab.id ? 0 : -1" :class="activeTab === tab.id ? 'border-emerald-600 text-emerald-700' : 'border-transparent text-slate-600 hover:text-slate-900'"
            class="flex items-center gap-2 whitespace-nowrap border-b-2 px-4 py-3 font-semibold focus-visible:outline-2 focus-visible:outline-emerald-600"
            @click="activeTab = tab.id" @keydown="onTabKeydown($event, tab.id)">
            {{ tab.label }}
            <span v-if="errorCount(tab.id)" class="rounded-full bg-rose-100 px-2 py-0.5 text-xs text-rose-800" :aria-label="`${errorCount(tab.id)} Fehler`">{{ errorCount(tab.id) }}</span>
          </button>
        </div>
      </div>
      <p v-show="activeTab === 'daten'" class="mb-4 text-sm text-slate-500">MQTT und Influx lassen sich unabhängig aktivieren. Beim Abschalten bleiben die Zugangsdaten erhalten.</p>
      <div v-for="tab in tabs" v-show="activeTab === tab.id" :key="tab.id" :id="`setup-panel-${tab.id}`"
        role="tabpanel" :aria-labelledby="`setup-tab-${tab.id}`" tabindex="0"
        class="grid grid-cols-1 md:grid-cols-2 gap-6">

        <div v-if="tab.id === 'netzwerk'" class="bg-white p-6 rounded-[2rem] shadow-sm border border-slate-100 md:col-span-2">
          <h2 class="text-[11px] font-black text-blue-500 uppercase tracking-widest mb-6">Konnektivität</h2>
          <div class="space-y-4">
            <ConfigInput label="WLAN SSID" data-field="wlan_ssid" v-model="setup.wlan_ssid" icon="wifi" />
            <ConfigInput label="WLAN Passwort" data-field="wlan_password" v-model="setup.wlan_password" type="password" />
            <ConfigInput label="Wechselrichter IP" data-field="ip_wechselrichter" v-model="setup.ip_wechselrichter" placeholder="192.168..." />
            <div class="pt-4 border-t border-slate-50">
              <ConfigInput label="AMIS Reader IP" data-field="amisreader_ip" v-model="setup.amisreader_ip" />
              <ConfigInput label="AMIS Key" data-field="amisreader_key" v-model="setup.amisreader_key" />
            </div>
          </div>
        </div>

        <div v-if="tab.id === 'heizung'" class="bg-white p-6 rounded-[2rem] shadow-sm border border-slate-100">
          <h2 class="text-[11px] font-black text-rose-500 uppercase tracking-widest mb-6">Leistung & Regelung</h2>
          <div class="space-y-4">
            <ConfigInput label="Heizstab Leistung" data-field="heizstab_leistung" v-model="setup.heizstab_leistung" type="number" unit="W" />
            <div class="grid grid-cols-2 gap-3">
              <ConfigInput label="Temp Min / Heizplan-Ziel" data-field="heizstab_temp_min" v-model="setup.heizstab_temp_min" type="number" unit="°C" />
              <ConfigInput label="Temp Max" data-field="heizstab_temp_max" v-model="setup.heizstab_temp_max" type="number" unit="°C" />
            </div>
            <div class="grid grid-cols-2 gap-3">

              <ConfigInput label="Regel-Präzision (PID)" data-field="pid_epsilon" v-model="setup.pid_epsilon" type="number" step="0.01" />
              <ConfigInput label="Watt-Bias" data-field="watt_bias" v-model="setup.watt_bias" type="number" />
            </div>

            <div class="pt-2">
              <label class="text-[10px] font-bold text-slate-400 uppercase ml-1">Force Mode (Laden)</label>
              <select v-model.number="setup.heizstab_force" data-field="heizstab_force"
                class="w-full bg-slate-50 border border-slate-200 rounded-xl px-3 py-2.5 mt-1 focus:ring-2 focus:ring-rose-500 outline-none font-medium">
                <option :value="1">Erzwungen (Immer An)</option>
                <option :value="0">Automatik (PV-Überschuss)</option>
              </select>
            </div>
          </div>
        </div>

        <div v-if="tab.id === 'heizung'" class="bg-white p-6 rounded-[2rem] shadow-sm border border-slate-100">
          <h2 class="text-[11px] font-black text-amber-500 uppercase tracking-widest mb-6">Management & Hygiene</h2>
          <div class="space-y-4">
            <div class="p-4 bg-amber-50/50 rounded-2xl border border-amber-100">
              <ConfigInput label="Legionellen Ziel-Temp" data-field="legionellen_temp" v-model="setup.legionellen_temp" type="number" unit="°C" />
              <ConfigInput label="Legionellenintervall" data-field="legionellen_differenz" v-model="setup.legionellen_differenz" type="number" unit="Stunden" />
              <router-link to="/dashboard/legionellen" class="mt-3 inline-block text-sm font-semibold text-amber-800 underline">Fälligkeit und Zyklusstatus ansehen</router-link>
            </div>
            <div class="pt-4">
              <label class="text-[10px] font-bold text-slate-400 uppercase ml-1 text-emerald-600">
                Speicher-Konfiguration
              </label>

              <div
                class="flex items-center space-x-3 bg-slate-50 border border-slate-200 rounded-xl px-3 py-2.5 mt-1 mb-3">
                <input id="akku-checkbox" type="checkbox" data-field="akku_vorhanden" v-model="setup.akku_vorhanden" :true-value="true"
                  :false-value="false" class="w-5 h-5 accent-emerald-600 cursor-pointer" />
                <label for="akku-checkbox" class="text-sm font-medium text-slate-700 cursor-pointer">
                  Akku vorhanden
                </label>
              </div>

              <ConfigInput v-if="setup.akku_vorhanden" label="Priorität (0 = Heizpatrone zuerst, 1 = Akku zuerst)"
                data-field="akku_priori" v-model="setup.akku_priori" type="number" min="0" max="1" />
              <p v-if="setup.akku_vorhanden" class="mt-2 text-sm text-slate-500">
                Beide Modi schützen vor Akkuentladung im Automatikbetrieb. Akku zuerst:
                Heizfreigabe ab 90 %, erneute Sperre unter 88 %.
              </p>
            </div>
          </div>
        </div>

        <div v-if="tab.id === 'daten'" class="bg-white p-6 rounded-[2rem] shadow-sm border border-slate-100 md:col-span-2">
          <h2 class="text-[11px] font-black text-indigo-500 uppercase tracking-widest mb-6">Datenschnittstellen (MQTT &
            InfluxDB)</h2>
          <div class="grid grid-cols-1 md:grid-cols-2 gap-8">
            <div class="space-y-4">
              <p class="text-[10px] font-bold text-slate-300 -mb-2 italic">MQTT Broker</p>
              <label class="flex gap-2"><input type="checkbox" data-field="mqtt_enabled" v-model="setup.mqtt_enabled" :disabled="!capabilities.mqtt" /> MQTT aktivieren</label>
              <p v-if="!capabilities.mqtt" class="text-sm text-amber-700">In dieser Firmware nicht verfügbar.</p>
              <fieldset :disabled="!setup.mqtt_enabled || !capabilities.mqtt" class="space-y-4 disabled:opacity-50">
              <ConfigInput label="Hostname / IP" data-field="mqtt_server_ip" v-model="setup.mqtt_server_ip" />
              <ConfigInput label="Port" data-field="mqtt_port" v-model="setup.mqtt_port" type="number" min="1" max="65535" step="1" />
              <div class="grid grid-cols-2 gap-3">
                <ConfigInput label="User" data-field="mqtt_user" v-model="setup.mqtt_user" />
                <ConfigInput label="Passwort" data-field="mqtt_passwd" v-model="setup.mqtt_passwd" type="password" />
              </div>
              </fieldset>
              <label class="flex gap-2"><input type="checkbox" data-field="fronius_modbus_enabled" v-model="setup.fronius_modbus_enabled" :disabled="!setup.mqtt_enabled || !capabilities.mqtt" /> Fronius Smart Meter per Modbus zusätzlich erfassen</label>
              <p class="text-sm text-slate-500">Benötigt GEN24-IP im Feld Wechselrichter und Smart Meter mit Unit ID 200. Die Regelung verwendet weiterhin MQTT.</p>
              <p class="text-sm text-slate-500">Wechselrichter-IP: <span class="font-semibold">{{ setup.ip_wechselrichter || 'nicht eingetragen' }}</span>
                <button type="button" class="ml-1 font-semibold text-emerald-700 underline" @click="showError('ip_wechselrichter')">IP bearbeiten</button>
              </p>
            </div>
            <div class="space-y-4 border-l border-slate-50 md:pl-8">
              <p class="text-[10px] font-bold text-slate-300 -mb-2 italic">InfluxDB Time-Series</p>
              <label class="flex gap-2"><input type="checkbox" data-field="influx_enabled" v-model="setup.influx_enabled" :disabled="!capabilities.influx" /> Influx aktivieren</label>
              <p v-if="!capabilities.influx" class="text-sm text-amber-700">In dieser Firmware nicht verfügbar.</p>
              <fieldset :disabled="!setup.influx_enabled || !capabilities.influx" class="space-y-4 disabled:opacity-50">
              <ConfigInput label="Server URL" data-field="influx_server_ip" v-model="setup.influx_server_ip" placeholder="http://influx.local:8086" />
              <ConfigInput label="Organization" data-field="influx_org" v-model="setup.influx_org" />
              <ConfigInput label="Access Token" data-field="influx_token" v-model="setup.influx_token" type="password" />
              <ConfigInput label="Bucket" data-field="influx_bucket" v-model="setup.influx_bucket" />
              </fieldset>
            </div>
          </div>
        </div>

        <div v-if="tab.id === 'abfrage'" class="bg-white p-6 rounded-[2rem] shadow-sm border border-slate-100 md:col-span-2">
          <h2 class="font-bold mb-4">Adaptive Energy-Abfrage</h2>
          <div class="grid grid-cols-1 md:grid-cols-3 gap-4">
            <ConfigInput label="Normalintervall" data-field="energy_day_seconds" v-model="setup.energy_day_seconds" type="number" min="5" max="3600" step="1" unit="s" />
            <ConfigInput label="Intervall bei geringer PV-Leistung" data-field="energy_saving_seconds" v-model="setup.energy_saving_seconds" type="number" :min="setup.energy_day_seconds" max="86400" step="1" unit="s" />
            <ConfigInput label="Mindestdauer geringer PV-Leistung" data-field="energy_hold_seconds" v-model="setup.energy_hold_seconds" type="number" min="1" max="86400" step="1" unit="s" />
            <ConfigInput label="Sparbetrieb unter" data-field="energy_low_pv_watts" v-model="setup.energy_low_pv_watts" type="number" min="0" max="1000000" step="0.1" unit="W" />
            <ConfigInput label="Normalbetrieb über" data-field="energy_wake_pv_watts" v-model="setup.energy_wake_pv_watts" type="number" min="0" max="1000000" step="0.1" unit="W" />
          </div>
          <label class="flex gap-2 my-4"><input type="checkbox" data-field="energy_night_enabled" v-model="setup.energy_night_enabled" /> Nächtliche Abfragepause aktivieren</label>
          <fieldset :disabled="!setup.energy_night_enabled" class="flex gap-6 disabled:opacity-50">
            <label>Beginn <select v-model.number="setup.energy_night_start" data-field="energy_night_start"><option v-for="hour in 24" :key="hour" :value="hour - 1">{{ String(hour - 1).padStart(2, '0') }}:00</option></select></label>
            <label>Ende <select v-model.number="setup.energy_night_end" data-field="energy_night_end"><option v-for="hour in 24" :key="hour" :value="hour - 1">{{ String(hour - 1).padStart(2, '0') }}:00</option></select></label>
          </fieldset>
          <p class="mt-3 text-sm text-slate-500">Während der Pause entfallen Energy-Abfragen, außer ein aktives Tarifintervall oder eine begrenzte Notfallheizung benötigt Netzwerte. Gleiche Start- und Endzeit bedeutet keine Pause.</p>
        </div>

        <div v-if="tab.id === 'heizung' || tab.id === 'abfrage'" class="bg-white p-6 rounded-[2rem] shadow-sm border border-slate-100 md:col-span-2 flex flex-wrap gap-4">
          <router-link v-if="tab.id === 'heizung'" to="/dashboard/tagesplan" class="font-semibold text-emerald-700 underline">Tagesplan</router-link>
          <router-link v-if="tab.id === 'abfrage'" to="/energie/netzbezug" class="font-semibold text-indigo-700 underline">Viertelstundenbezug und Verlauf</router-link>
        </div>

      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, onMounted, onUnmounted, nextTick } from 'vue';
import ConfigInput from '../components/ConfigInput.vue'; // Eine kleine Hilfs-Komponente
import StatusToast from '../components/StatusToast.vue'; // Importieren

const notify = (msg, type = 'success', timeout = 4000) => {
  statusMsg.value = msg;
  statusClass.value = type;
  if (timeout > 0) {
    setTimeout(() => statusMsg.value = '', timeout);
  }
};

const statusMsg = ref('');
const statusClass = ref('');
const tabs = [
  { id: 'netzwerk', label: 'Netzwerk & Geräte' },
  { id: 'heizung', label: 'Heizung & Speicher' },
  { id: 'daten', label: 'Datendienste' },
  { id: 'abfrage', label: 'Abfrage & Zeiten' }
];
const activeTab = ref('netzwerk');
const fieldsByTab = {
  netzwerk: ['wlan_ssid', 'wlan_password', 'ip_wechselrichter', 'amisreader_ip', 'amisreader_key'],
  heizung: ['heizstab_leistung', 'heizstab_temp_min', 'heizstab_temp_max', 'pid_epsilon', 'watt_bias', 'heizstab_force', 'legionellen_temp', 'legionellen_differenz', 'akku_vorhanden', 'akku_priori'],
  daten: ['mqtt_enabled', 'fronius_modbus_enabled', 'mqtt_server_ip', 'mqtt_port', 'mqtt_user', 'mqtt_passwd', 'influx_enabled', 'influx_server_ip', 'influx_org', 'influx_token', 'influx_bucket'],
  abfrage: ['energy_day_seconds', 'energy_saving_seconds', 'energy_hold_seconds', 'energy_low_pv_watts', 'energy_wake_pv_watts', 'energy_night_enabled', 'energy_night_start', 'energy_night_end']
};
const tabForField = field => Object.keys(fieldsByTab).find(tab => fieldsByTab[tab].includes(field));
const errorCount = tab => validationErrors.value.filter(error => tabForField(error.field) === tab).length;
const showError = async field => {
  activeTab.value = tabForField(field) || activeTab.value;
  await nextTick();
  [...document.querySelectorAll('[data-field]')].find(input => input.dataset.field === field)?.focus();
};
const onTabKeydown = (event, id) => {
  if (!['ArrowLeft', 'ArrowRight', 'Home', 'End'].includes(event.key)) return;
  event.preventDefault();
  const index = tabs.findIndex(tab => tab.id === id);
  const next = event.key === 'Home' ? 0 : event.key === 'End' ? tabs.length - 1
    : (index + (event.key === 'ArrowRight' ? 1 : -1) + tabs.length) % tabs.length;
  activeTab.value = tabs[next].id;
  nextTick(() => document.getElementById(`setup-tab-${tabs[next].id}`)?.focus());
};
const setup = ref({
  // Netzwerk & Kommunikation
  wlan_ssid: '',
  wlan_password: '',
  ip_wechselrichter: '',
  amisreader_ip: '',
  amisreader_key: '',

  // Heizstab & Temperatur
  heizstab_leistung: 0,
  heizstab_temp_min: 0,
  heizstab_temp_max: 0,
  heizstab_force: 0,

  // Hygiene & Legionellen
  legionellen_temp: 65,
  legionellen_differenz: 5,

  // Energiemanagement
  akku_vorhanden: false,
  akku_priori: 1,

  // Daten-Schnittstellen (MQTT / Influx)
  mqtt_enabled: false,
  fronius_modbus_enabled: false,
  mqtt_port: 1883,
  influx_enabled: false,
  energy_day_seconds: 40,
  energy_saving_seconds: 300,
  energy_night_enabled: true,
  energy_night_start: 23,
  energy_night_end: 5,
  energy_low_pv_watts: 20,
  energy_wake_pv_watts: 50,
  energy_hold_seconds: 300,
  mqtt_server_ip: '',
  mqtt_user: '',
  mqtt_passwd: '',
  influx_server_ip: '',
  influx_token: '',
  influx_org: '',
  influx_bucket: '',

  // Regelungstechnik
  pid_epsilon: 0.1,
  watt_bias: 0
});

const capabilities = ref({ mqtt: false, influx: false });
const runtimeState = ref({});
const applyMessage = ref('');
const saving = ref(false);
const props = defineProps({ liveData: { type: Object, default: () => ({}) }, isConnected: Boolean });
let pollTimer;
let disposed = false;

const updateState = data => {
  capabilities.value = data.capabilities || { mqtt: false, influx: false };
  runtimeState.value = data.state || {};
  if (data.source === 'defaults') { applyMessage.value = 'Standardwerte geladen; noch nicht gespeichert.'; return; }
  applyMessage.value = runtimeState.value.pending ? 'Gespeichert; Übernahme durch die Dienste steht aus.' : 'Gespeicherte Einstellungen sind übernommen.';
};
const pollApplied = (revision, attempt = 0) => {
  clearTimeout(pollTimer);
  pollTimer = setTimeout(async () => {
    if (disposed) return;
    try {
      const response = await fetch('/getSetup');
      const data = await response.json();
      if (disposed) return;
      if (response.ok && data.error?.code === 1) {
        updateState(data); // Do not overwrite edits made while polling.
        if (data.state?.savedRevision === revision && !data.state.pending) return;
      }
    } catch { /* A restart temporarily interrupts the connection. */ }
    if (!disposed && attempt < 29) pollApplied(revision, attempt + 1);
    else if (!disposed) applyMessage.value = 'Übernahme noch nicht bestätigt. Verbindung oder Gerätestatus prüfen.';
  }, 2000);
};

const load = async () => {
  try {
    const res = await fetch('/getSetup');
    const data = await res.json();
    if (data.error.code !== 1) {
      notify("Fehler beim Laden: " + (data.error.msg || "Unbekannt"), "error");
      return;
    }
    let result = data.result;
    // ESP32 sendet akku_vorhanden als Zahl (0/1) oder bool → auf true/false normalisieren
    if (typeof result.akku_vorhanden === 'number') {
      result.akku_vorhanden = result.akku_vorhanden !== 0;
    }
    // This view submits only its own fields. The other views save their own
    // patches, so stale browser tabs cannot overwrite plan/demand settings.
    setup.value = Object.fromEntries(Object.keys(setup.value).map(key => [key, result[key] ?? setup.value[key]]));
    updateState(data);


    notify(data.warning || "Konfiguration erfolgreich geladen!", data.warning ? "info" : "success");
  } catch (e) {
    notify("Keine Verbindung zum ESP32.", "error");
    console.error("Fetch-Error:", e);
  }
};

const validationErrors = ref([]);

const pushToESP = async () => {
  if (saving.value) return;
  saving.value = true;
  clearTimeout(pollTimer);
  validationErrors.value = [];
  statusMsg.value = "Speichere...";

  try {
    const res = await fetch('/storeSetup', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(setup.value)
    });
    const data = await res.json();
    console.log("storeSetup - returned data:", data);
    if (data.done) {
      const warnings = Array.isArray(data.warnings) ? data.warnings : [];
      applyMessage.value = data.apply === 'restart_required' ? 'Gespeichert; Gerät startet neu.' : 'Gespeichert; Übernahme läuft.';
      notify(warnings.length ? warnings.join(' ') : applyMessage.value, warnings.length ? 'info' : 'success', warnings.length ? 0 : 4000);
      pollApplied(data.revision);

    } else {
      validationErrors.value = Array.isArray(data.errors) ? data.errors : [];
      const firstTab = validationErrors.value.map(error => tabForField(error.field)).find(Boolean);
      if (firstTab) activeTab.value = firstTab;
      notify(data.error || "Fehler beim Speichern der Konfiguration!", "error", 0);
      if (data.error) {
        console.error("Error in storing setup: ", data.error);
      }
    }
  } catch (e) {
    notify("Fehler beim Speichern der Konfiguration!", "error");
    console.log("Fehlerdetails:", e);
  } finally {
    saving.value = false;
  }
};

onMounted(load);
onUnmounted(() => { disposed = true; clearTimeout(pollTimer); });
</script>
