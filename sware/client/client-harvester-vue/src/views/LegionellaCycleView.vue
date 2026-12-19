<template>
  <div class="mx-auto max-w-5xl space-y-6">
    <LegionellaStatus :plan="liveData?.heatingPlan" :connected="isConnected" />
    <section class="space-y-4 rounded-3xl bg-white p-6 shadow-sm">
      <h2 class="text-lg font-bold">Zyklus einstellen</h2>
      <div class="grid gap-4 sm:grid-cols-2">
        <ConfigInput label="Zieltemperatur" v-model="values.legionellen_temp" type="number" unit="°C" />
        <ConfigInput label="Intervall" v-model="values.legionellen_differenz" type="number" unit="Stunden" />
      </div>
      <button type="button" :disabled="saving || loading" @click="save" class="rounded-xl bg-emerald-600 px-5 py-3 font-semibold text-white disabled:opacity-50">Zyklus-Einstellungen speichern</button>
      <p role="status" class="text-sm text-slate-700">{{ message }}</p>
      <ul v-if="errors.length" role="alert" class="list-disc pl-5 text-rose-700">
        <li v-for="error in errors" :key="error.field">{{ error.field }}: {{ error.message }}</li>
      </ul>
    </section>
  </div>
</template>

<script setup>
import { onMounted } from 'vue';
import ConfigInput from '../components/ConfigInput.vue';
import LegionellaStatus from '../components/heating/LegionellaStatus.vue';
import { useSetupPatch } from '../composables/useSetupPatch';

defineProps({ liveData: Object, isConnected: Boolean });
const { values, loading, saving, message, errors, load, save } = useSetupPatch({
  legionellen_temp: 65,
  legionellen_differenz: 5,
});
onMounted(load);
</script>
