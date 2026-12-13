# S2.5 · Blick und Kopf

Stand 13.12.2026 · [Engine-Befunde](research/s28s8.md) · [Spieltests](live-tests.md#s25-s28-s81--s85--blick-stimme-host-stand-aktivierung--figurenwechsel-schutz-ports-27324--27334)

Die Partner-Puppe dreht Kopf und Blick weich dorthin, wohin der Partner schaut — und schaut dir direkt in die Augen, wenn er in deine Richtung blickt. Standardmäßig **aktiv** (`[ghost] look=1`, im F4-Menü unter *Einstellungen* umschaltbar).

## Datenquelle (`Msg::Combat = 5`)

Jeder `CombatState` trägt `aim`: einen Punkt 50 m entlang der Kamera des Senders (`readCombat`). Es wird keine neue Nachricht benötigt.

## Glättung, Augenkontakt & Ziel-Vorrang (`core/include/luzlink/look.h`)

`LookSmoother` baut auf `lookFor(...)` auf und verhindert hektisches Kopfschütteln bei schnellen Kameraschwenks:

- **Winkelgeschwindigkeits-Begrenzung:** maximal `160°/s` Nachführgeschwindigkeit (keine ruckartigen Kopf-Snaps).
- **Totzone:** `2,5°` unterdrücken Mikrozittern im Stand.
- **Augenkontakt-Hysterese (`350 ms`):** Führt die Blicklinie näher als `1,5 m` am lokalen Kopf vorbei (Abstand `< 25 m`, vor der Kamera, innerhalb `100°` zum Körper), rastet `atYou` sauber ein und flackert am Kegelrand nicht.
- **Strikter S5.3-Ziel-Vorrang:** Sobald die Puppe zielt oder schießt (`aiming`), gibt `LookSmoother` die Kopf-IK sofort frei (`yieldedToAim`), damit die S5.3-Zielhaltung nicht überschrieben wird.

## Engine-Ausführung (`plugin/game.cpp`, `Puppet::lookAround`)

- **Hybride Kopf-IK (`SET_IK_TARGET`):**
  - Bei **Augenkontakt (`atYou`)** bindet `SET_IK_TARGET(ped, 1, localPlayer, 31086 /* SKEL_Head */, {0,0,0}, 0, 320, 450)` direkt an den Kopfknochen des lokalen Spielers.
  - Bei **freiem Blick** zeigt `SET_IK_TARGET(ped, 1, 0, -1, smoothPoint, 0, 250, 250)` auf den geglätteten Weltpunkt.
  - Beim Abschalten oder Ziel-Vorrang räumt das verifizierte null-sichere `TASK_CLEAR_LOOK_AT` (`0x4E646976F07FB0E2`) offene Blick-Tasks sauber auf.
- **Warum kein `TASK_LOOK_AT_ENTITY` (`0x794E332BFAC1C285`):** Das Offline-Disassembly von `0x044C7530 → 0x044E1620` zeigte, dass Parameter 2 und 3 in GTA VI 1.0.2.1 interne RAGE-Objektzeiger erwarten (`[rdi+0x2C]`, `[rbx+8]`). Ein Aufruf mit normalem `Entity`-Handle führt zum Absturz und wird daher strikt vermieden.

## Diagnose & Prüfung

- **F4 → Diagnose → Blick, Stimme & Wechsel (S2.5/S2.8/S8.5)** sowie Block `Look & Speech (S2.5/S2.8) + Switch (S8.5)` in `diag-*.txt` zeigen Aktivität, Augenkontakt-Anteil und Ziel-Vorrang.
- Offline-Unit-Tests in [`tests/s28s8.inc`](../tests/s28s8.inc) (`build/s28s8`).
