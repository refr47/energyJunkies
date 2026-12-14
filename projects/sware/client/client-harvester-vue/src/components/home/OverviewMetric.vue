<template>
  <article class="min-w-0 rounded-2xl border bg-white p-4 shadow-sm sm:p-5" :class="colors.border">
    <div class="flex items-start justify-between gap-3">
      <div class="min-w-0">
        <h3 class="text-sm font-semibold text-slate-700">{{ metric.label }}</h3>
        <p v-if="metric.detail" class="mt-1 text-xs font-medium text-slate-600">{{ metric.detail }}</p>
      </div>
      <span class="flex h-10 w-10 shrink-0 items-center justify-center rounded-xl" :class="[colors.surface, colors.text]" aria-hidden="true">
        <svg v-if="metric.icon === 'solar'" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" class="h-6 w-6">
          <circle cx="12" cy="12" r="4" /><path d="M12 2v3m0 14v3M2 12h3m14 0h3M4.9 4.9 7 7m10 10 2.1 2.1M19.1 4.9 17 7M7 17l-2.1 2.1" />
        </svg>
        <svg v-else-if="metric.icon === 'home'" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" class="h-6 w-6">
          <path d="m3 11 9-8 9 8v9a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1v-9Z" /><path d="M9 21v-7h6v7" />
        </svg>
        <svg v-else-if="metric.icon === 'grid'" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" class="h-6 w-6" :class="metric.tone === 'generation' ? 'rotate-180' : ''">
          <path v-if="metric.tone === 'neutral'" d="M3 8h18M3 16h18" />
          <path v-else d="M3 12h18m-6-6 6 6-6 6" />
        </svg>
        <svg v-else-if="metric.icon === 'battery'" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" class="h-6 w-6">
          <rect x="2" y="6" width="18" height="12" rx="2" /><path d="M22 10v4M5 9v6m4-6v6m4-6v6" />
        </svg>
        <svg v-else-if="metric.icon === 'temperature'" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" class="h-6 w-6">
          <path d="M9 14V5a3 3 0 0 1 6 0v9a5 5 0 1 1-6 0Z" /><path d="M12 8v9" />
        </svg>
        <svg v-else viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" class="h-6 w-6">
          <circle cx="12" cy="12" r="9" /><path d="M12 8v4m0 4h.01" />
        </svg>
      </span>
    </div>
    <p class="mt-4 break-words text-2xl font-bold tabular-nums sm:text-3xl" :class="colors.text">{{ metric.value }}</p>
    <div v-if="metric.percent != null" class="mt-4">
      <div class="h-2.5 overflow-hidden rounded-full bg-slate-200" aria-hidden="true">
        <div class="h-full rounded-full transition-[width] duration-300" :class="colors.bar" :style="{ width: metric.percent + '%' }"></div>
      </div>
      <p v-if="metric.scaleLabel" class="mt-2 text-xs text-slate-600">{{ metric.scaleLabel }}</p>
    </div>
  </article>
</template>

<script setup>
import { computed } from 'vue';
import { flowStyles } from '../../utils/energyFlow.js';

const props = defineProps({ metric: { type: Object, required: true } });
const colors = computed(() => flowStyles[props.metric.tone] || flowStyles.neutral);
</script>
