# SnackVerb GUI mockup

Clickable browser mockup of the SnackVerb reverb plugin faceplate, for sign-off before the JUCE GUI is built.

## Run

```bash
cd mockup
npm install
npm run dev        # http://localhost:47321
```

### Run it on Windows

Install [Node.js](https://nodejs.org/) 20 or newer (LTS) and [Git](https://git-scm.com/download/win), then in PowerShell or Command Prompt:

```powershell
git clone <this-repo-url> snackverb
cd snackverb\mockup
npm install
npm run dev
```

Open http://localhost:47321 in your browser. Press `Ctrl+C` in the terminal to stop the server.

Open `?preset=Reverse%20Hit` (or any factory preset name) to start on a specific preset.

## What is in it

- 960x600 (16:10) rack unit with rack ears, screws, Snack Pack colours, logo, Luckiest Guy + Fredoka fonts (both OFL).
- Top strip: preset bar (prev/next, factory/user menu, Save, Load with XML import/export) and the Eco/High switch.
- Live display: oscilloscope-style tail drawn from the parameters on a 60 dB scale, with a sweep beam, wet meter, and HF/damping trace. It swells in Swell mode and flips around the dry hit in True Reverse, showing the latency window.
- Main (Size, Decay, Pre-delay, Mix), Tone (Damping, Low cut, High cut, Width, Mod), Reverse (Off/Swell/True Rev, window sync or ms, latency readout).
- Knobs: drag up/down or left/right, Shift for fine, double-click to reset, mouse wheel, arrow keys, value tooltip.
- Page toolbar (outside the plugin) previews the 100/125/150/200% sizes.

## JUCE notes

Everything is drawn with flat fills, linear/radial gradients, strokes and arcs. Glows are wider, low-alpha strokes under a solid stroke rather than blur filters, so each element maps to `juce::Graphics` / `Path` calls. The display logic in `src/Display.tsx` is a single per-frame draw function that ports directly to a `Component::paint` driven by a `Timer`.
