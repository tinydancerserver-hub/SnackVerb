import { useEffect, useMemo, useRef, useState } from 'react'
import logo from './assets/snackpack-logo.png'
import { Display } from './Display'
import { Knob } from './Knob'
import {
  defaultState,
  HOST_BPM,
  latencySamples,
  PARAMS,
  SYNC_OPTIONS,
  windowLengthMs,
  type ContinuousId,
  type PluginState,
  type ReverseMode,
} from './params'
import {
  FACTORY_PRESETS,
  loadUserPresets,
  presetFromXml,
  presetToXml,
  saveUserPresets,
  statesEqual,
  type Preset,
} from './presets'

const BASE_W = 960
const BASE_H = 600
const ZOOMS = [1, 1.25, 1.5, 2] as const
type Zoom = (typeof ZOOMS)[number] | 'fit'

const MODES: { id: ReverseMode; label: string }[] = [
  { id: 'off', label: 'Off' },
  { id: 'swell', label: 'Swell' },
  { id: 'true', label: 'True Rev' },
]

function Screw({ className = '' }: { className?: string }) {
  return (
    <svg className={`screw ${className}`} viewBox="0 0 14 14" width="14" height="14">
      <circle cx="7" cy="7" r="6" className="screw-head" />
      <line x1="3.5" y1="5" x2="10.5" y2="9" className="screw-slot" />
    </svg>
  )
}

function Section({ title, className, children }: { title: string; className: string; children: React.ReactNode }) {
  return (
    <section className={`panel ${className}`}>
      <Screw className="tl" />
      <Screw className="tr" />
      <Screw className="bl" />
      <Screw className="br" />
      <h2 className="panel-title">{title}</h2>
      {children}
    </section>
  )
}

function useFitScale(zoom: Zoom) {
  const [fit, setFit] = useState(1)
  useEffect(() => {
    const update = () => {
      const s = Math.min((window.innerWidth - 32) / BASE_W, (window.innerHeight - 110) / BASE_H)
      setFit(Math.max(0.3, Math.min(2, s)))
    }
    update()
    window.addEventListener('resize', update)
    return () => window.removeEventListener('resize', update)
  }, [])
  return zoom === 'fit' ? fit : zoom
}

