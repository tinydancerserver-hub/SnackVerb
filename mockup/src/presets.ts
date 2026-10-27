import { defaultState, PARAMS, type ContinuousId, type PluginState } from './params'

export interface Preset {
  name: string
  factory: boolean
  state: PluginState
}

function make(name: string, patch: Partial<Record<ContinuousId, number>>, rest: Partial<Omit<PluginState, 'values'>> = {}): Preset {
  const base = defaultState()
  return { name, factory: true, state: { ...base, ...rest, values: { ...base.values, ...patch } } }
}

export const FACTORY_PRESETS: Preset[] = [
  make('Init', {}),
  make('Hall', { size: 85, decay: 3.8, predelay: 32, mix: 30, damping: 40, highcut: 10000, width: 100, modulation: 30 }),
  make('Room', { size: 35, decay: 0.8, predelay: 8, mix: 25, damping: 55, highcut: 9000, width: 80, modulation: 10 }),
  make('Plate', { size: 55, decay: 2.2, predelay: 0, mix: 35, damping: 20, lowcut: 150, highcut: 16000, width: 100, modulation: 45 }),
  make('Reverse Swell', { size: 75, decay: 4.5, predelay: 0, mix: 50, damping: 45, width: 100, modulation: 35 }, { mode: 'swell', sync: '1/2' }),
  make('Reverse Hit', { size: 70, decay: 3, predelay: 0, mix: 60, damping: 35, lowcut: 120, width: 90, modulation: 20 }, { mode: 'true', sync: '1/4' }),
]

const STORAGE_KEY = 'snackverb.userPresets'

export function loadUserPresets(): Preset[] {
  try {
    const raw = localStorage.getItem(STORAGE_KEY)
    return raw ? (JSON.parse(raw) as Preset[]) : []
  } catch {
    return []
  }
}

export function saveUserPresets(list: Preset[]) {
  localStorage.setItem(STORAGE_KEY, JSON.stringify(list))
}

export function statesEqual(a: PluginState, b: PluginState) {
  if (a.mode !== b.mode || a.sync !== b.sync || a.quality !== b.quality) return false
  return (Object.keys(PARAMS) as ContinuousId[]).every((k) => Math.abs(a.values[k] - b.values[k]) < 1e-6)
}

export function presetToXml(p: Preset): string {
  const params = (Object.keys(PARAMS) as ContinuousId[])
    .map((k) => `    <PARAM id="${k}" value="${p.state.values[k]}"/>`)
    .join('\n')
  return `<?xml version="1.0" encoding="UTF-8"?>
<SnackVerbPreset version="1" name="${escapeXml(p.name)}">
  <SETTINGS mode="${p.state.mode}" sync="${p.state.sync}" quality="${p.state.quality}"/>
  <PARAMS>
${params}
  </PARAMS>
</SnackVerbPreset>
`
}

export function presetFromXml(xml: string): Preset {
  const doc = new DOMParser().parseFromString(xml, 'application/xml')
  const root = doc.querySelector('SnackVerbPreset')
  if (!root) throw new Error('Not a SnackVerb preset file')
  const state = defaultState()
  const settings = root.querySelector('SETTINGS')
  if (settings) {
    state.mode = (settings.getAttribute('mode') as PluginState['mode']) ?? state.mode
    state.sync = (settings.getAttribute('sync') as PluginState['sync']) ?? state.sync
    state.quality = (settings.getAttribute('quality') as PluginState['quality']) ?? state.quality
  }
  root.querySelectorAll('PARAM').forEach((el) => {
    const id = el.getAttribute('id') as ContinuousId
    const v = Number(el.getAttribute('value'))
    if (id in PARAMS && Number.isFinite(v)) state.values[id] = Math.min(PARAMS[id].max, Math.max(PARAMS[id].min, v))
  })
  return { name: root.getAttribute('name') || 'Imported', factory: false, state }
}

function escapeXml(s: string) {
  return s.replace(/[<>&"]/g, (c) => ({ '<': '&lt;', '>': '&gt;', '&': '&amp;', '"': '&quot;' })[c]!)
}
