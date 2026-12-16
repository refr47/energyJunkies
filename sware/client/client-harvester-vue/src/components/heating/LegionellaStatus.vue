<template>
  <section class="bg-white p-6 rounded-3xl shadow-sm space-y-3" aria-labelledby="legionella-status">
    <div class="flex flex-wrap items-center justify-between gap-2">
      <h2 id="legionella-status" class="font-bold text-lg">Legionellenzyklus</h2>
      <span class="rounded-full px-3 py-1 text-sm font-semibold" :class="statusClass">{{ statusText }}</span>
    </div>
    <p class="text-sm text-slate-600">Eigenständiger Zyklus mit Vorrang vor dem Tagesplan. Temperatur- und Netzbezugsgrenzen bleiben wirksam.</p>
    <p v-if="!connected" class="text-sm text-amber-700">Verbindung unterbrochen; die Werte können veraltet sein.</p>
    <div v-if="plan" class="grid sm:grid-cols-2 gap-3 text-sm">
      <p>Aktuell / Ziel: <strong>{{ temperature(plan.legionellaCurrentC) }} / {{ temperature(plan.legionellaTargetC) }}</strong></p>
      <p>Geschätzte Heizdauer: <strong>{{ plan.legionellaEstimatedSeconds ? `${Math.ceil(plan.legionellaEstimatedSeconds / 60)} min` : '–' }}</strong></p>
      <p>Geplanter Start: <strong>{{ dateTime(plan.legionellaPlannedStart) }}</strong></p>
      <p>Spätestens fällig: <strong>{{ dateTime(plan.legionellaNextDue) }}</strong></p>
      <p class="sm:col-span-2">Letztes erreichtes Ziel: <strong>{{ dateTime(plan.legionellaLastSuccess) }}</strong></p>
    </div>
    <p v-if="plan?.legionellaStatus === 'blockedDemand'" class="text-sm text-rose-700">Das Netzbezugslimit gibt derzeit keine Heizleistung frei.</p>
    <p v-else-if="plan?.legionellaStatus === 'blockedSafety'" class="text-sm text-rose-700">Temperatursensor oder absolute Temperaturgrenze sperrt die Heizung.</p>
    <p v-else-if="plan?.legionellaStatus === 'timeInvalid'" class="text-sm text-amber-700">Uhrzeit nicht synchronisiert; der geplante Termin ist nicht verfügbar.</p>
    <p v-else-if="plan?.legionellaStatus === 'manualOverride'" class="text-sm text-amber-700">Manuelle Steuerung unterbricht den geplanten Zyklus.</p>
    <p class="text-xs text-slate-500">Die Dauer ist eine Schätzung aus Boilerinhalt, Temperatur und Heizstableistung. „Ziel erreicht“ bezieht sich auf den gemessenen Boilerwert.</p>
  </section>
</template>

<script setup>
import { computed } from 'vue';
const props = defineProps({ plan: Object, connected: Boolean });
const labels = {
  disabled: 'Ausgeschaltet', sensorInvalid: 'Sensorfehler', timeInvalid: 'Uhrzeit fehlt',
  scheduled: 'Geplant', start: 'Start fällig', due: 'Überfällig', heating: 'Heizt',
  waitingPower: 'Wartet auf Leistung', blockedDemand: 'Durch Bezugslimit blockiert',
  blockedSafety: 'Sicherheitssperre', manualOverride: 'Manuell unterbrochen'
};
const statusText = computed(() => props.plan ? labels[props.plan.legionellaStatus] || 'Status unbekannt' : 'Warte auf Live-Daten');
const statusClass = computed(() => ['due', 'blockedDemand', 'blockedSafety'].includes(props.plan?.legionellaStatus)
  ? 'bg-rose-100 text-rose-800' : props.plan?.legionellaStatus === 'heating'
    ? 'bg-emerald-100 text-emerald-800' : 'bg-amber-100 text-amber-800');
const dateTime = seconds => seconds ? new Date(seconds * 1000).toLocaleString('de-DE', { dateStyle: 'short', timeStyle: 'short' }) : '–';
const temperature = c => Number.isFinite(c) && c >= 0 ? `${c} °C` : '–';
</script>
