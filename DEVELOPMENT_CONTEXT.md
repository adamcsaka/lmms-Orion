# LMMS Orion – Fejlesztői kontextus (handoff)

Ezt a fájlt azért hoztuk létre, hogy egy új fejlesztő (vagy egy új AI-párbeszéd)
azonnal fel tudja venni a fonalat: mi a projekt, milyen döntések születtek, mi
készült el, és mihez nem érdemes hozzányúlni. A részletes build-környezet a
`LMMS_ORION_MASTER_GUIDE.md`-ben van, ezt nem duplikáljuk.

Utolsó frissítés: 2026-12-11 (v15.8.0 kiadás után)

---

## 1. Mi ez a projekt

* **LMMS Orion** = az upstream LMMS forkja (`adamcsaka/lmms-Orion`), saját verziózással.
* A fejlesztés verzióágakon folyik (`v15.x`), a kiadások a `master` ágra merge-ölve
  jelennek meg, és **git tag** (`v15.x.y`) jelöli őket.
* A verziószámot a `cmake/modules/VersionInfo.cmake` a git tagből származtatja
  (`git describe`). Tag nélkül a build „15.7.1-4+c818467" jellegű nevet kap.
* A `.github/workflows/release.yml` **tag pushra** (és workflow_dispatch-ra) lefuttatja
  a Windows (portable zip + NSIS installer), Linux **AppImage** és **Flatpak** buildet,
  majd publikálja a GitHub Release-t.

## 2. Build / futtatás

* Toolchain, elérési utak, vcpkg: `LMMS_ORION_MASTER_GUIDE.md`.
* Gyors helyi build: `powershell -ExecutionPolicy Bypass -File C:\lmms\lmms-repo\build-local.ps1`
  (Qt6.8 + MSVC, Ninja, 3–4 mag szabadon hagyva).
* Csomagolás: `deploy-v15.8.ps1` → `Downloads\LMMS-Orion-v15.8` + zip + NSIS installer
  (`nsis-build\lmms-orion-v15.8.nsi`).

## 3. Fontos döntések

* **Qt6-only (2026-12):** a `WANT_QT6` opció megszűnt, Qt6 az egyetlen támogatott
  verzió. A Qt5-ös kódutak (Qt5 X11Extras VST embed, `qt5-x11embed`) törölve.
  A Qt5-öt is tartalmazó gépek nem zavarnak: az LMMS csak Qt6-hoz linkel,
  a csomagok Qt6-ot szállítanak.
* **Webapp-integráció (15.8):** megvalósult, majd kérésre **eltávolítva**. A Qt
  WebEngine modul telepítve maradt a Qt alá, de a build már nem használja.
  Ne vezesd vissza, hacsak a felhasználó kifejezetten nem kéri.
* **Undo:** a `ProjectJournal` checkpoint-alapú (objektumonként szerializált
  állapot). Csak élő objektumok állapotát tudja visszaállítani – törölt objektumot
  nem támaszt fel. A track/pattern törlés undo-ja ezért **szándékosan nincs**
  journalozva (`TrackContainerView::deleteTrackView` kommentje): a container-szintű
  checkpoint `clearAllTracks()` + teljes deserializálást igényelt, ami Ctrl+Z-re
  crash-elt. Ne vezesd vissza naivan; ha kell, soft-delete alapon, külön tervezéssel.
* **PatternStore invariáns:** egy tracken egy patternhez **pontosan egy clip**
  tartozik, és a `Track::getClip(pattern)` erre az indexelésre épül. Ha bármely
  művelet második clipet tenne ugyanarra a patternre, az csendben korrupttá teszi
  a projektet (dupla hangok, hibás törlés).
* **`doc/wiki` submodule** (lmms.wiki repo): a fő repóból nem lehet pusholni a
  tartalmát; a helyi módosítások külön repóban maradnak.

## 4. Ami a 15.8-ban elkészült

* **Hangjegyenkénti hangerő-automatizálás:** `Note::ParameterType::Volume`,
  `include/VolumeHelper.h` (`InlineAutomation`), mentés/betöltés a projekttel,
  másolás a hangjegyekkel, lejátszáskor buffer-enként (`NotePlayHandle::processVolumePos`),
  MIDI velocity a note-on-nál. GUI: Piano Roll „Note Volume" mód (Shift+V),
  `PianoRoll::drawParameterInfo`, a detuning-gépezet általánosított változata.
* **Automatika-felvétel a Song Editorban:** `Song::handleLiveAutomation`
  (Touch/Write módok, automatikus automation track + clip létrehozás a playheadnél),
  bekötve az `AutomatableModel::setValue`-be és a Song Editor toolbarjába.
* **Control Surface:** `include/ControlSurfaceDialog.h` +
  `src/gui/modals/ControlSurfaceDialog.cpp` – a Keyboard Shortcuts listából
  nyílik; knobok, faderek és egyéb vezérlők csoportosítva, határértékekkel,
  egérrel mozgathatóan.

## 5. Szabályok és buktatók

* Lásd `AGENTS.md`: MIDI tört-step határok (`ticksPerStep`, `m_userSteps`),
  ADSR szintik ne hívjanak `applyRelease`-t, `fxChain()->clear()`, null-pointer
  ellenőrzések, randomizer biztonsági szabályai.
* Soha ne commitolj titkot (tokent, jelszót) a repóba.
* A changelogot minden commitnál/mérföldkőnél frissíteni kell (`CHANGELOG.md`).
* A repó vegyesen tartalmaz CRLF és LF sorvégű fájlokat – a git kezeli, de
  ne formázd át véletlenül egész fájlokat.

## 6. Git állapot a fájl írásakor

* `master` = a v15.8.0 kiadás commitja, `v15.8.0` tag feltöltve; a release
  workflow a tag pushra fut.
* Helyi `v15.8` ág: a master már tartalmazza (nem kell külön pusholni).
* `doc/wiki`: helyi, nem pusholt módosítások (Qt5→Qt6 dokumentáció).
