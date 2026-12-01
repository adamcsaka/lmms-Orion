<div align="center">
	<h1>
	<img src="https://raw.githubusercontent.com/LMMS/artwork/master/Icon%20%26%20Mimetypes/lmms-64x64.svg" alt="LMMS Logo"><br>LMMS Orion Edition
	</h1>
	<p><strong>A Modernized, High-Precision, Producer-Focused Digital Audio Workstation</strong></p>
	<p>
		<a href="https://github.com/adamcsaka/lmms-Orion">LMMS Orion Repository</a>
		⦁︎
		<a href="https://lmms.io/">Upstream LMMS Website</a>
		⦁︎
		<a href="https://lmms.io/documentation">User Manual</a>
	</p>
</div>

---

## What is LMMS Orion?

**LMMS Orion** is an enhanced, production-ready fork of LMMS (Linux MultiMedia Studio) designed to overcome legacy workflow limitations, modernize the core architecture for 64-bit multi-core Windows environments, and provide professional sequencing, automation, modulation, and sound design tools.

The project is versioned by release milestones: **v1 through v7** built the foundation (toolchain, sequencing, theming), the **v8 / v9 / v10** development lines added workspace, mixer, modulation and instrument features, and the current **v15.x** release series (v15.0 → v15.3) focuses on per-target modulation, mixer workflow, project persistence and release polish. Every release is preserved as an annotated Git tag (`v15.0.0` … `v15.3.0`); `master` always tracks the latest stable development line.

For the complete technical ledger see [`CHANGELOG.md`](CHANGELOG.md).

---

## Key Differences & Enhancements from Upstream LMMS

Below is the complete summary of all architectural and feature enhancements introduced across the Orion development milestones, from the beginning to **v15.3**.

### 🧪 Milestone v15.3 — Project Persistence, Modulation Switch & Mixer QoL

* **Master limiter saved in projects:** `LIMIT`/`SOFT` values are stored in the project file (`masterlimitdb`/`masterlimitsoft` head attributes) and restored on load — they also apply to WAV export since rendering shares `renderStageMix`. Pre-v15.3 projects load with transparent defaults, so old files sound exactly as before.
* **Modulation enable switch:** The LED in the MODULATION section of the controller-link dialog is now functional — toggles whether per-target shaping (amount/phase/speed/base/invert) is applied, live, and persists as `mod_enabled`. Shaping values are kept while disabled.
* **Infinite-drag everywhere:** Knobs (`FloatModelEditorBase`) and mixer faders wrap the cursor across monitor edges while dragging — no control ever "hits the wall".
* **Stereo Matrix shortcut:** Every mixer channel strip has an "SM" button (next to EQ) that inserts or opens the stereo matrix effect; also in the channel context menu.
* **Default channel effects:** "Chan FX…" button in the mixer top bar — pick up to 4 effects automatically inserted into every newly created mixer channel (master channel, project load and duplication unaffected). Stored in `lmms.conf` (`mixer/defaultfx`).
* **Master oscilloscope in the mixer:** "SCOPE" toggle shows a master-output oscilloscope spanning the mixer width; persists in `lmms.conf` (`mixer/showscope`).
* **Collapsed group indicator + expand:** Collapsed track groups show `▸ GroupName (N)` on the header strip, and the track operations menu offers Expand/Collapse/Rename on any grouped track — no multi-selection needed.
* **Fixed:** "Edit connection" no longer drops modulation — the dialog round-trips the enable flag and re-selecting the same controller can't touch stored shaping.

### 🎛️ Milestone v15.2 — Master Limiter & Connection Fixes

* **Master output limiter:** Two toolbar fields next to master volume — **LIMIT** (threshold in dBFS, -24…0) and **SOFT** (0–100%). Peaks above threshold are processed in `AudioEngine::renderStageMix`: 0 = hard clip, higher values blend toward smooth tanh saturation approaching 0 dBFS asymptotically. Persisted in `lmms.conf` (`audioengine/masterlimitdb`, `audioengine/masterlimitsoft`); transparent by default.
* **Fixed — "Edit connection" dropped modulation:** Reopening the controller-link dialog on a connected knob overwrote stored shaping with defaults. Re-selecting the same controller now leaves modulation untouched.
* **Fixed — element style textures not rendering:** Qt style sheets don't resolve `file:///` URLs in `url()`; the generated tile path is now emitted as a plain absolute path with `background-repeat: repeat`.

### 🎨 Milestone v15.1 — UX & Theming Batch

