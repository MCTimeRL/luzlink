# LuzLink: Nahkampf, Takedowns, Treffer & Schaden (S5.5, S5.6, S5.7 & S5.9)

Stand: 2026-12-13 (ab LuzLink `0.13.0`, Protokoll 5 · GTA VI `1.0.2.1` Build `1794606036` unter VODKA).

Dieses Dokument beschreibt das Konzept, das Protokoll und die Spielintegration für:

- **S5.5 — Nahkampf und Takedowns:** Kampfhaltung, Schläge, Tritte, Schubser und Stealth-Takedowns über `Ev::Melee = 19` und `Msg::AimOrMelee = 13` (`StateKey = 8`).
- **S5.6 — Treffer und Schaden:** Autoritative Treffermeldungen vom Schützen an den Besitzer/das Opfer über `Ev::Damage = 15`, Same-Tick-Bündelung für Schrotflinten/SMGs bei ~19 Hz Skript-Tickrate, Kopfschuss-Erkennung und GTA-VI-6-Zonen-Rüstungsabzug (`VI_GET_PED_VITAL` / `VI_SET_PED_VITAL`).
- **S5.7 — NPC-Todesbestätigung (`Killed`):** Zuverlässige Todesbestätigung beim Ableben geteilter S3.1-NPCs, damit getötete Gegner bei beiden Spielern dauerhaft als Ragdoll tot liegen bleiben.
- **S5.9 — Friendly Fire:** Sicherer Koop-Standard `friendly_fire=0` (doppelter Schutz auf Sender- **und** Empfängerseite), umschaltbar in F4 und vom Host über `DamageOp::FriendlyFireSync` an den Gast synchronisiert.

Alle verwendeten GTA-VI-`1.0.2.1`-Natives wurden vorab offline per Disassembly an `game_scarlett_master.exe` verifiziert; siehe [docs/research/kampf.md](research/kampf.md).

---

## 1. Architektur & Autoritätsmodell

1. **Treffer werden beim Schützen erkannt, Schaden beim Besitzer/Opfer angewendet:**
   - **Partner-Puppe (S5.6 / S5.9):** Die lokale Puppe bleibt `SET_ENTITY_INVINCIBLE(TRUE)` + `SET_ENTITY_CAN_BE_DAMAGED(TRUE)` (`Puppet::pollHit`). Lokale Treffer ziehen der Puppe keine LP ab, sondern werden über `DamageController::onPuppetHit` als `DamageTarget::Partner` gemeldet — aber **nur**, wenn `effectiveFriendlyFire()` aktiv ist.
   - **Geteilte S3.1-NPCs, Polizisten & Tiere (S5.6):** Fremdbesessene S3.1-Ped-Kopien erhalten ebenfalls `SET_ENTITY_INVINCIBLE(TRUE)` + `SET_ENTITY_CAN_BE_DAMAGED(TRUE)`. `DamageController::pollRemotePedHits` erkennt lokale Treffer (`HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY` + `_GET_LAST_DAMAGE_DEALT_BY_ENTITY` + `GET_PED_LAST_DAMAGE_BONE` mit `alignas(16)`-Puffern, danach sofort `CLEAR_ENTITY_LAST_DAMAGE_ENTITY` + `CLEAR_PED_LAST_DAMAGE_BONE`) und meldet sie per `Ev::Damage = 15` (`DamageTarget::SharedPed`) an den Besitzer.
   - **Besitzer-Ausführung:** Der Besitzer stuft das getroffene Ped auf `EntityPriority::Interacted` hoch, wendet den Schaden mit dem verifizierten 6-Argument-Native `PED::APPLY_DAMAGE_TO_PED(ped, intDmg, 0, puppet, FALSE, weapon)` an (mit `SET_ENTITY_HEALTH`-Fallback, falls ein Engine-Flag den Schaden schluckt) und meldet Übergriffe auf Zivilisten/Polizisten optional an S3.4 (`WantedController::reportCrime`, 1★/2★).
   - **Kein Doppelschaden bei Nahkampf (S5.5):** `Ev::Melee` synchronisiert Zielbindung, Ausrichtung und physischen Stagger-/Schubs-Impuls (`APPLY_FORCE_TO_ENTITY`, da `SET_PED_TO_RAGDOLL` in GTA VI `1.0.2.1` nicht existiert); der eigentliche LP-/Rüstungsabzug läuft ausschließlich über S5.6 `Ev::Damage`.
