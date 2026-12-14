<div align="center">

# 💜 Bei LuzLink mitmachen

**Jede gemeinsame Fahrt, von der ihr berichtet, macht die nächste besser.**

[English](CONTRIBUTING.md) · **Deutsch**

[Testen](#testen) · [Fehler melden](#fehler) · [Ideen](#ideen) · [Screenshots](#medien) · [Übersetzungen](#uebersetzungen) · [Code](#code) · [Pull Requests](#pull-requests)

</div>

---

Schön, dass du da bist. Du musst nicht programmieren können, um wirklich zu helfen: LuzLink hat weit mehr Features, als eine Person testen kann, und viele lassen sich nur von **zwei Leuten an zwei PCs** beurteilen.

## Such dir deinen Einstieg

| Ich möchte… | Zeit | Was du brauchst | Weiter |
|---|---|---|---|
| Ein Feature ausprobieren und berichten | 10 Min | Das Spiel und LuzLink | [Testen](#testen) |
| Etwas Kaputtes melden | 5 Min | Deine Beobachtung | [Fehler](#fehler) |
| Ein Feature vorschlagen | 5 Min | Eine Idee | [Ideen](#ideen) |
| Screenshots oder Clips teilen | 15 Min | Einen schönen Moment im Spiel | [Screenshots](#medien) |
| Deutsche oder englische Texte verbessern | 30 Min | Einen Texteditor | [Übersetzungen](#uebersetzungen) |
| Etwas reparieren oder bauen | ein paar Abende | Visual Studio 2022 | [Code](#code) |
| LuzLink in einen Launcher oder Mod einbinden | je nachdem | Einen kurzen Vorschlag | [Kooperation](https://github.com/acuteflower/luzlink/issues/new?template=collaboration.md) |

Deutsch und Englisch sind überall willkommen.

<a name="testen"></a>

## 🧪 Testen

Hier wird Hilfe am dringendsten gebraucht. Die [Test-Übersicht](docs/ingame-tests.md) listet **265+ klassische Testfälle** sowie die **`0.19.2`**-Räume/Freunde (**R1–R12**), **`OV-28`/`OV-29`**-Nachtests (**FIX28**), Spawn-/Paritätsprüfungen, Handy-Handel (**PT15**), natives Fokusmenü (**IN14**), Karten-UI (**UI16**), Vorab-Checkliste (**PF01**) und die wichtigen Nachtests (**FIX24–27**).

1. **Fall auswählen** und in den [vorhandenen Berichten](https://github.com/acuteflower/luzlink/issues?q=is%3Aissue+Playtest) nachsehen. Ein zweiter unabhängiger Versuch ist trotzdem willkommen.
2. **Aufbau notieren**: LuzLink-Version auf beiden PCs, Spiel-Build, LAN oder Internet, ein PC oder zwei.
3. **Von beiden Seiten beobachten.** Eine Person führt die Aktion aus, die andere beschreibt das Ergebnis. Dann tauschen.
4. **[Ergebnis melden](https://github.com/acuteflower/luzlink/issues/new?template=playtest.md)**: bestanden, fehlgeschlagen, teilweise oder blockiert. Ein Fall pro Issue.

**Gute erste Fälle**

| Fall | Was du tust | Worauf du achtest |
|---|---|---|
| **CH03** · Chat | Beide drücken <kbd>Y</kbd> und schreiben sich mit Umlauten | Nachrichten kommen einmal und in Reihenfolge an; nach dem Schließen geht die Steuerung wieder |
| **PR02** · Innenräume | Einer geht in einen Laden, der andere wartet, dann beide rein und raus | Wo ist der Partner, wann ist er sichtbar, taucht er jemals doppelt auf? |
| **CH10** · Bewegter Ping | Einer markiert mit <kbd>B</kbd> ein Auto, der andere fährt es weg | Der Marker bleibt auf beiden Bildschirmen am selben Auto |

> [!WARNING]
> Sichert vorher eure Spielstände. Brecht ab, wenn die Steuerung hängt oder sich ein Spielstand seltsam verhält. Testet Story-Fortschritt nie mit eurem einzigen Spielstand.

Was als Nachweis zählt: Ein Lauf mit dem <kbd>F9</kbd>-Geist ist eine lokale Wiedergabe, ein Lauf mit `fakepeer` nutzt einen simulierten Partner, und **nur zwei echte Spiele zählen als Zwei-PC-Test**. Schreibt bitte dazu, was davon ihr gemacht habt.

<a name="fehler"></a>

## 🐞 Fehler melden

[Fehlerbericht eröffnen](https://github.com/acuteflower/luzlink/issues/new?template=session.md). Am meisten helfen diese Angaben:

- Welche Versionen laufen auf **jedem** PC (GTA VI, VODKA, LuzHook, LuzLink)?
- Was hast du Schritt für Schritt gemacht?
- Wo waren die beiden Bildschirme **zum ersten Mal** verschieden?
- Hilft ein erneuter Beitritt? Wie oft passiert es?
- Was zeigen die Zähler unter **F4 → Diagnose**?

<a name="ideen"></a>

## 💡 Feature vorschlagen

[Feature-Wunsch eröffnen](https://github.com/acuteflower/luzlink/issues/new?template=feature.md) und den **Moment** beschreiben, den ihr zusammen erleben wollt („wir wollen…“), nicht nur die technische Lösung. Vorher lohnt ein Blick in den [Fahrplan](docs/masterplan.md). Manches ist absichtlich nicht geplant:

- mehr als zwei Spieler, Serverlisten, Kick oder Bann
- eigener Sprachchat (das kann Discord gut)
- Trainer-Cheats im Koop
- alles rund um GTA Online

<a name="medien"></a>

## 📸 Screenshots, Clips und Anleitungen

In der README stehen noch Platzhalter, und wir würden sie gern mit euren Momenten füllen. Der [Medien-Leitfaden](docs/media/README.md) listet jeden offenen Platz mit Größe und Dateinamen.

Teilt nur Aufnahmen, die ihr selbst gemacht habt. Blendet Einladungscodes, IP-Adressen, Kontonamen und Chat aus. Sagt uns, wie wir euch nennen dürfen.

<a name="uebersetzungen"></a>

## 🌍 Übersetzungen

LuzLink gibt es auf Englisch und Deutsch.

| Texte | Wo |
|---|---|
| Einstellungen, Tasten und Hilfe im Luz-Menü | `manifests/LuzLink.luz.json`, unter `i18n.de`. Der Schlüssel ist der exakte englische Text |
| F4-Koop-Karte | `plugin/card.cpp`, als Paare `tr(L"English", L"Deutsch")` |
| Spieler-Doku | `README.md` und `README.de.md`, `CONTRIBUTING.md` und `CONTRIBUTING.de.md`. Bitte immer beide Fassungen ändern |

Jeder sichtbare Text im Manifest braucht einen passenden deutschen Eintrag. Eine dritte Sprache braucht erst eine Code-Änderung, also bitte vorher vorschlagen.

<a name="code"></a>

## 💻 Code

### Einrichten

Du brauchst Windows x64, **Visual Studio 2022** (Desktopentwicklung mit C++), **CMake 3.21+** und **Python 3.10+**. LuzLink baut gegen [LuzHook](https://github.com/acuteflower/luz), ausgecheckt **neben** diesem Repository:

```powershell
git clone https://github.com/acuteflower/luz.git luzhook
git clone https://github.com/acuteflower/luzlink.git luzlink
```

```powershell
cmake -S luzhook -B luzhook/build -G "Visual Studio 17 2022" -A x64
cmake --build luzhook/build --config Release --target LuzHook
```

```powershell
cd luzlink
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DLUZHOOK_DIR="../luzhook"
cmake --build build --config Release
powershell -ExecutionPolicy Bypass -File tools\test.ps1
```

`tools\test.ps1` führt alle Prüfungen aus, die ohne Spiel gehen, genau wie die CI. **Du kannst auch ohne das Spiel beitragen**, solange deine Änderung in `core/` liegt.

### Wo was liegt

| Ordner | Inhalt |
|---|---|
| `core/` | Spielunabhängige Logik: Protokoll, Verschlüsselung, Zustandsmaschinen, Codecs |
| `plugin/` | Alles, was mit dem Spiel spricht, und die F4-Karte |
| `tests/` | `coretest` und seine `.inc`-Dateien je Subsystem |
| `tools/` | `fakepeer` (simulierter Partner), Netzwerktests, Paketbau, Installer |
| `manifests/` | Einstellungen und Übersetzungen für das Luz-Menü |
| `docs/` | Ein Dokument je Subsystem; Engine-Befunde in `docs/research/` |

### Testen ohne zweiten PC

| Werkzeug | Was es tut |
|---|---|
| <kbd>F9</kbd> im Spiel | Spielt deine eigene Bewegung als Geist ab |
| `build\Release\fakepeer.exe --listen --port 27315 --verbose` | Ein simulierter Partner, der dir folgt, mitfährt und dich wiederbelebt ([Details](docs/begleiter.md)) |
| `fakepeer --scenario <name>` | Vorbereitete Situationen: Fahrzeuge, Kampf, Story und mehr |
| `python -I tools/test-<bereich>.py build` | Netzwerktest mit zwei Prozessen, teils mit Paketverlust |

### Grundregeln

Es gibt sie, weil ein Verstoß das Spiel abstürzen lässt oder Spielstände beschädigt. Die vollständige Liste steht in den [Entwicklungs-Richtlinien](docs/richtlinien.md).

1. **`core/` kennt kein Spiel.** Dort keine Spiel-Header, und jede Regel bekommt einen Test.
2. **Misstraue jedem Paket.** Decoder weisen kurze, kaputte, NaN- oder Außerhalb-des-Bereichs-Daten ab.
3. **Spiel-Natives laufen nur im Skript-Thread.** Nie aus dem Render-Thread, einem Hilfsthread oder `DllMain`.
4. **Frame-Budget einhalten**: im Schnitt unter 1 ms pro Tick.
5. **Nie einen Spielstand gefährden.** Die Story-Figuren nicht löschen oder dauerhaft verändern.
6. **Protokoll-IDs sind reserviert.** `Msg`, `Ev`, State-Keys und Ports nur aus der Registry in den Richtlinien, damit nichts kollidiert.
7. **Neue Engine-Aufrufe brauchen Belege** in `docs/research/`. Ein fehlerhaftes Native kann das ganze Spiel einfrieren.

### Fertig ist es, wenn

- [ ] Die Logik in `core/` liegt und in `coretest` geprüft ist, `0 failed`
- [ ] Es, wo sinnvoll, ein `fakepeer`-Szenario oder einen Netzwerktest gibt
- [ ] Neue Nachrichten in der Diagnose auftauchen
- [ ] Alte Aufnahmen (`.lzlg`) weiterhin laden
- [ ] Neue sichtbare Texte auf Englisch **und** Deutsch da sind
- [ ] Es ein kurzes Dokument in `docs/` und Testschritte fürs Spiel gibt
- [ ] Ein Eintrag im [CHANGELOG.md](CHANGELOG.md) steht

<a name="pull-requests"></a>

## 🔀 Pull Requests

1. Bei allem, was größer als ein kleiner Fix ist, **zuerst ein Issue eröffnen**, damit wir die Richtung klären.
2. Forken und einen fokussierten Branch anlegen, zum Beispiel `fix/passenger-door`.
3. Ein Thema pro Commit. In klaren Worten sagen, was sich ändert und warum.
4. Pull Request gegen `main` öffnen und die Vorlage ausfüllen.
5. Sagen, was du **getestet** hast und was noch **einen zweiten PC braucht**. Beides ist in Ordnung, Raten nicht.

Bei Änderungen am Netzwerk bitte beschreiben, wie sich eine ältere Gegenstelle verhält. Jeder Pull Request wird von der CI gebaut und getestet.

## 🚫 Bitte nie hochladen

- Spieldateien, extrahierte Assets oder Kunstwerke anderer
- Spielstände, Speicherabbilder, Rohlogs
- Einladungscodes, IP-Adressen, Kontonamen, Tokens

## 🤗 Miteinander

Seid freundlich und unterstellt gute Absichten. Unser [Verhaltenskodex](CODE_OF_CONDUCT.md) ist kurz. Fragen gehen an die [Hilfe](SUPPORT.md), Sicherheitsprobleme beschreibt die [Sicherheitsrichtlinie](SECURITY.md).

Mit deinem Beitrag stimmst du zu, dass er unter der [MIT-Lizenz](LICENSE) steht. Übernommene Recherche nennt ihre Quelle.
