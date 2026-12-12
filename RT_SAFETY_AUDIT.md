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
| `Song::processAutomations` | A scratch konténerek újrahasznosítva; a `QMap` csomópontjai még cserélődhetnek | Közepes |
| `InstrumentTrack::processOutEvent` | `m_midiNotesMutex` megszűnt (atomikus számláló + atomikus Piano billentyűállapot) | Javítva |
| `AutomationClip::valueAt` | `m_clipMutex` zár buffer-enként (most már a hangerő/panning görbéknél is) | Közepes |
| `Mixer::mixToChannel` | `MixerChannel::m_lock` zár a hangszálon | Közepes |
| `NotePlayHandle` | `lock()/unlock()` (Track lock) a feldolgozás közben | Közepes |
| `Mixer::captureScope` | `QMutexLocker` a scope-mintavevőnél | Alacsony |

## Részletek

### 1. Allokáció minden periódusban (Közepes)
`Song::processAutomations` (`src/core/Song.cpp`) már tagváltozóként tárolja és
újrahasznosítja az `AutomatedValueMap`, `QSet<const AutomatableModel*>` és
`Track::clipVector` konténereket; a `TrackContainer::automatedValuesFromTracks`
pedig thread-local, mélység-indexelt scratch puffereket használ a clip-vektorhoz
és a beágyazott pattern-értéktérképhez. A `QMap` csomópontjai a `clear()` miatt
még cserélődhetnek egy perióduson belül – ehhez egy generáció-számlálós,
in-place frissítés kellene.

### 2. Zár a hangszálon (Magas/Közepes)
- `InstrumentTrack::processOutEvent` (`src/tracks/InstrumentTrack.cpp`)
  már nem használ mutexet: a futó MIDI hangok számlálója atomikus, a Piano
  billentyűállapota szintén atomikus, a `silenceAllNotes` pedig a dokumentált
  `AudioEngine::requestChangeInModel()` biztonsági ponton belül nulláz.
- `AutomationClip::valueAt` / `recordValue` `QMutexLocker`-rel védi a timeMap-et.
  A 15.9-es hangerő/panning görbék ezt buffer-enként, hangjegyenként hívják.
- `Mixer::mixToChannel` a `MixerChannel::m_lock`-ot veszi.
- `NotePlayHandle::play`/`noteOff` a Track `lock()`-ját használja.

**Javaslat:** a MIDI-jegyzet állapotot atomikus gyűrűpufferen vagy lock-free
struktúrán átadni; a rövid zárásokat dokumentáltan „soha nem blokkol" módon
tartani; hosszú távon egy lock-free audio–GUI csatorna.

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
