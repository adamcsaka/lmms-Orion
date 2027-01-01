# LMMS Orion - Changelog & Modification Ledger

All notable changes, architectural improvements, bug fixes, and safety rules for the **LMMS Orion** digital audio workstation are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/), and adheres to semantic versioning milestones.

---

## [v16.7.5] - 2026-12-31

> VMAP reachability milestone: every automatable control can now be bound to a track's VMAP straight from its right-click menu, and project load no longer warns about a phantom "velocitymappings" plugin.

### Added
- **"Connect to VMAP…" on every control:** right-clicking any knob, slider, fader, button or other automatable model now offers "Connect to VMAP…". Pick the instrument track whose mapping should drive the control and the VMAP editor opens with a ready-made row for it (trigger defaults to note velocity, range preset to the control's min/max). Works from instrument windows, effect racks, mixer channels and dialogs alike.

### Fixed
- **Phantom "velocitymappings" plugin warning on project load:** the `<velocitymappings>` track element fell through to the legacy "unknown element = instrument plugin" branch, producing "The plugin \"velocitymappings\" wasn't found" on every load of a project containing mappings. The element is now recognised explicitly and skipped during instrument resolution.
- **Song Editor clips rounded up to whole bars:** auto-resize fitted pattern clips to the exact last note end (fractional steps) but rounded song clips up to the next bar. Song clips now use the same precise `beatClipLength()` fit, so the clip size follows the notes with the same precision as in the Pattern Editor.

---

## [v16.7.4] - 2026-12-29

> Reliability & sound-design milestone: VMAP lanes are reachable like the scalar lanes and survive save/load, the SoundFont player follows per-note volume curves properly and gains modulation-envelope + vibrato shaping, and every column of the shortcut manager is resizable.

### Added
- **VMAP lanes in the piano-roll cycle:** left-clicking the note-edit mode box now cycles through *all* editable lanes — velocity, panning, detuning and every enabled VMAP lane — so mappings are selectable the same way as the built-in lanes (right-click menu still lists everything).
- **Per-note values for MIDI-sourced VMAP lanes:** CC, pitch-bend and channel-pressure mappings are now editable in the piano roll like the note-attribute lanes. Each note can carry a stepped 0-100 % override (drag, mouse wheel or typed entry); notes without an override are drawn as a dim tick and keep following the live MIDI source. Overrides are stored on the note (`<triggervalue>` elements) and applied once per note-on in `NotePlayHandle`, so they survive save/load, copy/paste, split and clone like any other note property.
- **SoundFont modulation envelope & vibrato:** the "SoundFont shaping" dialog gained a modulation-envelope section (ADSR override, optional routing to filter cutoff and pitch in cents) and a vibrato section (rate/delay/depth). Rate 0 keeps the SoundFont's own vibrato; all new controls are saved in the project.
- **All shortcut columns resizable:** every column of both trees in the Keyboard Shortcuts dialog (control shortcuts and application shortcuts) can now be resized by dragging the header edges.

### Fixed
- **VMAP targets lost on project load:** models saved as plain attributes carry no journal id, so mappings pointing at non-automated controls silently broke after every reload. Targets of VMAP mappings are now always serialized with their journal id (element form), resolved right after project load on all tracks (song + pattern store), and the VMAP dialog no longer silently retargets or drops rows whose target cannot be resolved — they show "(unresolved target)" and keep the stored id.
- **SoundFont ignored per-note volume curves outside the sustain stage:** the volume curve was applied through the volume-envelope sustain level, which has no effect during attack, decay and release. It is now applied via the voice's initial-attenuation generator (`GEN_ATTENUATION`), a pure gain that covers the whole note lifetime.

---

## [v16.7.3] - 2026-12-29

> Piano-roll editing milestone: VMAP lanes in the note-edit selector, curve-aware X/Y flips, equal-part note splitting, resizable shortcut commands, and a fast-display mode for smoother painting.

### Added
- **VMAP lanes in the Piano Roll:** the note-edit selector (the box under the keyboard, right-click for the menu) now lists every configured control mapping (VMAP) of the track next to Note Velocity / Note Panning / Note Detuning, labelled `VMAP: <source> → <target>`. Selecting a lane lets you drag on notes (or use the mouse wheel / double-click value entry) to edit the note attribute that feeds the mapping — velocity, panning, key, length or detuning. Mappings triggered by MIDI sources (CC, pitch bend, channel pressure) are listed but disabled, since they cannot be edited per note. Lanes refresh whenever the clip or track changes.
- **Note Detuning lane:** a dedicated bottom lane for the per-note detuning value (drag, wheel and typed entry set a flat detuning curve on the selected notes).
- **Split notes into equal parts:** `C` splits the selected notes into 2 equal pieces, `V` into the count chosen in the new toolbar spinner (2-12, default 3). Works on the current selection (all notes when nothing is selected is *not* implied — only selected notes are split). Per-note detuning/volume/panning curves are sliced to each piece with interpolated boundary values, so bends and fades continue correctly across the cuts. One undo step per gesture.
- **X/Y flip also flips note curves (toggleable, on by default):** flipping notes horizontally (X) now time-mirrors their detuning/volume/panning curves inside the note span (previously the curves only moved with the note), and flipping vertically (Y) inverts the curve values. The note-tools menu has a "Mirror also flips pitch/volume curves" checkbox to switch this off.
- **Resizable Application Shortcuts commands:** the Command column in the Keyboard Shortcuts dialog is now user-resizable and wraps text, so long command names stay readable.
- **Fast note display:** a "Fast note display (smoother)" toggle in the piano-roll note tools skips note names and per-note parameter curves while painting (persisted in the config). Combined with cheaper off-screen culling in the paint loop, dragging and zooming stays fluid on large projects.

### Fixed
- The note-edit mode box no longer crashes when a VMAP lane is active (the label lookup used to index past the end of the mode-name table).
- Left-clicking the note-edit mode box cycles only the scalar lanes (velocity → panning → detuning) instead of falling into the VMAP pseudo-mode.

---

## [v16.7.2] - 2026-12-29

> Arpeggio & per-note curves milestone: arp slices follow their own source note's pitch bend and volume curves (live and baked), SoundFont notes follow volume/panning curves while playing, velocity mappings grow into project-wide control mappings with MIDI CC sources, note volumes get float precision, and the bar/beat/tick display becomes scrollable with a loop context menu.

### Added
- **Control mappings (VMAP):** the velocity-mapping window now has a *Source* column: note velocity, note panning, note key, note length (1 bar = 100%), note pitch bend, MIDI CC, MIDI pitch bend, or MIDI channel pressure. MIDI mappings match by channel (0 = any) and controller number, and listen on the track's MIDI input — including the internal MIDI CC rack knobs — so any learned CC can drive them. Mappings work without a configured MIDI port. Several mappings targeting the same control add up instead of overwriting each other.
- **Project-wide mapping targets:** the *Target* list now contains every automatable control in the whole project (all tracks, instruments, effects and mixer channels) in a searchable, sorted combo box.
- **Fractional note volumes:** the note volume scale is float-based internally (0-200 with decimals). The piano-roll drag, wheel and typed entry keep fractions, per-note volume curves are no longer rounded to integers, and the LMMS project stores the precise value (`volf` attribute; `vol` stays an integer for older versions). MIDI output and MIDI-file export still round to the 0-127 MIDI-1.0 standard.
- **Scrollable bar/beat/tick display:** in BAR/BEAT/TICK mode the main-window time display can be scrolled (bar field = ±1 bar, beat = ±1 beat, tick = ±1 tick), double-click opens a "bar.beat.tick" jump dialog, and right-click offers jump, "Set loop begin/end here", a loop on/off toggle and an "Automatic loop fit" switch (loop points are only editable after turning automatic fitting off). Loop-point changes now repaint the timeline immediately.

### Fixed
- **Arpeggio slices ignored their source notes' curves:** every arp slice now carries the pitch bend, volume and panning curves, velocity, panning, clip position and clip offset of the source note it was built from. In Sort mode the slice takes them from the chord note it plays (previously every slice inherited the first-triggered note's curves, so one note's pitch bend bent *all* slices and others' bends were lost).
- **Arp curves were frozen at slice start:** slices now follow their source note's detuning/volume/panning curves live during the whole arp step, not only the value sampled when the slice started.
- **Arp slice lifetime:** arpeggio slices own their detuning value instead of aliasing the parent's (which left a dangling pointer after the parent finished and could corrupt the sub-note list); sub-note lists are now mutated under the recursive processing lock; `currentDetuning()` is null-safe.
- **Break arpeggio to new track lost all curves:** the baked notes now receive the source note's detuning/volume/panning curve sliced to each step, with exact boundary nodes so the curve continues instead of jumping to 0. Sort mode now bakes one shared series per note group starting together (like live playback) instead of restarting the full pattern per note. The new track's arpeggio and chord/stacking functions are turned off so the baked clip is not arpeggiated a second time.
- **SoundFont volume and panning curves were inaudible:** Sf2Player now applies the per-note volume curve to its FluidSynth voices live (as an offset on the voices' volume-envelope sustain attenuation, pure gain without changing the soundfont's filter/tone) and follows the panning curve after note-on. Previously only the note-on velocity/panning ever reached FluidSynth.
- **Velocity mappings needed a MIDI port:** the mappings are driven from the note data directly, so they work on tracks without any MIDI device attached; the velocity source now follows velocity-sensitivity and randomization.

### Notes
- The failed v16.8 experiment was discarded; v16.7.2 is built on the v16.7.1 tag (its patch is kept as `C:\lmms\16.8-draft.patch`).
- The Windows package keeps the full LADSPA pack (including SWH): the SWH DLLs are synced from the portable package during deployment, as in v16.7.1.

---

## [v16.7.1] - 2026-12-21

> Effects workflow milestone: every effect window can jump to its rack, FX groups carry their LFOs, control shortcuts and nested modulation, and horizontal bar sliders drag smoothly.

### Added
- **Jump to effect rack:** effect control windows have a button next to Detach (and a "Jump to effect rack" context-menu action) that raises the owning rack: for mixer effects it opens the Mixer on the right channel, for instrument/sample track effects it opens the track window on the Effects tab, and the effect is scrolled into view and highlighted briefly.
- **Save FX / Load FX keeps modulation and shortcuts:** an effect group now stores the LFO controllers connected to its controls (including custom waveforms) together with the per-target modulation settings, and the per-control keyboard shortcuts bound in the effect's control window. Loading recreates the LFOs in the controller rack, reconnects them to the matching controls and restores the shortcuts; a shortcut that clashes with an existing one asks whether to take it over, skip it or skip all.
- **Append or replace on Load FX:** when the rack is not empty the dialog asks whether to append the loaded effects after the existing ones or replace the whole chain.
- **Nested modulation is saved:** the MODULATION amount/phase/speed/base knobs of a connection are real models now, so further controllers can be attached to them and the whole chain (to any depth) is saved in the project and in FX groups.

### Fixed
- **Horizontal bar sliders (e.g. Hard Limiter) jumped while dragging:** `BarModelEditor` treated the cursor position as an absolute value while the drag only delivers incremental movement, so every move snapped back to the press position. The accumulated position is remembered now and the bar follows the drag smoothly in both directions.
- **Identical SoundFonts were bundled several times:** saving a project bundle copies an identical `.sf2`/`.sf3` only once into `resources/` and points every track at that single copy; different banks that share a file name still get distinct names.

### Recap since v16.2 (last GitHub release)
- **v16.2 follow-ups:** exact auto loop/step counts with a per-editor auto-fit toggle, timeline repaint when the fitted loop range changes, track humanize against a reference track, and a seeded melody generator.
- **v16.4 - collapsed track groups:** instrument and automation tracks inside a collapsed group are edited together.
- **v16.5 - performance and precision:** the native EQ no longer stutters with several instances open (opacity effect removed, incremental band updates, 30 Hz spectrum while playing), loop markers and step counts snap exactly to notes, clips and automation nodes even below one step, the exit-time `SubWindow::isDetached()` crash is fixed, and L/R side mode no longer allocates on the audio thread.
- **v16.6 - interaction:** every effect window shows its owning track / mixer channel in the title and context menu, and knob/slider/fader/LCD drags use a hidden pinned cursor with pure relative movement instead of warping across screen edges.
- Everything from v16.7.1 is listed above.

