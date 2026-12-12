# Netcode im Story-Build und was LuzLink daraus nimmt

Build 1.0.2.1 (`game_scarlett_master.exe`, PE `1794606036`), offline gelesen am 2026-12-12 mit
`luzhook\tools\native_handler.py`. Status: **gelesen, nicht im Spiel geprüft** (das Ergebnis ist eindeutig genug).

## 1. Die NETWORK-Natives sind Stubs

| Native | Handler | Verhalten |
|---|---|---|
| `NETWORK_HAS_CONTROL_OF_NETWORK_ID` | `0x4C14EE0` | schreibt immer `1` |
| `NETWORK_GET_ENTITY_IS_NETWORKED` | `0x4C14A70` | schreibt immer `0` |
| `NETWORK_REQUEST_CONTROL_OF_NETWORK_ID` | `0x4C152B0` | nimmt das Native-Lock (`0x4B40`) und gibt es frei (`0x4D9DAB0`), sonst nichts |
| `NETWORK_IS_PLAYER_ACTIVE` | `0x4C15140` → `0x6382F0` | `test cl, cl; sete al`: wahr nur für Spieler 0 |

Alle vier haben den üblichen Rahmen (Id-Abfrage bei negativem Zellenzähler, Lock, Unlock), aber keinen Netz-Code.

## 2. Keine Spiel-Netcode im Binary erkennbar

- Kein RTTI-Name einer Spielklasse ist im Binary (weder `CPed` noch `CNetObj*`, `netObjectMgr`, Sync-Trees). Die 133
  RTTI-Einträge stammen aus der MS-Laufzeit und dem Xbox-GDK. Das Fehlen der Net-Namen beweist für sich nichts, die
  Stubs oben schon.
- Vorhanden ist nur Plattform-Code des GDK: `MultiplayerActivityService`, `MultiplayerManager`,
  `XNetworkingQueryPreferredLocalUdpMultiplayerPortAsync`. Das ist Xbox-Live-Präsenz, keine Spielsynchronisation.

**Folge:** Der FiveM-Weg (die Synchronisation des Spiels wiederverwenden, nur den Transport tauschen) ist in diesem
Build zu. LuzLink synchronisiert selbst.

## 3. Nebenfund: Entities löschen

`DELETE_ENTITY` (`0x42E65B68B32C7387`, Handler `0x3C06FF0`) nimmt **eine** Zelle: einen **Zeiger auf die 16-Byte-
Referenz**. Der Handler ruft `0x3C353C0` (`xor edx, edx; jmp 0x5ABEE50`), und dort:

- liest es `[rcx]` und `[rcx+8]` (die Referenz) und löst sie auf (`0x350170`);
- prüft es, ob das Entity dem **aufrufenden Skript** gehört (`call [vtable+0x38]` gegen `0xA54D90`); sonst nichts;
- löscht es und **nullt die Referenz** am Zeiger (`vmovups [rsi], xmm0`).

Das heißt für LuzLink und LuzHook:

- Aufruf: `lh::invoke<void>(0x42E65B68B32C7387, (uint64_t)&entity)`. Danach ist `entity` null, wenn gelöscht wurde
  (`game::deleteEntity`).
- Nur, was im selben Skript-Thread erzeugt wurde, lässt sich löschen. LuzHook tickt alle Plugins im gewählten Thread
  und spawnt dort, also passt das. Wird der Thread neu gewählt (er endet), sind ältere Puppen nicht mehr „unsere".
  Dann versteckt LuzLink sie und gibt sie frei (`SET_ENTITY_AS_NO_LONGER_NEEDED`, ebenfalls ein Zeiger).
- `SET_ENTITY_AS_NO_LONGER_NEEDED` (`0x3C13010`) hat dieselbe Form (eine Zelle, an `0x1556AA0` weitergereicht).

Im Spiel zu bestätigen: T07 in [../live-tests.md](../live-tests.md).
