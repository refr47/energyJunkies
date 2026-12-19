<template>
  <div v-if="plan && plan.status !== 'disabled'" class="mb-4 rounded-2xl bg-white border border-slate-200 p-4 flex flex-wrap items-center justify-between gap-2 text-sm">
    <p><strong>Tagesplan:</strong> {{ status }}</p>
    <div class="flex gap-4"><router-link to="/dashboard/tagesplan" class="text-emerald-700 underline">Plan</router-link><router-link to="/energie/netzbezug" class="text-indigo-700 underline">Bezugslimit</router-link></div>
  </div>
  <div v-if="legionellaAlert" class="mb-4 rounded-2xl border p-4 flex flex-wrap items-center justify-between gap-2 text-sm"
    :class="legionellaAlert === 'heating' ? 'bg-emerald-50 border-emerald-200 text-emerald-900' : 'bg-amber-50 border-amber-200 text-amber-900'">
    <p><strong>Legionellenzyklus:</strong> {{ legionellaLabels[legionellaAlert] }}</p>
    <router-link to="/dashboard/legionellen" class="font-semibold underline">Details ansehen</router-link>
  </div>
</template>

<script setup>
import { computed } from 'vue';
const props = defineProps({ plan: Object });
const labels = {
  outsideWindow: 'außerhalb des Tarifintervalls', atTarget: 'Zieltemperatur erreicht',
  waitingLoad: 'wartet wegen hoher Hauslast', heating: 'Heizen freigegeben',
  deadline: 'spätester Heizbeginn erreicht', emergency: 'Notfallheizung angefordert',
  blockedDemand: 'Heizen durch Bezugslimit blockiert', timeInvalid: 'Uhrzeit ungültig',
  sensorInvalid: 'Temperatursensor ungültig'
};
const status = computed(() => labels[props.plan?.status] || 'Status unbekannt');
const legionellaLabels = {
  start: 'Start fällig', due: 'Fälligkeit erreicht', heating: 'Heizt',
  waitingPower: 'Wartet auf Leistung', blockedDemand: 'Durch Bezugslimit blockiert',
  blockedSafety: 'Sicherheitssperre', manualOverride: 'Manuell unterbrochen'
};
const legionellaAlert = computed(() => legionellaLabels[props.plan?.legionellaStatus]
  ? props.plan.legionellaStatus : null);
</script>
