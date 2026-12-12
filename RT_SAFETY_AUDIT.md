# LMMS Orion – Real-time biztonsági audit (hangszál)

Ez a dokumentum a hangszálon (audio callback) futó kód statikus átvizsgálásának
eredménye. Nem profilozás: a megállapítások kódból származó következtetések.
Megerősítésükhöz érdemes `AudioEngineProfiler`-rel, AddressSanitizerrel /
ThreadSanitizerrel és sok sávos terheléses projekttel mérni.

Alapszabály, amit vizsgálunk: **a hangszálon nem szabad blokkolni, memóriát
foglalni, zárat venni vagy lassú rendszerhívást csinálni.**

## Összefoglaló

| Terület | Megállapítás | Súlyosság |
|---|---|---|
| `Song::processAutomations` | Scratch konténerek + generáció-számlálós, in-place értékbuffer; steady state-ben nincs QMap újraallokáció | Javítva |
| `InstrumentTrack::processOutEvent` | `m_midiNotesMutex` megszűnt (atomikus számláló + atomikus Piano billentyűállapot) | Javítva |
| `AutomationClip::valueAt` | `m_clipMutex` zár buffer-enként, de dokumentáltan rövid, csak memória-művelet | Közepes (dokumentált) |
| `Mixer::mixToChannel` | `MixerChannel::m_lock` csak a hangszálon, uncontended | Alacsony (dokumentált) |
| `NotePlayHandle` | `PlayHandle`-per-note zár csak audio workerek között, rövid note-off bejárás; GUI csak `requestChangeInModel` alatt | Alacsony (dokumentált) |
| `Mixer::captureScope` | `QMutexLocker` a scope-mintavevőnél | Alacsony |

## Részletek

### 1. Allokáció minden periódusban (Javítva)
`Song::processAutomations` (`src/core/Song.cpp`) tagváltozóként tárolja és
újrahasznosítja az `AutomatedValueBuffer`, `QSet<const AutomatableModel*>` és
`Track::clipVector` konténereket; a `TrackContainer::automatedValuesFromTracks`
pedig thread-local, mélység-indexelt scratch puffereket használ a clip-vektorhoz
és a beágyazott pattern-értékbufferhez. Az `AutomatedValueBuffer` a kulcsokat
periódusok között megtartja és generáció-számlálóval jelöli, így steady state-ben
a `QMap` csomópontok helyben frissülnek (nincs `clear()` + újrabeszúrás); a nem
érintett kulcsok az `endPass()`-ban törlődnek.

### 2. Zár a hangszálon (Magas/Közepes)
- `InstrumentTrack::processOutEvent` (`src/tracks/InstrumentTrack.cpp`)
  már nem használ mutexet: a futó MIDI hangok számlálója atomikus, a Piano
  billentyűállapota szintén atomikus, a `silenceAllNotes` pedig a dokumentált
  `AudioEngine::requestChangeInModel()` biztonsági ponton belül nulláz.
- `AutomationClip::valueAt` / `recordValue` `QMutexLocker`-rel védi a timeMap-et.
  A 15.9-es hangerő/panning görbék ezt buffer-enként, hangjegyenként hívják, de a
  kritikus szakasz dokumentáltan csak rövid memória-művelet (keresés/beszúrás/
  törlés), sosem I/O, repaint vagy várakozás. A hosszabb ideig tartó zárolást a
  GUI-nak kell elkerülnie (ne tartson zárat signal/repaint közben).
- `Mixer::mixToChannel` a `MixerChannel::m_lock`-ot veszi, de ezt kizárólag a
  hangszál használja, tehát uncontended – nem tud priority inversiont okozni.
- `NotePlayHandle::noteOff`/`forceRelease` a sub-note-ok `PlayHandle::lock()`-ját
  veszi: a play handle-eket audio worker szálak dolgozzák fel párhuzamosan, ezért
  kell a szinkronizáció. A kritikus szakasz rövid, memóriabeli note-off bejárás;
  a GUI ugyanezt a zárat csak `AudioEngine::requestChangeInModel()` alatt veszi
  (`Song::setTempo`), ami kizárja a teljes audio periódust, így nem tud
  összeakadni a workerekkel. A zárási szabály a `PlayHandle::lock()`
  dokumentációjában is szerepel.

**Javaslat:** a `NotePlayHandle` Track-zárját hosszabb távon lock-free struktúrára
váltani; az automatika- és mixerzárak dokumentált, rövid használatát megőrizni.

### 3. A 15.9-es változások hatása
- `NotePlayHandle::processVolumePos` / `processPanningPos`: csak akkor fut, ha a
  hangjegynek van görbéje; a `valueAt` zárja a meglévő minta szerinti (a
  detuning már eddig is így működött). A görbe nélküli hangjegyeknek nincs extra
  költségük.
- Gain smoothing (`InstrumentTrack::processAudioBuffer`): fix számú lebegőpontos
  művelet mintánként, allokáció nélkül.
- A track-kijelzés CPU-mérője atomikus float, a hangszál csak ír, a GUI csak olvas.
- A Song Editor automatika-felvétel a GUI-szálon fut (widget `setValue`), a
  timeMap módosítását a clip mutexe védi.

### 4. Erősségek
- A `NotePlayHandle` objektumok előre allokált poolból jönnek
  (`NotePlayHandleManager`), nem `new`-val a hangszálon.
- A Track-kijelzés és a webes részek teljesen kikerültek a hangszálból.
- A `SampleBuffer`/`AudioBuffer` fix puffereken dolgozik.

## Következő lépések
1. A maradék `QMap`-allokáció megszüntetése in-place frissítéssel.
2. A `AutomationClip` és `MixerChannel` zárak rövidítése/optimalizálása.
3. Terheléses mérés ASan/TSan builddel (a CI már tartalmaz ilyen jobokat).