export default function App() {
  const [initial] = useState(
    () => FACTORY_PRESETS.find((p) => p.name === new URLSearchParams(location.search).get('preset')) ?? FACTORY_PRESETS[1],
  )
  const [state, setState] = useState<PluginState>(() => structuredClone(initial.state))
  const [userPresets, setUserPresets] = useState<Preset[]>(() => loadUserPresets())
  const [current, setCurrent] = useState<Preset>(initial)
  const [menuOpen, setMenuOpen] = useState(false)
  const [dialog, setDialog] = useState<null | 'save' | 'load'>(null)
  const [toast, setToast] = useState<string | null>(null)
  const [zoom, setZoom] = useState<Zoom>('fit')
  const scale = useFitScale(zoom)

  const all = useMemo(() => [...FACTORY_PRESETS, ...userPresets], [userPresets])
  const dirty = !statesEqual(state, current.state)
  const winMs = windowLengthMs(state)
  const latency = latencySamples(state)

  const flash = (msg: string) => {
    setToast(msg)
    window.setTimeout(() => setToast((t) => (t === msg ? null : t)), 2200)
  }

  const setValue = (id: ContinuousId) => (v: number) => setState((s) => ({ ...s, values: { ...s.values, [id]: v } }))

  const applyPreset = (p: Preset) => {
    setCurrent(p)
    setState(structuredClone(p.state))
    setMenuOpen(false)
  }

  const step = (dir: 1 | -1) => {
    const i = all.findIndex((p) => p.name === current.name && p.factory === current.factory)
    applyPreset(all[(i + dir + all.length) % all.length])
  }

  const knob = (id: ContinuousId, size: 'lg' | 'sm' | 'xs', disabled = false) => (
    <Knob key={id} param={PARAMS[id]} value={state.values[id]} onChange={setValue(id)} size={size} disabled={disabled} />
  )

  return (
    <div className="stage">
      <div className="stage-inner" style={{ width: BASE_W * scale, height: BASE_H * scale }}>
        <div className="unit" style={{ transform: `scale(${scale})` }}>
          <div className="ear ear-left">
            <span className="ear-hole" />
            <span className="ear-hole" />
          </div>
          <div className="ear ear-right">
            <span className="ear-hole" />
            <span className="ear-hole" />
          </div>

          <div className="faceplate">
            <header className="topbar">
              <img src={logo} alt="The Snack Pack" className="logo" draggable={false} />
              <div className="brand">
                <h1 className="title">SnackVerb</h1>
                <div className="subtitle">Reverberation Unit · Model SV-1</div>
              </div>

              <div className="preset-bar">
                <button className="hw-btn icon" aria-label="Previous preset" onClick={() => step(-1)}>
                  ◀
                </button>
                <div className="preset-lcd-wrap">
                  <button className="preset-lcd" onClick={() => setMenuOpen((o) => !o)} aria-haspopup="listbox">
                    <span className="preset-kind">{current.factory ? 'FACTORY' : 'USER'}</span>
                    <span className="preset-name">
                      {current.name}
                      {dirty && <span className="dirty">*</span>}
                    </span>
                    <span className="caret">▾</span>
                  </button>
                  {menuOpen && (
                    <div className="preset-menu" role="listbox">
                      <div className="menu-group">Factory</div>
                      {FACTORY_PRESETS.map((p) => (
                        <button key={`f-${p.name}`} className={`menu-item${p === current ? ' active' : ''}`} onClick={() => applyPreset(p)}>
                          {p.name}
                        </button>
                      ))}
                      <div className="menu-group">User</div>
                      {userPresets.length === 0 && <div className="menu-empty">No user presets yet. Press Save.</div>}
                      {userPresets.map((p) => (
                        <button key={`u-${p.name}`} className={`menu-item${p === current ? ' active' : ''}`} onClick={() => applyPreset(p)}>
                          {p.name}
                        </button>
                      ))}
                    </div>
                  )}
                </div>
                <button className="hw-btn icon" aria-label="Next preset" onClick={() => step(1)}>
                  ▶
                </button>
                <button className="hw-btn" onClick={() => setDialog('save')}>
                  Save
                </button>
                <button className="hw-btn" onClick={() => setDialog('load')}>
                  Load
                </button>
              </div>

              <div className="quality">
                <span className="mini-label">Quality</span>
                <div className="toggle" role="radiogroup" aria-label="Quality">
                  {(['eco', 'high'] as const).map((q) => (
                    <button
                      key={q}
                      role="radio"
                      aria-checked={state.quality === q}
                      className={`toggle-opt${state.quality === q ? ' on' : ''}`}
                      onClick={() => setState((s) => ({ ...s, quality: q }))}
                    >
                      <span className="led" />
                      {q === 'eco' ? 'Eco' : 'High'}
                    </button>
                  ))}
                </div>
              </div>
            </header>

            <div className="row row-mid">
              <div className="display-bezel">
                <Screw className="tl" />
                <Screw className="tr" />
                <Screw className="bl" />
                <Screw className="br" />
                <div className="display-glass">
                  <Display state={state} scale={scale} width={516} height={202} />
                </div>
              </div>

              <Section title="Reverse" className="panel-reverse">
                <div className="mode-select" role="radiogroup" aria-label="Reverse mode">
                  {MODES.map((m) => (
                    <button
                      key={m.id}
                      role="radio"
                      aria-checked={state.mode === m.id}
                      className={`mode-btn${state.mode === m.id ? ' on' : ''}`}
                      onClick={() => setState((s) => ({ ...s, mode: m.id }))}
                    >
                      <span className="led" />
                      {m.label}
                    </button>
                  ))}
                </div>

                <div className="mini-label left">Window · host {HOST_BPM} BPM</div>
                <div className={`sync-select${state.mode === 'off' ? ' dim' : ''}`} role="radiogroup" aria-label="Reverse window">
                  {SYNC_OPTIONS.map((o) => (
                    <button
                      key={o.id}
                      role="radio"
                      aria-checked={state.sync === o.id}
                      className={`sync-btn${state.sync === o.id ? ' on' : ''}`}
                      onClick={() => setState((s) => ({ ...s, sync: o.id }))}
                    >
                      {o.label}
                    </button>
                  ))}
                </div>

                <div className="reverse-bottom">
                  {knob('windowMs', 'xs', state.sync !== 'ms' || state.mode === 'off')}
                  <div className="latency-lcd">
                    <div className="lcd-label">Latency</div>
                    <div className="lcd-value">{state.mode === 'true' ? `${Math.round(winMs)} ms` : '0 ms'}</div>
                    <div className="lcd-sub">
                      {state.mode === 'true'
                        ? `${latency.toLocaleString()} smp @ 48k`
                        : state.mode === 'swell'
                          ? `swell rise ${Math.round(winMs)} ms`
                          : 'reverse off'}
                    </div>
                  </div>
                </div>
              </Section>
            </div>

            <div className="row row-bottom">
              <Section title="Main" className="panel-main">
                <div className="knob-row">{(['size', 'decay', 'predelay', 'mix'] as const).map((id) => knob(id, 'lg'))}</div>
              </Section>
              <Section title="Tone" className="panel-tone">
                <div className="knob-row">
                  {(['damping', 'lowcut', 'highcut', 'width', 'modulation'] as const).map((id) => knob(id, 'sm'))}
                </div>
              </Section>
            </div>
          </div>

          {menuOpen && <div className="menu-backdrop" onClick={() => setMenuOpen(false)} />}
          {dialog === 'save' && (
            <SaveDialog
              initialName={current.factory ? `${current.name} Copy` : current.name}
              onCancel={() => setDialog(null)}
              onSave={(name, exportFile) => {
                const p: Preset = { name, factory: false, state: structuredClone(state) }
                const next = [...userPresets.filter((u) => u.name !== name), p]
                setUserPresets(next)
                saveUserPresets(next)
                setCurrent(p)
                setDialog(null)
                if (exportFile) downloadXml(p)
                flash(`Saved “${name}” to Documents/SnackVerb/Presets`)
              }}
            />
          )}
          {dialog === 'load' && (
            <LoadDialog
              userPresets={userPresets}
              onCancel={() => setDialog(null)}
              onLoad={(p) => {
                applyPreset(p)
                setDialog(null)
                flash(`Loaded “${p.name}”`)
              }}
              onImport={(p) => {
                const next = [...userPresets.filter((u) => u.name !== p.name), p]
                setUserPresets(next)
                saveUserPresets(next)
                applyPreset(p)
                setDialog(null)
                flash(`Imported “${p.name}”`)
              }}
              onDelete={(p) => {
                const next = userPresets.filter((u) => u !== p)
                setUserPresets(next)
                saveUserPresets(next)
              }}
              onError={(m) => flash(m)}
            />
          )}
          {toast && <div className="toast">{toast}</div>}
        </div>
      </div>

      <footer className="toolbar">
        <div className="zoom" role="radiogroup" aria-label="Plugin size">
          {(['fit', ...ZOOMS] as Zoom[]).map((z) => (
            <button key={String(z)} className={`zoom-btn${zoom === z ? ' on' : ''}`} onClick={() => setZoom(z)}>
              {z === 'fit' ? 'Fit' : `${z * 100}%`}
            </button>
          ))}
        </div>
        <p className="hint">Drag knobs up/down · Shift for fine · Double-click to reset · Scroll wheel works too</p>
        <button
          className="zoom-btn"
          onClick={() => {
            setState(defaultState())
            setCurrent(FACTORY_PRESETS[0])
          }}
        >
          Reset all
        </button>
      </footer>
    </div>
  )
}

