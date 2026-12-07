<template>
  <section v-if="network" class="mb-6 rounded-2xl border border-slate-200 bg-white/80 px-4 py-3 text-sm text-slate-700">
    <div class="flex flex-wrap items-center gap-x-3 gap-y-1">
      <span class="font-bold">WLAN</span>
      <span :class="network.connected ? 'text-emerald-700' : 'text-rose-700'">
        {{ network.connected ? 'Verbunden' : 'Nicht verbunden' }}
      </span>
      <span v-if="network.ssid">{{ network.ssid }}</span>
      <span v-if="network.connected">{{ network.rssi }} dBm</span>
      <span v-if="network.apActive" class="rounded bg-amber-100 px-2 py-0.5 text-amber-800">Setup-AP aktiv</span>
      <span v-if="mqtt?.enabled" class="ml-auto" :class="mqtt.connected ? 'text-emerald-700' : 'text-rose-700'">
        MQTT: {{ mqtt.connected ? 'verbunden' : 'nicht verbunden' }}
      </span>
    </div>
    <details class="mt-2 text-xs text-slate-600">
      <summary class="cursor-pointer font-semibold">Netzwerkdiagnose</summary>
      <dl class="mt-2 grid grid-cols-1 gap-x-4 gap-y-1 sm:grid-cols-2">
        <div><dt class="inline font-semibold">IP:</dt> <dd class="inline">{{ network.ip || '–' }}</dd></div>
        <div><dt class="inline font-semibold">Zugangspunkt:</dt> <dd class="inline">{{ network.bssid || '–' }}</dd></div>
        <div><dt class="inline font-semibold">Kanal:</dt> <dd class="inline">{{ network.channel || '–' }}</dd></div>
        <div><dt class="inline font-semibold">Signal:</dt> <dd class="inline">{{ network.connected ? `${network.rssi} dBm` : '–' }}</dd></div>
        <div><dt class="inline font-semibold">WLAN-Abbrüche:</dt> <dd class="inline">{{ network.disconnectCount ?? 0 }}</dd></div>
        <div><dt class="inline font-semibold">AP-Fallbacks:</dt> <dd class="inline">{{ network.apFallbackCount ?? 0 }}</dd></div>
        <div v-if="mqtt?.enabled"><dt class="inline font-semibold">MQTT-Verbindungen:</dt> <dd class="inline">{{ mqtt.connections ?? 0 }}</dd></div>
        <div><dt class="inline font-semibold">Letzter Abbruchgrund:</dt> <dd class="inline">{{ network.lastDisconnectReason || '–' }}</dd></div>
      </dl>
      <p class="mt-2 text-slate-500">Die Zähler bleiben bei einem Neustart erhalten; nach einer Stromunterbrechung können sie zurückgesetzt sein.</p>
    </details>
  </section>
</template>

<script setup>
defineProps({
  network: { type: Object, default: null },
  mqtt: { type: Object, default: null },
});
</script>
