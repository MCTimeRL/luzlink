# S8.2 · Mission starten, Host-Vorrang & Flug-Einladung

> **Protokoll-Slot:** `Ev::MissionState = 28` (zuverlässiger Kanal, [richtlinien.md](richtlinien.md) §2)  
> **INI-Sektion:** `[story]` (`settings\LuzLink.ini` & `manifests/LuzLink.luz.json`, koexistiert mit S8.5 `[story] wheel=`)  
> **Engine-Grundlagen:** [research/mission.md](research/mission.md) (offline geprüft gegen `game_scarlett_master.exe` GTA VI `1.0.2.1`, Build `1794606036`, 0 Treffer in `tools/audit-natives.py`)  
> **Live-Testport:** `27334` ([live-tests.md](live-tests.md#s82-mission-starten-port-27334))

---

## 1. Ablauf & Zustandsautomat

1. **Multi-Signal-Erkennung beim Host (2 Hz, `< 0,05 ms`/Tick):**
   - Kombiniert den lockfreien SEH-Lesezugriff auf das globale `SET_MISSION_FLAG`-Byte (`[gameBase + 0x98F84A8]`), `HUD::_UI_IS_MISSION_HUD_ITEM_VISIBLE` (`0x2500C6A2BC6DF401`), `ANIMSCENE::_IS_CUTSCENE_PLAYING` (`0x5729033625EDA6F2`) und `SharedWorld::info().stats.missions` (S3.1-Missions-Entities).
   - **Entprellung / Hysterese:** Ein Missionsstart wird erst nach **`600 ms`** anhaltender Signale als `MissionOp::Start` gesendet; ein Missionsende erst nach **`1.500 ms`** ohne aktive Signale (`MissionOp::End`). Übergangs-Blips oder kurze Cutscene-Wechsel erzeugen dadurch keine Fehlauslösungen.
   - **Story-Flow-Digest (nur bei Kante):** Beim bestätigten Start wird einmalig (niemals pro Frame!) `LuzHook::flowRun("")` via `GetProcAddress` abgefragt, um den 64-Bit-Story-Flow-Digest mitzugeben.

2. **Strikter Host-Vorrang & Gast-Stillhalten:**
   - Nur der Host startet Story-Missionen; eingehende `Start`/`Heartbeat`/`End`-Pakete werden vom Host abgewiesen.
   - Beim Beitritt als Gast sichert `MissionController` lockfrei die lokale Baseline von `[gameBase + 0x98F84A8]` und dämpft Solo-Missions-/Random-Event-Trigger über `MISC::SET_MISSION_FLAG(TRUE)`.
   - Beim Verlassen (`onLeave`), Verbindungsverlust (`reset`) oder `Einfg`-Hot-Reload wird exakt die gesicherte Baseline zurückgeschrieben (`SET_MISSION_FLAG(baseline)`).
   - Berührt der Gast dennoch einen lokalen Solo-Trigger, meldet er dies ratenlimitiert (`1 / 10 s`) über `MissionOp::GuestConflict` samt Hinweis im Feed, ohne den Host zu überschreiben.

3. **30-s-`SkyCam`-Flug-Einladung (S9.5-Brücke) & S8.4-Cutscene-Freigabe:**
   - Bei jedem Host-Missionsstart geht automatisch (sofern `[story] invite_on_start=1`) eine 30-s-Flug-Einladung (`MissionOp::Invite`) an den Gast.
   - Im F4-Sitzungsmenü erscheint **„Zur Mission des Hosts fliegen“** (`MissionFlyToHost`), das `InviteReply{accepted=true}` sendet und direkt den bestehenden `SkyCam`-Flug (`Ghost::flyToPartner()`) startet.
   - Läuft beim Host eine Missions-Cutscene (`MissionPhase::Cutscene`), setzt `MissionController::shouldReleasePuppet()` die Puppen-Steuerung in `Ghost::draw()` sowie den `SyncMonitor` sauber aus, damit RAGEs Regie-Choreografie nicht bekämpft wird (S8.4-Vorbereitung).

---

## 2. Protokoll (`Ev::MissionState = 28`)

| `MissionOp` | Wert | Richtung | Zweck |
|---|---:|---|---|
| `Start` | `1` | Host → Gast | Missionsstart (`missionId`, `scriptHash`, `flowDigest`, `originPos`, `flags`, `title <= 40 B`), 32er-Dedup-Ring |
| `Heartbeat` | `2` | Host → Gast | Periodischer Status (alle `2 s` + sofort bei Cutscene-Kante): `phase`, `elapsedMs`, `missionEntityCount`, `anchorPos` |
| `End` | `3` | Host → Gast | Missionsende (`outcome`: `Passed` / `Failed` / `Aborted` / `Disconnected`, `elapsedMs`, `flowDigest`) |
| `Invite` | `4` | Host → Gast | 30-s-`SkyCam`-Flug-Einladung (`inviteId`, `missionId`, `targetPos`, `title`) |
| `InviteReply` | `5` | Gast → Host | Annahme oder Ablehnung (`inviteId`, `accepted`, `distanceM`) |
| `GuestConflict` | `6` | Gast → Host | Ratenlimitierter Hinweis bei lokalem Solo-Missions-Trigger am Gast |
| `Objective` | `7` | Host → Gast | **S8.8-Anker:** Aktuelles Missionsziel (`objectiveSeq`, `pos`, `radiusM`, `flags`, `text <= 64 B`) |

Fällt der Host ohne `MissionEnd` aus, beendet ein `15 s`-Heartbeat-Timeout den Missionszustand beim Gast sauber zurück auf `Freie Welt`.

---

## 3. Einstellungen (`[story]` in `settings\LuzLink.ini`)

| Schlüssel | Standard | Bedeutung |
|---|---|---|
| `mission_sync` | `1` | Master-Schalter für S8.2 Missionsstart-Erkennung & `Ev::MissionState (28)` |
| `suppress_guest` | `1` | Gast-Solo-Missionen während der Sitzung stillhalten (inkl. Baseline-Restore) |
| `invite_on_start` | `1` | Automatische 30-s-`SkyCam`-Flug-Einladung bei Host-Missionsstart |
| `cutscene_release` | `1` | Puppen-Steuerung während laufender Missions-Cutscenes freigeben (S8.4) |
| `mission_probe` | `0` | Ausführliches Diagnose-Logging in `LuzHook.log` |

---

## 4. Diagnose, F4-UI & Automatisierte Tests

- **Diagnose (`S1.9`):** `EvKind::MissionState`, CSV-Spalten `ev_mission_in,ev_mission_out`, Abschnitt `Mission Start (S8.2)` in `diag-*.txt`, F4-Diagnosezeile „Story-Missionsstart (S8.2)“ sowie `Miss` im Events-Balken.
- **F4-Sitzungsaktionen:** Gast sieht „Zur Mission des Hosts fliegen“; Host sieht „Partner zur Mission einladen“ (bei aktiver Mission) sowie „Test-Mission starten/beenden (S8.2)“ für schnelle Ein-PC-/2-PC-Proben.
- **Offline- & UDP-Prüfung:**
  - `tests/mission.inc` in `coretest` (alle 7 Ops Round-Trip, Truncation + 256× Junk-Fuzzing, 600-/1500-ms-Hysterese, Dedup, GuestConflict-Cooldown, 32-Bit-Timer-Wrap, 30 % Verlust über `SimNet`, CSV-Spaltenprüfung).
  - `python -I tools/test-mission.py build/s82` (2-Prozess-UDP auf ephemerem Port `0`, LAN + 15 % DSL-Verlust).
  - `python -I tools/audit-natives.py --risky` (`0` unaufgelöste Aufrufe, `0` Blacklist-Treffer).
