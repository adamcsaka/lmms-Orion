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
| `Song::processAutomations` | Minden audio-periódusban heap-allokáció (`AutomatedValueMap`, `QSet`, `clipVector`) | Magas |
| `InstrumentTrack::processOutEvent` | `m_midiNotesMutex` zár a hangszálon | Magas |
| `AutomationClip::valueAt` | `m_clipMutex` zár buffer-enként (most már a hangerő/panning görbéknél is) | Közepes |
| `Mixer::mixToChannel` | `MixerChannel::m_lock` zár a hangszálon | Közepes |
| `NotePlayHandle` | `lock()/unlock()` (Track lock) a feldolgozás közben | Közepes |
| `Mixer::captureScope` | `QMutexLocker` a scope-mintavevőnél | Alacsony |

## Részletek

### 1. Allokáció minden periódusban (Magas)
`Song::processAutomations` (`src/core/Song.cpp`) bufferenként új
`AutomatedValueMap`-ot, `QSet<const AutomatableModel*>`-ot és `Track::clipVector`-t
hoz létre. Ezek a legdrágább nem-determinisztikus műveletek a hangszálon.
**Javaslat:** ezeket tagváltozóként tárolni és `clear()`-rel újrahasznosítani
(a `clear()` megtartja a kapacitást), valamint a hívók előzetesen `reserve`-eljenek.

### 2. Zár a hangszálon (Magas/Közepes)
- `InstrumentTrack::processOutEvent` (`src/tracks/InstrumentTrack.cpp`)
  `m_midiNotesMutex`-et zár a note-on/off körül. Ha a GUI-szál ezt hosszabban
  tartja, a hangszál várakozik (priority inversion → xrun).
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
1. `processAutomations` allokációinak megszüntetése (legkisebb kockázatú, legnagyobb haszon).
2. `m_midiNotesMutex` kiváltása lock-free megoldásra.
3. Terheléses mérés ASan/TSan builddel a javítások előtt és után.
