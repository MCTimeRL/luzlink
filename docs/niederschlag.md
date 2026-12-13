# LuzLink: Niederschlag, Wiederbeleben, Koop-Respawn & Nachladen (S5.8 & S5.10 — Abschluss Säule 5)

Stand: 2026-12-13 (ab LuzLink `0.13.0+`, Protokoll 5 · GTA VI `1.0.2.1` Build `1794606036` unter VODKA).

Mit **S5.8 (Tod, Niederschlag, Wiederbeleben & Koop-Respawn)** und **S5.10 (Nachladen, Munition & Waffenrad)** ist die gesamte **Säule 5 (Kampf, S5.1–S5.10)** vollständig im Code umgesetzt. Alle neuen Natives wurden vorab offline per Disassembly an `game_scarlett_master.exe` verifiziert; siehe [docs/research/niederschlag.md](research/niederschlag.md).

---

## 1. S5.8 Niederschlag, Wiederbeleben & Koop-Respawn (`Ev::Downed = 16`)

### 1.1 Abfangen vor `Wasted` (F6)
- Im Koop setzt `DownedController` zu Sitzungsbeginn `PED::SET_PED_DIES_WHEN_INJURED(me, FALSE)` (beim Verlassen/Reload zurück auf `TRUE`) und überwacht jeden Tick die lokalen LP gegen `downedHpThreshold(maxHp) = clamp(maxHp / 10, 15, 30)` sowie direkte tödliche S5.6-Partnertreffer (`DamageController::onLethalPartnerHit`).
- Fällt der Spieler auf oder unter die Schutzschwelle, klemmt LuzLink die LP **vor** `0`, aktiviert `SET_ENTITY_INVINCIBLE(TRUE)` + `SET_PLAYER_INVINCIBLE(TRUE)` + `SET_PLAYER_CONTROL(FALSE, 256)` (Kamera bleibt frei drehbar) + `FREEZE_ENTITY_POSITION(TRUE)` + `TASK_COWER` (Boden-/Schutzhaltung) + `DISABLE_PLAYER_FIRING`, und sendet zuverlässig `DownedOp::Downed` über `Ev::Downed = 16`.
- **Soforttod-Fallback:** Tritt trotz Wächter ein unvermeidbarer Engine-Soforttod ein (z. B. Fahrzeug-Explosion → `IS_ENTITY_DEAD`), rettet `PED::RESURRECT_PED(me)` (verifiziert in [research/niederschlag.md](research/niederschlag.md)) in Verbindung mit `Body::EmergencyUnpark` (S2.1) den Spieler ohne Sitzungsabbruch in den Koop-Respawn.

### 1.2 Wiederbeleben (< 2,5 m, 2-s-Haltebalken)
- Steht der Partner innerhalb von `2,5 m` neben dem niedergeschlagenen Spieler, blendet LuzLink direkt unter dem Namensschild einen grünen/roten **Haltebalken (`E halten · Wiederbeleben`)** ein (inkl. `blockGameKey('E')`) und zeigt im **Partner-HUD (S10.8)** den Status `AM BODEN (XX s)` bzw. `WIRD BELEBT`.
- **Halten (`revive_ms`, Standard `2000 ms`):** Sendet `ReviveStart` (pausiert den Bleedout-Timer beim Opfer, damit niemand bei 99 % verblutet) → bei Abbruch/Weglaufen `ReviveCancel` → bei 100 % `ReviveComplete (50 % LP)`.
- Das Opfer steht mit **50 % LP** und einer **2-s-Schonzeit (`DownedPhase::Grace`)** auf; danach werden alle Sperren und Unverwundbarkeits-Flags sauber zurückgesetzt.

### 1.3 Aufgeben, Verbluten, „Beide am Boden“ & SkyCam-Koop-Respawn
- **Aufgeben (`Rücktaste` / Gamepad `B` halten, `1,5 s`)** oder abgelaufener **Bleedout-Timer (`30 s`)**: sendet `GiveUp`/`Respawn` und löst einen **Koop-Respawn per `SkyCam`** (`flyToPartner()`) mit `100 % LP` in sicherer Nähe zum Partner aus — **ohne** den Einzelspieler-Krankenhaus-Zeitsprung, sodass die Weltuhr des Hosts unberührt bleibt.
- **Beide Spieler am Boden:** Fällt auch der zweite Spieler, sendet der Erkennende sofort `DownedOp::BothDownRespawn` — beide Spieler respawnen sofort gemeinsam mit `100 % LP`, ohne sinnlos 30 s zu warten.
- **Hot-Reload- & Trennungs-Sicherheit:** `onDisconnect()`, `reset()` und `load()` stellen in jedem Fall `SET_PLAYER_CONTROL(TRUE, 0)`, `FREEZE_ENTITY_POSITION(FALSE)`, `SET_ENTITY_INVINCIBLE(FALSE)`, `SET_PLAYER_INVINCIBLE(FALSE)` und `SET_PED_DIES_WHEN_INJURED(TRUE)` wieder her — der Spieler bleibt niemals eingefroren zurück.

