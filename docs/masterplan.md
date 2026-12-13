# LuzLink-Masterplan: der Koop für Jason und Lucia

Stand 2026-12-12, LuzLink 0.6.0. Dieses Dokument ist der große Plan, also **was** wir für den Koop brauchen und
**in welcher Reihenfolge**. Was wir entschieden haben, steht in [konzept.md](konzept.md). Was als Nächstes im Spiel
zu testen ist, steht in [live-tests.md](live-tests.md). Funde stehen in [research/](research/).

**Zeichen:** ✓ läuft (im Spiel bestätigt) · ◐ teilweise oder gebaut, aber ungetestet · ○ offen · ? Forschung nötig

---

## 0. Das Ziel

Zwei Menschen spielen VI zusammen: einer ist **Jason**, einer ist **Lucia**. Es soll sich anfühlen, als hätte das
Spiel den Koop von Anfang an gehabt.

| # | Erlebnis | Woran man es merkt |
|---|---|---|
| E1 | **Eine Welt** | Beide sehen dieselbe Uhrzeit, dasselbe Wetter, dieselben Autos, Passanten, Polizisten, Explosionen. Was einer kaputt macht, ist beim anderen kaputt. |
| E2 | **Jeder kann alles** | Laufen, springen, klettern, schwimmen, fahren, fliegen, schießen, werfen, prügeln, einkaufen, sich umziehen, Autos tunen. Keiner ist nur Beifahrer. |
| E3 | **Zusammen** | Im selben Auto fahren, einer fährt und der andere schießt. Zusammen einen Laden ausrauben, zusammen vor der Polizei fliehen, die Beute teilen. |
| E4 | **Unabhängig** | Jeder kann allein losziehen, in einen anderen Stadtteil, in einen anderen Laden, und trotzdem in derselben Welt bleiben. Mit einem Knopf ist man wieder beim anderen. |
| E5 | **Story zu zweit** | Die Missionen der Geschichte spielen beide mit, jeder als seine Figur. Dialoge, Anrufe und Zwischensequenzen sehen beide. |
| E6 | **Sicher** | Kein Spielstand geht kaputt, ein Absturz des einen reißt den anderen nicht mit, Wiederverbinden geht in Sekunden. |
| E7 | **Schön** | Beitreten, Wechseln und Teleportieren sehen aus wie im Spiel selbst (Kameraflug, Filter, Ton). |

**Der Weg dahin:** Erst muss alles **grundsätzlich gehen**, dann wird es Stufe für Stufe ausgereift (§4). Jede Säule
baut auf den Säulen darunter auf (§2).

---

## 1. Grundprinzipien

Diese Regeln gelten für jede Säule. Wenn etwas Neues gebaut wird, wird es an diesen Regeln gemessen.

1. **Das Spiel hat kein Netz.** Die Netz-Natives des Story-Builds sind Stubs, und es gibt nur Spieler 0
   ([research/netcode.md](research/netcode.md), [research/duo.md](research/duo.md)). LuzLink überträgt alles selbst.
   Der andere Spieler ist bei mir ein **Ped, den LuzLink steuert** (die Puppe). Bei sich selbst ist er ganz normal
   Spieler 0.
2. **Jedes Ding hat genau einen Besitzer.** Der Besitzer rechnet es (Physik, KI, Schaden) und schickt den Zustand.
   Beim anderen ist es eine Kopie, die nur folgt. Besitz kann wandern, zum Beispiel wenn der andere ein Auto übernimmt.
   - Die eigene Figur gehört dem eigenen Spieler.
   - Ein Fahrzeug gehört dem, der es fährt.
   - Die Welt (Zeit, Wetter, Fahndung, Story, Missionen) gehört dem **Host**.
   - Passanten und Verkehr gehören dem, in dessen Nähe sie sind (§S3.3).
3. **Zwei Arten von Nachrichten.**
   - **Zustand** wird ständig geschickt (Position, Tempo, Lenkung), unzuverlässig, nur das Neueste zählt.
   - **Ereignisse** müssen genau einmal ankommen (Treffer, Kauf, Tod, Missionsstart), also zuverlässig und geordnet.
4. **Der Host ist die Story.** Sein Spielstand bestimmt Fortschritt, freigeschaltete Gebiete und Missionen. Der Gast
   spielt mit dem Stand des Hosts. Sein eigener Spielstand wird **nie verändert**, sondern vorher gesichert.
5. **Gleicher Build, gleiche Mods.** Beide haben VI 1.0.2.1 unter VODKA, dieselbe LuzHook- und LuzLink-Version. Der
   Handshake prüft das, bevor irgendetwas passiert.
6. **Erst grob, dann fein.** Jede Funktion bekommt zuerst eine Version, die grundsätzlich geht (zum Beispiel Kugeln
   ohne Zielhaltung), und wird später ausgereift. Nichts blockiert alles andere.
7. **Alles ist allein testbar.** Mit `fakepeer` (Echo, Abspielen, Host an einem festen Ort) und Aufnahmen geht jede
   Funktion zuerst auf einem PC. Erst dann kommen zwei PCs dazu.

---

## 2. Die Säulen auf einen Blick

```
                      S8 Story zu zweit
                ┌────────────┼────────────┐
        S6 Überfälle   S7 Läden & Customizing   S9 Unabhängig spielen
                └──────┬─────┴─────┬──────┘
               S4 Fahrzeuge     S5 Kampf
                      └─────┬─────┘
              S3 Gemeinsame Welt (Entity-Sync)
                            │
              S2 Die Figuren Jason und Lucia
                            │
              S1 Fundament: Netz und Sitzung

   quer durch alles:  S10 Kommunikation und HUD · S11 Präsentation · S12 Stabilität und Werkzeuge
```

| Säule | Kurz | Stand |
|---|---|---|
| **S1** Fundament | Verbindung, Lobby, Handshake, zuverlässige Ereignisse, Wiederverbinden | ◐ UDP, Lobby, Handshake laufen; der verschlüsselte, zuverlässige Kanal ist gebaut (0.6.0) |
| **S2** Figuren | Jason und Lucia sichtbar, jede Bewegung, jedes Aussehen | ◐ Laufen und Rennen bestätigt, weitere Bewegungen in Prüfung, Aussehen offen |
| **S3** Gemeinsame Welt | Ein System, das beliebige Dinge (Autos, Peds, Objekte) zwischen beiden teilt | ◐ Zeit und Wetter, [Entity-Sync](entities.md) gebaut, Spieltests E01–E08 offen |
| **S4** Fahrzeuge | Fahren, Mitfahren, Tuning, Schaden, alle Fahrzeugarten | ◐ Fahren läuft |
| **S5** Kampf | Schießen, Zielen, Werfen, Prügeln, Treffer, Tod | ◐ Waffe in der Hand und Kugeln laufen |
| **S6** Überfälle | Zusammen ausrauben, fliehen, Beute teilen | ○ |
| **S7** Läden und Customizing | Jeder kauft, zieht sich um, tunt, überall | ○ |
| **S8** Story zu zweit | Missionen, Dialoge, Zwischensequenzen, Figurenwechsel | ? Forschung läuft (PERSCHAR) |
| **S9** Unabhängig spielen | Getrennte Wege in derselben Welt | ○ |
| **S10** Kommunikation | Blips, Namensschild, Wegpunkte, Chat | ◐ Namensschild läuft |
| **S11** Präsentation | Kameraflug, Filter, Ton, Übergänge | ◐ Kameraflug läuft, Filter in Arbeit |
| **S12** Stabilität | Spielstand-Schutz, Absturzsicherheit, Testwerkzeuge | ◐ fakepeer und Aufnahmen laufen |

**Die wichtigste Erkenntnis:** S3.1, das **Entity-Sync-System**, ist das Herz des Ganzen. Fahrzeuge, die man sich
teilt, getötete Passanten, geklaute Autos, Polizei, Beute, Missions-Figuren: alles ist am Ende „ein Ding, das einer
besitzt und der andere sieht“. Wird es einmal richtig gebaut, gehen S4 bis S8 deutlich schneller.

---

## 3. Die Säulen im Einzelnen

Jeder Punkt hat dasselbe Raster:
- **Ziel:** was am Ende geht.
- **Brauchen:** was wir dafür bauen, herausfinden oder haben müssen.
- **Stand:** wo wir sind.
- **Baut auf:** was vorher da sein muss.