* **Random splash screens:** Nine "Lmms Folklorion" photos in `data/splashes/`, one picked at random on every startup (falls back to the logo).
* **Wallpaper alignment modes:** Theme wallpaper can be **Stretch**, **Fit** (aspect-preserved, centered), **Tile**, or **Center** via a new "Align" combo in the Theme & Appearance dialog; stored in theme presets and project files (`bgalign`).
* **Element Styles (per-element transparency + textures):** New "Element Styles" section for **Panels/toolbars/menus**, **Input fields**, and **Headers/group boxes** — element color picker with alpha, a mini texture generator (Noise / Gradient / Checker / Stripes, two colors, opacity slider, live preview), persisted in presets and project files.
* **Delete key removes effects:** Matches existing Ctrl+C / Ctrl+V clipboard support; also in the context menu.
* **Controller linking without OK:** Picking a user controller in "Link to controller" applies the connection immediately — audible while the dialog stays open; Cancel restores the previous state.
* **Fixed:** Release workflow portable ZIP name mismatch (the portable ZIP never reached releases); theme wallpaper rendering on installed builds.

### 🔗 Milestone v15.0 — Per-Target Modulation Shaping

* **MODULATION section in the controller-link dialog:** Right-click any automatable knob/slider/fader → "Link to controller" now shows AMNT (0–400%), PHS (0–360°), SPD (0.01–16×), BASE (-1…+1) and Invert — Ableton/Bitwig-style per-target modulation routing. All changes apply live.
* **Per-target LFO evolution:** Each connection evaluates the waveform at its own phase — derived from song position for synced LFOs (seek/playback jumps stay sample-accurate) or accumulated locally for free-running LFOs.
* **Serialization:** Shaping persists as `mod_amount`/`mod_phase`/`mod_speed`/`mod_invert` on each `<connection>` element; old projects load with defaults (100%, 0°, 1×, off) and sound unchanged.

### 🧩 Milestone v10 — Undo Coverage, Swing, ModularSynth & Performance

* **ModularSynth instrument (new plugin):** Native sound-design instrument with up to 64 oscillators — waveforms (sine/saw/square/triangle/noise, polyBLEP band-limited saw & square), frequency in Hz with no practical upper limit (±1,000,000 Hz), amplitude with headroom, stereo pan, and **FM routing** between any oscillators. Master volume/pan + full ADSR. All parameters journallable (undo, controller links, automation); state persists in project files.
* **Global Swing + per-track swing:** "SWING" spinbox in the main toolbar (0–100%, persisted as `swing`); every instrument track can override with its own `trackswing` (-1 = inherit, persisted, undoable, automatable). Off-16th notes delayed up to half a 16th — ~67% ≈ triplet shuffle. Applies to Song and Pattern playback.
* **Piano-Roll note transforms:** Duplicate Notes, Double Note Lengths (x2), Halve Note Lengths (/2) on the selection (or all notes).
* **Gesture-based automation recording:** `PatternStore::handleLiveAutomation()` records only while a model reports `isBeingManipulated()` — programmatic/idle changes no longer spawn automation nodes or empty clips.
* **Undo/redo — comprehensive coverage:** `EffectChain` is now a `JournallingObject`; add/paste/load/delete/move/randomize/clear effects and EQ quick-insert are all undoable. Clip transforms (`duplicateContent`, `scaleContent`) too. Mass randomizations (instrument + FX rack) are now exactly one undo step via checkpoint batching instead of hundreds of per-parameter entries.
* **Global knob scroll/drag sensitivity ("SENS"):** SENS spinbox in the toolbar (×2/÷2 buttons, 0.05–20, default 1.0 = previous feel) scales every float knob/dial plus fractional LCD spinbox parts.
* **Finer knob precision everywhere:** `FloatModelEditorBase` — double-click entry offers more decimals, wheel moves continuously in value space, drag quantizes to step/16, floating text shows sub-step values.
* **Plugin lazy-loading with on-disk metadata cache:** Startup no longer loads every plugin DLL — descriptors are cached in `plugin-cache.json` + `plugin-logos/*.png`; DLLs load on demand only. Idle startup dropped from ~75 plugin DLLs to ~5.
* **Performance & stability:** Idle 60 fps `periodicUpdate()` GUI storm gated on playback; plugin DLLs load once (Zyn pre-pass removed); denormal flush on the audio callback thread; swing no longer eats short notes (playable duration preserved from delayed onset); Vestige knob automation ownership fixed; theme "Randomize all colors" applies in one restyle; release CI builds an explicit `PLUGIN_LIST` matching portable contents (Carla/Vestige/Zyn excluded).

