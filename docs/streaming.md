# Streaming und Entfernung (S3.10)

Wenn beide Spieler in GTA VI mehr als ~300 m auseinander sind, streamt RAGE VI die entfernten Karten-Zellen, Kollisionen und Gebäude des Partners aus. Ein sichtbares Partner-Ped außerhalb der geladenen Kollision würde durch den Boden fallen, falsche `DESYNC`-Warnungen im `SyncMonitor` auslösen und unnötig volle 30-Hz-Bewegungs-, Fahrzeug-, Kampf- und Animationspakete über das Netz senden.

**Säule S3.10** trennt Nah- und Fernbetrieb über eine klare 3-Zonen-Hysterese (`Near` / `StreamingIn` / `Far`), ersetzt den 30-Hz-Nahstream im Fernbereich durch ein leichtgewichtiges 1-Hz-Präsenzpaket (`Msg::FarPresence = 14`), zeigt einen echten Welt-/Minimap-Blip am Fernort des Partners und streamt die Kollision beim Wiedereintritt vor, bevor die Puppe wieder freigegeben wird.

Engine- und ABI-Nachweise aus `game_scarlett_master.exe` (`1.0.2.1` Build `1794606036`) stehen in [docs/research/streaming.md](research/streaming.md).

---

## 1. Architektur & Zustandsautomat (`Near` / `StreamingIn` / `Far`)

Kern-Logik: [streaming.h](../core/include/luzlink/streaming.h) · [streaming.cpp](../core/src/streaming.cpp)  
Plugin-Brücke: [plugin/streaming.h](../plugin/streaming.h) · [plugin/streaming.cpp](../plugin/streaming.cpp)

| Zone | Bedingung | Puppen-Verhalten | Netz & Kollision |
|---|---|---|---|
| **`Near` (`0`)** | Normalbetrieb (`dist <= hideDistM` bzw. `dist <= showDistM` nach `StreamingIn`) | Sichtbar, normale Interpolation & Namensschild | Volle 30-Hz-Streams (`Ped`, `Vehicle`, `Combat`, `Animation`); im äußeren Nahring (`>= 100 m`) zusätzlich `REQUEST_COLLISION_AT_COORD` mit `5 Hz` |
| **`Far` (`2`)** | `dist > hideDistM` (Standard `320 m`) über mindestens `2,0 s` (`hideHoldMs`) | **Sicher geparkt** (nicht gelöscht!): unsichtbar, Kollision aus, eingefroren +18 m über lokalem Spieler, Tasks geleert, eigenes temporäres Geist-Auto entfernt, Namensschild ausgeblendet, `SyncMonitor` stummgeschaltet | 30-Hz-Nahstreams gedrosselt (>95 % Bandbreitenersparnis); `Msg::FarPresence = 14` mit `1 Hz` (`StateKey 9`, `Channel::World`); Welt-/Minimap-Blip (`far_blip=1`, seit S10.1 der [Partner-Blip](comms.md)) |
| **`StreamingIn` (`1`)** | Rückkehr aus `Far` auf `dist <= showDistM` (Standard `280 m`) oder aktiver `SkyCam`-Partnerflug | Unsichtbar und eingefroren an der Partner-Position (`setCollisionFreeze`), `SyncMonitor` stummgeschaltet | `REQUEST_COLLISION_AT_COORD` (`5 Hz`) + `SET_ENTITY_LOAD_COLLISION_FLAG(puppet, TRUE)`; Freigabe nach `Near` sobald `HAS_COLLISION_LOADED_AROUND_ENTITY` `TRUE` meldet oder der Sicherheits-Timeout (`1,5 s`) abläuft; 30-Hz-Streams laufen sofort wieder an |

### Schutz von Story-Figuren (`PERSCHAR`) & `Body::owns()`
- Die Puppe wird beim Eintritt in `Far` **niemals gelöscht**, sondern über `Puppet::setFarParked(true, localPos)` geparkt. Dadurch bleiben geliehene Story-Leads (`PERSCHAR`) intakt und es entsteht kein Respawn-Ruckeln beim Annähern.
- Ein S3.1-Shared-Fahrzeug (`carId`) wird beim Parken niemals gelöscht — nur ein temporäres Nicht-S3.1-Geist-Auto wird bereinigt.
- Bei `Puppet::release()`, `Puppet::destroy()`, Sitzungsende oder `Einfg`-Hot-Reload werden Park-/Freeze-Zustand und der Fern-Blip (`HUD::REMOVE_BLIP` mit Pointer-ABI `&cell`) garantiert rückstandsfrei aufgeräumt.

---

## 2. Drahtformat (`Msg::FarPresence = 14`, `StateKey 9`)

Fest reservierter Slot gemäß [docs/richtlinien.md](richtlinien.md) §2:

- **Typ-Byte:** `Msg::FarPresence = 14` (`core/include/luzlink/wire.h`)
- **StateKey / Kanal:** `kStateKeyFarPresence = 9` auf `Channel::World`
- **Paketgröße:** exakt **26 Bytes** (1 Typ-Byte + 25 Nutzbytes)
- **Rate:** sofort beim Eintritt in `Far`, danach `1 Hz` (`1000 ms`)

