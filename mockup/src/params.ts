export type Skew = 'lin' | 'log'

export interface ParamDef {
  id: ContinuousId
  label: string
  min: number
  max: number
  def: number
  skew: Skew
  format: (v: number) => string
}

export type ContinuousId =
  | 'size'
  | 'decay'
  | 'predelay'
  | 'mix'
  | 'damping'
  | 'lowcut'
  | 'highcut'
  | 'width'
  | 'modulation'
  | 'windowMs'

export type ReverseMode = 'off' | 'swell' | 'true'
export type WindowSync = '1/8' | '1/4' | '1/2' | '1' | 'ms'
export type Quality = 'eco' | 'high'

export interface PluginState {
  values: Record<ContinuousId, number>
  mode: ReverseMode
  sync: WindowSync
  quality: Quality
}

const pct = (v: number) => `${Math.round(v)} %`
const hz = (v: number) => (v >= 1000 ? `${(v / 1000).toFixed(v >= 10000 ? 1 : 2)} kHz` : `${Math.round(v)} Hz`)
const ms = (v: number) => (v >= 1000 ? `${(v / 1000).toFixed(2)} s` : `${Math.round(v)} ms`)
const sec = (v: number) => (v < 1 ? `${Math.round(v * 1000)} ms` : `${v.toFixed(v < 10 ? 2 : 1)} s`)

export const PARAMS: Record<ContinuousId, ParamDef> = {
  size: { id: 'size', label: 'Size', min: 0, max: 100, def: 60, skew: 'lin', format: pct },
  decay: { id: 'decay', label: 'Decay', min: 0.1, max: 20, def: 2.5, skew: 'log', format: sec },
  predelay: { id: 'predelay', label: 'Pre-delay', min: 0, max: 250, def: 20, skew: 'lin', format: ms },
  mix: { id: 'mix', label: 'Mix', min: 0, max: 100, def: 35, skew: 'lin', format: pct },
  damping: { id: 'damping', label: 'Damping', min: 0, max: 100, def: 50, skew: 'lin', format: pct },
  lowcut: { id: 'lowcut', label: 'Low Cut', min: 20, max: 1000, def: 80, skew: 'log', format: hz },
  highcut: { id: 'highcut', label: 'High Cut', min: 1000, max: 20000, def: 12000, skew: 'log', format: hz },
  width: { id: 'width', label: 'Width', min: 0, max: 100, def: 100, skew: 'lin', format: pct },
  modulation: { id: 'modulation', label: 'Mod', min: 0, max: 100, def: 25, skew: 'lin', format: pct },
  windowMs: { id: 'windowMs', label: 'Window', min: 50, max: 2000, def: 500, skew: 'log', format: ms },
}

export const toNorm = (p: ParamDef, v: number) =>
  p.skew === 'log' ? Math.log(v / p.min) / Math.log(p.max / p.min) : (v - p.min) / (p.max - p.min)

export const fromNorm = (p: ParamDef, n: number) => {
  const c = Math.min(1, Math.max(0, n))
  return p.skew === 'log' ? p.min * Math.pow(p.max / p.min, c) : p.min + c * (p.max - p.min)
}

export const HOST_BPM = 120
export const SAMPLE_RATE = 48000

export const SYNC_OPTIONS: { id: WindowSync; label: string; beats: number }[] = [
  { id: '1/8', label: '1/8', beats: 0.5 },
  { id: '1/4', label: '1/4', beats: 1 },
  { id: '1/2', label: '1/2', beats: 2 },
  { id: '1', label: '1 Bar', beats: 4 },
  { id: 'ms', label: 'MS', beats: 0 },
]

export function windowLengthMs(s: PluginState): number {
  if (s.sync === 'ms') return s.values.windowMs
  const opt = SYNC_OPTIONS.find((o) => o.id === s.sync)!
  return (60000 / HOST_BPM) * opt.beats
}

export function latencySamples(s: PluginState): number {
  return s.mode === 'true' ? Math.round((windowLengthMs(s) / 1000) * SAMPLE_RATE) : 0
}

export function defaultState(): PluginState {
  const values = Object.fromEntries(Object.values(PARAMS).map((p) => [p.id, p.def])) as Record<ContinuousId, number>
  return { values, mode: 'off', sync: '1/4', quality: 'high' }
}
