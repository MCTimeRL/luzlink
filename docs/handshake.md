# S1.3 Handshake und Versionen

Stand 2026-12-12, LuzLink 0.7.0, Protokoll 5. Baut auf dem Kanal auf ([kanal.md](kanal.md)).

## Ziel

Nur Spiele, die wirklich zusammenpassen, verbinden sich. Passt etwas nicht, sagt die Karte in einem Satz, **was**
nicht passt, **wer** was hat und **was zu tun ist**. Kleine Unterschiede, die das Spiel nicht kaputt machen,
blockieren nicht, sie werden aber angezeigt.

## Was jede Seite von sich sagt

| Wo | Feld | Neu | Wozu |
|---|---|---|---|
| Hello / Welcome (im Handshake, in die Schlüssel eingebunden) | Protokoll | | Gleiches Paketformat |
| | Sitzung | | Neustart erkennen |
| | Spiel-Build | | Gleiche Natives und Adressen |
| | LuzHook-Version | | Gleiche Hook-Fähigkeiten |
| | **LuzLink-Version** | ✓ | Gleiches Verhalten (gleiche Ereignisse, gleiche Regeln) |
| | Figur (Lead) | | Wer spielt wen |
| | Name | | Anzeige |
| Profil-Ereignis (gleich nach dem Verbinden, verschlüsselt) | **Mods** (Name + Version jedes eingeschalteten Mods) | ✓ | Gleiche Welt (World Smith & Co.) |
| | Später: Story-Fortschritt | | S8.1 |

Die Mod-Liste geht als Ereignis, nicht im Hello: Sie kann lang sein, und ein Hello muss in ein Paket passen.

## Die Regeln (`compat.h`, ohne Spiel getestet)

| Prüfung | Gleich | Anders | Stufe |
|---|---|---|---|
| Protokoll | ✓ | Host weist ab: „anderes Protokoll“ | **Sperre** |
| Spiel-Build | ✓ | Host weist ab: beide Builds genannt | **Sperre** (beide bekannt) |
| LuzLink Haupt-/Nebenversion (0.7.x) | ✓ | Host weist ab: beide Versionen genannt | **Sperre** |
| LuzLink Patch (0.7.1 / 0.7.2) | ✓ | Hinweis | Warnung |
| LuzHook-Version | ✓ | Hinweis | Warnung |
| Figuren | einer Lucia, einer Jason | beide dieselbe: „wechselt einer die Figur“ | Warnung |
| Mods | gleiche Liste, gleiche Versionen | fehlt bei einem / andere Version, je Mod | Warnung |

- **Sperre** heißt: Der Host antwortet mit Refuse. Das Refuse trägt jetzt Build, LuzLink- und LuzHook-Version des
  Hosts, damit der Gast es genau sagen kann. Abweisungen sind endgültig: Der Gast hört auf zu rufen.
- **Warnung** heißt: Die Verbindung steht. Die Karte zeigt die Unterschiede, und beim Verbinden kommt eine Meldung.
- Ältere LuzLinks (Protokoll 4) bekommen ein Refuse „anderes Protokoll“. Das neue Refuse beginnt wie das alte, also
  versteht es ein 0.6.0-Gast auch.

## In der Karte

- **Sitzung:** Bei einer Abweisung steht der Grund als Statuszeile und als Meldung, z. B. „Der Host hat LuzLink
  0.6.0, du 0.7.0. Beide brauchen dieselbe Version.“
- **Verbindung → neuer Abschnitt „Kompatibilität“**, je Zeile ✓ / ⚠ / ✗:
  - Spiel: Build beider Seiten.
  - LuzLink: Version beider Seiten.
  - LuzHook: Version beider Seiten.
  - Figuren: „Du Jason · Partner Lucia“.
  - Mods: „gleich (4)“ oder „2 Unterschiede“; das Detail nennt jeden Unterschied.
- Kopfzeile der Karte: ein Warnzeichen, solange es Warnungen gibt.

## Testen

- **coretest:** Version-Sperre (Neben-, nicht Patch-Version), Build-Sperre mit Text, Protokoll-4-Gast, Refuse-Inhalt,
  Regeln für Figuren, Mods (fehlt, andere Version, gleich), LuzHook-Hinweis.
- **fakepeer:** `--as-version 0.6.0`, `--as-build N`, `--as-hook N`, `--lead lucia|jason`, `--mods "a 1.0,b 2.0"`
  spielen jeden Fall im Spiel nach.