### S1 Fundament: Netz und Sitzung

**S1.1 Transport** ✓
- **Ziel:** Pakete zwischen zwei PCs, über LAN, Tailscale oder Portfreigabe.
- **Brauchen:** UDP, nicht blockierend, ein Port mit Ausweichen (+9). Ist da (`core/src/udp.cpp`).
- **Stand:** über fakepeer bestätigt. **Mit zwei echten PCs noch nicht getestet (T42).**

**S1.2 Zuverlässiger Kanal** ● (0.6.0, im Spiel geprüft: T63–T67, [kanal.md](kanal.md))
- **Ziel:** Ereignisse (Treffer, Kauf, Tod, Missionsstart, Chat) kommen genau einmal und in Reihenfolge an.
- **Brauchen:**
  - Sequenznummern, Bestätigungen (Acks, im Huckepack auf den Zustandspaketen) und erneutes Senden nach etwa 2 × RTT.
  - Eine Ereignis-Warteschlange im Link.
  - Große Nachrichten (Spielstand-Teile, Weltabzug) in Stücke teilen.
  - Tests in coretest mit der simulierten Leitung (Verlust, Vertauschung, Verdopplung).
- **Stand:** nur unzuverlässige Zustände. **Das ist der nächste Grundbaustein**, viele Punkte unten warten darauf.
- **Baut auf:** S1.1

**S1.3 Handshake und Versionen** ● (0.7.0, im Spiel geprüft: T69–T72, [handshake.md](handshake.md); Story-Fortschritt kommt mit S8.1)
- **Ziel:** Nur passende Spiele verbinden sich, und wenn nicht, sagt die Lobby klar, warum.
- **Brauchen:**
  - Im Hello: Spiel-Build (PE-Zeitstempel), LuzHook-Version, LuzLink-Protokoll ✓, Rollenwunsch, Name.
  - Später: Story-Fortschritt des Hosts (für S8.1) und eine Liste weiterer Mods, die die Welt ändern.
- **Stand:** 0.7.0: Protokoll, Build, LuzLink-Version sperren; LuzHook, Figuren und Mods werden verglichen und angezeigt. Offen: Story-Fortschritt (S8.1).
- **Baut auf:** S1.1

**S1.4 Lobby und Beitritt** ✓
- **Ziel:** F4, „Hosten“ oder „Beitreten“, Adresse eintippen oder einfügen, „nochmal“.
- **Brauchen:**
  - Später ein **Einladungscode** statt IP:Port: eine kurze Zeichenfolge, die Adresse und Port kodiert. Ohne Server
    reicht das, über Tailscale ist die Adresse fest.
  - Später eine Anzeige „wer ist drin“ mit Ping.
- **Stand:** T40, T41, T60 bestanden.

**S1.5 Rollen: wer ist Jason, wer ist Lucia** ● (0.8.0, im Spiel geprüft: T74, T75, T77; offen T76, [rollen.md](rollen.md))
- **Ziel:** Beim Beitreten wählt man die Figur, oder sie ergibt sich: der Gast ist die Figur, die der Host gerade
  nicht spielt.
- **Brauchen:**
  - Ein Rollenfeld im Hello und eine Regel bei Gleichstand.
  - Wechsel der Rolle nur außerhalb von Missionen.
  - Die eigentliche Umwandlung der eigenen Figur ist S2.1.
- **Stand:** Heute zeigt jeder den anderen als „die andere Hauptfigur“. Gewählt wird noch nichts.
- **Baut auf:** S1.3, S2.1

**S1.6 Uhrzeit und Playout** ✓
- **Ziel:** Der andere wird flüssig gezeigt, etwa 100 ms in der Vergangenheit, auch bei schwankendem Netz.
- **Stand:** `Playout`, Hermite-Blending und bis 250 ms Vorausrechnen laufen.

**S1.7 Wiederverbinden, Abbruch, Pause** ● (0.9.0, im Spiel geprüft: T78–T82)
- **Ziel:** Ein Netzaussetzer von ein paar Sekunden fällt kaum auf. Ein Neustart des einen bringt ihn ohne Menü
  zurück. Das Pausemenü des einen hält den anderen nicht auf.
- **Brauchen:**
  - Automatisches Neu-Beitreten zur letzten Adresse.
  - Beim Wiederkommen einen vollen Abzug der Welt (S3.1, S12.6).
  - Die Puppe des Pausierenden friert ein und bekommt ein Zeichen „pausiert“ (H7 in LuzHook).
- **Stand (0.9.0):** Pause-Faden und Ereignis `Pause`, 12 s Timeout, Figur bleibt 1 min über einen Abbruch,
  Fortsetzen nach Neustart (15 min). S3.1 baut den geteilten Bestand der laufenden Instanz beim Wiederkommen neu auf. Offen: Puppe einfrieren statt
  nur stehen lassen.
- **Baut auf:** S1.2

**S1.8 Bandbreite und Prioritäten** ● (0.10.0, im Spiel geprüft: T83–T85. Die Raten für Nahes und Fernes nutzt erst S3.1)
- **Ziel:** Auch mit 50 geteilten Dingen und schwachem Upload bleibt alles flüssig.
- **Brauchen:**
  - Ein Budget pro Paket.
  - Senderaten nach Wichtigkeit: eigene Figur 30 Hz, nahe Autos 20 Hz, ferne Passanten 2 Hz.
  - Delta-Kodierung und gepackte Zahlen.
  - Eine Messung im Statusfeld (kB/s).
- **Baut auf:** S3.1

**S1.9 Diagnose** ◐ (0.11.0 gebaut & offline getestet; Spieltests D01–D06 offen, [diagnose.md](diagnose.md))
- **Ziel:** Jeden Fehler ohne zweiten Menschen nachstellen.
- **Stand:** `TrafficLog` (Paket-, Zustands-, Ereignis- und Steuerarten pro Sekunde, 120-s-Ringpuffer, schaltbares
  CSV-Netz-Log, `diag-*.txt`-Bericht, Frame-Zeit in µs), `SyncMonitor` + `Ev::SyncCheck` (6-Achsen-Desync-Anzeige
  inkl. latenzfreiem Spiegel-Abgleich und S12.6-Entity-Hash-Haken), eigener F4-Tab „Diagnose“, Statuspille mit
  `DRIFT`/`DESYNC`/`LOG`/`SIM`, optionale Sitzungs-Leitungssimulation, `fakepeer` mit echter `SimNet`-Leitung
  (`--net`, `--loss`, `--lag`, `--jitter`, `--dup`, `--blackout`, `--seed`), Szenarien (`circle`, `drive`, `shoot`,
  `burst`, `desync`), `--desync` und `--netlog`.
- **Offen:** Spieltests D01–D06 ([live-tests.md](live-tests.md)); S3.1 liefert den Entity-Hash, Prüfung E06 offen.

### S2 Die Figuren Jason und Lucia

**S2.1 Die eigene Figur des Gasts umwandeln** ◐ (gebaut & offline getestet; Spieltests T86–T91 offen, [figur.md](figur.md))
- **Ziel:** Wer Lucia ist, **spielt Lucia**, mit Steuerung, Kamera, Waffenrad, Munition, Fahrzeug und HUD, auch wenn
  der eigene Spielstand gerade Jason hat.