### 🗺️ Milestone v9 — Pattern Cap, Track Groups, Workspace Radar & Minimap

* **Configurable pattern length cap (guide 9.2):** The hard 32-bar LCM clamp is now driven by `patterns/lengthcap` (fractional bars allowed, unlimited option with ~5.2e5-bar safety bound, 64-bit LCM accumulator). "Pattern length limit…" dialog in the Pattern Editor toolbar; per-project override via the `patternlengthcap` attribute. 64-bit-safe pattern strip rendering for very long patterns.
* **Multi-track selection (guide 9.1):** Click/drag rubber-band, Ctrl+click toggle, Shift+click range — in both Song and Pattern Editors. Translucent accent overlay; Escape clears.
* **Batch track operations:** "N tracks selected" submenu — clone/remove/clear/move/mute/solo/set color for the whole selection.
* **Track groups (guide 9.1):** Group, add-to-group, ungroup, rename, collapse/expand; `trackgroup`/`trackgroupname` persist in project files and presets; stable per-group tint; collapsed groups keep the first member as header.
* **Workspace Radar & Minimap + workspace zoom (guide 9.3):** "Workspace Radar & Minimap" window (Ctrl+9) renders a live minimap of all MDI subwindows with click-drag panning; workspace supports Ctrl+wheel zoom (40–250%, zoom-to-cursor) and double-click reset; minimap stays pinned.
* **Theme color randomizer:** "R" button per color target plus "Randomize all colors" in the Theme & Appearance dialog.
* **Mixer pan + parametric EQ (v8-original line):** Every mixer channel has an automatable post-fader pan (-100…+100, center-detented, `<pan>` attribute, smooth `ValueBuffer` automation). One-click 8-band parametric EQ via the channel strip "EQ" button / context menu (`EffectRackView::addEffectByName`).
* **Extended theme customization (v8-original line):** 11 additional precise color targets (accent hover, text on accent, general text, grid/beat/bar lines, note, selection, input fields, sliders & scrollbars, headers & group boxes) plus new `fieldColor`/`sliderColor`/`headerColor` palette fields driving generated QSS for inputs, sliders, group boxes, dock titles and tooltips — full-interface theme propagation.

### ⚙️ Milestone v7 — Theme Engine, Engine Stability & Cloud Releases

* **Dynamic Theme & Appearance Engine (`ThemeManager` & `ThemeDialog`):** Zero-overhead Qt palette/styling with live preview; 5 factory presets (*Orion Obsidian Gold*, *Cyber Neon Cyan*, *Studio Dark Lime*, *Solarized Amber*, *Classic LMMS*); customizable accent/base/border/workspace colors; custom wallpaper support; project-specific theme persistence via `<projecttheme>` XML; global override toggle.
* **Comprehensive subwindow & frame theming:** Window borders, active/inactive titlebar gradients, labels, sidebars, menus, docks, mixer strips all follow the theme.
* **Upstream engine stability & hardware crash prevention:** ZynAddSubFX `SVFilter` null-pointer fix (0xc0000005); SlicerT thread-safety decoupling (queued connections off the audio callback); Vestige/Carla/VstEffect double-free fixes; AudioFileProcessor empty-buffer guard; PatternClipView tiled-pixmap batch rendering; native Win32 SEH interceptor with diagnostic crash dialogs.
* **Precision sequencing & modulation:** Automation Editor multi-node selection/editing (rubber-band, multi-drag, unquantized Ctrl-drag, keyboard micro-stepping, step multipliers); Piano Roll quick length controls; Controller Rack "LFO Presets" (save/load whole controller chains); 60 FPS GUI modulation throttling decoupling DSP from Qt paint queues.
* **Multi-platform cloud releases:** GitHub Actions pipeline producing Windows x64 (portable ZIP & setup EXE), Linux x86_64 (.AppImage) and macOS (.dmg) with zero local CPU load.

### 🚀 Milestone v6 — Auto-Adapting Steps, Smart Randomizers & CPU Guard

