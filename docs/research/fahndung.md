# Engine-Forschung: Polizei, Fahndung & Dispatch in GTA VI `1.0.2.1` (S3.4 / F5)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` (GTA VI `1.0.2.1`, Build `1794606036`, PE-Zeitstempel geprüft via `..\luzhook\tools\native_handler.py`).

Dieses Dokument belegt alle für **S3.4 (Polizei und Fahndung)** sowie Forschungsfrage **F5** verwendeten Natives anhand des Offline-Disassemblies — kein Raten aus GTA V.

---

## 1. Kernbefund: `PLAYER`-Fahndungs-Natives arbeiten auf `Entity` (Ped) und `IncidentId`

In GTA V erwarteten viele `PLAYER`-Natives den Spielerindex `0`. In GTA VI `1.0.2.1` ist das **grundlegend anders**:

| Native | Hash | Handler-RVA | Verifizierte ABI / Wirkung |
|---|---|---|---|
| `PLAYER::GET_PLAYER_WANTED_LEVEL` | `0xF6740262543ACD06` | `0x03E885A0` | **`(Entity ped) -> int`**: löst Ped-Entity via `0x526e340` → `0x53c100` → `0x53c150(ped)` (Law-Info) auf und liest Sterne aus `dword [lawInfo + 0x5f2c]`. |
| `PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL` *(Alias `SET_PLAYER_WANTED_LEVEL`)* | `0x88C97E5E37D82C5F` | `0x03E91DB0` | **`(Entity ped, int level) -> void`**: ruft `0x3e952c0` → `0x2367480(ped, level, 1, 1, 1)`. Bei `level == 0` löscht es die Fahndung (`0x2367780`). Bei `level > cur` erstellt es eine Tat mit passendem Score-Delta (`0x9b1520(level)` → `0x5cb85f0`); ist `level > maxWanted` (`0xe6b1b0`), hebt es vorher das Maximum (`0x582f070`). Bei `0 < level < cur` senkt es den Wanted-Score (`0x595d3a0`). |
| `PLAYER::CLEAR_PLAYER_WANTED_LEVEL` | `0x6D738559B1B46693` | `0x03E83400` | **`(Entity ped) -> void`**: löst Ped via `0x526e340` auf → `0x3eb8530` → bereinigt Law-Komponente (`0x5828b60(lawComp, 5, 0)`). |
| `PLAYER::GET_MAX_WANTED_LEVEL` | `0x1D4867B52FB3052E` | `0x03E86760` | **`() -> int`**: liest das globale Fahndungs-Maximum (`0x3eb0d10`). |
| `LAW::GET_WANTED_SCORE` | `0xB7E09B7422A029FE` | `0x03E88620` | **`(Entity ped) -> int`**: liest den numerischen Fahndungswert `dword [lawInfo + 0x5f28]` (`-1` falls ungültig). |

---

## 2. Kritische Entdeckung: Polizei-Dispatch abschalten (`IncidentId` statt Spieler `0`!)

Um beim **Gast** während einer gekoppelten Fahndung die Stern-Anzeige identisch zum Host zu halten, aber **keine doppelten lokalen Polizeistreifen** zu spawnen, wurden alle Dispatch- und Random-Cop-Natives disassembliert:

| Native | Hash | Handler-RVA | Verifizierte ABI / Wirkung |
|---|---|---|---|
| `PED::SET_CREATE_RANDOM_COPS` | `0xFDB2AC92EFD1974D` | `0x04BD5F60` | **`(BOOL toggle) -> void`**: ruft `0x4be37f0` auf und schreibt zwei **persistente globale Bytes** (`[0x6dd58a8] = toggle`, `[0x6dd58aa] = toggle`). **Kein `*_THIS_FRAME`-Native!** Bleibt auch bei ~18–20 Hz VODKA-Skript-Tickrate lückenlos aktiv, bis es explizit mit `TRUE` wiederhergestellt wird. |
| `LAW::_GET_WANTED_INCIDENT_FOR_PED` | `0xC6083B9EAAA46238` | `0x03E88160` | **`(Entity ped, int faction, BOOL includeInactive) -> int`**: ruft `0x20a16f0` → `0x53c150(ped)` → `0x81740(info, faction)` (Standard-Polizeifraktion `faction = 0`, wie in `VI_RAISE_PLAYER_WANTED_LEVEL` bei `0x23674d6: xor edx, edx`) → liefert `int incidentId` (`-1`, wenn kein aktiver Incident). |
| `MISC::IS_INCIDENT_VALID` | `0x2BEDDB95C60D4E45` | `0x03E8BD90` | **`(int incidentId, BOOL includeInactive) -> BOOL`**: prüft Incident-Lookup `0x1397390` und Aktiv-Status. |
| `PLAYER::SET_DISPATCH_COPS_FOR_PLAYER` | `0x7042B9CCAD69C9EC` | `0x03E90440` | **`(int incidentId, BOOL toggle) -> void`** (**Achtung!**): ruft `0x3e966d0` → **`0x1397390(incidentId)`** (Incident-Manager, **nicht** Spielerindex `0`!), prüft `dword [inc + 0x2b58] == 1` (Wanted-Incident) und ruft `0x2f52320(inc, toggle)` auf: setzt Bit 7 von `[inc + 0xb271]`, `[dispatch + 0x4017] = toggle` und `[...+0x1ac4] = toggle ? 0x01010101 : 0`. Ein Aufruf mit `0` wäre ein No-Op! |
| `LAW::_SET_INCIDENT_DISPATCH_ENABLED` | `0x37C62CA51CFFFBFF` | `0x03E90830` | **`(int incidentId, BOOL toggle) -> void`**: ruft `0x3e962c0` → `0x1397390(incidentId)` und schaltet Bit 1 (invertiert) in `[inc + 0x2c20]`. Persistent am Incident. |
| `LAW::_SET_USE_DISPATCH_RESPONSE` | `0x83959D5574D7F0BE` | `0x03E917C0` | **`(int incidentId, BOOL toggle) -> void`**: setzt Bit 35 (`1ULL << 0x23`) in `[inc + 0xb240]` (`0x3e95740`). |

**Konsequenz für LuzLink (Gast im gekoppelten Fahndungsmodus):**
1. Beim Eintritt in gekoppelte Fahndung (`coupled && stars > 0`): `PED::SET_CREATE_RANDOM_COPS(FALSE)` (persistent).
2. Sobald lokal ein Fahndungs-Incident existiert (`int inc = LAW::_GET_WANTED_INCIDENT_FOR_PED(me, 0, FALSE)` mit `inc >= 0 && MISC::IS_INCIDENT_VALID(inc, FALSE)`): `PLAYER::SET_DISPATCH_COPS_FOR_PLAYER(inc, FALSE)` und `LAW::_SET_INCIDENT_DISPATCH_ENABLED(inc, FALSE)` setzen.
3. Beim Entkoppeln (Trennung > Hysterese-Radius), Fahndungsende (`stars == 0`) oder Sitzungsende: `PED::SET_CREATE_RANDOM_COPS(TRUE)` sowie bei noch laufendem eigenem Incident `SET_DISPATCH_COPS_FOR_PLAYER(inc, TRUE)` und `_SET_INCIDENT_DISPATCH_ENABLED(inc, TRUE)` sauber wiederherstellen!
4. `PLAYER::SET_POLICE_IGNORE_PLAYER` (`0x3CDC5451252F7504`, setzt Bit 11 in `[lawComp + 0x10]` + ruft `0x10a2b50`) wird **nicht** als Dispatch-Blocker genutzt, damit die Stern-Anzeige beim Gast nicht unterdrückt oder verworfen wird.

---

## 3. Sichtkontakt, Tatort-Koordinaten & Fluchtstatus

| Native | Hash | Handler-RVA | Verifizierte ABI / Wirkung |
|---|---|---|---|
| `LAW::_GET_IS_PED_SPOTTED_BY_LAW` | `0xEF280E0ED5DFF234` | `0x03E85F00` | **`(Entity ped, int faction=0) -> BOOL`**: ruft `0x5a144a0` → `0x1cc7a70` und prüft Bit 2 (`0x04`) von `[incident + 0xb26e]` (aktiv von Polizei gesehen vs. suchend/graue Sterne). |
| `LAW::_ARE_ANY_LAW_PEDS_AWARE_OF_PED` | `0xCCDE4ED762A365A5` | `0x03E82AF0` | **`(Entity ped) -> BOOL`**: ruft `0x3eb8f60` → `0x3f1440` und liefert `count > 0`. |
| `LAW::_GET_WANTED_LAST_KNOWN_POSITION` | `0x0AD17D3FEACC4526` | `0x03E88470` | **`(int incidentId, BOOL includeInactive) -> Vector3`**: liest `xmmword [incident + 0x2ad0]` (Nullvektor bei ungültigem Incident). |
| `LAW::_SET_INCIDENT_LAST_SEEN_COORDS` | `0xF851225DB2846A9D` | `0x03E90880` | **`(int incidentId, Vector3 coords) -> void`**: ruft `0x3e96290` → `0x2f41010(incident, coords)`, aktualisiert den letzten bekannten Tat-/Sichtungsort am Host-Incident, wenn der Gast in der Nähe ein Verbrechen meldet. |

