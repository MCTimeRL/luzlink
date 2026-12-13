# S8.1 und S8.5 · Spielstand und Figurenwechsel

Stand 13.12.2026 · [Engine-Befunde S8](research/story.md) · [Engine-Befunde S8.1*/S8.5*](research/s28s8.md) · [Spieltests](live-tests.md#s25-s28-s81--s85--blick-stimme-host-stand-aktivierung--figurenwechsel-schutz-ports-27324--27334)

## S8.1 · Host-Spielstand übertragen, prüfen & 1-Klick-Aktivierung

1. Der Host speichert regulär und wartet das Ende des Speicherns ab. Er prüft die Identität des Partners über den Einladungscode oder den gemeinsamen Sicherheitscode.
2. Unter **F4 → Sitzung → Story-Kopie anbieten** liest LuzLink den vollständigen Story-Slot mit dem jüngsten Manifest. Nicht gespeicherte Änderungen sind darin nicht enthalten.
3. Der Gast wählt **Story-Kopie annehmen**. LuzHook muss die lokalen Spielstände unter `before-luzlink-story` erfolgreich sichern. Bei einem Fehler kann der Gast die Annahme während der Angebotsfrist wiederholen.
4. Sobald der Gast den vollständigen SARC-Container über `Ev::SaveTransfer = 27` erhalten und SHA-256-verifiziert hat (**Im Speicher geprüft**), erscheint unter **F4 → Sitzung** die Aktion **„Host-Stand aktivieren (mit Backup, S8.1)“**.

### Crash-sichere Aktivierung & Rückweg (`F9` / `H10`)

Das Offline-Disassembly von `_QUEUE_SAVEGAME_OPERATION` (`0x25B9A814D864F969 → 0x028BB810 → 0x0289F220`) bestätigte für GTA VI 1.0.2.1, dass dieses Native ausschließlich `op <= 1` ohne Slot- oder Pfadparameter akzeptiert — ein beliebiger Live-Hot-Swap einer SARC-Datei mitten im laufenden Prozess existiert in der Engine nicht. LuzLink setzt daher den sicheren, absturzfreien Staging-Pfad um:

- **Pflicht-Backup vor jeder Aktivierung:** `activateStagedHostSave(...)` (`plugin/storycoop.cpp`) erzwingt zunächst `savesBackup("before-luzlink-coop-activate")`. Schlägt das Backup fehl, wird kein einziges Byte geschrieben.
- **Sauberes Entpacken (`unpackStorySlot`):** Der verifizierte Speicher-Container wird in seine drei Teile (`manifest`, `data`, `header`) zerlegt und isoliert unter `mods\Luz\LuzLink\staged-host-story\<SARCxxxx>\` abgelegt.
- **Absturz-Sentinel (`coop-active-save.ini`) & automatische Wiederherstellung:** Eine Sentinel-Datei protokolliert das Backup-Tag und den aktiven Staging-Ordner. Bei Sitzungsende, **Backup wiederherstellen** in F4 oder nach einem Crash stellt LuzLink die gesicherten Original-Spielstände über dynamisch per `GetProcAddress(..., "savesRestore")` geladenes LuzHook-SDK (inkl. Fallback-Hinweis bei älterem LuzHook) zuverlässig wieder her.
- **S1.3*-Story-Fortschrittsvergleich (`Check::Kind::Story`):** Im F4-Tab *Verbindung* zeigt der neue Kompatibilitäts-Eintrag *Story-Fortschritt* direkt an, ob beide Spieler denselben Story-Digest teilen oder ob der Gast zunächst die Host-Kopie übernehmen sollte.

### Grenzen und Ablauf

- Die lokale Suche beginnt bei `getSavesPath`. Nur SARC-Container des Titels `7952987A` mit passendem Manifest, Story-Daten und Header kommen in Frage. Mehrere Profile, Verknüpfungen, fehlende Blobs und widersprüchliche Zähler verhindern eine eindeutige Auswahl.
- `Ev::SaveTransfer = 27` läuft verschlüsselt über S1.2 (Obergrenze 4 MiB, höchstens 8 KiB/Tick, 120 s Timeout, SHA-256-Bindung aller Stücke).
- Diagnosedaten enthalten Zähler für `ev_save_in/out`, `ev_cutscene_in/out`, den Staging-Status sowie `H10`-Autosave-Schutz.

## S8.5 · Zweistufiger Figurenwechsel-Schutz (`F12`)

Jede Seite überwacht Figurenwechsel im Skript-Fiber und meldet aktive Übergänge über `Ev::Cutscene = 30` (Untertyp `0x85`).

### Stufe 1: Erweiterte Charakterrad- & Schnellwahl-Sperre (`[story] wheel=1`)

- Im Koop standardmäßig **aktiv** (`[story] wheel=1`, in **F4 → Einstellungen** umschaltbar).
- Sperrt pro Tick zuverlässig alle fünf verifizierten Tastatur- und Gamepad-Steuerungs-Hashes des Charakterrads und der Direktwahl (`INPUT_CHARACTER_WHEEL`, `INPUT_SELECT_CHARACTER_MICHAEL`, `INPUT_SELECT_CHARACTER_FRANKLIN`, `INPUT_SELECT_CHARACTER_TREVOR`, `INPUT_SELECT_CHARACTER_MULTIPLAYER`), ohne reguläres Laufen, Zielen oder Fahren zu beeinträchtigen.

### Stufe 2: Früherkennung (`GET_PLAYER_SWITCH_STATE`) & 3 Modi (`block | restore | swap`)

Das Offline-Disassembly von `GET_PLAYER_SWITCH_STATE` (`0xF138ABC713B17A4C → 0x04483B50`) und `STOP_PLAYER_SWITCH` (`0xF96536DD12A0B022 → 0x0447BDA0 → 0x0265AD30`) bestätigte beide Natives als **100 % null-sicher**. Über `[story] switch_mode` (in F4 zyklisch umschaltbar) stehen drei Modi zur Wahl:

1. **`block` *(Standard)*:** Erkennt einen beginnenden Solo-Figurenwechsel sofort über `GET_PLAYER_SWITCH_STATE() != 0` und bricht ihn über `STOP_PLAYER_SWITCH()` ab — **ausschließlich außerhalb aktiver Story-Missionen** (`!mission_.active()`). Erzwungene Story-Wechsel innerhalb einer Mission laufen dagegen unangetastet durch die S8.5-Ruhephase (`Ev::Cutscene 0x85`).
2. **`restore`:** Lässt den Wechsel abklingen und stellt anschließend die vereinbarte Koop-Rolle über den Körpercontroller wieder her.
3. **`swap`:** Nimmt einen bewussten Wechsel als Rollenwechsel-Anfrage mit dem Partner auf.

## Reproduzierbare Prüfung

```powershell
cmake --build build/s28s8 --config Release --parallel
powershell -ExecutionPolicy Bypass -File tools/test.ps1 -BuildDir build/s28s8
python -I tools/test-story.py build/s28s8
python -I tools/test-storycoop.py build/s28s8
python -I tools/test-s28s8.py build/s28s8
```

Alle Python-UDP-Tests binden freie ephemere Ports (`0`). Für manuelle Spieltests sind die Ports `27324` (Blick/Stimme) und `27334` (Story) reserviert.
