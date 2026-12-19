<template>
  <div class="min-h-screen bg-[#f1f5f9] p-4 md:p-8 text-slate-900">
    <SystemStatusHeader :is-connected="isConnected" :error-list="errorList" />

    <nav aria-label="Dashboard-Bereiche" class="mb-6 overflow-x-auto rounded-2xl bg-white p-2 shadow-sm">
      <div class="flex w-max min-w-full gap-1">
        <router-link
          v-for="tab in tabs" :key="tab.id" :to="'/dashboard/' + tab.id"
          :aria-current="activeTab === tab.id ? 'page' : undefined"
          class="whitespace-nowrap rounded-xl px-4 py-3 text-sm font-semibold text-slate-600 hover:bg-slate-100 focus-visible:outline-2 focus-visible:outline-emerald-600"
          :class="activeTab === tab.id ? 'bg-emerald-600 text-white hover:bg-emerald-700' : ''"
        >{{ tab.label }}</router-link>
      </div>
    </nav>

    <p v-if="!liveData" role="status" class="rounded-2xl bg-white p-6 text-slate-600">Warte auf Live-Daten.</p>
    <section v-else-if="activeTab === 'boiler'" aria-label="Boilermanagement" class="space-y-6">
      <BoilerPanel :live-data="liveData" />
      <HeatingPlanSummary :plan="liveData?.heatingPlan" />
    </section>

    <section v-else-if="activeTab === 'energie'" aria-label="Live-Energiebilanz" class="space-y-6">
      <details class="rounded-xl bg-white px-4 py-3 text-sm text-slate-600 shadow-sm">
        <summary class="cursor-pointer font-semibold" :class="liveData?.energyQuality?.valid ? 'text-emerald-700' : 'text-amber-700'">
          Live-Messung: {{ liveData?.energyQuality?.valid && isConnected ? 'aktuell' : 'nicht verfügbar oder veraltet' }}
          · {{ liveData?.energyQuality?.source || dataSource || 'keine Quelle' }}
        </summary>
        <p class="mt-2">Alter: {{ liveData?.energyQuality?.ageMs == null ? 'unbekannt' : Math.round(liveData.energyQuality.ageMs / 1000) + ' s' }}
          · Messzeit: {{ liveData?.energyQuality?.sampledAt ? new Date(liveData.energyQuality.sampledAt * 1000).toLocaleString('de-AT') : 'unbekannt' }}</p>
        <p>Wetterprognose: {{ liveData?.forecastQuality?.valid ? 'gültig' : 'nicht verfügbar' }}
          <span v-if="liveData?.forecastQuality?.validUntil">· gültig bis {{ new Date(liveData.forecastQuality.validUntil * 1000).toLocaleString('de-AT') }}</span>
        </p>
        <p class="mt-1 text-xs">Zählerstände und die Qualität einzelner MQTT-Werte stehen unter Energie → Bilanz.</p>
      </details>
      <div class="grid grid-cols-1 gap-6 lg:grid-cols-12">
        <div class="rounded-3xl bg-white p-5 shadow-sm lg:col-span-8 md:p-8">
          <div class="mb-6 flex items-center justify-between gap-3">
            <h2 class="text-lg font-bold">Live-Energiebilanz</h2>
            <DataSourceBadge :source="dataSource" />
          </div>
          <EnergyBalanceFronius v-if="isRichSource" :live-data="liveData" />
          <EnergyBalanceAmis v-else-if="isAmis" :live-data="liveData" />
          <EnergyBalanceFallback v-else />
        </div>
        <div v-if="isRichSource" class="lg:col-span-4">
          <EnergyBalanceBattery :live-data="liveData" />
        </div>
      </div>
      <GridDemandSummary :demand="liveData?.gridDemand" :loads="liveData?.externalLoads" />
      <router-link to="/energie/netzbezug" class="inline-block font-semibold text-indigo-700 underline">Netzbezug und Viertelstundenlimit ansehen</router-link>
      <router-link to="/energie/bilanz" class="ml-4 inline-block font-semibold text-indigo-700 underline">Tagesbilanz ansehen</router-link>
    </section>

    <HeatingPlanView v-else-if="activeTab === 'tagesplan'" :live-data="liveData" :is-connected="isConnected" />
    <LegionellaCycleView v-else-if="activeTab === 'legionellen'" :live-data="liveData" :is-connected="isConnected" />

    <section v-else-if="activeTab === 'vorhersage'" aria-label="Energievorhersage" class="space-y-6">
      <div class="flex flex-wrap gap-3 text-sm">
        <span class="rounded-xl bg-white px-4 py-3 shadow-sm">Wettervorhersage: <strong>{{ liveData?.weatherPredictionUsed ? 'aktiv' : 'inaktiv' }}</strong></span>
        <span class="rounded-xl bg-white px-4 py-3 shadow-sm">Frühheizung: <strong>{{ liveData?.earlyHeatingMode ? 'aktiv' : 'inaktiv' }}</strong></span>
      </div>
      <EnergyForecast :live-data="liveData" />
    </section>

    <section v-else aria-label="Netzwerkmanagement" class="space-y-6">
      <NetworkDiagnostics :network="liveData?.network" :mqtt="liveData?.mqtt" />
      <MqttActivity v-if="liveData?.mqtt?.enabled" :mqtt="liveData.mqtt" :is-connected="isConnected" />
      <div class="rounded-2xl bg-white p-6 shadow-sm">
        <h2 class="text-lg font-bold">Netzwerk und Datenquellen</h2>
        <p class="mt-2 text-sm text-slate-600">WLAN, MQTT, Wechselrichter und weitere Datenquellen werden im Setup konfiguriert.</p>
        <router-link to="/setup" class="mt-4 inline-block rounded-xl bg-emerald-600 px-4 py-2 font-semibold text-white">Setup öffnen</router-link>
      </div>
    </section>
  </div>