2. **S5.7 Zuverlässige Todesbestätigung (`DamageOp::Killed`):**
   - Stirbt ein lokal besessenes S3.1-Ped (durch Partner-Treffer, eigene Schüsse, Explosion oder Unfall), sendet der Besitzer sofort `DamageOp::Killed` über den zuverlässigen Kanal.
   - Der Empfänger setzt am `SharedWorld::Binding` das feste Flag `killedConfirmed = true`, entsperrt `SET_ENTITY_INVINCIBLE(FALSE)`, schaltet `SET_PED_CAN_RAGDOLL(TRUE)`, setzt `SET_ENTITY_HEALTH(0)` und gibt den Todesimpuls per `APPLY_FORCE_TO_ENTITY` mit. Veraltete interpolierte `EntityFrame`-Pakete können ein bestätigtes totes Ped nicht mehr „wiederbeleben“.
3. **Schutz vor Story-Schäden:**
   - Alle Schadens-, Todes- und Nahkampf-Pfade prüfen strikt `PED::IS_PED_A_PLAYER(ped)` sowie `PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(ped).valid()` — Story-`PERSCHAR`-Hauptfiguren und `Body::owns()`-Entities werden niemals beschädigt oder gelöscht.

---

## 2. Protokoll & Wire-Formate (`core/include/luzlink/damage.h`)

Verwendet werden ausschließlich die in [docs/richtlinien.md](richtlinien.md) §2 reservierten Slots:

| Typ / Slot | Größe | Kanal | Zweck |
|---|---|---|---|
| `Ev::Damage = 15` | **40 B** fest | zuverlässig (`Link::post`) | `DamageOp::Hit (1)`, `DamageOp::Killed (2)`, `DamageOp::FriendlyFireSync (3)` |
| `Ev::Melee = 19` | **30 B** fest | zuverlässig (`Link::post`) | `MeleeKind`: `Strike (1)`, `Heavy (2)`, `Kick (3)`, `Shove (4)`, `Takedown (5)` |
| `Msg::AimOrMelee = 13` (`StateKey = 8`) | **15 B** fest | `Channel::Combat` (`Link::send`, `.lzlg`) | Nahkampf-Haltung (`InCombat`, `Swinging`, `Stealth`, `Blocking`), Ziel-`NetId`, Waffe, `swingSeq` |

### 2.1 `DamageEvent` (`Ev::Damage = 15`, 40 Bytes)

`Msg::Event (1)` · `Ev::Damage (1)` · `op (1)` · `target (1)` · `flags (1)` · `reserved=0 (1)` · `netId (2)` · `hitId (4)` · `weapon (4)` · `bone (4)` · `rawDamageTenths (2, 0..10000)` · `hitPos (3×i32 cm)` · `impulse (3×i16 0,01 m/s)`.

- `flags`: `Bit 0` Headshot · `Bit 1` Melee · `Bit 2` Takedown · `Bit 3` Lethal · `Bit 4` FriendlyFire.
- **Strenge Decoder-Prüfung:** Ungültige Enum-Werte, gesetzte Reserve-Bits, `rawDamageTenths == 0` bei `Hit`, `Partner` mit `netId != 0`, `SharedPed` mit `netId == 0`, Out-of-World-Koordinaten (`|pos| > kWorldLimit`) oder falsche Paketlängen werden mit `false` verworfen.

### 2.2 `MeleeEvent` (`Ev::Melee = 19`, 30 Bytes)

`Msg::Event (1)` · `Ev::Melee (1)` · `seq (4)` · `kind (1)` · `target (1)` · `targetNetId (2)` · `weapon (4)` · `actionHash (4)` · `timeMs (4)` · `heading (u16 rad)` · `impulse (3×i16 0,01 m/s)`.

### 2.3 `AimOrMeleeState` (`Msg::AimOrMelee = 13`, 15 Bytes)

`Msg::AimOrMelee (1)` · `timeMs (4)` · `flags (1)` · `target (1)` · `targetNetId (2)` · `weapon (4)` · `swingSeq (2)`.

- **Rate:** `0 Hz` im Leerlauf, sofort bei Zustands-/Zielwechsel, max. `5 Hz` (`200 ms`) während aktivem Nahkampf. Voll `.lzlg`-kompatibel (bestehende Aufnahmen bleiben unverändert lesbar).

---

## 3. Schadensformel, Bündelung & Schutzmechanismen