---

## [v16.6] - 2026-12-21

> Interaction milestone: every effect window now says which track / mixer channel it belongs to, and knob/slider/fader drags hide the cursor and use pure relative movement instead of warping it across screen edges.

### Added
- **Effect window owner in the title and context menu:** opening any effect's control window now shows the owning track and the mixer channel it is routed to (or the mixer channel/master for mixer effects) in the window title, e.g. `Equalizer — Track: Bass → Mixer: 3 (Bass)` or `Compressor — Mixer channel 2 (Drums)`. Right-clicking the effect window also shows the same owner information in a read-only first menu entry. Two instances of the same effect can now be told apart immediately. The title is refreshed every time the window is shown, and the enclosing MDI sub-window title is kept in sync.

### Fixed
- **Value jumps at screen edges while dragging knobs/sliders/faders/LCDs:** the v15.3 screen-edge wrapping warped the visible cursor to the opposite screen edge, which changed the widget-local coordinate by hundreds of pixels and could deliver a queued/synthetic move event with a huge delta, making the value jump. All drag controls (`FloatModelEditorBase` knobs, `Fader`, `LcdSpinBox`, `LcdFloatSpinBox`) now use a shared `HiddenDragCursor` (in `CursorWrap.h`): on left-button press the cursor switches to a blank cursor and the invisible cursor is pinned back to the press position after every movement. Only the incremental relative movement is applied to the value, so dragging is endless and completely independent of screen edges, monitor layout and DPI scaling — no cursor warping across the screen is needed anymore (`verticalWrapTarget()` was removed). The cursor is never seen moving during the drag; on release or focus loss it is put back at the press position and made visible again, and the model value is committed as before. Shift fine-adjustment, the floating value display and the LCD remainder/fine-step logic are unchanged. `Fader` now also uses relative drag movement (its virtual local Y advances by the relative delta) and `Fader`, `LcdSpinBox` and `LcdFloatSpinBox` accept click focus so they also restore the cursor when focus is lost.

---

## [v16.5] - 2026-12-19

> Performance and precision milestone: the native EQ stays responsive with several EQ instances open, step counts and loop markers reach exact note/clip edges even below one step, and the exit-time crash in `SubWindow` is fixed.

### Fixed
- **Exit crash (`SubWindow::isDetached()`):** on shutdown `MainWindow::~MainWindow()` destroys the editor widgets before `Engine::destroy()` resets the theme, leaving the `QMdiSubWindow` alive with a null `widget()` while a stylesheet change delivers events to it. `isDetached()`, `setVisible()`, `showEvent()`, `detach()` and `attach()` now handle a null `widget()` instead of dereferencing it (the minidump showed an access violation at offset `0x20` in `SubWindow::isDetached()` called from `changeEvent`/`setVisible` during `ThemeManager::applyTheme`).
- **Stuttering native EQ with multiple effects:** removed the permanently installed `QGraphicsOpacityEffect` from every `EffectView` (Qt rendered each effect view through an offscreen pixmap on every repaint; drag feedback is now a lightweight overlay). `EqHandle::paint` no longer emits `positionChanged()` on every repaint (only actual item movement emits it), `EqParameterWidget::updateHandle()`/`updateModels()` only update the changed band instead of all eight handles, `EqCurve` computes its sum in a flat array with the band-type switch hoisted out of the pixel loop, and `EqSpectrumView` skips hidden views, disables the audio-thread FFT analyser when hidden, and runs at 30 Hz instead of 60 Hz while playing. `EffectView::corruptStateUpdate()` also skips redundant LED/tooltip updates.
- **L/R side mode audio allocations:** `Effect::processAudioBuffer` reuses the side-scratch buffer capacity instead of resizing it every period; `EffectControls::m_viewVisible` is now atomic because the audio thread reads it.
- **Steps below one step/bar did not resize automation or manually resized clips:** the Piano Roll and Automation Editor Steps spin boxes and the clip context-menu "Set track step count..." dialogs now accept values from `0.001` to `1024` with 6 decimals, and the change threshold is `1e-6`. `AutomationClip::setFractionalSteps`/`setSteps` and `MidiClip::setFractionalSteps`/`setSteps` now resize the clip even when auto-resize was disabled by a manual resize (automation clips exactly as requested, MIDI clips to the exact note/step bound), and lengths are rounded to the nearest tick instead of truncated.
- **Loop markers snapped to whole bars in the Piano Roll, Automation Editor and Pattern Editor:** those timelines never received a snap size and stayed on the 1-bar default. They now follow the editor quantization (Pattern Editor: 1/16 bar), and loop markers snap magnetically to exact note starts/ends, automation node ticks and clip start/end edges (within 8 px) in every editor including the Song Editor. Holding Ctrl still disables snapping and places loop points at tick precision.

### Notes
- **Maximum UI refresh rate:** the main UI update timer in `MainWindow` runs at 60 Hz while playing (`m_updateTimer.start(1000 / 60)`), so the interface renders at most **60 FPS**; idle repaint throttling is unchanged.

---

## [v16.1.2] - Unreleased

> Instrument-shaping milestone: the SoundFont player gets per-voice envelope/filter shaping, velocity sensitivity and randomization arrive under the swing control, the arpeggiator can humanize its timing, project bundles keep their SoundFonts, piano-roll notes can be coloured, and several long-standing interaction bugs are fixed.