- **Stand:** Vollständiger Körper-Lebenszyklus in `core/include/luzlink/body.h` und `plugin/body.cpp`:
  - `_CHANGE_PLAYER_TO_PED` auf wiederverwendbarem 2-Slot-Pool (`BodySlotPool`, kein Leak, `Body::owns` schützt vor
    `Puppet`), nahtlos schon oben in der SkyCam.
  - Fahrzeug- und Sitzerhaltung, alle besessenen Waffen + Munition über nicht-blockierende Warteschlange (hin, beim
    Tausch und zurück auf die Original-Figur beim Sitzungsende), Gesundheit und Fahndung.
  - Kontext-Gate (Tod, Switch, Cutscene, Ragdoll, Fall, Fahrzeugeinstieg, Kontrolle), verzögertes `restore()` ohne
    Original-Verlust, `EmergencyUnpark` bei Respawn auf geparkter Figur.
  - Automatisches Spielstand-Backup (`savesBackup("before-luzlink-body")`), Autosave-Wächter und PERSCHAR-Selbstheilung
    nach `Insert`-Neuladen (`[body]` in `LuzLink.ini`).
  - Offen (im Spiel prüfen): [T86–T91](live-tests.md#s21-die-eigene-figur), insbesondere Speichern/Laden (F2).
- **Baut auf:** S12.1 (Sicherung vor dem Test)

**S2.2 Die Puppe darstellen** ✓
- **Ziel:** Der andere ist als richtige Figur sichtbar, mit Kleidung und überall in der Welt.
- **Stand:** Eine eigene Figur, sichtbar gemacht (T32 bis T36b). Beim Host übernimmt sie später die echte zweite
  Hauptfigur (S8.4).

**S2.3 Bewegung** ◐
- **Ziel:** Alles, was der Spieler mit seinen Beinen macht, macht die Puppe sichtbar gleich.

| Bewegung | Stand | Brauchen |
|---|---|---|
| Gehen, rennen, sprinten | ✓ | Go-to-Task alle 0,4 s und Geschwindigkeit (T36) |
| Stehen, drehen | ◐ | Kürzester Drehweg mit Zeitgrenze, B01 |
| Springen | ◐ | Sprungauftrag und zuverlässiger Wechsel, B02 |
| Klettern, über Hindernisse | ◐ | Klettern und Überspringen getrennt, B02 |
| Ducken, schleichen | ◐ | Duckauftrag, Schleichgang offen, B04 |
| Schwimmen, tauchen | ◐ | Getrennte Zustände mit Tiefenkorrektur, B03 |
| Fallen, Ragdoll, Fallschirm | ◐ | Fallbahn und Schirmaufträge, erzwungene Ragdoll-Pose offen, B05 |
| Deckung | ◐ | Eintritt und Zielen erkannt, dauerhaftes Anlehnen offen, B04 |
| Leitern | ◐ | Eigener Zustand und Leiterauftrag, B06 |
| Türen, Sitzen, Hinlegen | ◐ | [S2.4](animationen.md) erkennt Szenariopunkte und Türaktionen. Sichtprüfung offen |

[Konzept und Abnahme](bewegung.md) · [SDK-Befund](research/bewegung.md) · [B01–B07](live-tests.md#s23-bewegung)

- **Baut auf:** S1.2 (Ereignisse wie Springen)

**S2.4 Animationen und Gesten** ◐ ([Konzept](animationen.md), [Forschung F3](research/animationen.md), [A01–A08](live-tests.md#s24-animationen-und-gesten))
- **Ziel:** Beide sehen Gesten und Weltinteraktionen der anderen Figur zur richtigen Zeit.
- **Stand:** Beginn und Ende zuverlässig (`Ev 10`), laufende Pose mit Senderzeit (`Msg 8`), Aufnahmen (inkl. sofortigem
  Schlüsselzustand bei Aufnahmestart in laufender Pose), F9, F4-Steuerung/Diagnose und `fakepeer --scenario gesture --pose hands|phone|cycle`.
  Umschalt+F11 und F4 → Sitzung schalten Hände hoch/runter (auch per Controller). Telefon (inkl. sauberem Entfernen beim Ende),
  Szenariopunkte (inkl. 500-ms-Prüflog), Tür und Gegenstand (S3.1-ID oder Objekt-/Anker-Ausrichtung ohne Heading-Überschreibung,
  `_GET_ITEM_INTERACTION_ENTITY_FROM_PED`-Fallback) sowie Hex-/Dezimal-Clip-Katalog in `[animation]` sind fertig.
- **Brauchen:** Ingame-Abnahme A01–A08 (sichtbare Wirkung von Telefon/Szenario/Tür/Kasse und Clip-Knoten bestätigen).
- **Baut auf:** S1.2 für Wechsel, S2.3 für Vorrang und Abbruch, S3.1 für identische Weltobjekte.

**S2.5 Blick und Kopf** ⏸ (geparkt nach T92: sah nicht richtig aus, und frei umschauen gibt es in VI kaum außer beim Zielen. Aus per Standard, `[ghost] look=1`; kommt mit dem Zielen in S5 wieder. [blick.md](blick.md))
- **Ziel:** Die Puppe schaut, wohin der Spieler schaut (Kamera-Richtung).
- **Stand:** VI hat kein `TASK_LOOK_AT_COORD` mehr: `SET_IK_TARGET` (Kopf) auf den Kamerapunkt aus dem CombatState,
  jedes Bild. Bis 100° vom Körper, sonst bleibt der Kopf. Schaut der Partner dich an, sieht die Puppe dich an.

**S2.6 Aussehen** ◐ (gebaut & offline getestet; [Konzept](aussehen.md) · [Engine-Befunde](research/aussehen.md) · [O01–O06](live-tests.md#s26-aussehen))
- **Ziel:** Kleidung, Frisur, Tattoos, Schmuck, Brille und Dreck, Nässe oder Blut sind beim anderen gleich.
- **Stand:** Build-unabhängige Outfit-/Kit-Bridge direkt in LuzHook (`getPedOutfitKits` liest das RAGE-VI-Value-Array von
  `_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED`, `applyPedOutfitKits` baut eine temporäre Outfit-Collection und wendet sie per
  `_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED` direkt auf das Ped an — plus identischer SEH-Direkt-Fallback in LuzLink).
  Strikt am Ped (Story-`PERSCHAR`-Records bleiben unberührt). Einheitliches `Ev::Appearance` (`14`, zuverlässig im Koop)
  und `Msg::Appearance` (`11`, lokaler Geist & `.lzlg`-Aufnahmen) mit kanonischer Kit-Liste (bis 128 Kits), Basis-Outfit,
  Dreck, Nässe inkl. Haar-Nässe, Schweiß, Blut & Sauberkeit (`0..3`), 5-%-/1-Hz-Drosselung, 2-s-Oberflächen-Halten,
  Modell-Wächter bei Charaktertausch (S1.5/S2.1), F4-Diagnose-Zeile, CSV-Zählern, `[appearance]`-Einstellungen und
  `fakepeer --scenario appearance` + `--outfit/--kit/--dirt/--wet/--sweat/--blood/--cleanliness`.
- **Baut auf:** S1.2

**S2.7 Gesundheit, Rüstung, Ausdauer** ◐ ([Konzept](vitalwerte.md), [V01–V06](live-tests.md#s27-gesundheit-rüstung-ausdauer))
- **Ziel:** Man sieht, wie es dem anderen geht (Partner-HUD S10.8), und Treffer wirken bei dem, der getroffen wird (S5.6).
- **Stand:** Eigener 18-Byte-`VitalsState` (`Msg::Vitals = 10`, 1 Hz + sofort bei Änderung) mit echten Ist-/Max-Werten für Leben,
  GTA-VI-Körperzonen-Rüstung (`VI_GET_PED_VITAL 0..5`) und Ausdauer (`_GET_PED_STAMINA`, 5 Hz gedrosselt) sowie zuverlässige
  Übergänge (`Ev::Vitals = 13`: Start, Tod, Respawn, Rüstungsbruch). Puppe bleibt unverwundbar mit `CAN_BE_DAMAGED=TRUE` +
  `Puppet::pollHit()` als S5.6-Hook; `Body` (S2.1) überträgt Rüstung und Ausdauer beim Charakterwechsel mit. Namensschild
  (Lebens- & Rüstungsbalken + Trefferblitz), F4-Zeile „Partner-Vitalwerte“, Feed-Meldung bei Tod/Respawn, S1.9-CSV-Zähler
  und `fakepeer --scenario vitals`. Offline- und Live-UDP-Tests grün; Ingame-Abnahme V01–V06 offen.

**S2.8 Stimme** ◐ (gebaut, Tests T95–T96: der letzte Spruch geht als Kontext mit, `Speech`-Ereignis 12; die Puppe spricht ihn über `PLAY_PED_AMBIENT_SPEECH_NATIVE`, Aufbau offline gelesen)
- **Ziel:** Wenn Jason flucht oder Lucia etwas ruft, hört man es auch beim anderen.
- **Brauchen:** Ambient-Speech-Aufrufe der eigenen Figur abfangen (Trace) oder auf Ereignisse (Treffer, Fahndung)
  hin bei der Puppe selbst auslösen. Gering wichtig.

### S3 Gemeinsame Welt

**S3.1 Entity-Sync-System (das Herz)** ◐ (0.12.0, [Entwurf und Umsetzung](entities.md))
- **Ziel:** Ein allgemeines System, mit dem **jedes Ding** (Ped, Fahrzeug, Objekt, Pickup) bei beiden existiert, mit
  genau einem Besitzer.
- **Brauchen:**
  - **Netz-IDs:** Jedes geteilte Ding bekommt eine ID (16 Bit, Bereich pro Spieler, damit es keine Kollisionen gibt).
    Eine Tabelle Netz-ID ↔ lokale Entity bei beiden.
  - **Erzeugen und Löschen** als zuverlässige Ereignisse (S1.2): Art, Modell, Ort, Erscheinung (Farbe, Variante). Der
    andere spawnt eine Kopie, die nur folgt (ohne KI, unverwundbar oder Schaden über Ereignis).
  - **Zustandsströme:** Position, Geschwindigkeit, Drehung, bei Peds Aufgabe/Gangart, bei Autos Lenkung und
    Insassen. Rate nach Wichtigkeit (S1.8). Wiederverwendet wird, was die Puppe und der VehicleState schon können
    (Playout, Blending).
  - **Besitzwechsel:** anfragen → geben → bestätigen. Zum Beispiel beim Einsteigen in ein fremdes Auto oder wenn ein
    Passant aus der Nähe des einen in die Nähe des anderen läuft.
  - **Interessenbereich:** Nur Dinge im Umkreis (etwa 150 m) des anderen werden geteilt. Darüber hinaus nichts.
  - **Lokale Dinge der Engine übernehmen:** Ein Passant der eigenen Welt wird erst „geteilt“, wenn er wichtig wird
    (angefahren, angeschossen, bedroht, eingestiegen, Missions-Ped). Vorher hat jeder seinen eigenen.
  - **Grenzen:** Kopien beim Empfänger nicht vom Bevölkerungssystem löschen lassen (`SET_ENTITY_AS_MISSION_ENTITY`),
    beim Löschen aufräumen (H2, `entityTrack`).
  - **Tests:** coretest für IDs, Besitz und Ereignisse. Im Spiel zuerst mit fakepeer: „spawne ein Auto, das der Gast
    sieht“.
- **Stand:** Geteilte Fahrzeuge, Peds, Objekte und sichtbare Pickup-Kopien. ID-Bereiche, Übergabe
  mit Epochen, Radius 140/150 m, Wiederaufbau, Abgleich und fakepeer-Szenarien sind implementiert.
  Der Fahrer kann ein freies Fahrzeug übernehmen. [Spieltests E01–E08](live-tests.md) offen.
  Fahrzeuglack, weitere Interaktionsauslöser und Ped-Aufgaben sind [Forschung](research/entities.md).
- **Baut auf:** S1.2, S1.8, S1.9

**S3.2 Zeit und Wetter** ✓
- **Ziel:** Der Host bestimmt beides.
- **Stand:** Die Uhr ist im Spiel bestätigt (T60). Wetter ist gebaut, aber ungetestet mit zwei PCs (T42).
- **Brauchen später:** Wetterübergänge weich (Blend), Jahreszeit und Ereignisse (Sturm), wenn VI das hat.

**S3.3 Verkehr und Passanten** ○
- **Ziel:** Wo beide zusammen sind, sehen beide dieselben Autos und Menschen.
- **Brauchen**, in drei Stufen:
  - a) **Jeder hat seine eigenen.** So ist es heute. Fällt auf, wenn man nebeneinander steht.
  - b) **Der Host besitzt alles in der Nähe beider.** Beim Gast werden Verkehr und Passanten im Umkreis abgeschaltet
    (`SET_PED_DENSITY_MULTIPLIER_THIS_FRAME`, Population-Natives, 73 Stück) und durch Kopien des Hosts ersetzt.
  - c) **Getrennt:** Sind die beiden weit auseinander, hat jeder seine eigenen (S9.1). Kommen sie zusammen, gewinnt
    der Host, und die Kopien des Gasts verschwinden unauffällig (außer Sicht).
- **Baut auf:** S3.1, S1.8

**S3.4 Polizei und Fahndung** ○
- **Ziel:** Eine gemeinsame Fahndungsstufe. Polizisten jagen beide und schießen auf beide.
- **Brauchen:**
  - Die Fahndung gehört dem Host. Der Gast meldet seine Taten (Schuss, Überfall, Autodiebstahl) als Ereignis. Der
    Host setzt die Stufe (78 WANTED-Natives) und schickt sie zurück. Beim Gast wird dieselbe Stufe gesetzt, aber die
    eigene Polizei des Gasts bleibt aus.
  - Polizisten und Streifen sind Entities des Hosts (S3.1). Sie müssen die Puppe des Gasts als Ziel bekommen
    (Beziehungsgruppe des Spielers, `SET_PED_RELATIONSHIP_GROUP_HASH`).
  - Forschung: Lässt sich die Polizei-KI des Hosts auf die Puppe hetzen?
- **Baut auf:** S3.1, S5.6

**S3.5 Türen, Tore, Schranken** ○
- **Ziel:** Was einer aufmacht oder abschließt, ist beim anderen offen oder zu.
- **Brauchen:** 129 DOOR-Natives (Door-System mit Hash). Zustand pro Tür als Ereignis. Missions-Türen gehören dem Host.
- **Baut auf:** S1.2

**S3.6 Objekte, Pickups, Beute** ○
- **Ziel:** Geld, Waffen oder Gegenstände am Boden, die einer aufhebt, sind beim anderen weg.
- **Brauchen:** Pickups (45 Natives) als Entities in S3.1. Aufheben ist ein Ereignis mit „wer zuerst“ beim Besitzer.
  Lose Objekte (Kisten, Mülltonnen) erst später.
- **Baut auf:** S3.1

**S3.7 Feuer, Explosionen, Zerstörung** ○
- **Ziel:** Ein explodierendes Auto explodiert bei beiden, Feuer brennt bei beiden.
- **Brauchen:** Explosion als Ereignis (`ADD_EXPLOSION` mit Ort und Art), Feuer als Ereignis
  (`START_SCRIPT_FIRE`). Fahrzeug-Explosion über den Besitzer (S4.5). Glas und Kleinzeug bleiben lokal.
- **Baut auf:** S1.2

**S3.8 Tiere** ○
- **Ziel:** Alligatoren, Hunde und Vögel, die wichtig werden (angreifen, angeschossen), sind geteilt.
- **Brauchen:** wie Passanten (S3.3). Gering wichtig.

**S3.9 Weltzustand der Story** ?
- **Ziel:** Freigeschaltete Gebiete, offene Läden, zerstörte oder umgebaute Orte sind beim Gast wie beim Host.
- **Brauchen:** Kommt über S8.1, den Spielstand des Hosts beim Gast. Ohne das sieht der Gast seine eigene Welt.
- **Baut auf:** S8.1

**S3.10 Streaming und Entfernung** ○
- **Ziel:** Ist der andere 6 km weg, braucht er bei mir keine Welt. Die Puppe steht nur dort, wo meine Welt geladen
  ist. Sonst ist sie ein Blip.
- **Brauchen:** Die Puppe über etwa 300 m ausblenden (S9.1) und beim Näherkommen wieder zeigen. Die Kollision um die
  Puppe nachladen (`REQUEST_COLLISION_AT_COORD`).

### S4 Fahrzeuge

**S4.1 Fahren** ✓
- **Ziel:** Der andere fährt sichtbar und glatt, das Auto wackelt nicht.
- **Stand:** T31 bis T36: „klappt super“. Kollisionen mit Dingen bei hoher Geschwindigkeit sind noch nicht ganz
  sauber (die Puppe springt und klettert).

**S4.2 Mitfahren** ○
- **Ziel:** Einer fährt, der andere sitzt daneben oder hinten, kann aus dem Fenster schießen und aussteigen, wann er
  will.
- **Brauchen:**
  - Den Sitz im PedState (gibt es als Feld).
  - Beim Einsteigen in das Auto des anderen ist das Auto beim Mitfahrer eine Kopie (S3.1). Der Mitfahrer setzt sich
    selbst als Beifahrer hinein (`SET_PED_INTO_VEHICLE` mit Sitz), die Kopie folgt dem Fahrer.
  - Aus dem Fenster schießen: die Drive-by-Natives und der CombatState.
- **Baut auf:** S3.1

**S4.3 Fahrerwechsel und Besitz** ○
- **Ziel:** Der Beifahrer steigt um und fährt. Man kann ein Auto stehen lassen, und der andere nimmt es.
- **Brauchen:** Besitzwechsel (S3.1) beim Einsteigen auf den Fahrersitz.
- **Baut auf:** S3.1, S4.2

**S4.4 Aussehen** ○
- **Ziel:** Farbe, Tuning, Felgen, Kennzeichen und Lackschäden sind gleich.
- **Brauchen:** Beim Erzeugen der Kopie alle Mods (27 VEHICLE_MOD-Natives), Farben und Kennzeichen mitschicken.
  Änderungen (Werkstatt, S7.5) als Ereignis.
- **Baut auf:** S3.1

**S4.5 Schaden** ○
- **Ziel:** Delle, platter Reifen, kaputte Scheibe, Rauch und Explosion sind bei beiden.
- **Brauchen:** Motorschaden und Karosseriewert im Zustand (1 Hz). Reifen, Türen und Scheiben als Bitfeld.
  Verformung ist schwer, also nur grob oder gar nicht. Die Explosion entscheidet der Besitzer.
- **Baut auf:** S3.1

**S4.6 Licht, Hupe, Sirene, Türen** ○
- **Ziel:** Licht an, Blinker, Hupe, Sirene, Kofferraum offen: beim anderen gleich.
- **Brauchen:** ein Bitfeld im VehicleState. Hupe als Ereignis.

**S4.7 Alle Fahrzeugarten** ○
- **Ziel:** Motorrad, Fahrrad, Boot, Jetski, Flugzeug, Hubschrauber und Quad gehen alle.
- **Brauchen:**
  - Je Art prüfen: Pose der Puppe (Motorrad: lehnen), Rotor und Steuerflächen, Wasser.
  - Flugzeuge brauchen mehr Rate und Vorausrechnen.
  - Testen mit Aufnahmen.
- **Baut auf:** S4.1

**S4.8 Anhänger und Abschleppen** ○
- Gering wichtig. Anhänger als eigene Entity mit Kupplung.

**S4.9 Eigene Fahrzeuge** ○
- **Ziel:** Mein getuntes Auto aus meiner Garage kann ich zum Host mitbringen.
- **Brauchen:** Mein Auto ist eine Entity, die ich besitze, und wird beim Host als Kopie gezeigt (S3.1, S4.4). Die
  Garage bleibt mein Spielstand (S7.6).
- **Baut auf:** S3.1, S8.1

**S4.10 NPC-Autos klauen** ○
- **Ziel:** Der Fahrer wird herausgezerrt, und das Auto gehört jetzt dem Dieb, bei beiden.
- **Brauchen:**
  - Das Auto war ein Verkehrsauto des Besitzers (S3.3). Klaut der andere, geht das Auto über Besitzwechsel an ihn.
  - Der herausgezerrte Fahrer ist ein Passant mit Ereignis.
- **Baut auf:** S3.3, S4.3

### S5 Kampf

**S5.1 Waffe in der Hand** ✓ (T50 bis T50b)

**S5.2 Schießen** ✓
- **Ziel:** Mündungsfeuer, Kugel, Einschlag.
- **Stand:** Die Puppe schießt dieselbe Kugel von ihrer Hand zum Zielpunkt (`SHOOT_SINGLE_BULLET_BETWEEN_COORDS`).
- **Brauchen später:** Schrot (mehrere Kugeln), Rückstoß und Schalldämpfer.

**S5.3 Zielen** ○ (zurückgestellt)
- **Ziel:** Die Puppe hält die Waffe im Anschlag in die richtige Richtung.
- **Brauchen:** VI hat kein `TASK_AIM_GUN_AT_COORD`, und `_SET_PED_FORCE_AIM` wirkt nicht
  ([research/combat.md](research/combat.md)). Ideen:
  - a) Den Aim-Clip direkt abspielen (S2.4), mit IK-Richtung.
  - b) `TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD` mit einem Ziel knapp vor der Puppe, das jede Sekunde neu gesetzt wird.
  - c) Die Natives tracen, die die eigenen Missions-KI-Gegner fürs Zielen benutzen.
- **Baut auf:** S2.4

**S5.4 Werfen** ○
- **Ziel:** Granate, Molotow, Rohrbombe und geworfene Gegenstände fliegen bei beiden und explodieren bei beiden gleich.
- **Brauchen:**
  - Den Wurf erkennen (Projektil entsteht, 18 PROJECTILE-Natives) und als Ereignis mit Start, Richtung, Kraft und
    Art schicken.
  - Beim anderen ein Projektil gleicher Art erzeugen.
  - Die Explosion entscheidet der Werfer (S3.7), damit sie nicht zweimal passiert.
- **Baut auf:** S1.2, S3.7

**S5.5 Nahkampf und Takedowns** ○
- **Ziel:** Schlagen, Treten und Takedowns sieht der andere, und sie wirken.
- **Brauchen:** Nahkampf-Angriff als Ereignis (Ziel-Netz-ID, Art), dazu die Animation (S2.4). Treffer wie S5.6.
- **Baut auf:** S5.6

**S5.6 Treffer und Schaden** ○
- **Ziel:** Ich schieße auf einen Passanten des anderen, er fällt. Ich treffe den anderen, er verliert Leben (wenn
  Friendly Fire an ist).
- **Brauchen:**
  - **Der Schütze meldet, der Besitzer übernimmt.** Ein Treffer auf eine Kopie wird erkannt
    (`HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY`, Schadens-Ereignisse) und als Ereignis an den Besitzer geschickt: Netz-ID,
    Waffe, Schaden, Körperteil. Der Besitzer zieht ab und schickt Tod oder Zustand zurück.
  - Kopien sind lokal unverwundbar.
  - Treffer auf die Spieler: das Opfer übernimmt den Schaden.
- **Baut auf:** S3.1, S1.2

**S5.7 Tote NPCs bleiben tot** ○
- **Ziel:** Wer bei einem stirbt, liegt beim anderen tot da.
- **Brauchen:** Tod als Ereignis aus S5.6. Die Leiche ist eine Kopie mit Ragdoll und bleibt eine Weile.
- **Baut auf:** S5.6

**S5.8 Tod, Niederschlag, Wiederbeleben** ○
- **Ziel:** Stirbt einer, kann der andere ihn in ein paar Sekunden wiederbeleben. Sonst wacht er im Krankenhaus auf.
  Die Sitzung bleibt bestehen.
- **Brauchen:**
  - Den eigenen Tod abfangen: Das Spiel zeigt sonst „Wasted“, setzt Zeit, Wetter und Ort zurück und zieht Geld ab.
  - Forschung: Lässt sich der Tod verzögern? (Gesundheit über 0 halten und eine Niederschlag-Pose spielen)
  - Ein Ereignis „niedergeschlagen“ zum anderen, und ein Wiederbeleben-Knopf bei der Nähe.
  - Respawn beim Host mit dem Skycam-Effekt (S11.2).
- **Baut auf:** S5.6, S2.3 (Ragdoll)

**S5.9 Friendly Fire** ○
- Einstellung in der Lobby: an oder aus. Aus: Treffer auf den anderen werden verworfen.

**S5.10 Munition, Nachladen, Waffenrad** ◐
- Das Nachladen ist im CombatState vorgesehen (kReloading). Die Puppe hat unendlich Munition. Gering wichtig.

### S6 Überfälle und Kriminalität

**S6.1 Ladenüberfall zu zweit** ○
- **Ziel:** Einer hält den Kassierer in Schach, der andere leert die Kasse. Die Beute ist bei beiden sichtbar.
- **Brauchen:**
  - Forschung: Wie läuft ein Überfall in VI ab? (Interaktion, Loot-Natives wie `_SET_LOOT_CASH_AMOUNT`)
  - Der Kassierer ist eine geteilte Entity (S3.1), die dem Host gehört.
  - Das Bedrohen (Waffe auf ihn) ist ein Ereignis, damit er bei beiden die Hände hebt.
  - Das Leeren der Kasse ist eine Interaktion (S2.4), die Beute ein Ereignis (S6.4).
- **Baut auf:** S3.1, S2.4, S5.6

**S6.2 Fahndung zu zweit** → S3.4

**S6.3 Einschüchtern und Geiseln** ○
- Peds, die bedroht werden, sind geteilt. Ihre Reaktion (Hände hoch, fliehen, angreifen) rechnet der Besitzer.
- **Baut auf:** S3.1

**S6.4 Beute teilen** ○
- **Ziel:** Wer Geld nimmt, bekommt es. Wahlweise geht automatisch die Hälfte an den anderen.
- **Brauchen:** ein Beute-Ereignis und die Geld-Gutschrift (S7.1).
- **Baut auf:** S7.1

**S6.5 Flucht und Verstecken** ○
- Fahndung abhängen gilt für beide gemeinsam (der Host entscheidet). Verstecke (Unterschlupf, Garage) wirken für den,
  der drin ist. Forschung, wie VI das macht.

**S6.6 Große Coups** → S8 (die Story-Heists)

### S7 Läden, Wirtschaft und Customizing

**S7.1 Geld und Besitz** ?
- **Ziel:** Jeder hat sein Geld und seine Sachen. Was einer kauft, gehört ihm.
- **Brauchen:**
  - Forschung: Wie verwaltet VI Geld? Pro Figur oder gemeinsam für Jason und Lucia? (CASH, MONEY und
    Inventar-Natives)
  - **Entscheidung:** Beim Host bleibt alles im Spielstand des Hosts. Der Gast spielt mit einem **Koop-Profil**: sein
    Geld, seine Waffen und Outfits für die Rolle, als eigene Datei (`mods\Luz\LuzLink\profile-<rolle>.json`) von
    LuzLink gespeichert. Beim Beitreten wird es in die Figur geladen, beim Verlassen zurückgeschrieben. So bleiben
    beide Spielstände sauber.
  - Gutschrift und Abzug laufen als Ereignisse, damit z. B. geteilte Beute ankommt.
- **Baut auf:** S1.2, S8.1

**S7.2 Läden betreten und kaufen** ○
- **Ziel:** Jeder kann in jeden Laden, auch gleichzeitig in verschiedene.
- **Brauchen:**
  - Das Shop-Menü läuft lokal beim Käufer (Skripte des eigenen Spiels). Beim Host ganz normal.
  - Beim Gast muss das Spiel den Laden „offen“ haben (S3.9). Der Kauf geht an sein Inventar (S7.1).
  - Ergebnis zum anderen: neues Outfit (S2.6), neue Waffe (S5.1), neues Auto (S4.9).
  - Forschung: Laufen die Shop-Skripte, wenn der Gast eine umgewandelte Figur ist (S2.1)?
- **Baut auf:** S7.1, S2.6

**S7.3 Kleidung, Friseur, Tattoos** → S7.2 und S2.6

**S7.4 Waffenladen und Waffen-Tuning** ○
- Kauf wie S7.2. Aufsätze und Lackierung im CombatState-Ereignis „Waffe angelegt“ mitschicken.

**S7.5 Werkstatt und Fahrzeug-Tuning** ○
- Kauf wie S7.2. Danach S4.4. Wer in der Werkstatt ist, besitzt das Auto (S4.3).

**S7.6 Unterkünfte, Garagen, Immobilien** ○
- Die des Hosts gehören zur Story. Der Gast kann sie betreten (Innenräume, S9.2). Eigene Garagen des Gasts gibt es
  im Koop-Profil.

**S7.7 Inventar** ?
- VI hat ein Item-System mit GUIDs (177 Natives). Forschung: Lässt es sich für die umgewandelte Figur des Gasts
  befüllen (`_INVENTORY_ADD_ITEMS`, `_APPLY_INVENTORY_ITEM_TO_PED`)? Davon hängt S7.1 ab.

### S8 Story zu zweit

**S8.1 Spielstand und Rollen** ?
- **Ziel:** Beide stehen an derselben Stelle der Geschichte, der des Hosts.
- **Brauchen:**
  - Den Spielstand des Hosts beim Beitreten an den Gast schicken (S1.2 in Stücken). Der Gast sichert seinen eigenen
    vorher, lädt den des Hosts und legt seinen beim Verlassen zurück.
  - Forschung: Lässt sich ein Spielstand per Native laden (58 SAVE-Natives) oder nur übers Menü? Wo liegen die
    Spielstände unter VODKA?
  - Beim Gast: Autosave sperren (H10).
- **Baut auf:** S1.2, S12.1

**S8.2 Mission starten** ?
- **Ziel:** Der Host geht zum Missionsmarker. Der Gast sieht ihn auch und wird mitgenommen.
- **Brauchen:**
  - Den Missionsstart beim Host erkennen (Trace der Missions-Skripte, `IS_PLAYER_IN_CUTSCENE`, MISSION-Natives mit 125
    Stück) und als Ereignis schicken.
  - Beim Gast: ein Hinweis und die Teleport-Einladung (S9.4).
  - Missionen starten nur beim Host. Beim Gast laufen keine Missionsskripte.

**S8.3 Missions-Figuren und -Fahrzeuge beim Gast** ○
- **Ziel:** Gegner, Kontaktpersonen und Fluchtautos der Mission sieht der Gast und kann mit ihnen kämpfen.
- **Brauchen:** Alle Missions-Entities des Hosts (`SET_ENTITY_AS_MISSION_ENTITY` erkennen) werden in S3.1 geteilt.
  Ihr Besitzer ist immer der Host. Treffer des Gasts gehen über S5.6.
- **Baut auf:** S3.1, S5.6

**S8.4 Die zweite Hauptfigur übernehmen** ◐
- **Ziel:** Beim Host steuert der Gast die **echte** Lucia (oder den echten Jason) der Story, nicht eine Kopie. Die
  Missionsskripte merken nichts.
- **Brauchen:**
  - Ist die zweite Hauptfigur in der Welt (`VI_GET_SECONDARY_PLAYER_PED`, sichtbar), nimmt die Puppe sie (schon so,
    0.1.12). Die Begleiter-KI wird jeden Frame überstimmt (T07b).
  - Ist sie geparkt, eine eigene Figur (T32).
  - Offen: Missionen, die der zweiten Hauptfigur Aufgaben geben (z. B. „fahr zu X“). Die Aufgabe muss beim Gast als
    Missionsziel erscheinen, statt dass die KI sie erledigt. Forschung: Trace der TASK-Aufrufe auf die zweite Figur
    während einer Mission.
- **Baut auf:** S8.2

**S8.5 Figurenwechsel der Story** ?
- **Ziel:** Will die Story zu Lucia wechseln, bleibt jeder, wer er ist. Die Kamera macht beim Host keinen Wechsel,
  wenn der Gast Lucia ist.
- **Brauchen:**
  - Den Wechsel erkennen (`IS_PLAYER_SWITCH_IN_PROGRESS`, 19 PLAYER_SWITCH-Natives, `_START_PLAYER_HANDOFF_SWITCH`).
  - Forschung: Lässt er sich abfangen, oder nimmt der Host danach einfach die andere Figur und die Rollen tauschen?
  - Im Freeroam: Die Figurenwahl im Spiel (das Rad) sperren, solange der Koop läuft.

**S8.6 Dialoge, Untertitel, Anrufe** ○
- **Ziel:** Der Gast hört und liest, was in der Mission gesagt wird.
- **Brauchen:**
  - Gespräche beim Host erkennen (53 CONVERSATION-Natives, Trace) und als Ereignis „Zeile X von Gespräch Y“ schicken.
  - Beim Gast dieselbe Zeile abspielen (die Audio-Dateien hat er ja auch) oder nur den Untertitel zeigen.
  - Anrufe auf das Handy des Gasts: Forschung (23 PHONE-Natives).
- **Baut auf:** S1.2

**S8.7 Zwischensequenzen** ?
- **Ziel:** Beide sehen die Zwischensequenz gleichzeitig.
- **Brauchen:**
  - Forschung: VI hat kaum CUTSCENE-Natives (5). Zwischensequenzen laufen wohl über `ANIM_SCENE` (19 Natives).
    Trace beim Host während einer Mission: Welche Szene wird mit welchem Namen gestartet?
  - Weg a) Beim Gast dieselbe Szene mit demselben Namen und Startzeit abspielen. Die Darsteller sind seine eigenen
    Figuren, also passt es, wenn der Gast den Spielstand des Hosts hat (S8.1).
  - Weg b) Wenn a) nicht geht: Beim Gast eine Abblende mit Untertiteln und Ton, und er wartet am Ende der Szene.
  - In beiden Fällen: Überspringen nur durch den Host, und der Gast springt mit.
