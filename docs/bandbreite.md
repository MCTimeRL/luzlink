# S1.8 · Bandbreite, Senderaten und Prioritäten

Stand: 2026-12-13 (`0.10.0`–`0.13.0`). Masterplan: [masterplan.md](masterplan.md) S1.8. Code:
`core/include/luzlink/pacer.h`, `core/src/pacer.cpp`, `core/include/luzlink/link.h`, `core/src/wire.cpp`.
Spieltests: `T83–T85` in [live-tests.md](live-tests.md) (**bestanden**).

---

## 1. Ziel

Auch mit bis zu 128 geteilten Entities pro Seite ([S3.1](entities.md)) und begrenztem Upload soll die eigene Figur flüssig bleiben, ohne den UDP-Kanal zu überfahren oder zuverlässige Ereignisse ([S1.2](kanal.md)) auszubremsen.

## 2. Kanäle, Raten und Prioritäten (`Pacer`)

Jeder unzuverlässige Zustandsstrom gehört zu einem `Channel` mit Basisrate, Mindestrate und Paketpriorität (`priorityOf(Channel)` — kleinere Zahl = wichtiger):

| Kanal (`Channel`) | Priorität | Vollrate | Mindestrate | Verwendung & `Link::send`-StateKey |
|---|---|---|---|---|
| `Self` | `0` (höchste) | `30 Hz` (`[ghost] rate`) | `10 Hz` | Eigene Figur (`Msg::Ped`, Key `1`), laufende Pose (`Msg::Animation`, Key `5`), später `Msg::StorySync` (Key `11`) |
| `Vehicle` | `1` | `30 Hz` | `10 Hz` | Gefahrenes Auto (`Msg::Vehicle`, Key `2`; geteiltes Fahrer-Auto `0x10000 \| NetId`), später `Msg::VehicleDetail` (Key `7`) |
| `Combat` | `2` | `30 Hz` | `10 Hz` | Waffe/Schüsse (`Msg::Combat`, Key `3`), Vitalwerte (`Msg::Vitals`, Key `6`, eigenständig 1–5 Hz gedrosselt), später `Msg::AimOrMelee` (Key `8`) |
| `Near` | `3` | `20 Hz` | `5 Hz` | Geteilte Entities ≤ 50 m (`0x10000 \| NetId`, [S3.1](entities.md)) |
| `Far` | `4` | `2 Hz` | `1 Hz` | Geteilte Entities ab 300 m (`Pacer::rateFor(metres)` interpoliert linear `20 Hz → 2 Hz` zwischen `50 m` und `300 m`) |
| `World` | `5` (niedrigste) | `1 Hz` | `0,5 Hz` | Weltuhr & Wetter (`Msg::World`, Key `4`), später `Msg::FarPresence` (Key `9`) & `Msg::Population` (Key `10`) |

> **Laufzeit-Hinweis (VODKA):** Da der aktive Spiel-Skript-Fiber im Story-Build real oft mit **~17–21 Ticks/s** läuft, ist die effektive Emissionsrate eines 30-Hz-Kanals im Spiel auf höchstens einen Zustand pro Fiber-Tick begrenzt.

## 3. Staukontrolle (`Pacer::observe`)

Ein gemeinsamer Skalierungsfaktor `scale` (`0.25 .. 1.00`) regelt alle Kanäle proportional herunter, ohne dass ein Kanal jemals unter seine Mindestrate (`Self >= 10 Hz`) fällt:

- **Überlast erkannt (`congested`):** Schneller Paketverlust `Stats::recentLoss > 3 %` (exponentieller gleitender Schnitt mit Gewicht `1/16` pro Paket, reagiert nach wenigen Paketen statt über ein träges 256er-Fenster, Fix aus `T83`) **oder** `rttMs > bestRtt + 150 ms`.
- **Reaktion:** Höchstens einmal pro Sekunde Multiplikation mit `0,70` (Minimum `0,25`).
- **Erholung:** Jede ruhige Sekunde ohne Überlast hebt `scale` wieder um `+0,10` bis `1,00` an.

## 4. Upload-Budget & Schlüssel-Ersetzung (`Link::setStateBudget`)

- In `F4 → Einstellungen → Upload-Grenze` (`[net] upload`, in kB/s; `0` = unbegrenzt) lässt sich eine Obergrenze für Zustandsdaten setzen.
- Zuverlässige Ereignisse (`Ev`), Acks und Pings zählen **nicht** gegen das Zustandsbudget — sie sind klein und haben Vorrang.
- Reicht das Budget in einem Frame nicht für alle fälligen Zustände, sendet `Link::flush()` nach Priorität sortiert die wichtigsten zuerst. Zurückgehaltene Zustände (`Stats::statesHeld`) warten genau einen Frame; kommt vor dem Versand ein neuerer Zustand mit demselben `key` herein, ersetzt er den wartenden (`Stats::statesDropped`) — es entsteht niemals ein Rückstau alter Positionen.
- Verschwindet eine geteilte Entity oder wechselt sie den Besitzer (`Hide`, `Delete`, `Give`), verwirft `Link::cancelState(0x10000 | id)` sofort jeden noch wartenden Zustand dieser ID.

## 5. Kompakte Kodierung

- **Modell-Elision:** Das 64-Bit-Modell (`8 Byte`) wird in `PedState` und `VehicleState` nur bei Änderung sowie einmal pro Sekunde als Auffrischung mitgeschickt (`hasModel`-Bit im Bewegungs-/Flag-Byte). Dadurch schrumpft `PedState` im Regelfall von `38` auf **`30 Byte`** und `VehicleState` von `39` auf **`31 Byte`** — ältere `.lzlg`-Aufnahmen bleiben anhand der Nachrichtenlänge voll kompatibel.
- **Unveränderte S3.1-Entities:** Ruhende geteilte Objekte/Autos senden keinen Hochfrequenz-Strom, sondern nur eine 1-Hz-Auffrischung (`lastFull` in `EntitySync::publish`), und leere Mod-/Kit-Listen kosten `0` Zusatzbytes.
