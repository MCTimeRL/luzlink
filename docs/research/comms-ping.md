# Offline-Engine-Verifikation: S10.4 (3D-Pings) & S10.8* (Bildschirmrand-Kompasspfeile)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` (GTA VI `1.0.2.1`, Build `1794606036`) · Tool: `..\luzhook\tools\native_handler.py` + Capstone x64.

---

## 1. Verifizierte Natives für S10.4 (3D-Ping-Raycast)

Alle Kamera- und Projektions-Natives (`CAM::GET_FINAL_RENDERED_CAM_COORD`, `CAM::GET_FINAL_RENDERED_CAM_ROT`, `GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD` mit `alignas(16) float[4]`) waren bereits in `plugin/game.cpp`, `plugin/comms.cpp` und `plugin/main.cpp` verifiziert und im Einsatz. Für den einmaligen Tastendruck-Raycast (`0 ms` Grundlast im Leerlauf) wurden die beiden `SHAPETEST`-Natives offline gegen `game_scarlett_master.exe` geprüft:

| Native | Hash | Handler | Status | Verifiziertes ABI / Ausgabepuffer |
|---|---|---|---|---|
| `SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE` | `0x5CE1AA79C886F927` | `0x04462E00` → `0x0447E110` | **corroborated · SICHER** | 8 Zellen: `(Vector3 from, Vector3 to, int flags, Entity ignore, int options) -> int handle`. Intern kopiert der Handler `from`/`to` über `vmovups` und das 16-Byte-`Entity` über `vmovups` (mit `vptest`-NULL-Prüfung bei leerer Entity). |
| `SHAPETEST::GET_SHAPE_TEST_RESULT` | `0xAEF704E212175383` | `0x0445F390` → `0x01ABA1A0` | **corroborated · SICHER (mit `alignas(16)`!)** | 6 Zellen: `(int handle, int* hit, Vector3* endCoords, Vector3* surfaceNormal, Entity* entityHit, BOOL filterWorldEntities) -> uint32_t status` (`2` = fertig). |

### Kritischer ABI-Befund in `GET_SHAPE_TEST_RESULT` (`0x01ABA1E7..0x01ABA299`)

Die Disassembly der Schreib-Sektion von `0x01ABA1A0` zeigt zwingende Ausrichtungsanforderungen für `OV-17`/`OV-19`:

```asm
01ABA21F  mov      dword ptr [rbx], r8d          ; p1 (hit): 4-Byte-Write (alignas(16) int hit[4] empfohlen)
01ABA22C  vmovaps  xmmword ptr [rdi], xmm0       ; p2 (endCoords): ALIGNED 16-Byte XMM-Write!
01ABA236  vmovaps  xmmword ptr [rsi], xmm0       ; p3 (surfaceNormal): ALIGNED 16-Byte XMM-Write!
...
01ABA265  call     0x2a6520                      ; p4 (entityHit): 16-Byte Entity-Ref
01ABA26C  test     bpl, bpl                      ; p5 == TRUE: filtert Nicht-Ped/Veh/Obj-Entities (Bitmaske 0x1C)
01ABA28A  vmovups  xmmword ptr [rsi], xmm0       ; setzt p4 bei Nicht-Entity sauber auf 0
```

**Konsequenz für `plugin/comms.cpp`:**
- `hit`, `endCoords`, `surfaceNormal` und `entityHit` **müssen** mit `alignas(16)` (jeweils 16 Byte groß) übergeben werden, da `01ABA22C` und `01ABA236` `vmovaps` verwenden (nicht ausgerichteter Stack-Zeiger würde `0xC0000005` auslösen und den globalen Spinlock `[0x0AAD44E0]` leaken!).
- Mit `p5 = TRUE` liefert `entityHit` nur echte Spiel-Entities (Ped/Vehicle/Object, Bitmaske `0x1C`), während Gebäude-/Boden-Treffer `entityHit = {}` sauber genullt zurücklassen.
- Der Raycast wird **nur genau einmal beim Druck der Ping-Taste** ausgeführt (niemals pro Frame).

---

## 2. Ping-Ton ohne Engine-Soundbank-Risiko

Statt unbestätigter GTA-VI-Soundbank-Strings (`AUDIO::PLAY_SOUND_FRONTEND`), die je nach geladener Bank stumm bleiben oder falsche Parameter erwarten können, erzeugt `plugin/comms.cpp` einmalig beim Laden zwei winzige In-Memory-PCM-WAV-Puffer (~4 KB, 16-bit/22050 Hz Mono: heller Zwei-Ton-Chime `880→1175 Hz` für normalen/Entity-Ping und Doppelpuls `660→880 Hz` für Gefahren-Ping) und spielt sie komplett asynchron über `PlaySoundW(buf, nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT)` (`winmm.lib`, bereits über `luzlink-luzui` gelinkt). Das berührt weder den Engine-Spinlock `[0x0AAD44E0]` noch blockiert es den Skript-Fiber (`< 0,02 ms`) und lässt sich über `[comms] ping_sound=0` abschalten.

---

## 3. S10.8* Bildschirmrand-Kompasspfeile (Null zusätzliche Natives)

Die Bildschirmrand-Pfeile benötigen **keinen einzigen neuen Spiel-Native-Aufruf**:
- Für den **Partner** sind `tagShown`, `tagX`, `tagY` (aus `toScreen` in `main.cpp`), `partnerBearing` und `partnerDistanceM` bereits vorhanden.
- Für aktive **S10.4-Pings** (höchstens 2 gleichzeitig) nutzt `main.cpp` exakt das bereits verifizierte `toScreen(...)` (`GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD` mit `alignas(16) float[4]`) sowie `bearingTo(...)` aus `core/src/comms.cpp`.
- Die Projektion auf den Bildschirmrand (`computeEdgeArrow`) liegt vollständig spielunabhängig in `luzlink-core` (`core/src/comms.cpp`) und wird im Render-Thread (`plugin/card_comms.cpp`) gezeichnet.