- **Baut auf:** S8.1, S8.2

**S8.8 Missionsziele, Fehlschlag, Checkpoints** ○
- **Ziel:** Der Gast sieht dieselben Ziele (Marker, Text) und Blips. Fehlschlag und Neustart vom Checkpoint gelten
  für beide.
- **Brauchen:** Missionstext und Blips des Hosts als Ereignisse (BLIP-Natives mit 85 Stück, Text-Natives). Beim
  Neustart setzt der Host neu, und der Gast wird zum Checkpoint gesetzt (S9.4).
- **Baut auf:** S8.2

**S8.9 Missionen, in denen nur eine Figur spielt** ○
- **Ziel:** Hat die Mission nur Jason, ist Lucia frei: zuschauen (Kamera auf den anderen), mitkommen als Begleitung
  oder eigenes Ding machen.
- **Brauchen:** ein Zuschau-Modus (Skript-Kamera hinter der Puppe, wie die Skycam) und eine Regel, was der Gast in
  der Mission darf.

**S8.10 Speichern** ○
- **Ziel:** Fortschritt speichert der Host, wie im Einzelspieler. Der Gast speichert nur sein Koop-Profil (S7.1).
- **Baut auf:** S8.1, S12.1

### S9 Unabhängig spielen

**S9.1 Weit auseinander** ○
- **Ziel:** Einer ist in Vice City, der andere in den Keys. Beide haben flüssig ihre eigene Gegend. Der andere ist
  ein Blip.
