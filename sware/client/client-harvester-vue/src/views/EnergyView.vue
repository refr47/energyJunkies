<template>
  <div class="max-w-7xl mx-auto px-4 py-6 md:px-8">
    <h1 class="text-3xl font-bold text-slate-800">Energie</h1>
    <nav class="mt-6 overflow-x-auto border-b border-slate-200" aria-label="Energie-Bereiche">
      <div class="flex min-w-max gap-2" role="tablist">
        <router-link v-for="(tab, index) in tabs" :key="tab.path" :to="tab.path" role="tab"
          :id="`energy-tab-${index}`" :aria-controls="`energy-panel-${index}`"
          :aria-selected="activeIndex === index" :tabindex="activeIndex === index ? 0 : -1"
          :class="activeIndex === index ? 'border-indigo-600 text-indigo-700' : 'border-transparent text-slate-600 hover:text-slate-900'"
          class="whitespace-nowrap border-b-2 px-4 py-3 font-semibold focus-visible:outline-2 focus-visible:outline-indigo-600"
          @keydown="onTabKeydown($event, index)">{{ tab.label }}</router-link>
      </div>
    </nav>
    <section :id="`energy-panel-${activeIndex}`" role="tabpanel" :aria-labelledby="`energy-tab-${activeIndex}`" tabindex="0">
      <PiEnergyOverview v-if="activeIndex === 0 || activeIndex === 3" :key="activeIndex" :mode="activeIndex === 0 ? 'balance' : 'forecast'" />
      <GridDemandView v-else-if="activeIndex === 1" :live-data="liveData" :is-connected="isConnected" />
      <GridDemandHistoryView v-else />
    </section>
  </div>
</template>

<script setup>
import { computed, nextTick } from 'vue';
import { useRoute, useRouter } from 'vue-router';
import GridDemandView from './GridDemandView.vue';
import GridDemandHistoryView from './GridDemandHistoryView.vue';
import PiEnergyOverview from '../components/home/PiEnergyOverview.vue';

defineProps({ liveData: Object, isConnected: Boolean });
const route = useRoute();
const router = useRouter();
const tabs = [
  { path: '/energie/bilanz', label: 'Bilanz' },
  { path: '/energie/netzbezug', label: 'Netzbezug' },
  { path: '/energie/verlauf', label: 'Viertelstundenverlauf' },
  { path: '/energie/prognose', label: 'PV-Prognose' }
];
const activeIndex = computed(() => Math.max(0, tabs.findIndex(tab => tab.path === route.path)));

const onTabKeydown = async (event, index) => {
  if (!['ArrowLeft', 'ArrowRight', 'Home', 'End'].includes(event.key)) return;
  event.preventDefault();
  const next = event.key === 'Home' ? 0 : event.key === 'End' ? tabs.length - 1
    : (index + (event.key === 'ArrowRight' ? 1 : -1) + tabs.length) % tabs.length;
  await router.push(tabs[next].path);
  await nextTick();
  document.getElementById(`energy-tab-${next}`)?.focus();
};
</script>
