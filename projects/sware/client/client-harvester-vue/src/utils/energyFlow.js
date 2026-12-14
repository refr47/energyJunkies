// Farben beschreiben den Energiefluss, nicht das Vorzeichen der Rohdaten.
// Blau: Erzeugung / Einspeisung. Rot: Verbrauch / Bezug. Grau: kein Fluss.
export const flowStyles = {
  generation: {
    text: 'text-blue-700',
    border: 'border-blue-300',
    surface: 'bg-blue-50',
    bar: 'bg-blue-600',
  },
  consumption: {
    text: 'text-red-700',
    border: 'border-red-300',
    surface: 'bg-red-50',
    bar: 'bg-red-600',
  },
  neutral: {
    text: 'text-slate-700',
    border: 'border-slate-300',
    surface: 'bg-slate-50',
    bar: 'bg-slate-500',
  },
};

// Bei beiden Zählern bedeutet ein negativer Netzsaldo Einspeisung.
export const gridFlow = (value) => {
  const amount = Math.round(Number(value));
  if (value == null || !Number.isFinite(amount) || amount === 0) return 'neutral';
  return amount < 0 ? 'generation' : 'consumption';
};

export const gridLabel = (value) => {
  const flow = gridFlow(value);
  return flow === 'generation' ? 'Einspeisung'
    : flow === 'consumption' ? 'Bezug' : 'Ausgeglichen';
};