- **Brauchen:** S3.10 (Puppe ausblenden) und S3.3c (jeder besitzt seine Gegend). Fernes wird nur als Blip und
  Zustand mit 1 Hz übertragen.
- **Baut auf:** S3.3

**S9.2 Innenräume** ○
- **Ziel:** Einer ist in einem Laden oder einer Wohnung, der andere draußen oder im selben Raum.
- **Brauchen:**
  - Die Puppe im Innenraum anzeigen (Interior-ID übertragen, `GET_INTERIOR_FROM_ENTITY`, 39 INTERIOR-Natives).
  - Den Innenraum beim anderen laden, wenn er dazukommt.

**S9.3 Nebenaktivitäten parallel** ○
- Jeder kann Nebenaktivitäten machen. Läuft das Skript nur beim Host oder bei jedem lokal? Lokal, solange es keine
  geteilten Entities braucht.

**S9.4 Zum anderen kommen** ◐
- **Ziel:** Ein Knopf in F4: „zu meinem Partner“. Kameraflug hoch, rüber, runter, und man steht neben ihm.
- **Stand:** Der Beitrittsflug macht das schon (0.5.0, T61 bestanden). Fehlt: ein Knopf, der es jederzeit macht,
  in beide Richtungen.
- **Brauchen:** Den Lobby-Eintrag „Zu Jason / Lucia fliegen“, der `SkyCam` mit dem letzten Zustand des anderen
  startet.