function downloadXml(p: Preset) {
  const blob = new Blob([presetToXml(p)], { type: 'application/xml' })
  const a = document.createElement('a')
  a.href = URL.createObjectURL(blob)
  a.download = `${p.name.replace(/[^\w\- ]+/g, '_')}.snackverb.xml`
  a.click()
  URL.revokeObjectURL(a.href)
}

function SaveDialog({
  initialName,
  onCancel,
  onSave,
}: {
  initialName: string
  onCancel: () => void
  onSave: (name: string, exportFile: boolean) => void
}) {
  const [name, setName] = useState(initialName)
  const [exportFile, setExportFile] = useState(false)
  const trimmed = name.trim()
  return (
    <div className="modal-backdrop" onClick={onCancel}>
      <form
        className="modal"
        onClick={(e) => e.stopPropagation()}
        onSubmit={(e) => {
          e.preventDefault()
          if (trimmed) onSave(trimmed, exportFile)
        }}
      >
        <h3 className="modal-title">Save Preset</h3>
        <label className="field">
          <span>Name</span>
          <input autoFocus value={name} onChange={(e) => setName(e.target.value)} maxLength={32} />
        </label>
        <div className="path">Documents/SnackVerb/Presets/{trimmed || '…'}.xml</div>
        <label className="check">
          <input type="checkbox" checked={exportFile} onChange={(e) => setExportFile(e.target.checked)} />
          Also download the .xml file
        </label>
        <div className="modal-actions">
          <button type="button" className="hw-btn" onClick={onCancel}>
            Cancel
          </button>
          <button type="submit" className="hw-btn primary" disabled={!trimmed}>
            Save
          </button>
        </div>
      </form>
    </div>
  )
}

