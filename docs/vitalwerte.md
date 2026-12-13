# S2.7 · Gesundheit, Rüstung, Ausdauer

Synchronisiert Leben, Körperzonen-Rüstung und Ausdauer zwischen beiden Spielern, hält die Puppe lokal zuverlässig unverwundbar und legt die saubere Schnittstelle für Partner-HUD ([S10.8](masterplan.md)) und Treffer-/Schadenssync ([S5.6](masterplan.md)) an.

## 1. GTA-VI-Befund (Natives)

| Wert | GTA-VI-Natives | Besonderheit |
|---|---|---|
| **Gesundheit** | `ENTITY::GET_ENTITY_HEALTH`, `GET_ENTITY_MAX_HEALTH`, `IS_ENTITY_DEAD`, `SET_ENTITY_HEALTH` | Ganzzahlig (z. B. `200/200`). `PedState::health` (0–100 %) bleibt als Fallback für ältere Aufnahmen erhalten. |
| **Rüstung (6 Körperzonen)** | `PED::VI_GET_PED_VITAL(ped, 0..5)`, `VI_GET_PED_VITAL_MAX(ped, 0..5)`, `VI_SET_PED_VITAL(ped, val, i)` | GTA VI hat kein einzelnes GTA-V-`GET_PED_ARMOUR`. Ohne Rüstung liefern alle Zonen `-1/-1`. `ArmourZones::aggregate()` summiert nur Zonen mit `max > 0` zu Ist/Max. Bei jeder Änderung schreibt `LocalReader` eine Einmal-Diagnosezeile ins `LuzHook.log` (max. 32 pro Sitzung, 5 s Abstand). |
| **Ausdauer** | `PED::_GET_PED_STAMINA`, `_GET_PED_MAX_STAMINA`, `_CHANGE_PED_STAMINA` | Figuren- und Stat-abhängiger Float (live beobachtet: ~`40,8`–`44,2`). Auf der Leitung in Zehnteln (`uint16_t`, Faktor `10`, 0,1-Auflösung). |
| **Unverwundbarkeit** | `ENTITY::SET_ENTITY_INVINCIBLE`, `SET_ENTITY_CAN_BE_DAMAGED`, `GET_ENTITY_CAN_BE_DAMAGED` | Die Puppe behält `INVINCIBLE=TRUE` **und** `CAN_BE_DAMAGED=TRUE` (plus defensives Auffüllen lokaler LP), damit lokale Treffer für S5.6 weiter registriert werden können, ohne die Puppe lokal zu töten. |

## 2. Protokoll & Bandbreite

Statt den 30-Hz-`PedState` aufzublähen (und `.lzlg`-Aufnahmen zu brechen), laufen Vitalwerte über eigene, kompakte Pakete (`core/include/luzlink/vitals.h`, `core/src/vitals.cpp`):

- **Zustandsnachricht `Msg::Vitals = 10` (18 Bytes):**
  `[Msg::Vitals (1)] [timeMs (4)] [health (2)] [healthMax (2)] [armour (2)] [armourMax (2)] [stamina×10 (2)] [staminaMax×10 (2)] [flags (1)]`
  - `flags`: `kVitalDead` (Bit 0), `kVitalArmourEquipped` (Bit 1), `kVitalArmourBroken` (Bit 2), `kVitalExhausted` (Bit 3), `kVitalInvincible` (Bit 4).
  - State-Key im `Link`: `6` (Priorität `Channel::Combat` = 2).
- **Zuverlässiges Ereignis `Ev::Vitals = 13` (20 Bytes):**
  `[Msg::Event (1)] [Ev::Vitals (1)] [VitalTransition (1)] [VitalsState-Body (17)]`
  - Übergänge: `Initial` (sofort bei Verbindung), `Died` (lebend → tot), `Respawned` (tot → lebend), `ArmourBroken` (Rüstung > 0 → 0).