1. **Same-Tick-Bündelung (Schrotflinten / SMGs bei ~19 Hz):**
   Mehrere lokale Treffer innerhalb desselben Skript-Ticks auf dasselbe `(target, netId)` werden in `CombatSync` zu einem einzigen `DamageEvent` summiert (`hitsAggregated++`), die Flags per OR vereinigt und Kopfschuss-Knochen priorisiert.
2. **Sliding-Window-Ratenbremse & Deduplizierung:**
   - Maximal `16` ausgehende Treffer pro Sekunde (überlaufsicher über `timeDiff`), darüber `hitsRateDropped++`.
   - 64er `hitId`-Dedup-Ring für `Ev::Damage`, 32er `seq`-Dedup-Ring für `Ev::Melee`.
3. **Kopfschuss-Multiplikatoren & GTA-VI-6-Zonen-Rüstung (`applyDamageToVitals`):**
   - Bekannte Kopf-/Nacken-Knochen (`31086`, `39317`, `12844`, `65068`) setzen `kDmgFlagHeadshot`: `2,0×` auf NPCs, `1,5×` auf den Partner bei aktivem Friendly Fire.
   - `armourZoneForBone` ordnet den Trefferknochen einer der 6 GTA-VI-Rüstungszonen (`0..5`: Kopf, Torso, Arme, Beine) zu. Ist die Zielzone aktiv (`max > 0 && cur > 0`), absorbiert sie zuerst; sonst greift der Fallback auf die erste aktive Zone. Unbelegte `-1/-1`-Slots werden niemals überschrieben. Der Restschaden wird von `curHp` abgezogen (Klemme bei `0`).
4. **Friendly Fire (S5.9 — Defense in Depth):**
   - Standardmäßig `friendly_fire=0`.
   - Der Host sendet seine Einstellung beim Verbinden und bei jedem Umschalten zuverlässig über `DamageOp::FriendlyFireSync` an den Gast.
   - Effektives Friendly Fire beim Gast ist `localFF && hostFF`; sowohl Sender (`queueLocalHit`) als auch Empfänger (`onDamageEvent`) blockieren Partnertreffer unabhängig voneinander (`friendlyFireBlocked++`), sobald Friendly Fire aus ist.

---

## 4. Einstellungen (`LuzLink.ini` `[combat]` & F4)

| Schlüssel (`[combat]`) | Standard | F4 / Manifest | Wirkung |
|---|---|---|---|
| `damage` | `1` | Manifest | Autoritative Treffer- & Schadens-Sync (S5.6) |
| `friendly_fire` | `0` | **F4 → Einstellungen** & Manifest | Friendly Fire (S5.9, vom Host synchronisiert) |
| `melee` | `1` | Manifest | Nahkampf- & Takedown-Sync (S5.5) |
| `death_confirm` | `1` | Manifest | Zuverlässige NPC-Todesbestätigung `Killed` (S5.7) |
| `wanted_hook` | `1` | Manifest | Meldet Gast-Angriffe auf geteilte NPCs/Cops an S3.4 |
| `damage_probe` | `0` | Manifest | Ausführliches Diagnose-Logging in `LuzHook.log` |

---

## 5. Diagnose & Ein-PC-Tests (`fakepeer`)

- **F4 → Diagnose → „Kampf & Nahkampf (S5.5/S5.6)“:** Zeigt Treffer S/E, gebündelte Schrot-Treffer, blockiertes Friendly Fire, angewendete NPC-/Partner-Treffer, S5.7-Todesbestätigungen sowie Nahkampf- und Takedown-Zähler.
- **`diag-*.txt`:** Eigener Block `Combat & Melee (S5.5/S5.6)`.
- **`netlog-*.csv`:** Spalten `melee_in,melee_out,ev_dmg_in,ev_dmg_out,ev_melee_in,ev_melee_out`.
- **Automatisierte Ein-PC-Prüfung:**
  - `build/s56/Release/coretest.exe` (`tests/damage.inc`: Codecs, 256× Junk-Fuzzing, 6-Zonen-Rüstung, Aggregation, Ratenbremse über 32-Bit-Zeitüberlauf, Friendly-Fire-Defense-in-Depth, 30-%-Verlust über `SimNet`, `.lzlg`-Roundtrip).
  - `python -I tools/test-damage.py build/s56` (Zwei-Prozess-UDP-Test auf freiem Port `0` mit `--scenario damage` unter LAN & 15 % DSL-Verlust sowie `--scenario melee` unter 15 % Verlust).
  - Spieltests im Spiel: [C01–C06 in docs/live-tests.md](live-tests.md#s55--s56-nahkampf-takedowns-treffer--schaden-port-27328-konzept).