</template>

<script setup>
import { computed } from 'vue';
import { useRoute } from 'vue-router';
import DataSourceBadge from '../components/DataSourceBadge.vue';
import EnergyBalanceFronius from '../components/EnergyBalanceFronius.vue';
import EnergyBalanceAmis from '../components/EnergyBalanceAmis.vue';
import EnergyBalanceFallback from '../components/EnergyBalanceFallback.vue';
import EnergyBalanceBattery from '../components/EnergyBalanceBattery.vue';
import SystemStatusHeader from '../components/home/SystemStatusHeader.vue';
import NetworkDiagnostics from '../components/home/NetworkDiagnostics.vue';
import MqttActivity from '../components/home/MqttActivity.vue';
import GridDemandSummary from '../components/home/GridDemandSummary.vue';
import EnergyForecast from '../components/home/EnergyForecast.vue';
import BoilerPanel from '../components/home/BoilerPanel.vue';
import HeatingPlanSummary from '../components/home/HeatingPlanSummary.vue';
import HeatingPlanView from './HeatingPlanView.vue';
import LegionellaCycleView from './LegionellaCycleView.vue';

const tabs = [
  { id: 'boiler', label: 'Boilermanagement' },
  { id: 'energie', label: 'Live-Energiebilanz' },
  { id: 'tagesplan', label: 'Tagesplan' },
  { id: 'legionellen', label: 'Legionellenzyklus' },
  { id: 'vorhersage', label: 'Energievorhersage' },
  { id: 'netzwerk', label: 'Netzwerkmanagement' },
];

const props = defineProps({ liveData: Object, isConnected: Boolean });
const route = useRoute();
const activeTab = computed(() => tabs.some(tab => tab.id === route.params.tab) ? route.params.tab : 'boiler');
const dataSource = computed(() => props.liveData?.dataSource ?? null);
const isRichSource = computed(() => ['fronius', 'modbus', 'huawei', 'loxone'].includes(dataSource.value));
const isAmis = computed(() => dataSource.value === 'amis');

const errorDefinitions = {
  1: 'MicroCard', 2: 'Flash Speicher', 4: 'Modbus/Wechselrichter',
  8: 'Temperatur Sensorik', 16: 'Boiler Heizung nicht aktiv',
  32: 'Amis Reader', 64: 'MQTT Schnittstelle', 128: 'InfluxDB Schnittstelle',
  256: 'Watt Bias AKTIV', 512: 'Manuelle Heizung',
};
const errorList = computed(() => {
  const bits = Number(props.liveData?.errors);
  if (!Number.isFinite(bits)) return [];
  return Object.entries(errorDefinitions)
    .filter(([bit]) => (bits & Number(bit)) === Number(bit))
    .map(([, label]) => label);
});
</script>
