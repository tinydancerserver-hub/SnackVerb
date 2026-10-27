import { useRef, useState } from 'react'
import { fromNorm, toNorm, type ParamDef } from './params'

interface KnobProps {
  param: ParamDef
  value: number
  onChange: (v: number) => void
  size: 'lg' | 'sm' | 'xs'
  disabled?: boolean
}

const START = -135
const SWEEP = 270
const DIM = { lg: 104, sm: 62, xs: 48 }

function polar(cx: number, cy: number, r: number, deg: number) {
  const a = ((deg - 90) * Math.PI) / 180
  return [cx + r * Math.cos(a), cy + r * Math.sin(a)]
}

function arc(cx: number, cy: number, r: number, from: number, to: number) {
  const [x0, y0] = polar(cx, cy, r, from)
  const [x1, y1] = polar(cx, cy, r, to)
  const large = to - from > 180 ? 1 : 0
  return `M ${x0} ${y0} A ${r} ${r} 0 ${large} 1 ${x1} ${y1}`
}

export function Knob({ param, value, onChange, size, disabled }: KnobProps) {
  const [hover, setHover] = useState(false)
  const [dragging, setDragging] = useState(false)
  const drag = useRef<{ y: number; x: number; norm: number } | null>(null)

  const d = DIM[size]
  const c = d / 2
  const ringR = c - 5
  const capR = c * 0.62
  const norm = toNorm(param, value)
  const angle = START + norm * SWEEP

  const onPointerDown = (e: React.PointerEvent) => {
    if (disabled || e.button !== 0) return
    e.currentTarget.setPointerCapture(e.pointerId)
    drag.current = { y: e.clientY, x: e.clientX, norm }
    setDragging(true)
  }

  const onPointerMove = (e: React.PointerEvent) => {
    const s = drag.current
    if (!s) return
    const range = e.shiftKey ? 2000 : 220
    const delta = (s.y - e.clientY + (e.clientX - s.x)) / range
    s.y = e.clientY
    s.x = e.clientX
    s.norm = Math.min(1, Math.max(0, s.norm + delta))
    onChange(fromNorm(param, s.norm))
  }

  const endDrag = () => {
    drag.current = null
    setDragging(false)
  }

  const onWheel = (e: React.WheelEvent) => {
    if (disabled) return
    const step = (e.shiftKey ? 0.002 : 0.02) * Math.sign(-e.deltaY)
    onChange(fromNorm(param, norm + step))
  }

  const ticks = Array.from({ length: 11 }, (_, i) => {
    const a = START + (i / 10) * SWEEP
    const [x0, y0] = polar(c, c, c - 0.5, a)
    const [x1, y1] = polar(c, c, c - 2.5, a)
    return <line key={i} x1={x0} y1={y0} x2={x1} y2={y1} className="knob-tick" />
  })

  const knurl = Array.from({ length: 24 }, (_, i) => {
    const a = (i / 24) * 360
    const [x0, y0] = polar(c, c, capR - 0.5, a)
    const [x1, y1] = polar(c, c, capR - 3.5, a)
    return <line key={i} x1={x0} y1={y0} x2={x1} y2={y1} className="knob-knurl" />
  })

  const [px0, py0] = polar(c, c, capR * 0.25, angle)
  const [px1, py1] = polar(c, c, capR * 0.85, angle)
  const showTip = (hover || dragging) && !disabled

  return (
    <div className={`knob knob-${size}${disabled ? ' is-disabled' : ''}`}>
      <div
        className="knob-hit"
        style={{ width: d, height: d }}
        onPointerDown={onPointerDown}
        onPointerMove={onPointerMove}
        onPointerUp={endDrag}
        onPointerCancel={endDrag}
        onDoubleClick={() => !disabled && onChange(param.def)}
        onPointerEnter={() => setHover(true)}
        onPointerLeave={() => setHover(false)}
        onWheel={onWheel}
        role="slider"
        aria-label={param.label}
        aria-valuemin={param.min}
        aria-valuemax={param.max}
        aria-valuenow={value}
        aria-valuetext={param.format(value)}
        tabIndex={disabled ? -1 : 0}
        onKeyDown={(e) => {
          const step = e.shiftKey ? 0.002 : 0.02
          if (e.key === 'ArrowUp' || e.key === 'ArrowRight') onChange(fromNorm(param, norm + step))
          if (e.key === 'ArrowDown' || e.key === 'ArrowLeft') onChange(fromNorm(param, norm - step))
        }}
      >
        <svg width={d} height={d} viewBox={`0 0 ${d} ${d}`}>
          {ticks}
          <path d={arc(c, c, ringR, START, START + SWEEP)} className="knob-track" />
          {norm > 0.002 && (
            <>
              <path d={arc(c, c, ringR, START, angle)} className="knob-glow" />
              <path d={arc(c, c, ringR, START, angle)} className="knob-value" />
            </>
          )}
          <circle cx={c} cy={c + 2} r={capR} className="knob-shadow" />
          <circle cx={c} cy={c} r={capR} className="knob-cap" />
          {knurl}
          <circle cx={c} cy={c} r={capR * 0.72} className="knob-face" />
          <line x1={px0} y1={py0} x2={px1} y2={py1} className="knob-pointer" />
        </svg>
        {showTip && <div className="knob-tip">{param.format(value)}</div>}
      </div>
      <div className="knob-label">{param.label}</div>
      <div className="knob-readout">{param.format(value)}</div>
    </div>
  )
}