### Added
- **SoundFont player shaping:** the Sf2 Player now has an envelope override (attack/decay/sustain/release) and a filter (cutoff/resonance) applied to the FluidSynth voices of each new note. A small "SoundFont shaping" dialog is opened from the player panel; every value is saved with the project. The SoundFont's own envelope is kept while the override is disabled.
- **Velocity sensitivity and randomization:** the instrument window has a `VEL` control under swing (-100 = inverted, 0 = the piano-roll velocity is ignored, 100 = normal) and a `VRND` control that randomizes each note's velocity by +/- a percentage. Both are saved per track and applied to note-on, key-pressure and MIDI-out velocities as well as to the gain of internal instruments (so the change is audible, not only visible in MIDI output). The control row is no longer clipped by the settings widget.
- **Arpeggiator humanize and velocity:** a `HUMAN` knob directly next to `GATE` randomly shifts each arpeggiated note's onset and length, in every arpeggio mode and direction (the step grid itself stays regular). A `VELO` knob randomizes the volume of the arpeggiated hits, and "Bake arpeggio to new track" renders the current settings over the open MIDI clip into a new track with the same instrument.
- **Project bundles include SoundFonts:** saving as a project bundle copies the configured `.sf2`/`.sf3` file into `resources/` and rewrites the instrument path, so a project keeps its sound when the original bank is moved.
- **Piano-roll note colours:** a note-colour selector offers a semitone palette and a full rainbow mode (one hue per key across the whole range, not repeating each octave). The 12 semitone colours are user-assignable (with randomize/reset) and remembered between sessions. The rainbow hue distribution is re-randomized whenever the mode is activated and can be shifted on demand. The note-tools menu can randomize colours, pick a colour for the selected notes, or clear them. Per-note colours are saved in the project.
- **Velocity mappings:** the `VMAP` button (in the instrument window and in the Piano Roll toolbar) binds any automatable control of the track or its instrument to note velocity, each mapping with its own minimum, maximum, invert and enable flags. Mappings are saved with the project and applied at note-on.
- **Effect rack: reset and stereo side:** right-clicking an effect offers "Reset effect settings" (resets the effect's own controls, leaving dry/wet and bypass alone) and an "Apply effect to" submenu with Both sides / Left side only / Right side only. The side choice is saved with the project. When one side is selected the effect still processes a full stereo input, but the untouched side passes through unchanged. The effect view shows a small coloured left/right arrow while a side is selected.
- **Every UI area is colourable:** the theme editor's Element Styles list now enumerates 24 areas one by one (panels/toolbars, inputs, headers, buttons, tabs, menus, dialogs, lists/tables, scrollbars, sliders/faders, tooltips, status bar, track controls, timeline, Song/Pattern/Automation editors, Piano Roll, piano keys, mixer, instrument window, controller rack, effect rack and effect slots), each with its own colour (and optional texture).
- **Bake arpeggio copies the whole instrument:** the generated MIDI goes to a new track that keeps the source instrument's sound, effects, arp/stacking and track settings (only MIDI routing, mixer channel and velocity mappings stay with the original).
- **Theme palette sync:** the large gray areas (instrument windows, controller rack, effect chain) now follow the theme's Base Color and the input fields its Input Fields Color, so they can be recoloured from the theme color chooser instead of staying at the hard-coded palette gray.
- **Collapsed track groups edit as one:** while a group is collapsed, note moves/shifts, knife cuts, sticky note resizes and duplicate/paste on the visible header track are mirrored to every member track (MIDI notes and automation nodes) across the whole timeline, in both the Song Editor and the Pattern Editor. A gesture records a single container-level undo step, and automation cuts insert an interpolated node at the cut tick without wrapping the later nodes.

### Added
- **Track-level humanize:** every instrument track has timing, velocity and length humanization (0-100 %) with a reference selector (Grid / Swing / Triplet) that decides what the timing variation is measured against. It runs during playback on every note of the track, so it also applies to arpeggiated notes.
- **Seeded melody generator:** the Piano Roll note-tools menu has "Generate melody..." (seed, density, octaves, note-length feel, replace) and "Regenerate melody from seed". The generator uses the current key/scale, is fully deterministic, and stores its seed and settings on the MIDI clip so the exact melody can be reproduced later.
- **Loop auto-fit can be toggled per editor:** right-clicking the loop area offers "Auto-fit loop to content". In auto mode the loop follows the exact first note start and last note end (no grid snapping, no gap); switching it off keeps the loop exactly where it is, so it can be dragged freely.
- **Exact automatic step count:** with auto-resize enabled the MIDI clip's step count now follows the exact end of the last note instead of being rounded to full bars, and is stored/shown with 6 decimals (Song Editor, Pattern Editor, Piano Roll, Automation Editor and MIDI export all use the same value).

### Fixed
- **First/last note markers stole the base-note click:** when the markers were close together, the marker nearest by *key number* was moved instead of the one actually clicked. Hit-testing now compares the drawn marker positions (and prefers the base note on a tie).
- **Stopping playback jumped the view:** the Song Editor, Piano Roll and Automation Editor scrolled back to the play-start marker on stop, even with follow/auto-scroll disabled. The scroll-back logic was removed entirely, so stopping never moves the viewport.
- **Zoom and horizontal scroll sensitivity:** the existing `SENS` control (Song Editor toolbar) now also scales Ctrl+wheel zooming and sideways scrolling in the Song Editor and the Piano Roll, not just knob scrolling. Higher values give finer steps; the zoom step is accumulated fractionally so it can be finer than one zoom level per wheel notch.
- **"Fill evenly" overwrote the endpoints:** the shortcut step filler now keeps the first and last step values as entered and distributes only the steps in between (0 ... 100 with 4 steps gives 0, 33.33, 66.66, 100).
- **Arpeggio panel layout:** `HUMAN` and `VELO` now sit in the two free cells below the octave `RANGE` knob instead of overflowing next to `GATE`/`TIME`, the grid spacing was tightened, and the function tab is scrollable so a taller panel is never clipped.
- **Slicer bottom controls:** the control row was moved up and the minimum height raised, so the knobs and buttons no longer touch the piano keys.
- **Instrument window control row:** swing, velocity randomization and velocity sensitivity are now compact knobs in a second row that ends at the POLY column; the save and velocity-map buttons shrank to 24x24 icon buttons and moved next to them.
- **Crash when baking an arpeggio (audio thread):** the new track and its copied instrument are now created while holding the audio-engine change lock, so a note can no longer reach a half-replaced instrument. The minidump showed a jump to a null virtual function in `Instrument::desiredReleaseFrames()` reached from `InstrumentPlayHandle::play()`.
- **Instrument window layout restored:** the experimental graphics-view zoom host broke the plugin page (blank/abstract view, zoom without effect), so it was reverted; the instrument window keeps its original layout together with the new controls.
- **Separate zoom/scroll sensitivity:** the Song Editor toolbar now has `ZSENS` directly below `SENS`. `SENS` keeps controlling knob scrolling/dragging, while `ZSENS` controls Ctrl+wheel zooming and horizontal scrolling in the Song Editor and the Piano Roll.

### Notes
- The keyboard-shortcut dialog already offers "Fill evenly from min to max", which distributes the step values linearly between the control's minimum and maximum.

---

## [v16.1.0] - Unreleased

> Interaction milestone: the infinite drag no longer jumps when the cursor wraps at a screen edge, the Automation Editor joins the shared grid/zoom, every button can get a keyboard shortcut, and the Control Surface is a dockable, rearrangeable panel that can stay open while editing or playing.

### Fixed
- **Value jump when an infinite drag crossed the screen edge:** `QCursor::setPos()` can deliver a mouse-move event synchronously on some platforms. The reference position was only updated *after* the warp, so that event computed a delta across the whole screen and threw the value much further than a normal drag step. Knobs/sliders (`FloatModelEditorBase`), LCD spin boxes and LCD float spin boxes now update their reference **before** moving the cursor.
- **Downward drag got stuck (v16.1 regression, reported and reverted):** the experimental stale-event guard and the available-geometry wrap bounds could swallow legitimate mouse events after a warp. The wrap logic is back to the proven v16.0 behaviour (screen under the cursor with a primary-screen fallback, plain geometry) and keeps only the safe reference-position fix. The fader's experimental offset compensation was reverted as well.
- **Control Surface opened slowly:** the panel now appears first and fills itself from the event loop instead of building every control widget before the window is shown, and target registration no longer scans all targets for every new widget.
- **Explode pattern merged same-named tracks:** the Song Editor destination was matched by track name only, so several pattern tracks with the same name all landed in the first matching track. Each destination is now consumed once; additional same-named pattern tracks get their own track.
- **Application shortcuts list was mostly empty:** top-level windows are not children of `qApp` in Qt, so the old scan (`qApp->findChildren`) missed nearly every QAction/QShortcut in the application. The scan now walks every top-level window (plus actions added directly to widgets and non-widget-owned shortcuts).
- **Control Surface freeze hardening:** the context menu is never opened while a mouse button is held (a menu inside a drag's nested event loop could deadlock), drags are ignored while a modal dialog is open, and the flow layout protects itself against recursive resize/layout updates.
- **Offline render/export crash:** core-only mode created a `QCoreApplication`, but plugins create icons/`QPixmap`s during loading, which require a `QGuiApplication` and made the process fail-fast (`0xC0000409`) without writing any output. Render mode now uses `QGuiApplication` (with the offscreen platform on headless Unix), verified by rendering a project to WAV with profiler output.

### Added
- **Automation Editor shares grid and zoom:** the Automation Editor now follows the same shared editing grid and horizontal zoom as the Song Editor, Pattern Editor and Piano Roll. Both have their own "Link grid" / "Link zoom" toggles, so the window can still be unlinked and keep its own quantization/zoom.
- **Keyboard shortcuts for every button:** plain buttons (push buttons, tool buttons, check boxes, radio buttons...) are now registered as shortcut targets too. Assigning a key to a button without a value model makes the key press the button, and right-clicking such a button offers "Keyboard shortcut…" directly. Application and control shortcuts are checked against each other, so a key can never be silently ambiguous.
- **Complete default listing:** the Application shortcuts list has a separate "Default" column for every command (including commands without a default key), plus a "Reset all" button next to the per-row reset. A "Hide commands without a key" checkbox filters the list down to bound shortcuts.
- **Shortcut conflicts can be taken over:** instead of a dead-end warning, both shortcut editors now name the conflicting command and offer to take the key over - a conflicting application shortcut is disabled (resettable later) and a conflicting control shortcut is removed.
- **Detailed shortcut names:** control labels use the model's full name (`Track 1 / Volume` instead of just `Volume`) followed by the window context, and application shortcuts show the full window path in the Window column, so equal command names from different editors can be told apart.
- **Group-wide mute/solo:** when a track group is collapsed, the mute and solo buttons of the remaining group header now drive every member of the group (solo keeps the whole group audible and restores the previous mute states when switched off).
- **Group to mixer channel:** the track group menu has a "Send group to new Mixer Channel" action that creates one mixer channel (named and coloured after the group) and routes every member that has a mixer channel to it.
- **Undoable pattern-track deletion:** deleting a pattern track now keeps the track object alive (detached) like any other track, so its pattern index and clips stay valid and Ctrl+Z can bring it back without rebuilding the container. The Pattern Editor leaves the pattern's clip views in place until the deletion becomes final.
- **Dockable Control Surface panel:** the Control Surface is now a `QDockWidget` that can be docked anywhere, floated as its own window, and stays open while editing or playing. Controls are packed several per row in a flow layout, every card can be dragged by its handle into a new order (remembered between sessions), the panel has a filter and a "Show every registered control" option, and each card has a button to assign/edit its keyboard shortcut.
- **Diagnostics window:** Help → Diagnostics shows the build/platform information and the recent warnings and errors collected by a new in-memory `AppLog` (plugin load failures included), with copy and clear buttons. Plugin problems no longer disappear into the console.
- **Undo History panel:** Edit → Undo History lists the `ProjectJournal` timeline (past actions oldest first, undone actions greyed out, with a "current state" marker). Every checkpoint now carries a stable sequence number and a human-readable label, and double-clicking an entry undoes or redoes up to that point. A pending track deletion is included as the newest undoable action.
- **Sanitizer CI:** new `sanitizers.yml` builds and tests with ASan+UBSan (blocking) and TSan (informational) on Linux.
- **Startup deferral:** the sidebar file browsers and the instrument plugin browser now populate their trees on first show instead of scanning the filesystem and building every plugin widget while the window is still starting.
- **Profiling view:** View → Profiling… (Ctrl+Shift+P) shows the live `AudioEngineProfiler` data - overall audio CPU load plus the time spent in note setup, instruments, effects and mixing - and can write the per-period timings to a log file.
- **Autosave / recovery status:** the status bar shows the autosave interval (or that it is off), flashes "Autosaved HH:mm:ss" after every recovery-file save, reports "Autosave: paused" while a save has to wait and shows a persistent "Recovery mode – save a copy!" hint after loading a recovered session. The tooltip names the recovery file.

### Changed
- **Audio-thread buffers are reused:** `Song::processAutomations` no longer constructs new value maps, recorded-model sets and clip vectors every tick; the automation value API fills an existing `AutomatedValueBuffer` and the scratch containers live on `Song`. The buffer keeps its keys between passes and marks them with a generation stamp, so steady passes update the `QMap` nodes in place instead of clearing and reinserting them. `TrackContainer::automatedValuesFromTracks` uses thread-local, depth-indexed scratch buffers for its clip vector and nested pattern values, and `Song::automatedValuesAt` reuses its track list.
- **Remaining audio-thread locks are documented:** `AutomationClip::m_clipMutex` has an explicit locking discipline (bounded in-memory operations only, never I/O/repaint/waits), `MixerChannel::m_lock` is documented as audio-thread-only and therefore uncontended, and `PlayHandle::lock()` documents that its sub-note critical sections are short and that the GUI only takes it inside `requestChangeInModel()`.
- **The MIDI note mutex is gone from the audio thread:** `InstrumentTrack` keeps its running-note counts in atomic integers, `Piano`'s pressed-key states are atomic, and `silenceAllNotes` resets the bookkeeping inside the documented `AudioEngine::requestChangeInModel()` safe point instead of taking a mutex per MIDI event.
- **Control Surface does not list itself:** widgets inside the panel are no longer registered as shortcut targets, so the copies do not duplicate every entry.
- **Project DOM is released right after loading:** the parsed project tree used to stay alive through the post-load UI work. On the `unfa-Spoken` demo the measured peak render RSS dropped from 251,8 MB to 231,0 MB (the steady-state 152,5 MB is unchanged project data; no leak was found).
- **v16.0 vs v16.1 profiling:** the same project (`Pirates.mmpz`, three runs each, 22 555 audio periods) rendered with a v16.0 worktree build carrying only the render fix gives avg 602,3 µs / p95 863 / p99 1 233 / max 5 890 µs; v16.1 gives 596,7 / 846 / 1 156 / 5 125 µs. The average is ~1% lower and the tail latency 2–13% lower with the same wall time – the RT work targets worst-case behaviour rather than raw throughput. (The rendered audio itself is not sample-deterministic: even two runs of one binary differ, so profiler timings are the comparison basis.)

### Removed
- **Carla and ZynAddSubFX are gone completely:** plugin sources, submodules, CMake options and checks, plugin-list entries, deploy references, macOS/Linux packaging hooks and the FLTK dependency are removed. A startup smoke test confirms that no Carla/Zyn library is loaded any more.

---

## [v16.0.0] - Unreleased

> Stability-first milestone. The v15.9 undoable track deletion could delete the same track twice and take the whole application down with it; deleting an instrument track (e.g. a Slicer) while playing triggered exactly that. Autosave is now a real crash-safety net and project recovery also works from the backup/temp files left behind by an interrupted save.

### Fixed
- **Crash when deleting a track (v15.9 regression):** `ProjectJournal::clearPendingTrackDeletion()` destroyed the detached track while the pending deletion was still registered. The track's own destructor changes model values (`MidiPort` clears its readable/writable models), which requested a new journal checkpoint, which called `clearPendingTrackDeletion()` again — deleting the same track a second time. The second destructor ran on freed memory and the track's instrument call ended in an access violation at address `0x0` (crash dump `0xC0000005`, `ExceptionInformation [0x8, 0x0]`). The pending entry is now reset **before** the track is deleted and a re-entrancy flag suppresses journalling while the detached track is being torn down.
- **Double-free proofing for instruments:** `InstrumentTrack::~InstrumentTrack()` clears `m_instrument` before deleting it, so even an unexpected second destruction can no longer free the same plugin instance twice.
- **Recovery file missing after a crash:** an autosave interrupted between the backup rename and the final rename left only `recover.mmp.bak`. Startup now looks for `recover.mmp`, then `recover.mmp.new`, then `recover.mmp.bak`, promotes the newest complete file and offers it for recovery; the prompt also shows the recovery file's timestamp.
- **No recovery after a crash during playback:** autosave used to be skipped entirely while the transport was rolling unless "Allow autosave while playing" was enabled. A session that crashed after hours of playback therefore had no current `recover.mmp` at all. Autosave now always runs: with the option enabled it keeps the configured interval, with the option disabled it still saves every five minutes during playback (or at the configured interval if that is longer).
- **Recovery file was not written at startup:** the startup code only started the autosave timer although its comment promised an immediate save. The recovery file is now written as soon as the project is loaded, so even a crash in the first minutes of a session is recoverable.
- **Stale recovery files after a clean exit:** a clean exit removed only `recover.mmp`, leaving `.bak`/`.new` behind. All three are now removed, and cleanup also runs when autosave was disabled in the meantime.
- **Fail-safe guards:** `TrackContainerView::deleteTrackView()` now tolerates a null track view/track instead of dereferencing it.

### Changed
- **Autosave is unconditional:** "Allow autosave while playing" now only controls the cadence (normal interval vs. five-minute safety interval). Autosave can no longer stop completely, because losing a few minutes is always better than losing the whole session.

---

## [v15.9.0] - Unreleased

### Added
- **Per-note panning automation:** notes now carry a drawable panning curve next to the volume curve, edited in the Piano Roll's Note Panning mode (Shift+P) and applied per audio buffer during playback. Every parameter curve has its own colour (volume orange, panning green, pitch bend in the note colour) so they can be told apart at a glance.
- **Shared editor grid and zoom:** the Song Editor, Pattern Editor and Piano Roll can now share their editing grid and horizontal zoom. Grid and zoom are linked separately, each window can unlink and keep its own value (Link grid / Link zoom), and the shared values are remembered between sessions.
- **Pattern Editor selection and zoom:** the Pattern Editor gained a Select mode with rubber band selection and its own zoom slider (0 fits the pattern to the window width).
- **Continuous MIDI feedback for the volume curve:** volume changes are forwarded as throttled MIDI key pressure, so MIDI-driven instruments follow the curve after note-on too, not only through the initial velocity.

### Fixed
- **Crackle on fast per-note curves:** the note gain is now ramped across each audio buffer from its previous value to the new one instead of stepping at buffer boundaries.
- **Automation recording in the Song Editor:** the whole recording gesture is now a single undo step for the recorded curve, a loop wrap-around keeps recording forward instead of overwriting, and points are recorded at the finest resolution regardless of the grid the Piano Roll last set.

---

## [v15.8.0] - Unreleased

> Live automation recording in the Song Editor, mirroring the Pattern Editor's record action.

### Added
- **Song Editor automation recording:** a record action with Touch/Write modes in the Edit actions toolbar. While armed and playing, turning any knob or slider records the gesture into an automation clip at the playhead. If no clip controls the model yet, an automation track and a clip are created automatically at the current position. Recorded curves default to cubic hermite, and Touch mode auto-disarms after 4 seconds of idle time.
- **Per-note volume automation:** notes can carry a drawable volume curve, edited in the Piano Roll's new Note Volume mode (Shift+V) the same way pitch bend is drawn. The curve is evaluated per audio buffer while the note plays (internal instruments), is applied to the note's MIDI velocity at note-on, is saved with the project, and is copied together with the note. The automation editor also opens volume curves with a ghost-note view.
- **Control surface for shortcut-bound controls:** a "Control surface…" button in the Keyboard Shortcuts dialog opens a live panel that shows every control with a shortcut in one place - knobs for float models, draggable sliders for the rest - so they can be moved with the mouse without hunting down the original window. An option also lists every registered control, not only the bound ones.

### Changed
- **Qt6 is now the only supported Qt version:** the experimental `WANT_QT6` option was removed and Qt6 is always used. Qt5-only code paths (the Qt5 X11Extras VST embedding and the bundled qt5-x11embed) were dropped, together with their build flags in CI and the outdated Qt5 instructions in the documentation. Machines that still have Qt5 installed are unaffected: LMMS links only Qt6 libraries, and the AppImage/Windows bundles ship Qt6.

---

## [v15.7.0] - Unreleased

> Per-note pitch bend now survives pattern loops, live automation recording into patterns defaults to cubic hermite curves and covers mixer fader/pan movement, the AppImage packaging strips any stray Qt5 libraries, and Linux releases now also ship a portable tarball and an experimental Flatpak bundle.

### Added
- **Linux portable tarball:** the release pipeline extracts the AppDir from the built AppImage and ships it as `LMMS-Orion-linux-x86_64-portable.tar.gz` — extract and run `AppRun`, no FUSE required.
- **Experimental Flatpak bundle:** new `packaging/flatpak/` manifest repackages the tested AppDir into a `com.github.adamcsaka.lmms-orion.flatpak` single-file bundle (KDE runtime, PulseAudio/PipeWire sockets, home filesystem access). Built by a non-blocking CI job so a failure never delays the GitHub Release.

### Fixed
- **Per-note pitch bend dropped in Pattern Editor:** In `InstrumentTrack::play`, clips played by index (Pattern Editor playback and clip preview) loop on their own length while the detuning lookup used the unwrapped playhead position. Once the pattern length (LCM of clip lengths) exceeded a clip's length, pitch-bend/detuning curves froze or dropped out on subsequent loops. The detuning anchor (`songGlobalParentOffset`) is now set to the start of the current loop iteration, so curves apply correctly on every pass. Song Editor playback is unchanged.
- **"Record automation into pattern" no longer depends on playback position:** Live automation recording now anchors each manipulation gesture to tick 0 of the pattern and records only for as long as the control is actually being turned. Previously the recorded position was derived from the current playhead modulo the (possibly huge, LCM-based) pattern length, so after long playback the curve could start hundreds of steps in. A per-control session (`PatternStore::m_liveAutomationSessions`) accumulates elapsed ticks between model changes, wraps correctly at the pattern loop boundary, and is reset when the control is released (`AutomatableModel::setIsBeingManipulated`).
- **Recorded automation defaults to cubic hermite:** `handleLiveAutomation` now forces `AutomationClip::ProgressionType::CubicHermite` on the target clip instead of only upgrading `Discrete` to `Linear`, so recorded curves are smooth by default (v2).
- **Mixer strip movement is recordable:** `Fader` now sets `setIsBeingManipulated(true/false)` around drag gestures like `AutomatableSlider`/`FloatModelEditorBase`, so mixer channel volume (fader) and pan (knob, already via `FloatModelEditorBase`) movements are captured by "record automation into pattern" (v2).
- **Track deletion undo reverted for stability:** the journal checkpoints added for track/pattern deletion were removed — restoring a container-level checkpoint rebuilds the entire track container (`clearAllTracks` + full deserialization), which crashed on Ctrl+Z. Deletion of tracks/patterns once again cannot be undone, matching upstream behavior, rather than risking a crash (v2).
- **AppImage Qt dependency hardening:** `LinuxDeploy.cmake` now removes any `libQt5*` libraries that end up in the AppDir (e.g. `libQt5DBus` pulled in transitively), on top of the existing qmake/qmake6 PATH fix — the shipped AppImage should only ever contain Qt6 libraries.

---

## [v15.6.0] - Unreleased

> Autoscroll disabled by default, playback now returns to the position where play was started, loop points auto-fit to all project content (toggleable), four per-channel mixer FX slots beside the EQ/StereoMatrix buttons, and an AppImage fix that ensures the correct Qt6 libraries are bundled.

### Added
- **Mixer channel FX slots:** Every mixer channel strip (including Master) now shows four small FX slot buttons arranged two on each side of the EQ and StereoMatrix buttons, labelled with two-letter abbreviations derived from the effect name. Click an empty slot to pick an effect, click a filled slot to open its controls, right-click for Open controls / Change effect / Remove from slot / Assign effect. Slot assignments are stored in the project's `fxslot` effect attribute and saved with the project. External plugin hosts known to crash LMMS (`lv2`, `vst`, `vestige`, `carla`, `zynaddsubfx`) are excluded from the quick-pick dialog.
- **Loop points auto-fit:** Loop points can now automatically snap to the full extent of project content — MIDI notes, automation clips, and everything else that extends track length — so loops always cover the whole song. Enabled by default via the new "Auto-fit loop points to content" option in Setup; disabling it restores the classic manual loop-point behavior.

### Changed
- **Autoscroll disabled by default:** The default follow-playhead behavior is now "Disabled" instead of "Stepped". Users who want the old behavior can re-enable it in Setup → Audio/Misc settings (the `ui`/`autoscroll` config key is only overridden when explicitly changed, so existing installs keep their saved preference).
- **Stop returns to play-start position:** Stopping playback in the Song Editor and Piano Rolls now defaults to the timeline's "Back to start" stop behavior, returning the playhead to where playback was started instead of staying at the stop position.
- **AppImage Qt dependency fix:** The CPack linuxdeploy script now links the Qt `qmake` executable used by the build under both `qmake` and `qmake6` names in a dedicated PATH directory. Previously, on systems with both Qt5 and Qt6 installed (e.g. Ubuntu 24.04), linuxdeploy-plugin-qt resolved the bare `qmake` name to Qt5 and bundled `libQt5DBus`/Qt5-era libraries, producing an AppImage that could not start on machines without the matching Qt5 runtime.

---

## [v15.5.0] - 2026-12-02

> Per-control keyboard shortcuts are now project-scoped (saved in the project file), a unified Keyboard Shortcuts manager lists all application shortcuts (with editing and reset-to-default), and the embedded version string is bumped to 15.5.0.

### Added
- **Control shortcuts saved per-project:** Bindings from the per-control shortcut system are now stored inside the `.mmpz` project file (`ctrlshortcuts` head attribute) instead of the global `lmms.conf`. On first load of a project without stored shortcuts, any legacy global bindings from `lmms.conf` are migrated once and the global key is cleared so future projects start clean. New projects start with an empty control-shortcut set.
- **Full application shortcut list:** The Keyboard Shortcuts window now shows every `QAction`/`QShortcut` in the application (including actions without default keys), separators are skipped, and every entry can be re-bound or reset to its built-in default at any time.
- **Control shortcut list filtered to bound controls:** The "Control shortcuts" section only lists controls that actually have a custom key binding; unbound controls are hidden to keep the list focused.

### Changed
- **Version bump:** The fallback version in `CMakeLists.txt` is now `15.5.0`; the Git tag `v15.5.0` will drive the exact build metadata via `VersionInfo.cmake`.
- **Legacy control-shortcut migration:** On the first project load after upgrade, any `ctrlshortcuts/bindings` entries from `lmms.conf` are adopted into the project and the global key is deleted, preventing duplicate migrations.

### Fixed
- **Keyboard Shortcuts window no longer shows unbound control rows:** The list was previously merged with all registered targets, causing many "—" entries; now it only displays controls with an actual binding.
- **Application shortcuts no longer omits actions without default keys:** The filter that skipped entries with neither default nor override was relaxed (separators remain filtered).


## [v15.4.0] - Unreleased

> Per-control keyboard shortcuts with multi-step values, a unified Keyboard Shortcuts manager (control + application shortcuts), per-channel mixer oscilloscope, and fixes for the v15.3 default-FX crash.

### Added
- **Unified "Keyboard Shortcuts" window:** New toolbar button (keyboard icon, next to Theme & Appearance) opens a resizable two-section manager. **Control shortcuts** lists every automatable control in the app (knobs, faders, mixer sliders, LCD spinboxes, buttons — registered centrally via `AutomatableModelView`) with its bound key, step count and step order; double-click edits, "Remove" deletes. **Application shortcuts** lists every built-in `QAction`/`QShortcut` key (window switching, editing commands, F11, …); double-click re-binds it via `QKeySequenceEdit`, can disable it, and "Reset to default" restores the built-in key. Overrides persist in `lmms.conf` (`appshortcuts/overrides`) and are re-applied by an app-wide event filter whenever a window is shown — including lazily created dialogs. Conflicts with existing shortcuts are rejected with the conflicting command's name.
- **Per-control keyboard shortcuts:** Right-click any knob, fader, slider, spinbox or button → "Keyboard shortcut…" opens the step editor: pick any key, define 1–32 step values (clamped to the control's min/max), choose **Sequential**, **Random** or **Reverse** cycling. Values apply through `AutomatableModel::setValue` with a journal checkpoint (undoable, automation/controller-link safe). Implemented by `ControlShortcuts` (`include/ControlShortcuts.h`); bindings persist in `lmms.conf` (`ctrlshortcuts/bindings`) and keys are application-wide `QShortcut`s.
- **Per-channel mixer oscilloscope:** The mixer "SCOPE" strip now has a channel selector combo ("Master (output)" plus every mixer channel by name). Selecting a channel taps that channel's post-FX stereo signal: `MixerChannel::doProcessing()` publishes the buffer into a mutex-protected scope tap only while the channel is selected (`Mixer::m_scopeChannelIndex`), and `Oscilloscope::setScopeChannel()` pulls it instead of the master output buffer. The selection persists in `lmms.conf` (`mixer/scopechannel`).

### Changed
- **Theme & Appearance dialog:** the shortcuts overview was moved out into the dedicated Keyboard Shortcuts window; the keyed-color list is now vertically resizable instead of a fixed height.
- **Release pipeline:** the GitHub Actions release workflow now builds only the two supported targets — Windows x64 (portable ZIP + NSIS installer) and Linux x86_64 (AppImage). The macOS job was removed to match the documented release policy and to keep the run free of unschedulable/erroneous targets.

### Fixed
- **Keyboard Shortcuts window crash (access violation in Qt6Widgets):** `AppShortcuts::makeEntry(QShortcut*)` called `QShortcut::parentWidget()`, which in Qt6 is a `static_cast<QWidget*>(parent())` — for application-level `QShortcut`s parented to `QCoreApplication` (the per-control value shortcuts) it produced a bogus `QWidget*` and `windowTitle()` crashed on open. The scan now resolves the owner via `qobject_cast<QWidget*>(parent())`, and control-value shortcuts are marked (`lmms.controlShortcut` property) and excluded from the application-shortcut scan entirely — they no longer appear as editable "shortcut" rows nor can they be clobbered by app-shortcut overrides.
- **Control shortcuts not firing (colliding target ids):** Target ids are path-based (`Parent[...]/ClassName[...]`), and the sibling index was computed with `findChildren<QWidget*>(className)`, which matches **objectName**, not the class name. Every unnamed sibling therefore got index `-1`, so all knobs of one effect, all mixer faders, etc. produced identical ids: the target registry kept overwriting itself and the `QShortcut` fired into a stale/wrong entry. `targetIdFor()` now counts real same-class siblings in the parent's direct children, and the shortcut manager re-registers every control on `Show`/`ParentChange` through an app-wide event filter. `triggerId()`/`widgetForId()` fall back to re-resolving the stored id against the live widget tree, and legacy `[-1]` ids are matched index-insensitively (preferring the binding's control label) and migrated to the live id on first use, so existing bindings start working without being re-entered. Saving from a control's context menu now goes through the live widget (`setBinding()`), and `registerTarget()` drops stale ids pointing at the same widget.
- **Keyboard Shortcuts window listing orphaned control rows:** `ShortcutsDialog::rebuildControlList()` merges every stored binding onto the live target id resolved for it, instead of listing the stored (possibly stale) id next to the live one.
- **Controller connection modulation reset on reopen (real root cause):** The dialog constructor writes each modulation model while `liveUpdate` pushes the *other* still-default models into the existing connection, wiping the stored amount/phase/speed/base/invert before the "original" snapshot was taken. Construction is now guarded by `m_initializing` (all live-apply during prefill is suppressed), the original connection state is snapshotted **before** any widget write, the modulation models are prefilled from the connection, and the controller is selected exactly once afterwards (the duplicated selection block was removed). The modulation enable flag is also applied from the dialog on OK for both new and updated connections.
- **Default channel FX crash:** The "Chan FX…" picker listed sub-plugin effects (VST/LV2/Carla-style plugins) whose `lmms_plugin_main` hook requires a `SubPluginFeatures::Key`; `Mixer::createChannel()` passed `nullptr`, crashing on instantiation. The picker once again only offers standalone effects, and `createChannel()` defensively skips any saved name that still resolves to a sub-plugin plugin. (Supersedes the earlier v15.4 attempt to allow sub-plugin effects — they cannot be instantiated without a key.)
- **Controller connection modulation reset on reopen:** The dialog constructor now loads the modulation models **before** setting the user controller index, preventing the `userSelected()` live-apply from overwriting with defaults. (v15.3 bug)
- **Limiter persistence verification:** The save/load code paths are correct (`masterlimitdb`/`masterlimitsoft` head attributes). If values still don't persist, the issue may be in the UI spinbox connection to the AudioEngine setters.

### Docs
- **README overhaul:** Rewrote the feature summary to cover every milestone from v1 through v15.3 in detail (previously stopped at v7), updated build/deploy instructions to `deploy-v15.3.ps1`, and added a Releases section pointing at the tag-driven GitHub Actions pipeline.

---

## [v15.3.0] - Unreleased

> Project-file persistence for the master limiter, a real on/off switch for per-target modulation, infinite-drag for every knob and fader, mixer QoL (stereo matrix shortcut, default channel effects, master scope), and usable collapsed track groups.

### Added
- **Master limiter saved in projects:** The LIMIT/SOFT values are now stored in the project file (`masterlimitdb`/`masterlimitsoft` head attributes) and restored on load — they also apply to WAV export since rendering shares `renderStageMix`. Projects saved before v15.3 load with the transparent defaults (0 dB, hard clip), so old files sound exactly as before.
- **Modulation enable switch:** The LED on the MODULATION section of the controller-link dialog is now functional — it toggles whether the per-target shaping (amount/phase/speed/base/invert) is applied, live, and persists in the project file (`mod_enabled`). Shaping values are kept while disabled.
- **Infinite-drag everywhere:** Knobs (`FloatModelEditorBase`) and mixer faders now wrap the cursor across monitor top/bottom edges while dragging, same as the LCD spin boxes — no control ever "hits the wall".
- **Stereo Matrix shortcut:** Every mixer channel strip has an "SM" button (next to EQ) that inserts or opens the stereo matrix effect; also in the channel context menu.
- **Default channel effects:** Mixer window top bar has a "Chan FX…" button — pick up to 4 effects that are automatically inserted into every newly created mixer channel (master channel, project load and channel duplication unaffected). Stored in `lmms.conf` (`mixer/defaultfx`).
- **Master oscilloscope in the mixer:** A "SCOPE" toggle in the mixer top bar shows a master-output oscilloscope spanning the mixer width; the state persists in `lmms.conf` (`mixer/showscope`).
- **Collapsed group indicator + expand:** The visible header strip of a collapsed track group now shows `▸ GroupName (N)` on its label, and the track operations menu offers "Expand group"/"Collapse group"/"Rename group" on any grouped track — no multi-selection needed anymore.

### Fixed
- **"Edit connection" still dropped modulation:** the dialog now also round-trips the modulation enable flag, and re-selecting the same controller can no longer touch any stored shaping.

---

## [v15.2.0] - Unreleased

> Fixes and a master-bus limiter: connection editing no longer drops modulation settings, element textures actually render, and the master output can soft/hard-clip above a threshold.

### Added
- **Master output limiter:** Two new toolbar fields next to the master volume — **LIMIT** (threshold in dBFS, -24…0) and **SOFT** (0–100%). Peaks above the threshold are processed in `AudioEngine::renderStageMix`: softness 0 = hard clip at the threshold, higher values blend toward a smooth tanh saturation that approaches 0 dBFS asymptotically. Persisted in `lmms.conf` (`audioengine/masterlimitdb`, `audioengine/masterlimitsoft`); defaults are transparent (0 dB threshold, hard clip — same as the previous device-side clip).

### Fixed
- **"Edit connection" kept dropping modulation:** Reopening the controller-link dialog on an already-connected knob fired the live-apply path with uninitialized modulation models, overwriting the stored shaping with defaults. Re-selecting the same controller now leaves the connection's modulation untouched.
- **Element style textures not rendering:** Qt style sheets do not resolve `file:///` URLs in `url()`; the generated tile path is now emitted as a plain absolute path with forward slashes, and `background-repeat: repeat` tiles it across the targeted widgets.

---

## [v15.1.0] - Unreleased

> UX and theming batch: random splash screens, wallpaper alignment modes, per-element styles with transparency and generated textures, Delete-key effect removal, and OK-less controller linking.

### Added
- **Random splash screens:** Nine "Lmms Folklorion" photos ship in `data/splashes/` and one is picked at random on every startup, replacing the static LMMS logo splash (falls back to the logo if the folder is empty).
- **Wallpaper alignment modes:** The theme wallpaper can now be set to **Stretch**, **Fit** (aspect-preserved, centered), **Tile**, or **Center** via a new "Align" combo in the Theme & Appearance dialog. The mode is stored in theme presets and project files (`bgalign` attribute).
- **Element Styles (per-element transparency + textures):** The Theme & Appearance dialog has a new "Element Styles" section for **Panels/toolbars/menus**, **Input fields**, and **Headers/group boxes**. Each opens an editor with an element color picker (alpha channel enabled), a mini texture generator (Noise / Gradient / Checker / Stripes, two colors, opacity slider, live preview), and per-element override persistence in theme presets and project files.
- **Delete key removes effects:** The Delete key now removes the selected effect in the effect rack, matching the existing Ctrl+C / Ctrl+V clipboard support; also added to the context menu.
- **Controller linking without OK:** Picking a user controller (e.g. an LFO) in the "Link to controller" dialog now applies the connection immediately — audible while the dialog stays open for modulation tweaks. Cancel restores the previous connection state.

### Fixed
- **Release workflow portable ZIP:** The Windows packaging step wrote `LMMS-Orion-v8-win64-portable.zip` but uploaded `LMMS-Orion-v7-win64-portable.zip`, so the portable ZIP never reached releases. Both now use `LMMS-Orion-win64-portable.zip`.
- **Theme wallpaper on installed builds:** The wallpaper picker path is unchanged, but this build aligns the code path used by both portable and installed layouts (theme presets store absolute wallpaper paths; the workspace brush is now rendered per alignment mode on both).

---

## [v15.0.0] - Unreleased

> Per-target modulation shaping: one controller (e.g. an LFO) can now drive many knobs/sliders, each with its own amount, phase offset, speed multiplier and inversion — Ableton/Bitwig-style modulation routing.

### Added
- **MODULATION section in the controller-link dialog:** Right-clicking any automatable knob/slider/fader and choosing "Link to controller" now shows a MODULATION group with four knobs and a checkbox: **AMNT** (0–400%, deviation scaled around the mid value; 100% = previous behavior), **PHS** (0–360° waveform offset), **SPD** (0.01–16× rate multiplier), **BASE** (-1…+1 range offset that shifts the whole modulated range up or down, like the LFO's own base control but per target) and **Invert** (flips modulation direction). Phase and Speed are enabled only for periodic controllers (LFO); they stay disabled for MIDI/event sources. Amount, Base and Invert work for every controller type. All changes apply live while the dialog is open.
- **Per-target LFO evolution:** For LFO controllers with non-default phase/speed, each connection evaluates the waveform at its own phase — derived from song position for synced LFOs (seek/playback-position jumps stay sample-accurate) or accumulated locally for free-running LFOs. This lets a single LFO move e.g. one pan left while another pan moves right at half strength and a different rate.
- **Serialization:** The shaping parameters persist in project files as `mod_amount`/`mod_phase`/`mod_speed`/`mod_invert` attributes on each `<connection>` element; old projects without them load with defaults (100%, 0°, 1×, off).

### Notes
- Default settings (100% / 0° / 1× / off) are bit-identical to previous behavior — existing projects sound unchanged.
- The LFO's own AMOUNT parameter may itself be automated; per-connection evaluation uses its scalar value in that case.
- CPU cost is negligible: shaping is one multiply-add per sample per connection; per-connection LFO evaluation adds one oscillator sample per sample per shaped target.
- The SWH LADSPA pack (DC Offset Remover and ~70 other effects) cannot be built locally (missing perl XML modules) — release packages ship the prebuilt DLLs synced from the official portable bundle via the deploy script.

---

## [v10.0.0] - Unreleased

> Continuation of the v9 development line. Focus: comprehensive undo coverage, gesture-based automation recording, global swing, and new piano-roll note transforms.

### Added
- **Global knob scroll/drag sensitivity ("SENS"):** New SENS LCD spinbox in the main toolbar next to TEMPO/TIME SIG/SWING, with ×2 / ÷2 buttons for coarse steps. Value range 0.05–20 (default 1.0 = previous feel), persisted as `ui/knobscrollsensitivity` in the LMMS config. Applies to every float knob/dial in the app — including the Controller Rack LFO and the instrument ADSR-side LFO — plus the fractional part of LCD spinboxes (TEMPO decimals, SWING, SENS itself); the integer part of spinboxes is unaffected.
- **Finer knob precision everywhere:** `FloatModelEditorBase` improvements shared by all knobs (Controller Rack LFO `LfoControllerDialog` and instrument `EnvelopeAndLfoView` included):
  - Double-click value entry now offers `digitCount + 2` decimals (clamped 4–8) instead of `max(4, digitCount)`, so fine-step models accept e.g. 0.12345.
  - Mouse-wheel adjustment now moves continuously in value space instead of whole model steps — combined with the SENS multiplier and the existing Shift/Ctrl/Alt modifiers (now combinable, Alt > Ctrl > Shift priority), sub-step wheel adjustments are possible.
  - Drag adjustment quantizes to `step / 16` instead of `step`, so dragging can reach sub-step values on fine models (LFO amount, phase, ADSR times).
  - The floating value text now shows up to `digitCount + 1` decimals (max 6) with trailing zeros trimmed, so sub-step values are actually visible.

### Added
- **Plugin lazy-loading with on-disk metadata cache:** `PluginFactory::discoverPlugins()` no longer loads every plugin DLL at startup. On the first run it performs a full discovery, harvests each plugin's descriptor metadata (name, display name, description, author, type, supported file types, and every sub-plugin key with its attributes) into `plugin-cache.json` under the LMMS working directory, and extracts each plugin's logo pixmap to `plugin-logos/*.png` (plugin artwork lives inside the DLL's Qt resources and is unavailable while the library is unloaded). On subsequent starts the cached metadata populates the plugin browser, effect picker, file-association map and tool menu with **zero DLL loads** — a plugin library is only `QLibrary::load()`ed on demand when `pluginInfo()` is asked for it (instrument/effect instantiation, project load, file import, or previewing an effect in the "Add effect" dialog). Measured on Windows: idle startup dropped from ~75 plugin DLLs to ~5 (only Tool-type plugins that are instantiated at startup anyway, plus whatever the restored project uses). `PluginInfo::isNull()` now means "no such plugin" rather than "library not loaded"; `hasPlugin()` added for existence checks that must not trigger a load.

### Fixed
- **Swing ate short notes:** swung notes kept their absolute unswung `endPos`, so the playable duration became `length - swingDelay` — notes shorter than the delay (e.g. 32nd notes at high swing) got a negative frame count and went silent. Grid triggers now preserve the note's written length from the delayed onset; only mid-note catch-up triggers use the remaining tail.

### Added
- **Per-Track Swing:** Every instrument track now has its own swing control in the instrument track window ("SWING" LCD spinbox next to POLY). Range -1…100 with 0.1 resolution — scroll wheel, drag, or double-click editing all work. `-1` (shown as `-01.0`) inherits the global song swing; any other value overrides it for that track only. Persisted as the `trackswing` attribute in project files/presets and journaled like every other track model, so it is undoable and automatable.
- **ModularSynth instrument (new plugin):** A native sound-design instrument with **unlimited oscillators** (up to 64, add/remove in the resizable GUI). Each oscillator has: on/off, waveform (sine/saw/square/triangle/noise — saw & square are polyBLEP band-limited), **frequency in Hz with no practical upper limit** (±1,000,000 Hz, double-precision phase, exact values typable via double-click), amplitude (0–4, headroom allowed), stereo pan, and **FM routing** — any oscillator can frequency-modulate any other by a precise Hz depth (one-sample-delayed modulator output keeps feedback-free cycles stable). Master section: volume, pan, and a full **ADSR envelope** (attack/decay/release in ms, sustain level — all live/automatable). Every parameter is a journallable model, so knobs/spinboxes work with undo, controller links, and the new gesture-based automation recording. Oscillator count, all parameters, and FM routing persist in project files. DSP caches all oscillator parameters once per audio period (no per-sample model lookups) and skips the render loop entirely for silent patches — cheap even with 64 oscillators.
- **Global Swing:** New "SWING" spinbox in the main toolbar (next to TEMPO/TIME SIG), backed by `Song::m_swingModel` (0–100%, persisted as the `swing` attribute in project files, reset with the song). During playback, notes falling on the off-16ths of each beat are delayed by up to half a 16th step — ~67% approximates a triplet/shuffle feel. Applies to both Song and Pattern playback in `InstrumentTrack::processNextBuffer()`.
- **Piano-Roll Note Transforms:** The note-tools toolbar gains three new actions operating on the current selection (or all notes when nothing is selected): **Duplicate Notes** (clones the selection tiled seamlessly after itself), **Double Note Lengths (x2)**, and **Halve Note Lengths (/2)** — implemented as `MidiClip::duplicateNotes()` / `MidiClip::scaleNoteLengths()`.
- **Gesture-Based Automation Recording:** `PatternStore::handleLiveAutomation()` now only records while the automatable model reports `isBeingManipulated()` — i.e. strictly during an active knob/slider drag. Programmatic value changes, armed-but-idle states, and post-release changes no longer write automation nodes or spawn empty automation clips. Step count still grows dynamically to fit recorded nodes.

### Changed
- **Idle CPU: 60 fps GUI update storm gated on playback:** `MainWindow`'s update timer fired `periodicUpdate()` 60 times per second unconditionally, repainting mixer meters, track activity indicators, oscilloscopes and the time display even when the transport was stopped. The emit now happens only while `Song::isPlaying()` (which also covers pattern-editor preview playback); while stopped it degrades to a ~2 Hz tick so cheap state checks (e.g. corrupt-audio indicators) still refresh. `Controller::updateGuiControllers()` is unaffected — it already early-outs via its atomic dirty flag.
- **Startup: plugin DLLs load once, not twice:** `PluginFactory::discoverPlugins()` no longer runs the legacy ZynAddSubFxCore dependency pre-pass that loaded (and unloaded) every plugin DLL before the real load — every plugin's `DllMain` and static initializers ran twice per startup. With Zyn excluded from Orion builds the pre-pass was pure waste; Windows resolves plugin dependencies from the plugins directory automatically.
- **Audio callback denormal protection:** `AudioEngine::renderNextBuffer()` now calls `disableDenormals()` on the device callback thread. Worker threads already flushed denormals (FTZ/DAZ), but the callback thread runs the final mix itself — silent patches and long decaying tails could previously trigger denormal slowdowns there.
- **Release CI:** `.github/workflows/release.yml` now passes an explicit `PLUGIN_LIST` to all three platform builds (Windows/Linux/macOS), excluding Carla*, Vestige and ZynAddSubFX so CI artifacts match the portable-package contents. Default release tag bumped to `v10.0.0`.
- **Undo/Redo — batch randomizations are now single-step:** `AutomatableModel::setValue()` pushes a journal checkpoint per parameter, so mass randomizations previously flooded the undo stack with hundreds of per-parameter entries (effectively breaking undo). `InstrumentTrack::randomizeParameters()` and `EffectRackView::randomizeEffects()` now suppress per-model journalling during the batch: the instrument randomize takes one track checkpoint (plus a separate `EffectChain` checkpoint, since its FX params live on the mixer channel outside the track state), and the rack randomize keeps its single chain checkpoint — each randomization is now exactly one undo step. The instrument randomize's nested FX-chain parameter randomization is covered by the extra chain checkpoint.
- **Theme "Randomize all colors" performance:** each `ThemeManager::setThemeColor()` call rebuilt the entire application stylesheet (`qApp->setStyleSheet`) and re-polished every widget — 15 full restyles per click. New `ThemeManager::setThemeColors()` batch API assigns all fields first and applies the theme exactly once; the dialog's "Randomize all colors" button uses it. Shared `assignThemeField`/`assignAccentFields` helpers keep single-color behavior (including accent derivation) identical.
- **Undo/Redo — Effect Rack coverage:** `EffectChain` is now a `JournallingObject` (its `saveSettings`/`loadSettings` already round-trip the full chain), so the whole FX rack state is journaled. `EffectRackView` calls `addJournalCheckPoint()` before every structural mutation: add/paste/load effect group, delete plugin, move up/down, randomize rack, clear all effects, and programmatic inserts (`addEffectByName`, e.g. mixer EQ quick-insert). FX deletions, rack randomization, and reordering are now undoable.
- **Undo/Redo — Clip transforms:** `MidiClip::duplicateContent()` ("Double content") and `MidiClip::scaleContent()` ("Halve content", percentage scaling) now take a journal checkpoint, making clip duplication and percentage transforms undoable.
- **Vestige knob automation fix:** `ManageVestigeInstrumentView`'s destructor no longer deletes the instrument-owned `knobFModel` array/elements (nor the Qt-child knobs it did not own). Previously, closing the plugin control window destroyed the automation backing models — breaking knob automation and risking a double-free when the instrument was destroyed. Vestige's per-parameter `FloatModel`s are `JournallingObject`s, so all synth knobs are now reliably automatable (drag = gesture recording, links persist in project files).

### Removed
- **ZynAddSubFX presets:** Deleted `data/presets/ZynAddSubFX` (962 `.xiz`/`.xpf` preset files) from the repository. The plugin binary was already excluded from portable packages (`zynaddsubfx.dll`, `RemoteZynAddSubFx.exe`) due to randomizer crashes; its preset library is now gone as well.
- **Vestige + Carla excluded from packages:** `vestige.dll`, `carlabase.dll`, `carlarack.dll`, `carlapatchbay.dll`, and `libcarla_native-plugin.dll` are removed from portable builds — Vestige is a VST2-only bridge and Carla proved unreliable on this target; the new native ModularSynth covers the sound-design use case without external plugin hosting.
- **Carla exclusion lifted (superseded):** `carlabase.dll`, `carlarack.dll`, `carlapatchbay.dll` were briefly re-included for VST3 hosting, then removed again in favor of ModularSynth.

---

## [v9.0.0] - Unreleased

> Development line branched from **v8-original** (`87949a18e`). Implements guide section 9: configurable pattern-length cap, multi-track selection/groups, and the workspace minimap port.

### Added
- **Configurable Pattern Length Cap (guide 9.2):** The hard-coded 32-bar LCM clamp in `PatternStore::lengthOfPattern()` is now driven by the shared `patterns/lengthcap` config key (bars, fractional values allowed). Non-positive values mean "unlimited", internally bounded by a hard safety cap (~5.2e5 bars) so pathological clip-length combinations cannot exhaust memory. The LCM accumulator was widened to 64-bit so huge/unlimited combinations cannot overflow `tick_t` before the cap check. New "Pattern length limit..." toolbar action in the Pattern Editor opens a dialog with an Unlimited checkbox and a bars spinbox; applies to both Pattern and Song Editor, and forces clip-view repaints on change.
- **64-bit-safe pattern strip rendering:** `PatternClipView::paintEvent()` now computes `pixelsPerPattern` in `qint64` and draws notes directly per visible repetition when the pattern strip would exceed 65536 px, preventing allocation failures and integer overflow for very long patterns.
- **Multi-Track Selection (guide 9.1):** Click a track head to select it, drag vertically across track heads for rubber-band range selection, Ctrl+click toggles tracks, Shift+click range-selects from the anchor (a drag still performs the legacy track-height resize). Works in both Song and Pattern Editors via the shared `TrackView`/`TrackContainerView` code. Selection is shown with a translucent accent overlay and a colored left bar; Escape clears it.
- **Batch Track Operations:** The track operations (grip) menu gains a "N tracks selected" submenu when multiple tracks are selected: clone/remove/clear selected tracks, move up/down, mute/unmute/solo, and set a shared track color.
- **Track Groups (guide 9.1):** Selected tracks can be grouped (with optional name), added to an existing group, ungrouped, renamed, and collapsed/expanded. Group membership (`trackgroup`/`trackgroupname` attributes) persists in project files and presets. Grouped tracks show a stable per-group tint; collapsing keeps the first member visible as the group header.
- **Per-Project Pattern Length Cap:** The pattern length limit is now stored inside the project file (`patternlengthcap` attribute in the patternstore state), so each project remembers the cap it was saved with; projects without the attribute fall back to the global config value.
- **Theme Color Randomizer:** The Theme & Appearance dialog now has a small "R" button next to every color target (the four main pickers and all extended keyed colors) that assigns a random color to just that target, plus a "Randomize all colors" button that randomizes every theme color at once.
- **Workspace Radar & Minimap + Workspace Zoom (guide 9.3):** Ported from the v8 `master` line (commit `1c5935b0e`). New "Workspace Radar & Minimap" window (Ctrl+9 / toolbar button) renders a live minimap of all MDI subwindows with click-drag panning and theme-aware colors. The workspace MDI area additionally supports Ctrl+wheel zoom (40%–250%, zoom-to-cursor) and double-click reset to 100%. The minimap window itself is pinned — it no longer moves with workspace panning, zooming, or radar navigation.

### Build & Packaging
- **`build-local.ps1`:** Added `-DWANT_SWH=OFF` to the CMake configure flags (the swh LADSPA pack cannot build on this machine — its Perl `List::MoreUtils`/`XML::Parser` modules are unavailable), matching the existing local build configuration.

---

## [v8.0.0-original] - 2026-11-27

> Continuation line branched from **v7.0.0** (`02626bedb`) plus the safe GUI-only theme commits (`8f248f074`, `4f3c18286`). The unstable v8 engine experiments (minimap, polyphony rework, arp DSP, cent detune) are intentionally excluded.

### Added
- **Per-Channel Mixer Panning (`MixerChannel::m_panModel`):** Every mixer channel (including Master) now has an automatable pan control (-100..+100, center-detented). Implemented as a post-fader gain stage in `MixerChannel::doProcessing()` with sample-exact `ValueBuffer` support for smooth automation, full project save/load (`<pan>` attribute), channel duplication support, and a dedicated `Pan` knob rendered next to the channel fader in `MixerChannelView`.
- **One-Click Parametric EQ on Mixer Channels:** New `EQ` button on every mixer channel strip and a `Parametric EQ...` context-menu entry. Inserts (or re-opens) the native 8-band parametric `eq` effect directly into that channel's FX chain via the new `EffectRackView::addEffectByName()` / `editEffectControls()` / `findEffectByPluginName()` helpers. All EQ parameters are `FloatModel`-based and fully automatable through the standard automation-track drag & drop workflow.
- **Extended Precise Theme Color Customization:** The Theme & Appearance dialog now exposes 11 additional precise color targets in a scrollable section — Accent Hover, Text on Accent, General Text, Grid Lines, Beat Lines, Bar Lines, Note, Selection, Input Fields, Sliders & Scrollbars, and Headers & Group Boxes — on top of the existing Accent/Base/Border/Window pickers.
- **New Theme Palette Fields (`fieldColor`, `sliderColor`, `headerColor`):** `ThemePreset` gained three new colors driving generated QSS for input fields (line edits, spin boxes, combo boxes with accent focus borders), sliders/scrollbars (themed troughs + accent handles), and headers (group boxes, dock titles, tooltips). All five factory presets ship tuned values; missing values in older `.lmms-theme` presets and `<projecttheme>` XML blocks are auto-derived from the base color for backward compatibility.
- **Global Text & Widget QSS Coverage:** The dynamic theme stylesheet now recolors general foreground text (`QLabel`, `QCheckBox`, `QGroupBox`, item views), input fields, scrollbars, sliders, group boxes, dock titles and tooltips — so custom themes visibly propagate across the whole interface instead of only a handful of widgets.

### Build & Packaging
- **`deploy-v8.ps1`:** New portable deployment script producing `C:\Users\ahsoka\Downloads\LMMS-Orion-v8-original` plus a compressed `LMMS-Orion-v8-original.zip` archive.
- **`WANT_SWH=OFF` build configuration:** The optional swh LADSPA pack stays disabled (it was never built on this machine — its Perl `List::MoreUtils`/`XML::Parser` modules are unavailable); this matches all previous local builds.
- **`build-only.ps1`:** Lightweight incremental ninja wrapper reserving 3-4 CPU cores (`ProcessorCount - 4`).

---

## [v7.0.0] - 2026-11-23

### Added
- **Multi-Platform Automated Cloud Release Pipeline (`.github/workflows/release.yml`):** Added a GitHub Actions release automation workflow capable of building and publishing complete release assets for Windows (x64 Portable ZIP & NSIS Installer), Linux (Ubuntu 24.04 AppImage), and macOS (Apple Silicon / Universal DMG) in the cloud with zero host CPU load. Supports one-click manual triggers (`workflow_dispatch`) and automated publishing upon tag pushes (`v*`), attaching all platform binaries directly to GitHub Releases with auto-generated release notes.
- **Dynamic Theme, Appearance & Color Palette Customization (`ThemeManager` & `ThemeDialog`):** Introduced a zero-overhead, 100% native Qt styling and theme management engine.
  - **Dedicated Theme Dialog:** Accessible via the main toolbar (colorize palette icon, Ctrl+8) and `Edit -> Theme & Appearance...`. Allows live color customization of Accent (LEDs, active buttons, knobs, selections), Base Panel (toolbars, docks, sidebar, menus), Window Borders & Frames, and Workspace background.
  - **Comprehensive Subwindow & Frame Theming (`lmms--gui--SubWindow`):** Eliminated hardcoded legacy gray subwindow styling. Window borders (1px outline), active titlebar gradients (accent-tinted), inactive titlebars (harmonious base palette), and window labels dynamically match the chosen theme or user's custom border color.
  - **Global Interface Styling:** Dynamically recolors `SideBar`, `QMenuBar`, `QMenu`, `QStatusBar`, `QDockWidget`, `TrackLabelButton`, and `MixerChannelView` according to base and accent theme parameters.
  - **5 Factory Presets:** Built-in curated palettes (*Orion Obsidian Gold*, *Cyber Neon Cyan*, *Studio Dark Lime*, *Solarized Amber*, and *Classic LMMS*) with instant live switching without restart, plus user preset saving and loading (`.lmms-theme` JSON files).
  - **Workspace Wallpaper Management:** Supports custom background images (`.png`, `.jpg`, `.svg`) with automatic brush painting on the QMdiArea canvas, browse and clear actions.
  - **Project-Specific Theme Persistence (`<projecttheme>` XML):** Projects can save their chosen colors, preset name, border color, and wallpaper directly into `.mmp` / `.mmpz` files, restoring the project's unique visual identity on load.
  - **Global Override Protection:** Added *"Apply project-specific themes on load"* toggle in both `Settings (Display)` and the `Theme & Appearance` dialog. When unchecked, user's global theme remains strictly enforced across all opened projects. Reset-to-default ensures new projects (`Ctrl+N`) clean back to global user preferences.
- **CI / Submodule Checkout & Build Fixes:**
  - **Upstream Submodule Reference Alignment (`plugins/ZynAddSubFx/zynaddsubfx`):** Restored submodule git pointer to upstream commit `66a42ef`, preventing GitHub Actions runner checkout failures (`fatal: upload-pack: not our ref`).
  - **Automated CMake DSP Patching:** Integrated automatic configure-time patching for `SVFilter.cpp` directly in `plugins/ZynAddSubFx/CMakeLists.txt` to guarantee null pointer crash prevention across all platforms without dirtying upstream submodule commits.
  - **Fixed GitHub Actions Checkout Actions:** Restored `actions/checkout@v7` typo back to valid `actions/checkout@v4` in `build.yml`.
- **Upstream Stability & UI Acceleration Integrations:**
  - **Vestige, Carla & VstEffect Subwindow Double-Deletion Protection (`5ba6744e5`):** Removed redundant `setAttribute(Qt::WA_DeleteOnClose)` and `close()` calls immediately before explicit deletion of `m_subWindow` in `Vestige.cpp`, `Carla.cpp`, and `VstEffectControls.cpp`, eliminating heap double-free crashes when closing VST, Vestige, and Carla plugin windows.
  - **AudioFileProcessor Empty Sample Buffer Protection (`16dcfe966`):** Hardened `AudioFileProcessorWaveView::updateGraph()` with empty and null buffer guards (`!m_sample || !m_sample->buffer() || m_sample->sampleSize() <= 0`), preventing buffer overrun and null pointer crashes when opening or viewing empty audio files.
  - **Song Editor Beat Preview Batch Drawing Acceleration (`39c5654ab`):** Optimized `PatternClipView::paintEvent()` by drawing pattern notes into a transparent batching pixmap (`midiPatternPixmap`) once and rendering repeated pattern clips with `p.drawTiledPixmap()`. Eliminates heavy per-note fill loop overhead and substantially smooths timeline scrolling across large multi-track projects.
- **ZynAddSubFX SVFilter Null Pointer Dereference Fix (0xc0000005 Crash at 0x16c79):** Hardened `SVFilter` constructor, `settype()`, and `singlefilterout()` in `plugins/ZynAddSubFx/zynaddsubfx/src/DSP/SVFilter.cpp` against out-of-range filter types (`type > 3`). Clamped filter type strictly to `[0, 3]` and added a safe fallback (`out = &x.low`) in the `switch (type)` default branch. Prevents fatal access violations when loading analog/special filter presets or when randomizing musical parameters.
- **SlicerT GUI Signal-Slot Type Mismatch & 0x0 Crash Fix:** Fixed invalid member function pointer casts in `SlicerTView.cpp` where `QPushButton` instances (`m_midiExportButton`, `m_resetButton`) were bound to `&PixmapButton::clicked`. Connected to `&QPushButton::clicked`, eliminating the invalid vtable jump to `0x0000000000000000`.
- **SlicerT Audio-to-GUI Thread Decoupling & Paint Safety:** Bound `SlicerT::isPlaying` to `SlicerTWaveform::isPlaying` using `Qt::QueuedConnection` to ensure waveform redraws and playhead updates execute exclusively on the main GUI thread event loop instead of running synchronously within the real-time audio engine rendering thread.
- **SlicerT & FileBrowser Null Pointer Lifetime Protection:** Added defensive pointer checks in `SlicerT::playNote()`, `deleteNotePluginData()` (`handle->m_pluginData = nullptr`), and `FileBrowserTreeWidget::openInSlicerT()`, preventing crashes when dragging or loading samples into uninitialized tracks.
- **Automation Editor Selection Tool & Precision Multi-Node Editing:** Added dedicated `Select` tool (`edit_select` icon, Shift+S), interactive rubber-band rectangle selection on canvas, golden glowing selection outlines around active nodes, and simultaneous multi-node mouse dragging in time (ticks) and level (clamped to parameter bounds). Holding Ctrl enables smooth unquantized movement, while releasing snaps to the quantization grid. Micro-stepping keyboard navigation: Shift/Ctrl + Arrow keys allow ultra-fine 1-tick temporal adjustment and 1% level adjustment.
- **Automation Editor Step/Length Controls & Content Multipliers:** Added `Length / Step controls` toolbar to Automation Editor featuring a high-precision `Steps:` numeric spinbox, `-1 Bar` (remove 16 steps), `+1 Bar` (add 16 steps), `x2` (Double Content - duplicate points offset by clip length), and `/2` (Halve Content).
- **Piano Roll Step Controls, Content Duplication & Resize Actions:** Added `Remove steps (-1 Bar)`, `Add steps (+1 Bar)`, `Double content (x2)`, and `Halve content (/2)` action buttons directly to the Piano Roll toolbar next to the step spinbox. Users can now double, halve, expand, or shrink pattern lengths and note content directly from within Piano Roll without having to navigate back to the Pattern Editor.
- **Thread Affinity & Cross-Thread GUI Creation Fix (ZynAddSubFX Crash Fix):** Resolved fatal `0xc0000005` access violation in `Qt6Core.dll` when loading or drag-and-dropping ZynAddSubFX or other instruments. Bound `InstrumentLoaderThread::finished` signals to receiver context (`this`) in `TrackContainerView::dropEvent` and `PluginBrowser::openInTrackContainer`, ensuring window and widget instantiation (`InstrumentTrackWindow`) executes strictly on the main GUI thread rather than executing as a direct connection on secondary worker threads. Added automatic thread reclamation via `deleteLater` to prevent thread leaks.
- **Null Pointer Model Guards in InstrumentTrackWindow & ZynAddSubFxView:** Guarded model binding across `m_muteBtn`, `m_soloBtn`, `m_noteStackingView`, `m_arpeggioView`, `m_effectView`, `m_tuningView`, and `ZynAddSubFxView::modelChanged()`, preventing offset pointer dereferences on uninitialized tracks.
- **Native Windows SEH Hardware Crash Interceptor:** Integrated a top-level Win32 structured exception filter (`SetUnhandledExceptionFilter`) with a native modal message dialog (`MessageBoxW`) in `src/core/main.cpp`. Any unexpected CPU-level exception (e.g. faulty 3rd-party VSTs or driver faults) now displays a clear diagnostic alert with the faulting instruction address and hex exception code instead of silently terminating the application.
- **Fail-Safe Pointer Protection in NotePlayHandle (0xc0000005 Access Violation Fix):** Added comprehensive `nullptr` guards for `instrumentTrack()` across `NotePlayHandle::framesLeft()`, `setVolume()`, `midiKey()`, `play()`, `noteOff()`, `actualReleaseFramesToDo()`, and destructor. Prevents null-pointer dereferences when orphaned, preview, or released notes are polled by the audio engine play handle cycle.
- **Hardware Zero-Division Protection in Arpeggiator & Chord Stacking (0xc0000094 Fix):** Hardened `InstrumentFunctionArpeggio::processNote()` and `InstrumentFunctionNoteStacking::processNote()` against zero-divisor faults. Enforced minimum bounds (`repeats = std::max(1, ...)`, `range = std::max(1, ...)`, `arp_frames > 0`, `cycleRange = std::max(1, range / repeats)`), clamped down-direction index calculation (`std::max(1, range - 1)`), and added chord index validation with empty play handle fallbacks.
- **Multi-Node Automation Selection & Sideways Dragging:** Added rubberband box selection (Shift+drag on canvas or dedicated `Select` tool via Shift+S), Shift-click toggle selection, `Ctrl+A` select-all, `Delete`/`Backspace` node removal, and multi-node simultaneous dragging horizontally in time (with quantization snap) and vertically in value.
- **Infinite Drag Screen-Wrapping for BPM & Time Signature:** Added monitor edge cursor wrapping (`QGuiApplication::screenAt` + `QCursor::setPos` in `LcdFloatSpinBox` and `LcdSpinBox`), allowing users to smoothly adjust BPM or Time Signature continuously upwards or downwards without getting stuck at the top or bottom monitor edges.
- **Automation Decimal Range Clamping & High-Resolution Ruler Fix:** Replaced `roundf` level clamping with `std::clamp` in `AutomationEditor::getLevel` and `updateTopBottomLevels`, resolving the bug where parameters with non-integer upper limits (such as LB302 VCF Resonance = 1.25 and Cutoff = 1.5) were artificially capped at 1.0. Added fractional subdivisions to the Y ruler so values like 0.0, 0.31, 0.63, 0.94, 1.25 are clearly visible and drawn accurately.
- **Real-Time Playhead Tracking in Automation Editor:** Integrated `PositionLine` tracking synchronized with Song, Pattern, and AutomationClip playback modes, accompanied by a dynamic glowing playhead dot moving live along the automation curve.
- **Controller Rack Preset Management ("LFO Presets"):** Added Save Preset, Load Preset, and Presets quick menu to Controller Rack View. Presets are saved and loaded from `<UserDir>/presets/LFO Presets` with support for appending or replacing controllers and direct folder opening.
- **60 FPS GUI Modulation Throttling & Audio Thread Decoupling:** Decoupled the real-time audio thread from flooding Qt's main event queue. `Controller::triggerFrameCounter()` now marks dirty state via an atomic flag (`s_guiUpdateNeeded`), while `MainWindow::timerEvent` dispatches `Controller::updateGuiControllers()` at a steady 60 FPS directly within the main GUI thread. Eliminates thousands of cross-thread `QMetaCallEvent` allocations per second and eradicates interface lag and mouse stutter during active LFO, automation, and controller modulations.
- **Thread-Safe Period Tracking & Pointer Lifecycle Safety:** Converted `Controller::s_periods` to `std::atomic<long>` to eradicate audio-to-GUI data races. Hardened `Controller::updateGuiControllers()` with vector snapshot iteration, fail-safe pointer checks, and container membership validation to prevent iterator invalidation or use-after-free when controllers are dynamically created or destroyed during signal dispatch.
- **Knob Drawing Buffer Reuse & Bounds-Safe Resizing:** Optimized `Knob::drawKnob()` to reuse existing `QImage` backing buffer (`m_cache`) across frames rather than allocating a heap-backed `QImage` on every single repaint. Enforced `m_cache.size() == size()` cache validation to ensure proper crisp redraws on widget resize and high-DPI scaling, with early empty-size guards.
- **Hidden Widget Update Optimization:** Enhanced `FloatModelEditorBase::friendlyUpdate()` to skip string formatting, floating text updates, and update requests for invisible/closed widgets (`!isVisible()`), drastically reducing GUI overhead on large projects with dozens of background tracks.
- **Dynamic Controller Linking & Stopped-State Responsiveness:** Added `Controller::requestGuiUpdate()` hooks on `ControllerConnection::setController()` and `LfoController` parameter updates, ensuring knobs immediately update their visual state upon connection or parameter adjustment even when playback is stopped.
- **Smooth 60 FPS Knob Motion:** Cleaned obsolete modulo-1024 audio frame skips in `FloatModelEditorBase::friendlyUpdate()`, ensuring silky-smooth 60 FPS knob animation synchronized with display refresh rates without skipping or jumping.
- **Dedicated Isolated Deployment Pipeline (`deploy-v7.ps1`):** Automated deployment into versioned destination folder (`LMMS-Orion-v7`) to prevent Windows OS file lock conflicts (`EBUSY` / `UnauthorizedAccessException`) with existing running instances. Automatically prunes intermediate compiler artifacts (`.pdb`, `.obj`, `.ilk`, `CMakeFiles`), reducing overall package footprint from 1.2 GB down to ~150 MB.

### Planned & In-Progress
- **AVX2 SIMD Mixing & Dynamic Polyphony:** High-performance real-time mixing pipeline with AVX2 SIMD vectorization, runtime CPUID detection, and SSE fallback.
- **Voice Stealing Engine:** Intelligent audible voice-stealing preventing release freezes and CPU overload on high-polyphony tracks.

---

## [v6.0.0] - 2026-11-22

### Added
- **Instant Ctrl+Z Undo for Parameter Randomization:** Introduced `Song::saveUndoState` / `addJournalCheckPoint` before parameter randomization in `InstrumentTrack::randomizeParameters`, allowing immediate non-destructive revert via `Ctrl+Z` (`b453891a2`).
- **Acoustic Audio Ceiling Protection:** Enforced safe 70% Q resonance cap (`minVal + 0.70f * (maxVal - minVal)`) on filter resonance parameters (`resonance`, `filter q`, `res`, `q`) during randomization to protect ears and monitor speakers (`b453891a2`).
- **Dynamic MIDI Step Boundary Auto-Adaptation:** MidiClips automatically adapt their step count and bounding length to the actual extent of note data (`note->pos() + ticksPerStep`), shrinking back to `m_userSteps` on note deletion without clipping trailing steps (`cc3f4dfa7`).
- **Smart Musical Parameter Randomizer:** Independent and global randomization that protects pitch/detuning harmony, maintains mixer routing (`fxChannel`), preserves track MIDI group bonds, and strictly avoids muting tracks (`c14262c93`, `bedab042c`).
- **Configurable Random Synths Generator:** Dedicated "Random Synths..." dialog in Song Editor and Pattern Editor with configurable track count (1-32) and insert effect counts (0-10) per track (`d96ae621f`).
- **Persistent Dialog Memory:** Synced user count preferences with `ConfigManager` so randomizer configurations persist across application restarts (`e0da70cd0`).
- **Max Polyphony & Voice Stealing Controls:** Added `POLY` LCD spinbox on Instrument Track window with real-time dynamic voice stealing in `NotePlayHandle` (`ae9b196c6`).
- **ZynAddSubFX Randomization & Full Voice Stealing:** Fixed CPU release freeze and integrated deep synthesis parameter randomization for ZynAddSubFX (`abedcb577`).

### Fixed
- **Vibed Synth Identifer:** Corrected plugin identifier from `"vibed"` to `"vibedstrings"`, fixing empty synth track generation (`c24150620`).
- **Runtime Dependency Packaging:** Automatically copy vcpkg runtime DLLs (`zlib1.dll`, `fluidsynth.dll`) into deploy directories to ensure ZynAddSubFX and SoundFont player load reliably (`6b927abec`).
- **Effect Rack Memory Leak & Crash Prevention:** Cleaned effect racks using `fxChain()->clear()` instead of GUI-only `clearViews()` (`cc3f4dfa7`).
- **Build Concurrency CPU Guard:** Capped MSVC Ninja build parallelism to `[Math]::Max(1, $env:NUMBER_OF_PROCESSORS - 4)` to preserve OS smoothness (`ae34bb4da`).

---

## [v5.0.0] - 2026-11-15

### Added
- **Fine-Grained Zoom & Smooth Scrolling:** Extended Song Editor zoom range to 1–1000 px/bar (500 steps) and Piano Roll zoom to 24 steps (3.125% to 1600%) without jumping scroll coordinates (`aabf8149b`).
- **Fractional & Decimal Step Sequencing:** Step Sequencer support for 1, 2, 3, and decimal (e.g. 2.5) step counts in 4/4 time by eliminating artificial 1-bar constraints (`aabf8149b`).
- **Dedicated Piano Roll Step Toolbar:** Placed step count controls on a dedicated toolbar so they never get hidden in overflow menus (`aabf8149b`).
- **Automation Shifting:** Added Shift Left / Shift Right (1 step) and custom step shifts in automation clip context menus (`aabf8149b`).
- **FX Group Save & Load:** Interchangeable `.lmms-fxgroup` / `.xml` export and import between mixer channels and instrument chains (`aabf8149b`).
- **Random Instrumentation Prototype:** Quick 3–5 track random synth generator with DSP insert effects (`aabf8149b`).
- **Packaging Inclusions:** Bundled Commodore 64 SID plugin and STK rawwaves into distribution (`aabf8149b`).

---

## [v4.0.0] - 2026-11-08

### Added
- **Polymetric Track Lengths in Pattern Editor:** Individual track length customization per pattern calculated using Least Common Multiple (LCM) (`4a17e897b`).
- **Unused Automation Track Cleanup:** One-click deletion of unassigned/idle automation tracks from Song and Pattern Editors (`4a17e897b`).
- **Continuous Curve Recording:** Automatic linear curve generation for live automation recording (`4a17e897b`).
- **Pattern Audio Export:** Direct pattern-level audio export slot from MainWindow (`3f591a4e3`).

---

## [v3.0.0] - 2026-10-25
- Pattern loop range refinement and playback boundary synchronization.
- Step sequencer timing enhancements.

---

## [v2.0.0] - 2026-10-10
- Enhanced track container management and pattern lifecycle handling.
- Multi-track routing improvements.

---

## [v1.0.0] - 2026-09-20
- Ported toolchain to Qt 6.8.0 and Microsoft Visual C++ 2022 (MSVC x64).
- Cleaned legacy Qt 5 deprecated API references.