- **Baut auf:** S11.1

**S9.5 Getrennt, aber gleiche Story** ○
- Der Gast kann keine Missionen starten (nur der Host). Startet der Host eine, während der Gast weg ist: Einladung
  mit Flug (S9.4) oder der Gast bleibt frei (S8.9).

### S10 Kommunikation und HUD

**S10.1 Blip des anderen** ○
- **Ziel:** Ein farbiger Punkt auf Minimap und Karte, mit Richtungspfeil und Name.
- **Brauchen:** `ADD_BLIP_FOR_ENTITY` auf die Puppe, weit weg `ADD_BLIP_FOR_COORD` (85 BLIP-Natives). Farbe je Rolle.

**S10.2 Namensschild** ✓
- Das Schild über der Puppe zeigt jetzt „co-op (host)“. Später den gewählten Namen, Entfernung und Zustand
  (pausiert, niedergeschlagen).

**S10.3 Wegpunkt teilen** ○
- Setzt einer einen Wegpunkt auf der Karte, hat der andere ihn auch (`GET_FIRST_BLIP_INFO_ID` mit Wegpunkt-Art, als
  Ereignis).

**S10.4 Pings** ○
- Ein Knopf markiert, was man ansieht (Auto, Person, Ort), mit einem Marker beim anderen.

