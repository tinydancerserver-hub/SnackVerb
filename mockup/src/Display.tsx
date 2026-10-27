import { useEffect, useRef } from 'react'
import { PARAMS, windowLengthMs, type PluginState } from './params'

interface DisplayProps {
  state: PluginState
  scale: number
  width: number
  height: number
}

const N = 360
const SPANS = [0.5, 1, 2, 3, 5, 8, 12, 20, 30]

const COLORS = {
  bg0: '#0b1433',
  bg1: '#050a1c',
  grid: 'rgba(110, 160, 255, 0.10)',
  gridMajor: 'rgba(110, 160, 255, 0.20)',
  trace: '#f1f1f1',
  glow: '#4f8fe8',
  hf: 'rgba(140, 190, 255, 0.55)',
  hit: '#e1262d',
  text: '#9cc0ff',
}

function mulberry(seed: number) {
  return () => {
    seed |= 0
    seed = (seed + 0x6d2b79f5) | 0
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed)
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296
  }
}

/** Maps linear amplitude to a 60 dB display range so decay reads as a straight RT60 slope. */
const toDisp = (x: number) => (x <= 1e-6 ? 0 : Math.max(0, 1 + (20 * Math.log10(x)) / 60))

const smooth = (x: number) => (x <= 0 ? 0 : x >= 1 ? 1 : x * x * (3 - 2 * x))

/** Envelope of the wet signal at time t (seconds after the dry hit) for normal playback. */
function tailEnv(t: number, s: PluginState, hfBoost = 0) {
  const v = s.values
  const pd = v.predelay / 1000
  if (t < pd) return 0
  const tt = t - pd
  const k = 6.91 / v.decay
  const build = 1 - Math.exp(-tt / (0.004 + (v.size / 100) * 0.05))
  return build * Math.exp(-k * (1 + hfBoost) * tt)
}