---

## 2. Protokoll `Ev::Downed = 16` (`core/include/luzlink/downed.h`)

Verwendet wird ausschließlich der in [docs/richtlinien.md](richtlinien.md) §2.2 reservierte Slot **`Ev::Downed = 16`** als festes **30-Byte-Wire-Paket**:

`Msg::Event (1)` · `Ev::Downed (1)` · `op (1)` · `flags (1)` · `seq (4)` · `bleedoutMs (4)` · `reviveHpPct (1)` · `reserved=0 (1)` · `pos (3×i32 cm)` · `timeMs (4)`.

- **`DownedOp`:** `Downed (1)` · `ReviveStart (2)` · `ReviveCancel (3)` · `ReviveComplete (4)` · `GiveUp (5)` · `Respawn (6)` · `BothDownRespawn (7)`.
- **`flags`:** `Bit 0` InstantDeath · `Bit 1` ByPartner · `Bit 2` BothDown · `Bit 3` InVehicle.
- **Sicherheit:** Strikte Längen-, Enum-, Reserve-, `seq > 0`-, `bleedoutMs <= 120000`-, `reviveHpPct <= 100`- und `kWorldLimit`-Prüfung plus 32er-`seq`-Dedup-Ring.

---

## 3. S5.10 Munition, Nachladen & Waffenrad (`plugin/game.cpp`, `plugin/downed.cpp`)

1. **Puppen-Nachlade-Animation (`[combat] reload_sync=1`):**
   - `LocalReader::readCombat` sendet bereits `CombatState::kReloading` (Bit 2, kein Wire-Bruch).
   - Auf der Partner-Puppe (`Puppet::setCombat`) schaltet LuzLink bei steigender Flanke von `kReloading` (mit `1,2 s` Cooldown) kurzzeitig `SET_PED_INFINITE_AMMO_CLIP(FALSE)`, garantiert Reserve-Munition über `SET_PED_INFINITE_AMMO(TRUE, weapon)`, setzt `SET_AMMO_IN_CLIP(ped, weapon, 0)` und löst die echte GTA-VI-Nachladeanimation über `WEAPON::MAKE_PED_RELOAD(ped)` aus. Nach dem Nachladen wird `SET_PED_INFINITE_AMMO_CLIP(TRUE)` wiederhergestellt.
2. **Waffenrad-Zeitlupe im Koop neutralisieren (`[combat] no_wheel_slowmo=1`):**
   - Die Offline-Analyse von `MISC::SET_TIME_SCALE` (`0x03E957B0`) zeigte, dass die Engine das Minimum (`vminss`) aus 6 TimeScale-Slots bildet — alleiniges `SET_TIME_SCALE(1.0f)` kann das langsamere Waffenrad nicht überstimmen.
   - Hält der Spieler im aktiven Koop das Waffenrad (`Tab`), ruft `DownedController` daher die verifizierte Kombination `MISC::_RESET_TIME_SCALE_EFFECTS()` (`0xE682DACD61620579`) + `MISC::SET_TIME_SCALE(1.0f)` auf, sodass beide Spieler in Echtzeit synchron bleiben.

---

## 4. Einstellungen (`LuzLink.ini` `[combat]`), Diagnose & Tests

| Schlüssel (`[combat]`) | Standard | F4 / Manifest | Wirkung |
|---|---|---|---|
| `downed` | `1` | F4 & Manifest | S5.8 Niederschlag & Wiederbeleben aktiv |
| `bleedout_s` | `30` | Manifest | Dauer der Niederschlag-Phase (`10..90 s`) |
| `revive_ms` | `2000` | Manifest | Haltezeit für Partner-Revive (`500..5000 ms`) |
| `skycam_respawn` | `1` | Manifest | Koop-Respawn per `SkyCam` neben dem Partner |
| `reload_sync` | `1` | F4 & Manifest | S5.10 Partner-Nachladeanimation auf der Puppe |
| `no_wheel_slowmo` | `1` | F4 & Manifest | S5.10 Waffenrad-Zeitlupe im Koop neutralisieren |
| `downed_probe` | `0` | Manifest | Ausführliches S5.8-Logging in `LuzHook.log` |

- **Diagnose:** F4-Zeile „Niederschlag & Nachladen (S5.8/S5.10)“, `Downed & Reload (S5.8/S5.10)` in `diag-*.txt`, CSV-Spalten `ev_down_in,ev_down_out`.
- **Tests:** `tests/downed.inc` in `coretest`, `fakepeer --scenario downed` & `--scenario reload`, `python -I tools/test-downed.py build/s58` (freier Port `0`, LAN + 15 % DSL-Verlust) sowie Spieltests [C07–C12](live-tests.md#s58--s510-niederschlag-wiederbeleben--nachladen-port-27328-konzept).