**S10.5 Chat** ○
- Texteingabe gibt es schon im F4-Fenster. Ein kleiner Chat (Enter, tippen, Enter) über S1.2. Braucht H5 nicht mehr.

**S10.6 Sprachchat** ○
- **Entscheidung:** Zuerst Discord oder Ähnliches nebenbei. Eigene Sprache (Opus und Mikrofon) erst ganz am Ende,
  wenn überhaupt.

**S10.7 Benachrichtigungen** ○
- Ein kurzer Hinweis oben: „Lucia ist beigetreten“, „Jason wurde niedergeschlagen“, „Fahndung 3 Sterne“. Über das
  Toast-System von LuzHook.

**S10.8 Partner-HUD** ○
- Unter der Minimap: Leben und Rüstung des anderen und die Entfernung. Braucht S2.7.

### S11 Präsentation

**S11.1 Beitrittsflug** ✓
- Kamera in drei Sprüngen hoch, Schwenk, drei Sprünge runter, landen beim Host (T61).

**S11.2 Filter und Ton beim Flug** ◐
- **Ziel:** Der orange, rauschige Bildfilter und der Whoosh-Ton, wie beim Figurenwechsel des Spiels.
- **Stand:** Der Wechsel des Spiels ruft einmal `_PLAY_ANIMPOSTFX_STACKHASH` auf (FX1). Der Name des Effekts fehlt
  noch (FX2: Trace mit Argumenten).
- **Brauchen:** den Effekt-Hash, `_PLAY_ANIMPOSTFX_STACKHASH` beim Start, `_STOP_ANIMPOSTFX_STACKHASH` beim Landen,
  und den Ton (Trace der Sound-Natives beim Wechsel).

**S11.3 Übergänge** ○
- Abblenden statt Springen bei: Wiederbeleben, Checkpoint, Verbindungsverlust (die Puppe löst sich mit Alpha auf).

**S11.4 Lobby-Aussehen** ◐
- Das F4-Fenster ist funktional. Später schöner: Rollen-Bilder, Ping, Status des anderen. Keine Rockstar-Logos oder
  -Schriften.

### S12 Stabilität, Sicherheit und Werkzeuge

**S12.1 Spielstand-Schutz** ○
- **Ziel:** Kein Test und kein Koop kann einen Spielstand kaputt machen.
- **Brauchen:**
  - Vor jedem Beitreten die Spielstände des Gasts sichern (Ordner mit Zeitstempel).
  - Autosave während des Koop sperren (H10) oder gezielt nur beim Host erlauben.
  - Forschung: Wo liegen die Spielstände unter VODKA?

**S12.2 Absturzsicherheit** ◐
- Regeln: *_ASYNC-Natives nie mit 0-Delegate. Keine Natives außerhalb des Skript-Fibers. Sockets beim Entladen
  schließen (✓). Ungültige Pakete verwerfen (✓, coretest „junk“). Stürzt einer ab, sieht der andere nach 5 s
  „Verbindung verloren“ (✓).

**S12.3 Versionsgleichheit** → S1.3

**S12.4 Testwerkzeuge** ◐
- fakepeer ✓.
- Später: fakepeer bekommt Szenarien, z. B. „fährt eine Strecke“, „schießt“, „wirft eine Granate“, „gibt ein Auto
  ab“ (Besitzwechsel), dazu einen Paketverlust-Schalter.
- Zwei Spiele auf einem PC gehen wohl nicht (ein Spiel pro Konto). Darum zählt der fakepeer doppelt.

**S12.5 Leistung** ○
- Budget: LuzLink unter 1 ms pro Frame. Messen im Statusfeld. Natives pro Frame zählen (Trace count).

**S12.6 Desync erkennen und heilen** ○
- **Ziel:** Läuft etwas auseinander (eine Kopie steht woanders, eine Tür ist offen statt zu), heilt es sich.
- **Brauchen:** Alle 10 s eine Prüfsumme des geteilten Zustands, bei Abweichung einen vollen Abzug vom Besitzer. Das
  gleiche passiert beim Wiederverbinden (S1.7).
- **Baut auf:** S3.1

**S12.7 Logs** ✓
- LuzHook.log, LuzConsole.log und LuzTrace.log, dazu der Status in LuzLink.

