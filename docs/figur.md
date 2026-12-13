# S2.1: Die eigene Figur (Umwandlung und Körper-Lebenszyklus)

Stand 2026-12-13. Masterplan: [masterplan.md](masterplan.md) S2.1, baut auf S1.5 ([rollen.md](rollen.md)) und
LuzHooks Spielstand-Sicherung auf. Code: `core/include/luzlink/body.h`, `core/src/body.cpp` (Regeln, Pool,
Waffen-Warteschlange, offline getestet), `plugin/body.h`, `plugin/body.cpp` (Natives im Spiel).

---

## 1. Ziel

Wer Lucia zugeteilt bekommt, **spielt Lucia** – mit voller Steuerung, Kamera, Waffenrad, Munition, Fahrzeug und HUD,
auch wenn der eigene Spielstand eigentlich Jason steuert (und umgekehrt nach einem Charaktertausch). Der Wechsel darf
weder Spielstände beschädigen noch den Spieler jemals unsichtbar, eingefroren, waffenlos oder außerhalb seines Autos
zurücklassen.

## 2. Was über den 0.8.0-Grundbau hinaus gelöst wird

Der Grundbau (0.8.0, T73–T77) bestätigte `_CHANGE_PLAYER_TO_PED` auf einen gespawnten, sichtbar geschalteten Lead.
S2.1 schließt die acht Lücken für den echten Koop-Alltag:

| # | Thema | Lösung |
|---|---|---|
| 1 | **Fahrzeuge** | Vor dem Wechsel werden Fahrzeug und Sitz gelesen (`IS_PED_IN_ANY_VEHICLE`, `GET_VEHICLE_PED_IS_USING`, `GET_SEAT_PED_IS_USING`). Der verlassene Körper wird sauber aus dem Sitz geräumt, bevor er geparkt wird; der neue Körper landet per `SET_PED_INTO_VEHICLE` auf demselben Sitz. |
| 2 | **Alle Waffen & Munition** | Alle besessenen Waffen aus dem VI-Waffenkatalog (`weaponlist.h`, 117 Keys) plus die gehaltene Waffe werden inkl. Munition (`GET_PED_AMMO_TYPE_FROM_WEAPON`, `GET_PED_AMMO_BY_TYPE`) erfasst. Die Handwaffe kommt sofort mit, der Rest läuft ohne Frame-Ruckler über eine Warteschlange (max. 2 `giveWeapon` pro Frame) samt `SET_PED_AMMO_BY_TYPE`. Beim Sitzungsende (`restore`) werden Waffen und Munition auch wieder auf die Original-Figur zurückübertragen. |
| 3 | **Gesundheit & Fahndung** | Lebensanteil (`GET_ENTITY_HEALTH` / `GET_ENTITY_MAX_HEALTH`, abgesichert auf mindestens 20 HP bzw. 10 %) wird per `SET_ENTITY_HEALTH` übernommen. Fahndungssterne (`GET_PLAYER_WANTED_LEVEL`) werden geprüft und bei Verlust per `VI_RAISE_PLAYER_WANTED_LEVEL` gehalten. *(Rüstung/Vitals: `GET_PED_ARMOUR` gibt es in VI nicht und `VI_GET_PED_VITAL` liefert unter VODKA `-1`.)* |
| 4 | **Kontext-Gate & verzögerte Rückkehr** | Kein Wechsel bei Tod, Spiel-Figurenwechsel, Cutscene, Ragdoll, Fall, Fahrzeugeinstieg oder gesperrter Steuerung. Scheitert `restore()` deshalb (z. B. Spieler gerade tot), bleibt `Restoring` aktiv und versucht es jede Sekunde erneut – `original_` wird **nie** vor bestätigter Rückkehr vergessen. |
| 5 | **Notfall-Entparken (Tod/Respawn)** | Setzt das Spiel `PLAYER_PED_ID()` unerwartet auf eine von LuzLink geparkte Figur zurück (z. B. Krankenhaus-Respawn), entparkt `Body` sie noch im selben Frame (`EmergencyUnpark`), damit man nie unsichtbar oder eingefroren hängen bleibt. |
| 6 | **Fester 2-Slot-Pool (kein Leak)** | Höchstens **ein** geparkter Ersatzkörper pro Lead (Lucia / Jason), über Sitzungen hinweg wiederverwendet statt bei jedem Beitritt einen neuen Lead zu spawnen. `Body::owns(Entity)` schützt geparkte Körper vor Übernahme oder Löschung durch `Puppet`. |
| 7 | **Nahtlos in der SkyCam** | Während des Beitrittsflugs (Kamera oben auf 750 m, Spieler unsichtbar neben dem Host) wird die Figur bereits umgewandelt. Der Gast landet direkt als Lucia/Jason. Kommt die Rolle erst später, greift der normale Wechsel am Boden. |
| 8 | **Spielstand-Schutz & Reload-Selbstheilung** | Vor dem allerersten `_CHANGE_PLAYER_TO_PED` sichert LuzLink automatisch die Spielstände über LuzHooks `savesBackup("before-luzlink-body")`. Ein Speicher-Wächter protokolliert Autosaves während einer Umwandlung. Nach einem Plugin-Neuladen (`Insert`) in einer Sitzung erkennt `[body]` in `LuzLink.ini` den aktiven Ersatzkörper und holt die echte Story-Figur über `VI_GET_PERSISTENT_CHARACTER` + `_GET_PERSCHAR_PED_INDEX` zurück. |