---

## 4. Polizei-Erkennung für S3.1-Sharing & F5 (Zielerfassung auf Puppe)

| Native | Hash | Handler-RVA | Verifizierte ABI / Wirkung |
|---|---|---|---|
| `PED::_IS_PED_A_COP` | `0xCC532654BF7AE433` | `0x03E8C080` | **`(Entity ped) -> BOOL`**: löst Model-Info via `0x4e59150` (wie `IS_PED_MALE`) auf und prüft Flag-Bit 0 an `[modelInfo + 0x3c]` (`0x4ef62d0`). Kein Fehl-Alias. |
| `VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE` | `0x1A222320871FDED3` | `0x04A89010` | **`(Entity veh) -> BOOL`**: prüft Fahrzeug-Flag `0x79fbb0c5` (`0x506c670`) bzw. Fallback `[vehModelInfo + 0x407] & 4` (`0x56aaba0`). Zusammen mit `VEHICLE::IS_VEHICLE_SIREN_ON` (`0x2BD8340A7E0612F6`) erkennt der Host zuverlässig alle Streifenwagen. |
| `PED::GET_PED_RELATIONSHIP_GROUP_HASH` | `0x9D26A0FB82422FB7` | `0x04BCD6A0` | **`(Entity ped) -> Hash`**: liest `dword` Relationship-Group-Hash des Peds (`0x21454b0` → `0xf31190`). |
| `PED::SET_PED_RELATIONSHIP_GROUP_HASH` | `0x7D62226D37F58B53` | `0x04BDA5D0` | **`(Entity ped, Hash group) -> void`**: validiert `group` vorher über `0x113960` (kein Absturz bei ungültigem Hash) und weist die Gruppe dem konkreten Ped-Handle zu (`0x1742a40`), ohne Story-`PERSCHAR`-Records anzufassen. |

**Umsetzung F5:** Sobald Host und Gast gekoppelt gesucht werden (`coupled && stars > 0`) und `[world] wanted_target_peer=1` aktiv ist, merkt sich der Host die ursprüngliche Relationship-Gruppe der Partner-Puppe und weist ihr die Gruppe von `PLAYER_PED_ID()` zu. Endet die Fahndung oder trennen sich beide Spieler, wird die ursprüngliche Gruppe der Puppe sofort wiederhergestellt. Die In-Game-Verifikation (Feuereröffnung der Host-Polizei auf die Puppe) ist als Spieltest `W05` in [docs/live-tests.md](../live-tests.md) hinterlegt.

---

## 5. Tickrate- & Budget-Bewertung (`OV-03`, `< 1,0 ms`)

- Alle genutzten Setter (`SET_CREATE_RANDOM_COPS`, `SET_DISPATCH_COPS_FOR_PLAYER`, `_SET_INCIDENT_DISPATCH_ENABLED`, `SET_PED_RELATIONSHIP_GROUP_HASH`, `VI_RAISE_PLAYER_WANTED_LEVEL`, `CLEAR_PLAYER_WANTED_LEVEL`) sind **persistent** — kein einziges `*_THIS_FRAME`-Native wird benötigt. Damit treten bei real ~17–21 Hz VODKA-Skript-Ticks keinerlei Lücken auf.
- Die Incident-Prüfung und das S3.1-Polizei-Sharing laufen gedrosselt (4–5 Hz, eingebettet in den bestehenden `SharedWorld`-Scan ohne zusätzlichen `GET_PED_NEARBY_*`-Aufruf) und benötigen deutlich unter `0,05 ms` pro Tick.