**S12.8 Verteilung an den Mitspieler** ○
- Ein Paket (LuzHook und LuzLink, eine Anleitung, die Tailscale-Schritte) und ein Versions-Check. Vor einer
  öffentlichen Veröffentlichung: die Lizenzfrage zu rage.tools klären.

---

## 4. Ausbaustufen

Jede Stufe endet mit einem Testabend zu zweit. Innerhalb einer Stufe ist die Reihenfolge der Liste die
Bau-Reihenfolge.

### Stufe 1: „Zusammen in einer Welt“ *(fast erreicht)*

Fertig, wenn ihr 30 Minuten zusammen frei herumlauft, fahrt und schießt, ohne Absturz, und jeder ist seine Figur.

1. S11.2 Filter beim Flug (läuft gerade)
2. **T42:** zwei echte PCs mit Tailscale (S1.1, S3.2 Wetter)
3. S1.2 Zuverlässiger Kanal
4. S10.1 Blips und S9.4 „Zu meinem Partner“-Knopf
5. S2.3 Springen, Klettern, Schwimmen (Grundform)
6. S1.3 Build-Prüfung im Handshake und S1.7 automatisches Wiederverbinden
7. S2.1 Gast-Figur umwandeln (Forschung, mit gesichertem Spielstand) und S1.5 Rollen

### Stufe 2: „Jeder kann alles, die Welt ist eine“

Fertig, wenn ihr zusammen einen Laden ausraubt, gemeinsam vor der Polizei flieht, in einem Auto sitzt und einer aus
dem Fenster schießt.

1. **S3.1 Entity-Sync-System** (mit fakepeer-Szenarien, S12.4)
2. S4.2 Mitfahren und S4.3 Fahrerwechsel
3. S5.6 Treffer und S5.7 tote NPCs
4. S3.3b Verkehr und Passanten vom Host in der Nähe
5. S3.4 gemeinsame Fahndung
6. S5.4 Werfen und S3.7 Explosionen
7. S5.8 Niederschlag und Wiederbeleben
8. S6.1 Ladenüberfall und S6.4 Beute
9. S4.4 bis S4.6 Fahrzeug-Aussehen, -Schaden und -Licht
10. S2.6 Aussehen (Kleidung) und S10.5 Chat

### Stufe 3: „Eigenes Leben“: Läden, Geld, Customizing, getrennte Wege

Fertig, wenn jeder in seinem Laden einkauft, sich umzieht und sein Auto tunt, und der andere sieht das Ergebnis.

1. S7.7 und S7.1 Inventar- und Geld-Forschung, Koop-Profil
2. S7.2 Läden, S7.4 Waffen, S7.5 Werkstatt
3. S9.1 Weit auseinander und S9.2 Innenräume
4. S4.7 alle Fahrzeugarten, S4.9 eigene Fahrzeuge
5. S3.5 Türen und S3.6 Pickups

### Stufe 4: „Story zu zweit“

Fertig, wenn ihr eine ganze Mission zu zweit durchspielt, mit Dialogen und Zwischensequenz.

1. S12.1 Spielstand-Schutz (vor allem anderen in dieser Stufe)
2. S8.1 Spielstand des Hosts beim Gast
3. S8.2 Missionsstart erkennen, S8.3 Missions-Entities
4. S8.4 die zweite Hauptfigur übernehmen (Missionsaufgaben)
5. S8.6 Dialoge, S8.8 Ziele und Fehlschlag
6. S8.7 Zwischensequenzen
7. S8.5 Figurenwechsel, S8.9 Missionen für eine Figur, S8.10 Speichern

### Stufe 5: „Ausgereift“

Alles, was dann noch fehlt oder sich nicht richtig anfühlt:
- S5.3 Zielen
- S2.4 Animationen und S2.5 Blick
- S1.8 Bandbreite
- S12.6 Desync-Heilung
- S11.3 Übergänge, S11.4 Lobby
- S10.3 und S10.4 Wegpunkte und Pings, S10.7 und S10.8 Benachrichtigungen und Partner-HUD
- Tiere, Anhänger, Stimme

---

## 5. Offene Forschungsfragen, gesammelt

| # | Frage | Für | Wie herausfinden |
|---|---|---|---|
| F1 | Welcher PostFX-Effekt läuft beim Figurenwechsel? | S11.2 | Trace `_PLAY_ANIMPOSTFX_STACKHASH` beim Wechsel (FX2) |
| F2 | Macht `_CHANGE_PLAYER_TO_PED` die eigene Figur zu Lucia mit voller Steuerung? Was wird aus der alten? Speichert das Spiel das? | S2.1 | Konsole, mit gesichertem Spielstand |
| F3 | Wie werden Interaktionen (Kasse, Tür, Sitzen) abgespielt? | S2.4, S6.1 | Trace während einer Interaktion |
| F4 | Wie lese und setze ich angelegte Kleidung (Item-GUIDs)? | S2.6, S7 | Konsole: Inventar-Natives an der eigenen Figur |
| F5 | Lässt sich die Polizei des Hosts auf die Puppe hetzen? | S3.4 | Konsole: Beziehungsgruppen, Fahndung setzen |
| F6 | Lässt sich der eigene Tod verzögern (Niederschlag)? | S5.8 | Konsole: Gesundheit halten, Ragdoll |
| F7 | Wie verwaltet VI Geld (pro Figur, gemeinsam)? | S7.1 | Trace beim Einkaufen |
| F8 | Laufen Shop-Skripte mit umgewandelter Figur? | S7.2 | nach F2 |
| F9 | Lässt sich ein Spielstand per Native laden? Wo liegen die Spielstände? | S8.1, S12.1 | SAVE-Natives, Dateisystem |
| F10 | Wie startet eine Mission, wie eine Zwischensequenz (`ANIM_SCENE`)? | S8.2, S8.7 | Trace beim Missionsstart |
| F11 | Welche Aufgaben gibt eine Mission der zweiten Hauptfigur? | S8.4 | Trace der TASK-Natives auf ihren Handle |
| F12 | Lässt sich der Figurenwechsel der Story abfangen? | S8.5 | Trace beim Wechsel (die FX1-Liste hilft) |
| F13 | Wie dicht lassen sich Verkehr und Passanten pro Gebiet abschalten? | S3.3b | Population-Natives |

---

## 6. Risiken

| Risiko | Wirkung | Was wir dagegen tun |
|---|---|---|
| Die Gast-Figur lässt sich nicht sauber umwandeln (F2) | Der Gast spielt Jason, obwohl er Lucia sein soll | Rückfall: Der Gast bleibt seine Figur, und beim Host ist er die zweite Hauptfigur. Optisch passt es beim Host, beim Gast nicht |
| Missionsskripte erwarten Dinge, die nur beim Host sind | Die Story beim Gast bricht | Beim Gast laufen keine Missionen. Alles kommt als Kopie vom Host (S8.3) |
| Zwischensequenzen lassen sich nicht synchron abspielen | Der Gast sieht schwarz | Weg b) in S8.7 |
| Spielstand kaputt | Fortschritt weg | S12.1 vor jedem Story-Test, nie den echten Spielstand des Gasts überschreiben |
| Das Spiel-Update ändert Natives oder Adressen (neuer VODKA-Build) | LuzLink geht nicht mehr | Build-Prüfung (S1.3). Natives über Hash, nicht Adresse. Trace-Werkzeuge zum schnellen Wiederfinden |
| Zu viel Bandbreite bei vielen Kopien | Ruckeln | S1.8, Interessenbereich |
| Veröffentlichung: Lizenz der Native-Namen | Rechtliches | Vor jedem öffentlichen Push klären (S12.8) |

---

## 7. So arbeiten wir

- **Bauen, dann testen, dann reifen.** Jeder Punkt kommt zuerst in einer groben Form ins Spiel, und dein Test
  entscheidet, was als Nächstes kommt.
- **Erst mit fakepeer, dann zu zweit.** Jede Funktion bekommt eine fakepeer-Variante, bevor ein Testabend sie braucht.
- **live-tests.md** sagt immer, was jetzt zu testen ist und was wir brauchen. Dieser Plan sagt, wohin es geht. Wenn ein
  Punkt fertig ist, bekommt er hier ✓ und in live-tests.md seinen Eintrag unter „Erledigt“.
- **Forschung** kommt nach `docs/research/`, mit Test-Nummer und Datum.