## 3. Zustandsautomat im Core (`core/include/luzlink/body.h`)

Alle Entscheidungen laufen ohne Spielbefehle in `luzlink::BodyController` und sind vollständig offline getestet:

```
  Original ──(setTarget)──▶ Transforming ──(onSwitched)──▶ Transformed
     ▲                            │                              │
     │                            └──(onSwitchFailed / Retry)────┘
     │                                                           │
     ├────────────(onRestored)────────── Restoring ◀──(requestRestore)
     │
     └────────────(onRecovered)───────── Recovering ◀─(requestRecovery beim Start)
```

- **Sicherheitsregel 1 (`EmergencyUnpark`):** Ist `ctx.currentParked` wahr (der aktive Spieler-Ped wurde von LuzLink
  geparkt), wird sofort im selben Tick `EmergencyUnpark` ausgelöst – noch vor jeder Phasenprüfung.
- **Sicherheitsregel 2 (`BackupSave`):** Ist `backupBeforeTransform` aktiv (Standard: an), wird genau einmal vor der
  ersten Umwandlung `BackupSave` ausgegeben.
- **Sicherheitsregel 3 (`checkSwitchable`):** Prüft der Reihe nach `NoPlayer`, `Dead`, `PlayerSwitch`, `Cutscene`,
  `Ragdoll`, `Falling`, `EnteringVehicle`, `SkyCam` (nur erlaubt, wenn `transformInSkyCam && skyCamReady`), `NoControl`.
- **Waffen-Warteschlange (`WeaponQueue`):** Normalisiert die Liste (entfernt 0-Hashes, dedupliziert, hält höchste
  Munition, stellt die gehaltene Waffe an Position 0), überspringt die sofort gegebene Handwaffe und liefert pro Tick
  höchstens `maxWeaponsPerTick` (Standard: 2) Einträge. Ein neuer Wechsel erhöht `generation` und bricht alte
  Warteschlangen sauber ab.

## 4. Parken, Tausch und Eigentumsschutz (`BodySlotPool`)

- **Original (`original_`):** Die Story-Figur (`PLAYER_PED_ID()`), mit der der Spieler vor der Sitzung unterwegs war.
  Sie wird **niemals gelöscht** und **niemals freigegeben** (`SET_ENTITY_AS_NO_LONGER_NEEDED` wäre bei einem Story-Lead
  fatal: das Spiel zeigt ihn sofort wieder als zweiten Jason).
- **Parken:** Aus dem Fahrzeug lösen (`CLEAR_PED_TASKS_IMMEDIATELY` + wegrücken), `SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(TRUE)`,
  `SET_ENTITY_VISIBLE(FALSE)`, `SET_ENTITY_COLLISION(FALSE)`, `FREEZE_ENTITY_POSITION(TRUE)`,
  `SET_ENTITY_INVINCIBLE(TRUE)`, `SET_ENTITY_CAN_BE_DAMAGED(FALSE)`, und auf einen Parkpunkt außer Sicht (z. B. hoch
  über dem Spieler oder abseits) abstellen.
- **Körpertausch (`swapInto`):** Wie in [rollen.md](rollen.md) übernimmt jeder die Puppe seines Partners an der eigenen
  Stelle (bzw. auf dem eigenen Fahrzeugsitz), und der alte Körper geht an die Puppe. Waffen, Munition, Gesundheit und
  Fahndung kommen mit.
- **Eigentumsschutz:** `Body::owns(Entity)` liefert `true` für `original_` und jeden geparkten Ersatzkörper im Pool.
  `Puppet` übernimmt niemals ein Ped, das `Body` gehört.

## 5. Neuladen ohne LuzHook-Änderung (PERSCHAR-Selbstheilung)

Bei `Insert` (Neuladen aller Plugins) darf `DllMain` keine Spielbefehle rufen. Lösung in `LuzLink`:

1. Sobald der Spieler in einem Ersatzkörper steckt, schreibt LuzLink `[body] active=1` und `original_lead=1|2`
   (1 = Lucia, 2 = Jason) in `mods\Luz\settings\LuzLink.ini`. Bei erfolgreichem `restore()` wird `active=0` gesetzt.
2. Startet das neu geladene LuzLink im Spiel, liest es `[body]`. Ist `active=1`:
   - Ist `PLAYER_PED_ID()` bereits wieder ein Story-PERSCHAR (`_GET_PERSCHAR_INDEX_FROM_PED_INDEX(me).valid()`, z. B.
     nach einem Spielneustart), wird `[body]` einfach zurückgesetzt.
   - Ist `PLAYER_PED_ID()` **kein** Story-PERSCHAR (Plugin wurde mitten in der Sitzung neu geladen), startet
     `BodyController::requestRecovery(originalLead)`: LuzLink holt die geparkte Story-Figur über
     `VI_GET_PERSISTENT_CHARACTER(PLAYER_LUCIA / PLAYER_JASON)` + `_GET_PERSCHAR_PED_INDEX`, entparkt sie an der
     aktuellen Position, überträgt Waffen/Munition zurück, wechselt per `_CHANGE_PLAYER_TO_PED` auf sie zurück und
     parkt den verwaisten Ersatzkörper in den Slot-Pool (bzw. bindet das Original bei aktivem `resume` direkt ein).

## 6. Einstellungen (`settings\LuzLink.ini` `[body]`)

| Schlüssel | Standard | Bedeutung |
|---|---|---|
| `backup` | `1` | Vor der ersten Umwandlung automatisch `savesBackup("before-luzlink-body")` ausführen |
| `weapons` | `1` | Alle besessenen Waffen und Munition mitnehmen (0: nur die Waffe in der Hand) |
| `restore_weapons` | `1` | Waffen und Munition beim Verlassen der Sitzung wieder zurück auf die Original-Figur übertragen |
| `skycam` | `1` | Gast bereits oben in der SkyCam umwandeln, damit er nahtlos als seine Rolle landet |

In der F4-Karte zeigt der Tab **Sitzung** den aktuellen Körperstatus (Original vs. LuzLink-Körper, Backup-Status,
laufender Waffentransfer) und – falls außerhalb einer Sitzung noch ein Ersatzkörper aktiv ist – eine Zeile
**„Original-Figur wiederherstellen“**.

## 7. Prüfen

- **Offline (`coretest.cpp`, `testBody`):**
  - Gast-Umwandlung Jason → Lucia → Restore → Jason; Wiederverwendung des geparkten Ersatzkörpers ohne Leak.
  - Kontext-Gate für jeden einzelnen Sperrgrund (`Dead`, `PlayerSwitch`, `Cutscene`, `Ragdoll`, `Falling`,
    `EnteringVehicle`, `NoControl`, `SkyCam` vor/nach `skyCamReady`).
  - Verzögertes `restore()` bei Tod/Cutscene: `original` bleibt erhalten und wird nach Freigabe sauber wiederhergestellt.
  - `EmergencyUnpark` bei aktivem geparkten Ped (Tod/Respawn).
  - Körpertausch (`SwapWithPuppet`) + Fallback auf `SwitchTo` bei Fehlschlag.
  - `Loadout` & `WeaponQueue`: Normalisierung, Deduplizierung, Handwaffe zuerst, schrittweise Abarbeitung nach
    `maxWeaponsPerTick`, Abbruch/Neustart bei Generationswechsel, `safeHealth`-Grenzen.
  - Automatisches Backup genau einmal vor erster Umwandlung (und abgeschaltet bei `backupBeforeTransform = false`).
  - Reload-Selbstheilung (`RecoverPerschar` bei Nicht-PERSCHAR; sofortiger Abbruch bei echtem Spielneustart).
  - Autosave-Warnung während Umwandlung.
- **Im Spiel (`docs/live-tests.md`, T86–T91):**
  - Nahtloser Beitritt in der SkyCam, vollständiges Waffenrad + Munition + automatisches Backup (T86)
  - Beitritt & Verlassen im Auto auf dem Fahrersitz (T87)
  - Waffen- und Munitions-Rückführung bei Leave + Pool-Wiederverwendung ohne Leak (T88)
  - Tod als LuzLink-Lucia + verzögertes Restore / EmergencyUnpark (T89)
  - `Insert`-Reload während der Sitzung → PERSCHAR-Selbstheilung (T90)
  - Speichern/Laden während Umwandlung (T91 / F2)