function LoadDialog({
  userPresets,
  onCancel,
  onLoad,
  onImport,
  onDelete,
  onError,
}: {
  userPresets: Preset[]
  onCancel: () => void
  onLoad: (p: Preset) => void
  onImport: (p: Preset) => void
  onDelete: (p: Preset) => void
  onError: (msg: string) => void
}) {
  const fileRef = useRef<HTMLInputElement>(null)
  return (
    <div className="modal-backdrop" onClick={onCancel}>
      <div className="modal modal-load" onClick={(e) => e.stopPropagation()}>
        <h3 className="modal-title">Load Preset</h3>
        <div className="load-cols">
          <div>
            <div className="menu-group">Factory</div>
            {FACTORY_PRESETS.map((p) => (
              <button key={p.name} className="menu-item" onClick={() => onLoad(p)}>
                {p.name}
              </button>
            ))}
          </div>
          <div>
            <div className="menu-group">User</div>
            {userPresets.length === 0 && <div className="menu-empty">Nothing saved yet.</div>}
            {userPresets.map((p) => (
              <div key={p.name} className="user-row">
                <button className="menu-item" onClick={() => onLoad(p)}>
                  {p.name}
                </button>
                <button className="del" aria-label={`Delete ${p.name}`} onClick={() => onDelete(p)}>
                  ✕
                </button>
              </div>
            ))}
          </div>
        </div>
        <input
          ref={fileRef}
          type="file"
          accept=".xml,application/xml,text/xml"
          hidden
          onChange={async (e) => {
            const f = e.target.files?.[0]
            if (!f) return
            try {
              onImport(presetFromXml(await f.text()))
            } catch {
              onError('That file is not a SnackVerb preset')
            }
          }}
        />
        <div className="modal-actions">
          <button className="hw-btn" onClick={() => fileRef.current?.click()}>
            Import .xml…
          </button>
          <button className="hw-btn" onClick={onCancel}>
            Close
          </button>
        </div>
      </div>
    </div>
  )
}