- **Sende-Regel (`VitalsSender`, „1 Hz oder bei Änderung“):**
  - Ruhezustand: 1 Hz Heartbeat (**18 B/s**).
  - Leben oder Rüstung ändert sich (≥ 2 Punkte oder ≥ 2 %, oder Max-Wechsel): sofortiger Zustand.
  - Nur Ausdauer ändert sich (≥ 5 % oder Erschöpfungsgrenze ≤ 10 %): gedrosselt auf max. 5 Hz (200 ms).
  - Kritische Übergänge (`Initial`, `Died`, `Respawned`, `ArmourBroken`): zusätzlich zuverlässig über `Ev::Vitals`.
- **Empfang (`VitalsTracker`):**
  - Verwirft verspätete Pakete (`timeDiff < 0`), dedupliziert gleichzeitige `Msg::Vitals` + `Ev::Vitals` (kein doppelter Tod-/Respawn-Hinweis), fällt bei älteren `.lzlg`-Aufnahmen oder älteren Peers sauber auf `PedState::health` zurück und misst `lastDamagedAgeMs()` für den kurzen roten Treffer-Rahmen.

## 3. Verhalten im Spiel

- **Namensschild über dem Partner:** Schlanker Lebensbalken (grün > 55 %, gelb 26–55 %, rot ≤ 25 %, „TOT“/„DOWN“ bei 0), bei angelegter Rüstung zusätzlich ein Cyan-Balken darunter; kurzer roter Rahmenblitz (350 ms) bei Treffern.
- **F4-Karte (Sitzung & Verbindung):** Eigene Zeile **Partner-Vitalwerte** mit LP/Rüst/Ausd-Prozent + Balken; im Detailbereich exakte Ist/Max-Werte des Partners und der eigenen Figur.
- **Feed-Meldungen:** Kurzer Hinweis bei Partner-Tod („… ist am Boden“) und Respawn („… ist wieder auf den Beinen“).
- **Puppe & S5.6-Hook:** Unverwundbar (kein lokaler Tod durch Verkehr, Explosionen oder Beschuss). Bei `remoteVitals.dead()` stoppt die Puppe Bewegung/Aufträge, ohne lokal getötet zu werden (Ragdoll bleibt allein `Move::Ragdoll` vorbehalten). `Puppet::pollHit()` beobachtet lokale Treffer (`HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY`, `GET_PED_LAST_DAMAGE_BONE`, `_GET_LAST_DAMAGE_DEALT_BY_ENTITY`), leert den Schadenszustand und loggt ihn gedrosselt für S5.6.
- **Charakterwechsel (S2.1 `Body`):** `Loadout` sichert und überträgt neben Leben und Fahndung jetzt auch Ausdauer-Anteil (`staminaRatio`) und alle 6 Körperteil-Rüstungszonen (`ArmourZones`).
- **Diagnose (S1.9):** `TrafficLog` zählt `MsgKind::Vitals` und `EvKind::Vitals` pro Sekunde (auch im CSV als `vitals_in,vitals_out,ev_vitals_in,ev_vitals_out`, im F4-Diagnose-Tab und im Snapshot-Header).

## 4. Testen ohne zweiten PC (`fakepeer`)

```powershell
# 16-s-Durchlauf neben dir: Sprint/Ausdauer -> Rüstungsbruch -> wenig LP -> Tod -> Respawn
.\build\Release\fakepeer.exe --scenario vitals --verbose

# Feste Werte prüfen (z. B. 35 % LP, 60 % Rüstung, 20 % Ausdauer)
.\build\Release\fakepeer.exe --health 35 --armour 60 --stamina 20 --verbose
```

## 5. Schnittstellen für Folge-Säulen

- **S10.8 Partner-HUD:** Liest direkt `View::peerVitals`, `View::peerVitalsValid`, `View::peerVitalsDetailed`, `View::peerDamagedAgeMs` und `View::tagMetres` — keine weiteren Netz- oder Game-Änderungen nötig.
- **S5.6 Treffer und Schaden:** Hängt sich direkt an `Puppet::pollHit()` (`PuppetHit{timeMs, weapon, bone, damage, byLocalPlayer}`) und nutzt `VitalsState::healthMax` / `armourMax` für echte Schadenswerte.