| Feld | Typ | Kodierung |
|---|---|---|
| `type` | `uint8_t` | `14` (`Msg::FarPresence`) |
| `timeMs` | `uint32_t` | Lokale Spielzeit in ms |
| `pos` | `3 × int32_t` | Weltkoordinaten in `1 cm`-Schritten (`kPosStep = 0.01 m`) |
| `heading` | `uint16_t` | Radiant `[0, 2π)` als `0..65535` |
| `speed` | `uint16_t` | `0,01 m/s`-Schritte (`0..300 m/s`, ungültige Werte > `30000` werden abgelehnt) |
| `interiorId` | `uint32_t` | `0` im Freien, sonst `INTERIOR::GET_INTERIOR_FROM_ENTITY` |
| `flags` | `uint8_t` | Bit 0 `InVehicle`, Bit 1 `Dead`, Bit 2 `Paused`, Bit 3 `InInterior`, Bit 4 `FarMode` (Bits 5–7 reserviert, müssen `0` sein) |

### Abwärtskompatibilität & Partnerflug
- Peers, die noch kein `Msg::FarPresence` senden, werden vollständig über normale `Msg::Ped`-Pakete bedient (`StreamingController` nutzt die frischere Koordinate).
- Der `SkyCam`-Beitritts- und Partnerflug (`flyToPartner` / `landBesideHost`) nutzt im `Far`-Modus die aktuelle `FarPresence`-Koordinate, erzwingt sofortiges Aufheben der Nah-Drosselung und triggert die Kollisions-Vorladung am Zielort.

---

## 3. Einstellungen (`LuzLink.ini` / `manifests/LuzLink.luz.json`)

Alle Schlüssel liegen in der bestehenden Sektion **`[world]`**:

| Schlüssel | Standard | Bereich | Wirkung |
|---|---|---|---|
| `streaming` | `1` | `0 / 1` | Aktiviert die Fern-Hysterese (`Near` / `StreamingIn` / `Far`), Kollisions-Vorladung und 1-Hz-Fernpräsenz |
| `streaming_hide` | `320` | `120..600` m | Ab dieser Distanz (2 s gehalten) wird die Puppe geparkt; Wiedereintritt erfolgt 40 m darunter (`show = hide - 40`, mind. `80 m`) |
| `far_blip` | `1` | `0 / 1` | Zeigt einen echten Welt-/Minimap-Blip am Fernort des Partners, solange die Zone `Far` aktiv ist |
| `streaming_probe` | `0` | `0 / 1` | Schreibt detaillierte Zonenwechsel-, Blip- und Kollisions-Zeilen nach `LuzHook.log` |

In **F4 → Einstellungen** können `Fern-Streaming`, `Partner-Blip (Fern)` und die Park-Reichweite (`220 / 320 / 450 m`) zur Laufzeit umgestellt werden.

---

## 4. Diagnose (F4, CSV, `diag-*.txt`)

- **F4 → Diagnose → `Streaming & Entfernung (S3.10)`:** zeigt aktuelle Zone (`Nah` / `Streamt ein` / `Fern (geparkt)`), Distanz in m, Park-Reichweite, Fern-Übergänge, abgeschlossene Kollisions-Vorladungen (+ Timeouts), gesendete/empfangene `FarPresence`-Pakete, eingesparte 30-Hz-Nahpakete, aktiven Fern-Blip und `peerInteriorId`.
- **F4 → Diagnose → `Pakete je Typ`:** neue Zeile `FarPresence (1 Hz)`.
- **`netlog-*.csv` (S1.9):** additiv am Zeilenende erweitert um `far_in,far_out` (alte `.lzlg`-Aufnahmen bleiben vollständig lesbar).
- **`diag-*.txt`:** neuer Abschnitt `Streaming (S3.10)` mit allen Zählern und Konfigurationseinstellungen.

---

## 5. Reproduzieren & Prüfen ohne Spiel

```powershell
# Isolierter Build & komplette Test-Suite in build/s310
cmake -S . -B build/s310 -G "Visual Studio 17 2022" -A x64 -DLUZHOOK_DIR="../luzhook"
cmake --build build/s310 --config Release
powershell -ExecutionPolicy Bypass -File tools/test.ps1 -BuildDir build/s310

# Automatisierter 2-Prozess-UDP-Test (ephemerer Port 0, 10 % Verlust, 6 km Fernbetrieb & Near->Far->StreamingIn->Near)
python -I tools/test-streaming.py build/s310

# Manuelles fakepeer-Szenario für Spieltests (reservierter Port 27335)
.\build\s310\Release\fakepeer.exe --listen --port 27335 --stand 6000 0 10 --scenario far --verbose
.\build\s310\Release\fakepeer.exe --listen --port 27335 --stand 0 0 10 --scenario far_cycle --verbose
```
