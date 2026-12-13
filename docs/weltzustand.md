# S3.9: Laufzeit-Weltzustand der Story (IPLs & Interior-EntitySets)

Stand: 2026-12-13 · Protokoll 5 · Reserviert: `Ev::WorldState = 31`, INI `[world]`, Testport `27329`.
Engine- & Disassembly-Belege: [docs/research/weltzustand.md](research/weltzustand.md).

---

## 1. Ziel & Einordnung gegenüber S8.1

Der vollständige Story-Spielstandstransfer zwischen Host und Gast kommt in Stufe 4 mit **S8.1** (`Ev::SaveTransfer = 27`). Bereits **ohne S8.1** stellt **S3.9** sicher, dass dynamische Weltveränderungen des Hosts zur Laufzeit — freigeschaltete oder entfernte Map-IPLs sowie aktive Interior-EntitySets (z. B. geöffnete/umgebaute Innenräume) — live an den Gast gespiegelt und beim Verlassen sauber auf den Ursprungszustand des Gasts zurückgerollt werden.

---

## 2. Protokoll (`Ev::WorldState = 31`)

Über den zuverlässigen, geordneten Kanal (`Link::post`):

| Aktion | Richtung | Inhalt |
|---|---|---|
| `Snapshot (1)` | Host → Gast | Vollständiger aktueller Stand (bei Beitritt, Reconnect oder `AckRequest`): `epoch`, `seq`, 64-Bit-`storyDigest`, bis zu `128` 64-Bit-IPL-Einträge (`hash`, `active`), bis zu `128` Interior-EntitySet-Einträge (`anchorPos` cm-quantisiert, 32-Bit-`setHash`, `active`). |
| `Diff (2)` | Host → Gast | Minimaler Differenzsatz (nur neu aktive, geänderte oder deaktivierte IPLs/EntitySets bzw. geänderter `storyDigest`) — **0 Byte Leerlauf-Traffic**, wenn sich nichts ändert. |
| `AckRequest (3)` | Gast → Host | Gezielte Snapshot-Nachforderung (Hook für Reconnect & S12.6). |

Alle Decoder in `core/src/worldstate.cpp` prüfen Aktions-Enum, `epoch != 0`, Weltgrenzen für `anchorPos`, Non-Zero-Hashes, Listen-Obergrenzen (`<= 128`) und exaktes Paketende streng gegen Junk- und abgeschnittene Pakete.

---

## 3. Engine-Brücke, Hot-Reload & Baseline-Restore

1. **Direktes Auslesen der GTA-VI-1.0.2.1-Tabellen:**
   - `LuzHook` stellt die SEH-geschützten C-Exporte `getActiveIpls` (IPL-Swiss-Table `image + 0x9DF7928 / 0x9DF7930`) und `getInteriorEntitySets` (`CInteriorProxy`-Pool `image + 0x9E576C8`) bereit.
   - `LuzLink.asi` bindet beide dynamisch per `GetProcAddress` ein und bringt **identische SEH-geschützte Direkt-Fallbacks** (über `getGameBase()` + Build-Check `1794606036`) sowie einen optionalen INI-Katalog (`[world] world_extra_ipls=...`) für fremde Builds mit — voll `Einfg`-Hot-Reload-fähig!
2. **64-Bit-IPL-ABI:** `IS_IPL_ACTIVE_HASH`, `REQUEST_IPL_HASH` und `REMOVE_IPL` werden im Plugin immer mit voller 64-Bit-Hash-Zelle über `lh::invoke<...>(id, uint64_t(hash))` gerufen (kein 32-Bit-`Hash`-Abschneiden).
3. **Koordinaten-adressierte Interiors & Nachziehen:** Da `CInteriorProxy`-Handles zwischen Host und Gast abweichen können, löst der Gast jedes EntitySet über `INTERIOR::GET_INTERIOR_AT_COORDS(anchorPos)` auf; noch nicht gestreamte ferne Interiors merkt er sich in einer Warteliste und wendet sie an, sobald er sich auf `< 60 m` nähert.
4. **Saubere Rückstellung beim Gast (Baseline-Tracking):** Vor dem ersten Überschreiben eines IPLs oder Interior-EntitySets merkt sich `WorldStateSync` den ursprünglichen Lokal-Zustand des Gasts (`recordGuestIplBaseline` / `recordGuestSetBaseline`, First-Write-Wins). Beim Verlassen der Sitzung, Verbindungsabbruch oder Reload führt `WorldStateController::reset()` exakt die inversen Operationen aus, sodass der Spielstand/Weltzustand des Gasts unberührt bleibt.
5. **Story-Flow-Digest (S8.1-Frühwarnung):** Über `LuzHook::flowRun` berechnen Host und Gast einen 64-Bit-Digest des aktiven Story-Flows. Weichen beide ab, zeigt LuzLink dem Gast einmalig einen Hinweis im Feed und im F4-Diagnose-Tab.

---

## 4. Einstellungen, Diagnose & Ein-PC-Tests

- **INI (`[world]` in `LuzLink.ini` & `LuzLink.luz.json`):** `world_state=1`, `world_ipls=1`, `world_interiors=1`, `world_state_probe=0`, optional `world_extra_ipls=0x...,0x...`.
- **Diagnose (S1.9):** F4 → Diagnose → **Weltzustand & IPLs (S3.9)**, `diag-*.txt` sowie CSV-Spalten `ev_wstate_in,ev_wstate_out`.
- **Ein-PC-Test (`fakepeer`):**
  - `fakepeer.exe --listen --port 27329 --scenario worldstate --verbose`
  - Automatisierter 2-Prozess-UDP-Test (freier Port `0`, 12 % Verlust): `python -I tools/test-worldstate.py build/s3789`