* **Auto-adapting MIDI step count:** Step counts dynamically adapt to actual note bounds — expands when notes exceed baseline, contracts back to `m_userSteps` on deletion. Exact boundary math via `note->pos() + ticksPerStep`.
* **Smart musical parameter randomizer:** Per-instrument and global randomization preserving pitch/tuning harmony, mixer routing (`fxChannel`), MIDI groups, and never muting tracks; 70% Q resonance cap protects monitors; instant Ctrl+Z undo via `Song::saveUndoState`.
* **Configurable random instrumentation:** "Random Synths…" button (Song & Pattern Editors) — 1–32 instruments, 0–10 DSP effects each, persistent dialog memory.
* **Mixer & effect rack randomizer:** "Random FX" generates 1–10 insert effects with randomized parameters.
* **Max polyphony & voice stealing:** `POLY` spinbox on the instrument track window with intelligent voice stealing in `NotePlayHandle`.
* **Local build concurrency guard:** `build-local.ps1` reserves 3–4 CPU cores (`ProcessorCount - 4`).

### 🎛️ Milestone v5 — Precision Controls & Production Workflow

* **Ultra-fine zoom & smooth scrolling:** Piano Roll 24 zoom levels (3.125%–1600%); Song Editor 1–1000 px/bar (500 steps) with non-jumping scroll.
* **Fractional/decimal step sequencing:** 1, 2, 3 and decimal (e.g. 2.5) step counts in 4/4 — no 1-bar minimum clamp; melody track step length preserved.
* **Dedicated Piano Roll step toolbar** (never hidden in overflow menus).
* **Loop-safe automation recording:** Points modulo-clamped to pattern length — no 60–70 step displacement during loop recording.
* **Automation nudging:** Context-menu shift by 1 step or arbitrary counts.
* **FX chain group save/load:** `.lmms-fxgroup`/`.xml` interchange between mixer channels and instrument racks.
* **Commodore 64 SID & STK rawwaves** bundled in the portable package.

### 🎼 Milestone v4 — Polymetric Sequencing & Advanced Automation

* **Independent track lengths (polymetric sequencer):** Per-track step lengths (3, 5, 7, 11…) with automatic LCM looping — true polyrhythmic composition.
* **Unused automation purge:** One-click cleanup of orphaned automation tracks in Song and Pattern Editors.
* **Automatic linear curve mode:** Live automation recording defaults to smooth curves instead of stair-stepped events.
* **Direct pattern export:** Isolated pattern → audio export; explode pattern to song tracks.

### 🔁 Milestone v3 — Pattern Sequencing & Looping Refinements

* **Zero-jitter bar alignment:** Loop boundaries fixed — no sample dropouts or micro-stutters in continuous looping.
* **Step sequencer playback integrity:** Exact tick synchronization between looping MIDI clips and host transport.

### 🧱 Milestone v2 — Enhanced Track & Pattern Management

* **Seamless container synchronization:** Re-architected Song Editor ↔ Pattern Editor (Beat/Bassline) track interaction.
* **Robust track container operations:** Streamlined duplicating, channel routing, and safe lifecycle handling for instruments and automation.

### ⚙️ Milestone v1 — Modern Architecture & Toolchain

* **Qt 6.8 x64 & MSVC 2022:** Full migration from legacy Qt 5 / MinGW to native MSVC v143 and Qt 6.8.
* **vcpkg dependency management:** 40+ unified cached packages for audio processing.
* **High-DPI & multi-core optimization:** Improved UI responsiveness and thread scheduling.

---

## Building LMMS Orion (Windows x64)

### Prerequisites
* Visual Studio 2022 (MSVC v143, x64)
* Qt 6.8.0 MSVC 2022 64-bit (`C:\Qt\6.8.0\msvc2022_64`)
* Ninja Build System & CMake
* vcpkg installed with required audio packages (`C:\vcpkg`)

### Local Incremental Build
```powershell
powershell -ExecutionPolicy Bypass -File C:\lmms\lmms-repo\build-local.ps1
```

### Lightweight Incremental Ninja
```powershell
powershell -ExecutionPolicy Bypass -File C:\lmms\lmms-repo\build-only.ps1
```

### Portable Package Generation
```powershell
powershell -ExecutionPolicy Bypass -File C:\lmms\lmms-repo\deploy-v15.3.ps1
```
The deploy script outputs a self-contained portable distribution to:
`C:\Users\ahsoka\Downloads\LMMS-Orion-v15.3` (+ `LMMS-Orion-v15.3.zip`)

---

## Releases

Every release is tagged (`v15.0.0` → `v15.3.0`) and published via the [Release LMMS Orion](.github/workflows/release.yml) GitHub Actions workflow, producing Windows x64 (portable ZIP & installer), Linux x86_64 (AppImage) and macOS artifacts with zero local CPU load. See the [Releases](../../releases) page for binaries.

---

## License

LMMS Orion is released under the GNU General Public License (GPL) version 2 or later, following upstream LMMS.