export function Display({ state, scale, width, height }: DisplayProps) {
  const canvasRef = useRef<HTMLCanvasElement>(null)
  const stateRef = useRef(state)
  useEffect(() => {
    stateRef.current = state
  }, [state])

  useEffect(() => {
    const canvas = canvasRef.current!
    const ctx = canvas.getContext('2d')!
    const dpr = (window.devicePixelRatio || 1) * scale
    canvas.width = Math.round(width * dpr)
    canvas.height = Math.round(height * dpr)

    const rand = mulberry(7)
    const noise = new Float32Array(N).map(() => rand() * 2 - 1)
    const noiseR = new Float32Array(N).map(() => rand() * 2 - 1)
    const erSeeds = Array.from({ length: 24 }, () => [rand(), rand()])

    const w = { off: 1, swell: 0, true: 0 }
    let span = 2
    let last = performance.now()
    let sweep = 0
    let raf = 0
    let meter = 0

    const frame = (now: number) => {
      const dt = Math.min(0.05, (now - last) / 1000)
      last = now
      const s = stateRef.current
      const v = s.values

      const morph = 1 - Math.exp(-dt / 0.12)
      for (const m of ['off', 'swell', 'true'] as const) w[m] += ((s.mode === m ? 1 : 0) - w[m]) * morph
      const flip = w.true

      const winS = windowLengthMs(s) / 1000
      const needed = s.mode === 'true' ? Math.max(winS * 1.15, 0.5) : v.predelay / 1000 + v.decay * 1.05
      const targetSpan = SPANS.find((x) => x >= needed) ?? SPANS[SPANS.length - 1]
      span += (targetSpan - span) * morph

      const modAmt = v.modulation / 100
      const jitter = 0.08 + modAmt * 0.35
      for (let i = 0; i < N; i++) {
        noise[i] += ((rand() * 2 - 1) - noise[i]) * jitter
        noiseR[i] += ((rand() * 2 - 1) - noiseR[i]) * jitter
      }

      const W = width
      const H = height
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0)

      const bg = ctx.createRadialGradient(W / 2, H / 2, 10, W / 2, H / 2, W * 0.65)
      bg.addColorStop(0, COLORS.bg0)
      bg.addColorStop(1, COLORS.bg1)
      ctx.fillStyle = bg
      ctx.fillRect(0, 0, W, H)

      const padL = 16
      const padR = 16
      const top = 30
      const bottom = H - 26
      const mid = (top + bottom) / 2
      const amp = (bottom - top) / 2 - 4
      const xA = padL + 18
      const xB = W - padR - 18
      const pps = (xB - xA) / span

      ctx.lineWidth = 1
      for (let i = 0; i <= 10; i++) {
        const x = padL + ((W - padL - padR) * i) / 10
        ctx.strokeStyle = i % 5 === 0 ? COLORS.gridMajor : COLORS.grid
        ctx.beginPath()
        ctx.moveTo(x + 0.5, top)
        ctx.lineTo(x + 0.5, bottom)
        ctx.stroke()
      }
      for (let i = 0; i <= 6; i++) {
        const y = top + ((bottom - top) * i) / 6
        ctx.strokeStyle = i === 3 ? COLORS.gridMajor : COLORS.grid
        ctx.beginPath()
        ctx.moveTo(padL, y + 0.5)
        ctx.lineTo(W - padR, y + 0.5)
        ctx.stroke()
      }

      // Envelope sampled in "display seconds" measured away from the dry hit.
      const env = new Float32Array(N)
      const hf = new Float32Array(N)
      const hfBoost = (v.damping / 100) * 2.5 + (1 - Math.log(v.highcut / 1000) / Math.log(20)) * 1.5
      let swellPeak = 1e-6
      const swellRaw = new Float32Array(N)
      for (let i = 0; i < N; i++) {
        const t = (i / (N - 1)) * span
        swellRaw[i] = toDisp(tailEnv(t, s)) * smooth((t - v.predelay / 1000) / Math.max(0.05, winS))
        swellPeak = Math.max(swellPeak, swellRaw[i])
      }
      for (let i = 0; i < N; i++) {
        const t = (i / (N - 1)) * span
        const off = tailEnv(t, s)
        const rev = off * smooth((winS - t) / (winS * 0.35))
        const sw = swellRaw[i] / swellPeak
        env[i] = w.off * toDisp(off) + w.swell * sw + w.true * rev
        const hfLin = tailEnv(t, s, hfBoost)
        hf[i] = w.off * toDisp(hfLin) + w.true * hfLin * smooth((winS - t) / (winS * 0.35)) + w.swell * sw * toDisp(Math.exp(-hfBoost * 6.91 * t / v.decay))
      }

      const xOf = (t: number) => {
        const fwd = xA + t * pps
        const back = xB - t * pps
        return fwd + (back - fwd) * flip
      }
      const xs = new Float32Array(N)
      for (let i = 0; i < N; i++) xs[i] = xOf((i / (N - 1)) * span)

      sweep = (sweep + dt / Math.min(3.5, Math.max(1.2, span))) % 1
      const sweepX = padL + (W - padL - padR) * sweep

      const widthAmt = v.width / 100
      const mixAmt = 0.35 + (v.mix / 100) * 0.65

      ctx.save()
      ctx.beginPath()
      ctx.rect(padL, top - 2, W - padL - padR, bottom - top + 4)
      ctx.clip()

      ctx.beginPath()
      for (let i = 0; i < N; i++) ctx.lineTo(xs[i], mid - env[i] * amp * mixAmt)
      for (let i = N - 1; i >= 0; i--) ctx.lineTo(xs[i], mid + env[i] * amp * mixAmt)
      ctx.closePath()
      const fill = ctx.createLinearGradient(0, top, 0, bottom)
      fill.addColorStop(0, 'rgba(79,143,232,0.05)')
      fill.addColorStop(0.5, 'rgba(79,143,232,0.28)')
      fill.addColorStop(1, 'rgba(79,143,232,0.05)')
      ctx.fillStyle = fill
      ctx.fill()

      const er = Math.round(6 + (v.size / 100) * 18)
      const erLen = 0.015 + (v.size / 100) * 0.07
      ctx.strokeStyle = 'rgba(241,241,241,0.55)'
      ctx.lineWidth = 1.2
      for (let i = 0; i < er; i++) {
        const [a, b] = erSeeds[i]
        const t = v.predelay / 1000 + a * erLen
        if (w.true > 0.5 && t > winS) continue
        const h = (0.35 + b * 0.5) * (1 - a * 0.6) * amp * mixAmt * (1 - w.swell * 0.85)
        const x = xOf(t)
        ctx.beginPath()
        ctx.moveTo(x, mid - h)
        ctx.lineTo(x, mid + h)
        ctx.stroke()
      }

      const drawWave = (n: Float32Array, offset: number, alpha: number) => {
        ctx.beginPath()
        for (let i = 0; i < N; i++) {
          const y = mid + offset + n[i] * env[i] * amp * mixAmt * 0.92
          if (i === 0) ctx.moveTo(xs[i], y)
          else ctx.lineTo(xs[i], y)
        }
        ctx.globalAlpha = alpha * 0.35
        ctx.strokeStyle = COLORS.glow
        ctx.lineWidth = 5
        ctx.stroke()
        ctx.globalAlpha = alpha
        ctx.strokeStyle = COLORS.trace
        ctx.lineWidth = 1.3
        ctx.stroke()
        ctx.globalAlpha = 1
      }
      drawWave(noiseR, 0, 0.25 + 0.4 * widthAmt)
      drawWave(noise, 0, 0.95)

      const drawEnvLine = (arr: Float32Array, sign: number, style: string, lw: number, dash: number[]) => {
        ctx.beginPath()
        for (let i = 0; i < N; i++) {
          const y = mid - sign * arr[i] * amp * mixAmt
          if (i === 0) ctx.moveTo(xs[i], y)
          else ctx.lineTo(xs[i], y)
        }
        ctx.setLineDash(dash)
        ctx.strokeStyle = style
        ctx.lineWidth = lw
        ctx.stroke()
        ctx.setLineDash([])
      }
      drawEnvLine(env, 1, 'rgba(79,143,232,0.45)', 6, [])
      drawEnvLine(env, -1, 'rgba(79,143,232,0.45)', 6, [])
      drawEnvLine(env, 1, '#bcd6ff', 1.6, [])
      drawEnvLine(env, -1, '#bcd6ff', 1.6, [])
      drawEnvLine(hf, 1, COLORS.hf, 1, [3, 3])

      const hitX = xOf(0)
      const hitGlow = ctx.createLinearGradient(hitX - 8, 0, hitX + 8, 0)
      hitGlow.addColorStop(0, 'rgba(225,38,45,0)')
      hitGlow.addColorStop(0.5, 'rgba(225,38,45,0.45)')
      hitGlow.addColorStop(1, 'rgba(225,38,45,0)')
      ctx.fillStyle = hitGlow
      ctx.fillRect(hitX - 8, top, 16, bottom - top)
      ctx.strokeStyle = COLORS.hit
      ctx.lineWidth = 2.5
      ctx.beginPath()
      ctx.moveTo(hitX, mid - amp)
      ctx.lineTo(hitX, mid + amp)
      ctx.stroke()

      if (w.true > 0.02) {
        ctx.globalAlpha = w.true
        const x0 = xOf(winS)
        ctx.strokeStyle = 'rgba(225,38,45,0.8)'
        ctx.setLineDash([4, 4])
        ctx.lineWidth = 1
        ctx.beginPath()
        ctx.moveTo(x0, top + 4)
        ctx.lineTo(x0, bottom - 4)
        ctx.stroke()
        ctx.setLineDash([])
        ctx.beginPath()
        ctx.moveTo(x0, bottom - 10)
        ctx.lineTo(hitX, bottom - 10)
        ctx.stroke()
        ctx.fillStyle = '#ff8a8e'
        ctx.font = '600 10px Fredoka, sans-serif'
        ctx.textAlign = 'center'
        ctx.fillText(`WINDOW ${Math.round(winS * 1000)} ms`, (x0 + hitX) / 2, bottom - 14)
        ctx.globalAlpha = 1
      }

      // Sweep cursor: phosphor beam traversing the screen.
      const beam = ctx.createLinearGradient(sweepX - 40, 0, sweepX, 0)
      beam.addColorStop(0, 'rgba(188,214,255,0)')
      beam.addColorStop(1, 'rgba(188,214,255,0.16)')
      ctx.fillStyle = beam
      ctx.fillRect(sweepX - 40, top, 40, bottom - top)
      ctx.strokeStyle = 'rgba(241,241,241,0.7)'
      ctx.lineWidth = 1
      ctx.beginPath()
      ctx.moveTo(sweepX, top)
      ctx.lineTo(sweepX, bottom)
      ctx.stroke()
      ctx.restore()

      let level = 0
      for (let i = 0; i < N - 1; i++) {
        const a = xs[i]
        const b = xs[i + 1]
        if ((sweepX - a) * (sweepX - b) <= 0) {
          level = Math.max(level, env[i])
        }
      }
      level *= v.mix / 100
      meter = Math.max(level, meter - dt * 1.8)

      // Wet level meter on the right edge.
      const mH = bottom - top
      ctx.fillStyle = 'rgba(110,160,255,0.12)'
      ctx.fillRect(W - 10, top, 4, mH)
      const mGrad = ctx.createLinearGradient(0, bottom, 0, top)
      mGrad.addColorStop(0, '#4f8fe8')
      mGrad.addColorStop(0.75, '#f1f1f1')
      mGrad.addColorStop(1, '#e1262d')
      ctx.fillStyle = mGrad
      ctx.fillRect(W - 10, bottom - mH * meter, 4, mH * meter)

      ctx.font = '600 11px Fredoka, sans-serif'
      ctx.textAlign = 'left'
      ctx.fillStyle = COLORS.text
      const modeName = s.mode === 'off' ? 'TAIL' : s.mode === 'swell' ? 'SWELL' : 'TRUE REVERSE'
      ctx.fillText(`● ${modeName}`, padL, 19)
      ctx.textAlign = 'right'
      ctx.fillText(
        `RT60 ${PARAMS.decay.format(v.decay)}   PRE ${PARAMS.predelay.format(v.predelay)}   WET ${Math.round(v.mix)}%`,
        W - padR,
        19,
      )
      ctx.textAlign = 'center'
      ctx.font = '500 9px Fredoka, sans-serif'
      ctx.fillStyle = 'rgba(156,192,255,0.7)'
      for (let i = 0; i <= 4; i++) {
        const t = (span * i) / 4
        const label = t < 1 ? `${Math.round(t * 1000)}ms` : `${+t.toFixed(1)}s`
        ctx.fillText(flip > 0.5 && t > 0 ? `-${label}` : label, xOf(t), H - 10)
      }

      // Scanlines and glass reflection, both cheap fills that map to JUCE Graphics.
      ctx.fillStyle = 'rgba(0,0,0,0.12)'
      for (let y = 0; y < H; y += 3) ctx.fillRect(0, y, W, 1)
      const glass = ctx.createLinearGradient(0, 0, W * 0.4, H)
      glass.addColorStop(0, 'rgba(255,255,255,0.07)')
      glass.addColorStop(0.45, 'rgba(255,255,255,0.0)')
      ctx.fillStyle = glass
      ctx.fillRect(0, 0, W, H)

      raf = requestAnimationFrame(frame)
    }
    raf = requestAnimationFrame(frame)
    return () => cancelAnimationFrame(raf)
  }, [scale, width, height])

  return <canvas ref={canvasRef} className="display-canvas" style={{ width, height }} />
}
