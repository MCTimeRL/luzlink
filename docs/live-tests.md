# LuzLink: was im Spiel zu testen ist

Die eine Liste, aus der du weißt, was als Nächstes zu tun ist. Sie wird nach jedem Testabend und jeder neuen Version
aktualisiert: **Oben steht immer nur, was jetzt dran ist.** Darunter der Weg bis zum fertigen Koop, was wir dafür
brauchen, und ganz unten alles Erledigte mit Ergebnis.

Ergebnisse: schreib sie einfach in den Chat (Text, Bild vom Statusfeld). Sie werden hier und in `docs\research\`
eingetragen. **Konsolentests fahre ich selbst**, solange das Spiel läuft (über `mods\Luz\dev\LuzConsole.run`, Dev-Modus);
du sagst mir nur, was du siehst.

**Stand:** LuzLink **0.8.0** (S1.5 Rollen, S2.1 eigene Figur) ist installiert und geladen (2026-12-13, 00:05). Fake-Host als **Jason** auf `127.0.0.1:27320`, bis ~01:20 (jede Sitzung beginnt wieder als Jason); er stimmt jedem Tausch nach 2 s zu. Spielstand gesichert: `before-switch-test` (LuzHook `saves`). Die neue LuzHook.dll (T68) wirkt erst nach einem Spielneustart.

**Immer:** ein Spielstand, den du verlieren darfst (LuzHook sichert beim Start; `saves backup luzlink` in der Konsole
sichert sofort). Dev-Modus an (`dev=1` in `mods\Luz\settings\LuzHook.ini`), Konsole mit der Taste links neben 1.

Tasten: **F9** Geist an/aus · **F10** Modus (P2 velocity ist Standard, P1 teleport nur zum Messen) · **F11**
simulierte Leitung · **Shift+F9** Aufnahme · **Shift+F10** Aufnahme abspielen.

---

## 1. Jetzt testen (LuzLink 0.10.0)

Reihenfolge ist Absicht: das Wichtigste zuerst. Geist an (F9), Modus P2. Ist Jason in der Welt, nimmt LuzLink
ihn; ist er geparkt, seinen eigenen (Statusfeld: „the game's“ oder „spawned“). Beides zählt, ideal einmal jeder.

| # | Was tun | Worauf achten, was mir schicken | Ergebnis |
|---|---|---|---|
| T63 | **F4** drücken | Kommt die neue Karte im Luz-Design (Glas, Neon, Skyline, Tabs Sitzung/Verbindung/Einstellungen)? Schließt sie Luz (F3) bzw. LuzMenu (F2), und umgekehrt? Pfeile, Bild↑/↓, Enter, Esc gehen? | Karte kommt im Luz-Design (Screenshot 23:13). Gefunden: Die HUD-Anzeigen von LuzMenu (Leben, Ausdauer, FPS) lagen darüber, behoben (LuzMenu blendet sie jetzt unter jeder Luz-Karte aus). Kopf heißt jetzt „luz LINK“. Die Hyper-V-Adresse 172.27.x ist raus. **Nochmal ansehen** |
| T64 | Sitzung → Beitreten: `127.0.0.1 27320` tippen, Enter (Fake-Host läuft) | Flug wie bisher, du landest bei Jason. Oben links die **Statusanzeige** (verbunden, Ping), über Jason das **Namensschild** „fakepeer · 4 m“. Tab Verbindung: Ping, Verlust 0 %, **AES-256-GCM**, **Sicherheitscode** (gleich wie in der fakepeer-Konsole, ich vergleiche) | **Bestanden** (23:20): verbunden, fakepeer 4 m daneben, Ping 71 ms, Verlust 0 %, AES-256-GCM · P-256. Sicherheitscode **079 450** in Karte und fakepeer-Konsole gleich. Gefunden: hinter „fakepeer“ stand ein einsamer Punkt (fakepeer hat keine Figur), behoben |
| T65 | Verbindung → **Kanal testen**, Enter | Nach kurzer Zeit „bestanden“ und im Detail „201 of 201 back in order, 64 KB intact, … ms“? Meldung oben rechts? | **Bestanden** (23:30): „201 of 201 back in order, 64 KB intact, 312 ms there and back“, Ereignisse ein 403 / aus 403, 8 neu gesendet. Gefunden: das Ergebnis war Englisch, jetzt Deutsch |
| T66 | Mit dem **Pad** in der F4-Karte: Steuerkreuz hoch/runter, links/rechts, LB/RB, B | Hoch/runter geht genau eine Zeile in die richtige Richtung? Links/rechts und LB/RB wechseln den Tab? B geht erst zurück zu „Sitzung“, dann zu? Vorher (23:25) zählte jeder Pad-Druck doppelt, darum wirkte alles verdreht, und B schloss sofort | |
| T67 | LuzLink neu laden, während du verbunden bist und die F4-Karte offen ist | **Bestanden** (23:31, von mir per Konsole): fakepeer meldet sofort „the other player left“ (vorher erst nach 5 s Stille), Jason gelöscht („deleted 1 entities“), kein UDP-Port mehr offen, nur die neue LuzLink-Kopie geladen. Karte zu, Tasten gehen (du, 23:33). **Gefunden: Lucia blieb stehen.** LuzHook verweigerte beim Neuladen seine eigenen Spielbefehle („called outside a script fiber: refused“), das Aufräumen lief also nie. Nachgestellt mit Geist + Neuladen (23:36). Behoben in LuzHook.dll, wirkt nach Spielneustart → T68 |
| T68 | **Nach einem Spielneustart** (neue LuzHook.dll): F9 an (Lucia erscheint), dann **Einfg** | Ist Lucia danach weg? Im LuzHook.log steht „removed 1 entities“ und kein „refused“. Das Spiel löscht eine Lucia nicht (DELETE_ENTITY greift bei ihr nicht), LuzHook versteckt sie dann und räumt sie weg | |
| T69 | Beitreten `127.0.0.1 27320` (alles gleich), dann Verbindung → **Kompatibilität** | Fünf Zeilen, alle grün: Spiel-Build „gleich“, LuzLink „gleich · 0.7.0“, LuzHook „gleich · 1.0.0“, Figuren „du Jason · Partner Lucia“, Mods „gleich (3)“? | **Bestanden** (2026-12-12, ~23:55) |
| T70 | Verlassen, beitreten `127.0.0.1 27321` (nur Hinweise) | Verbunden, Zustand „VERBUNDEN · 4 HINWEISE“, Meldung „Hinweis: ihr spielt beide Jason …“. LuzLink 0.7.0/0.7.3, LuzHook 1.0.0/1.0.1, Figuren und Mods gelb. Bei Mods im Detail: „LuzMenu: 1.0.0 / 1.1.0“, „Trainer: fehlt / 2.0“? | **Bestanden** (2026-12-12, ~23:55) |
| T71 | Verlassen, beitreten `127.0.0.1 27322` (LuzLink 0.6.0) | Kein Flug, Zustand „ABGEWIESEN“, rote Meldung: „Der Host hat LuzLink 0.6.0, du 0.7.0. Beide brauchen dieselbe Version.“ Ruft danach nicht weiter an? | **Bestanden** (2026-12-12, ~23:55) |
| T72 | Sitzung verlassen, beitreten `127.0.0.1 27323` (anderer Build) | „Der Host spielt Spiel-Build 1700000000, du 1794606036. Beide brauchen dasselbe Spiel-Update.“? | **Bestanden** (2026-12-12, ~23:55) |
| T73 | Per Konsole (von mir): eigene Lucia erzeugen, `_CHANGE_PLAYER_TO_PED` auf sie, dann zurück auf die Jason des Spiels | **Bestanden** (2026-12-12, 23:56): beide Richtungen `true`, du warst Lucia („wurde gewechselt“). Offen: lief Steuerung, Kamera, HUD, Waffenrad als Lucia normal? |
| T74 | Als **Jason** `127.0.0.1 27320` beitreten (der Fake-Host ist auch Jason) | Nach dem Flug bist du **Lucia**, der Mitspieler daneben ist Jason. Meldung „Du bist Lucia, Jason spielt dein Mitspieler“. In der Karte unter Sitzung: Figuren „du Lucia · Partner Jason“. Steuerung, Kamera, HUD normal? | **Bestanden** (00:15–00:25): Rollen beim Beitreten richtig |
| T75 | Neben dem Mitspieler (unter 3,5 m): unter dem Namensschild steht „T halten · Charakter tauschen“. **T halten** | Die Pille füllt sich, dann „Wartet auf Jason · 20 s“. Nach 2 s stimmt der Fake-Host zu: **du bist Jason**, der Mitspieler wird Lucia. Meldung „Getauscht“. Deine Waffe in der Hand kam mit? | Teilweise (00:15): Tausch klappt. Gefunden: Lucia→Jason ergab einen **zweiten Jason** statt Lucia (eine Puppe aus der Story-Figur, nach der Freigabe wieder gezeigt). Beim Tausch kurz **an der Decke** und beide teleportiert (SET_ENTITY_COORDS hebt an). Umgebaut (00:19): **die Körper werden getauscht**, nichts erzeugt oder gelöscht, an derselben Stelle. **Bestanden nach dem Umbau** (00:25, „klappt super“): beide Richtungen, gleiche Stelle, je eine Lucia und ein Jason |
| T76 | Selbst über das Spiel die Figur wechseln (wie sonst) | LuzLink setzt dich innerhalb einer Sekunde zurück: „Du bist … (im Koop wechselt ihr nur gemeinsam)“? | |
| T77 | Sitzung verlassen | Du bist wieder die Figur, mit der du beigetreten bist (Jason), dort wo du stehst; keine zweite Figur bleibt stehen? | **Bestanden** (00:12, nach dem Umbau wieder 00:25) |
| T78 | Beitreten (`127.0.0.1 27320`), F4 offen lassen. Der Fake-Host **pausiert alle 40 s für 10 s** | Karte oben: „VERBUNDEN · MITSPIELER PAUSIERT“, Meldung „fakepeer hat pausiert“, Namensschild „· pausiert“, die Puppe steht still. Nach 10 s „spielt weiter“, **keine Trennung**? | **Bestanden** (00:29–00:30) |
| T79 | Selbst **Esc → Pausemenü**, 20 s drin bleiben, zurück | Bleibt die Verbindung (danach noch „VERBUNDEN“, gleicher Sicherheitscode)? Ich sehe im Log des Fake-Hosts „the other paused / plays on“ | **Bestanden** (00:30) |
| T80 | Verbunden, dann **Fake-Host kurz weg** (sag Bescheid, ich beende ihn für ~8 s und starte ihn neu) | Oben „VERBINDUNG HAKT · N s“, dann wieder verbunden, **du bleibst die Figur** (kein Wechsel zurück und wieder hin)? | **Bestanden** (00:30:47): Host 00:30:31 weg, 8 s später neu, nach 16 s wieder verbunden (neuer Code), **kein Figurwechsel**. Gefunden: ein kurzer Hänger beim Wiederverbinden galt schon als Pause; Schwelle 0,4 → 1,5 s |
| T81 | Verbunden, F4 → Einstellungen: „Nach Neustart fortsetzen“ ist an. **Spiel beenden und neu starten** (oder LuzLink neu laden lassen) | Sobald du in der Welt bist: „Die letzte Sitzung geht weiter“, Flug, du landest wieder beim Fake-Host? | **Bestanden** (00:31, per Neuladen): „Die letzte Sitzung geht weiter“, wieder beigetreten, gelandet. Ein zweiter Jason stand da: die Puppe von vor dem Neuladen (Aufräumen beim Neuladen, T68, wirkt erst nach Spielneustart); per Konsole versteckt. Nach einem echten Spielneustart nochmal |
| T82 | Absichtlich **verlassen**, dann neu laden | Diesmal **kein** automatisches Beitreten? | **Bestanden** (00:34): verlassen löschte `[session]`, nach dem Neuladen kein Beitritt |
| T83 | Beitreten (`127.0.0.1 27320`), F4 → Verbindung | Neue Zeile **Senderate**: „30 Hz · voll“. Der Fake-Host verwirft **20 s lang 15 %** deiner Pakete, dann 20 s nichts: fällt sie auf „21 Hz · 70 %, Leitung voll“ und weiter (nie unter 10 Hz), und kommt sie danach wieder auf „voll“? Läuft die Puppe dabei noch flüssig? | Halb (00:50): drosselt richtig (9 % Verlust → 10 Hz, 25 %, „Leitung voll“), kam aber nicht zurück: Verlust über 256 Pakete ist bei 10 Hz 25 s träge. Fix: schnelles Maß (`recentLoss`, 1/16 pro Paket), gebaut im Kern, installiert 00:56. **Bestanden** (00:59): fällt und kommt wieder |
| T84 | F4 → Einstellungen → **Upload-Grenze** auf **16 kB/s** (Enter schaltet weiter) | Ändert sich nichts Sichtbares (LuzLink braucht ~3 kB/s)? Bei „Daten“ ↑ jetzt weniger als vorher (das Modell geht nur noch einmal pro Sekunde mit)? Wieder auf „aus“ stellen | **Bestanden** |
| T85 | Ins Auto steigen, fahren, wieder aussteigen | Fährt die Puppe im richtigen Auto (das Modell kommt jetzt nur alle 1 s)? | **Bestanden** |
| T95 | Beitreten (`127.0.0.1 27320`), neben die Puppe. Deine Figur zum **Reden** bringen (Passanten anrempeln, jemanden anfahren, in die Luft schießen) | Sagt die Puppe danach **dasselbe** mit ihrer eigenen Stimme (Jason)? Im Log „speech: you said …: sent“ und „the puppet says it“? | **Klappt nicht** (01:47): jeder Spruch kam in ~50 ms an (6 von 6), aber das Spiel nahm nur jeden zweiten an und keiner war zu hören. Der Aufbau des Datenblocks reicht nicht (die Skripte rufen den Befehl nie auf, kein Vorbild). **Geparkt**, aus per Standard (`[ghost] speech=1`) |
| T96 | Mehrmals hintereinander reden lassen | Spricht sie jedes Mal, nicht doppelt, und nicht Sekunden zu spät? Stürzt nichts ab? | Entfällt (S2.8 geparkt) |
| T92 | Beitreten (`127.0.0.1 27320`), neben die Puppe stellen, **Kamera langsam links und rechts drehen** (der Fake-Host schaut parallel zu dir) | Dreht die Puppe **den Kopf** mit, solange es nach vorn bis seitlich geht (bis ~100°)? Nach hinten bleibt der Kopf beim Körper? Im Log steht „look: … the game says looking there: 1“? | **Nicht gut** (01:10, „klappt nicht richtig“). Das Spiel meldete „looking there: 1“, sah aber nicht richtig aus. Außerdem schaut man in VI außer beim Zielen kaum frei herum. **Geparkt:** aus per Standard (`[ghost] look=1` schaltet es an), kommt mit dem Zielen (S5) wieder |
| T93 | Vor die Puppe stellen (2–6 m), Kamera so drehen, dass ihre Blicklinie durch dich geht | Schaut sie **dich** an (Log „the partner looks at you“)? Sieht der Kopf natürlich aus, kein Zucken? | Entfällt (S2.5 geparkt) |
| T94 | Ins Auto steigen | Lässt die Puppe im Auto den Kopf in Ruhe (das Spiel macht das selbst)? | Entfällt (S2.5 geparkt) |
| T62 | Figur wechseln, während der Trace läuft (FX2) | Den Namen des Wechsel-Filters mitschneiden (orange, rauschig), für den Beitrittsflug | |
| T42 | Später mit deiner Freundin: beide 0.2.1. Du F4 → Host; sie F4 → Join-Feld: eine deiner Adressen aus dem Fenster (über Internet: Tailscale auf beiden PCs, oder Portfreigabe UDP 27315), Enter | Seht ihr euch gegenseitig als Puppe? | |
| T10b | Aussteigen, in ein anderes Auto steigen, losfahren | Wechselt der Geist das Auto mit, und sitzt Jason wieder am Steuer? Kommt die Meldung „the puppet was gone“? | |
| T19 | Als **Jason** spielen (wenn die Story es erlaubt): **F9** | Wird Lucia die Puppe („puppet Lucia (the game's)“)? Läuft sie genauso? | |
| T13 | In `mods\Luz\settings\LuzLink.ini` unter `[ghost]` `puppet=0` (immer der eigene Jason), F9 aus, Einfg, Geist an und im Auto, dann **Einfg** | Sind gespawnte Puppe und Geist-Auto danach weg? In `mods\Luz\LuzHook.log` steht dann „deleted 2 entities“. (Mit dem echten Jason wird nichts gelöscht, er bleibt stehen: so gewollt) | |
| T11 | **F11** bis „poor“ (180 ms, 10 % Verlust), laufen und fahren | Wie schlecht wird es? Wie oft steht „held“ rot im Statusfeld? Schreib mir „geht noch“ oder „unbrauchbar“ für DSL, far, poor | |
| T12 | **Shift+F9** (Aufnahme), 1 Minute fahren und laufen, **Shift+F9**. Dann **Shift+F10** | Spielt die Aufnahme dort ab, wo sie entstand? Liegt die Datei in `mods\Luz\LuzLink\`? | |
| T20 | Geist 10 Minuten an lassen: laufen, fahren, Ladezone, Wasser, Schwimmen | Stürzt etwas ab, hängt der Geist irgendwo fest, verschwindet Jason? Was sieht beim Schwimmen komisch aus? | |

**M1 (Geist) ist fertig. M2 läuft lokal** (Fake-Mitspieler über echtes UDP, Co-op-Fenster). Offen für M2: T42 mit zwei PCs.

---

### S1.9 Diagnose

Neuer Tab **Diagnose** (4. Tab in F4), Netz-Log, Desync-Anzeige und `fakepeer`-Szenarien ([diagnose.md](diagnose.md)).

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| D01 | Beitreten (`127.0.0.1 27320`), F4 → Tab **Diagnose** öffnen | Alle vier Tabs sichtbar (Sitzung · Verbindung · Diagnose · Einstellungen). Unter „Pakete pro Sekunde“ laufen `Ped`/`Cbt`/`Ev` live, „Leistung (Frame)“ liegt unter 1,0 ms (grün), „Desync-Status“ steht auf **Synchron** (grün), nach 5 s zeigt „Sync-Abgleich“ eine Spiegel-Abweichung nahe 0 m | offen |
| D02 | `fakepeer --listen --port 27320 --desync pos` (und danach `--desync weather`, `--desync role`, `--desync entity`) | Nach dem nächsten 5-s-Abgleich springt „Desync-Status“ auf **DESYNC** (rot) mit klarer Ursache im Detailbereich; bei geschlossener Karte zeigt die Statuspille oben links `· DESYNC` mit rotem Punkt | offen |
| D03 | `fakepeer --listen --port 27320 --net poor --blackout 15:3 --seed 42 --netlog fake.csv --verbose` | Während des 3-s-Blackouts meldet Playout `Gehalten` → `DRIFT`/`DESYNC`, danach saubere Rückkehr auf `Synchron`. Konsole zeigt `diag/s:`-Zeilen; `fake.csv` enthält eine Zeile pro Sekunde | offen |
| D04 | Im Tab **Diagnose**: **Netz-Log (CSV)** einschalten, 15 s spielen, dann **Diagnose-Bericht speichern** drücken | Statuspille zeigt `· LOG`; in `mods\Luz\LuzLink\` liegen `netlog-*.csv` (sauberer CSV-Header + Sekundenzeilen) und `diag-*.txt` (Kompatibilität, Sync-Achsen, Vorfälle, letzte 60 s Tabelle) | offen |
| D05 | Im Tab **Diagnose**: **Simulierte Leitung (Sitzung)** auf `Schlecht` schalten, laufen/fahren, dann zurück auf `aus` | Statuspille zeigt `· SIM`, Ping und Verlust im Tab Verbindung steigen sichtbar, S1.8-Senderate drosselt und erholt sich nach dem Zurückschalten | offen |
| D06 | `fakepeer --listen --port 27320 --scenario circle` (danach `drive`, `shoot`, `burst`) | Puppe läuft selbstständig eine Runde / fährt im Auto / schießt periodisch / schickt Event-Salven sichtbar im Netz-Log, ganz ohne eigene Aufnahme | offen |

### S2.1 Die eigene Figur

Vollständiger Körper-Lebenszyklus ([figur.md](figur.md)), erst nach Laden des aktuellen Builds. Fake-Host als Jason
auf `127.0.0.1:27320`.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| T86 | Als Jason mit mehreren Waffen (z. B. Pistole + Gewehr + Nahkampf) und halb vollem Leben beitreten | Bereits oben in der SkyCam umgewandelt: du landest direkt als Lucia (kein Aufploppen am Boden). In F4 → Sitzung steht **Körper: LuzLink-Körper · gesichert**; Waffenrad und Munition sind vollständig da (inkl. gehaltener Waffe) und Leben/Fahndung passen. In `mods\Luz\saves\` liegt ein automatisches Backup `*-before-luzlink-body` | offen |
| T87 | **Im Auto** (Fahrersitz) beitreten, später im Auto Tausch oder Sitzung verlassen | Du bleibst sauber auf dem Fahrersitz, keine unsichtbare blockierende Figur im Sitz, kein Dach-Teleport | offen |
| T88 | Während der Sitzung als Lucia eine neue Waffe aufnehmen / Munition verschießen, dann **Sitzung verlassen** | Zurück als Jason; neu aufgenommene Waffe und verbrauchte/aktuelle Munition sind auf die Original-Figur übertragen. Danach nochmal beitreten und verlassen: kein doppelter Jason/Lucia, im Log steht `reused LuzLink body` | offen |
| T89 | Als LuzLink-Lucia **sterben** (Explosion/Sturz), während der Tod-Animation ggf. Verbindung trennen | Kein unsichtbarer/eingefrorener Respawn am Krankenhaus (`EmergencyUnpark` greift); verzögertes `restore()` wartet bis nach dem Respawn und stellt das Original sauber wieder her | offen |
| T90 | Verbunden als LuzLink-Lucia: **Einfg** (Plugins neu laden), vorher `[net] resume=0` testen | Nach dem Neuladen erkennt LuzLink `[body] active=1` und holt die echte Story-Figur per PERSCHAR-Selbstheilung zurück (oder über F4 → „Original-Figur wiederherstellen“) | offen |
| T91 | Als LuzLink-Lucia ein manuelles Speichern / Autosave auslösen, Spielstand danach laden (F2, Backup vorhanden) | Speicher-Wächter meldet Autosave im Log; prüfen, ob der gespeicherte Stand sauber als reguläre Story-Figur lädt | offen |

### S2.3 Bewegung

Neuer Arbeitsstand, erst nach Laden des passenden Builds. P2 mit F9. Jeweils eigene und geliehene
Puppe unterscheiden. Bei Fehlern Aktion, Ort, Puppe und Aufnahme (Shift+F9) festhalten.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| B01 | Stehen, über die Winkelgrenze drehen, losrennen, abrupt halten | Kein Vollkreis, kein Weiterrutschen | offen |
| B02 | Aus Stand und Sprint springen, niedrige Mauer, hohe Kante, danach laufen | Je ein Absprung, kein zweiter beim Landen, kein Laufauftrag mitten im Klettern | offen |
| B03 | Ufer, Schwimmen, Abtauchen, Auftauchen, an Land gehen | Tiefe und Ufer stimmen, keine bleibende Höhendifferenz | offen |
| B04 | Ducken im Stand und Gehen, Schleichen, Deckung betreten, halten und verlassen | Wann greift die Duckpose, wann fehlt die Haltung oder bleibt sie hängen? | offen |
| B05 | Fall und Aufstehen, freier Fall und Schirm, Landung | Fallbahn, tatsächliche Ragdoll-Pose und Rückkehr getrennt bewerten | offen |
| B06 | Leiter aufwärts, abwärts, oben weiterlaufen, ins Auto und wieder aussteigen | Kein zweiter Kletterstart und kein alter Auftrag nach Ausstieg | offen |
| B07 | B02/B03 mit F11 poor und Shift+F10 wiederholen, dann fakepeer-Echo über UDP mit Pause und Wiederbeitritt | Nur einmal springen, kein später Sprung nach Pause, gleicher Verlauf in Aufnahme und Echo | offen |

### S2.4 Animationen und Gesten

[Ablauf](animationen.md) · [Forschung F3](research/animationen.md). Nach Laden des passenden Builds
mit P2 und eigener Puppe prüfen. Pro Test Körperart, Uhrzeit und sichtbares Ergebnis eintragen.
Im LuzHook.log nach `LuzLink: pose` suchen. Ein Eintrag allein bestätigt keine sichtbare Animation.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| A01 | F9, zu Fuß Umschalt+F11, nach drei Sekunden loslaufen | Beide heben einmal die Hände und nehmen sie wieder herunter. Kein Neustart alle 400 ms | offen |
| A02 | Telefon öffnen, Menü wechseln, gehen, schließen | Richtige Hand, kein dauerhaftes Gerät, andere Figur bleibt steuerbar | offen |
| A03 | Freier Sitz oder Liege, aufstehen, wiederholen bei besetztem Platz | Gleicher Szenariopunkt, niemand wird verdrängt. Bei F9 mit besetztem Ziel auch die Aufnahme nach Verlassen testen | offen |
| A04 | Tür und Kasse getrennt benutzen, Modell und Position protokollieren | Richtige S3.1-ID auch bei zwei gleichen Objekten, keine zweite Entnahme. Griff und Kassenanimation gesondert beurteilen | offen |
| A05 | Während einer Geste springen, Auto betreten, Figur tauschen und pausieren | Kein alter Auftrag auf der Folgefigur, Fahr- und Laufsteuerung bleiben erhalten | offen |
| A06 | fakepeer mit `--scenario gesture` und dann unter Verlust | Drei Sekunden Hände oben, drei unten. Fehlende Auffrischung endet selbständig | offen |
| A07 | Shift+F9 während der Geste, danach Shift+F10 zweimal und F11 poor | Aufnahmestart in laufender Pose, Schleife ohne alte Kennung, keine hängende Pose | offen |
| A08 | Bestätigtes Clip-Paar mit ausgeschalteten Knoten lesen. Erst nach Klärung des Knotentyps Wiedergabe prüfen | Hashpaar, Phase, Ladezeit und Abbruch festhalten. Unbekanntes Paar löst keinen Auftrag aus | offen |

### S2.6 Aussehen

[Konzept & Protokoll](aussehen.md) · [Engine- & Native-Befunde](research/aussehen.md). Allein prüfbar mit
`fakepeer --listen --port 27320 --scenario appearance --verbose` (20-s-Durchlauf), mit `--outfit`/`--kit`/`--dirt`/
`--wet`/`--sweat`/`--blood`/`--cleanliness` sowie im lokalen Geist (`F9`) und in Aufnahmen (`Shift+F9`/`F10`).

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| O01 | `fakepeer --listen --port 27320 --scenario appearance --verbose`, beitreten und Puppe beobachten | Alle 4 s sichtbarer Wechsel an der Puppe: sauber/trocken → durchnässt (inkl. nasse Haare) → dreckig/matschig → verschwitzt → blutig → wieder sauber. Im `LuzHook.log` stehen `LuzLink: appearance send` und `LuzLink: appearance apply` | offen |
| O02 | Während O01: **F4** → Tab **Diagnose** → Zeile **Aussehen (S2.6)** markieren + **Diagnose-Bericht speichern** | Zeigt Bridge (`LuzHook-SDK` nach Neustart bzw. `Direkt-Fallback` bei Hot-Reload), Sende-/Empfangs- und Apply-Zähler sowie deine eigene und des Partners Outfit-Hash, Kit-Anzahl und Dreck/Nässe/Schweiß-% live; dieselben Daten stehen in `diag-*.txt` | offen |
| O03 | Ins Wasser laufen / im Regen stehen / sprinten (Schweiß) mit normalem `fakepeer`-Echo oder lokalem Geist (`F9`) | Deine eigene Nässe/Dreck/Schweiß-Änderung ≥ 5 % (max. 1 Hz) erscheint sichtbar an der Puppe und trocknet erst ab, wenn du selbst wieder trocken bist; im Stehen ohne Änderung 0 Aussehen-Events/s | offen |
| O04 | Umziehen (Kleiderladen / Kleiderschrank / Brille / Frisur / Tattoo / Schmuck) mit `fakepeer --verbose` oder 2 PCs | `LuzHook.log` protokolliert sofort geänderte Kit-Anzahl / Outfit-Hash (`LuzLink: appearance send #... (kits/outfit)`) und beim Partner `apply ... (collection+base / collection -> ok)`; Kleidung/Kits sind an der Puppe identisch, Story-`PERSCHAR` bleibt unberührt | offen |
| O05 | Charakter tauschen (`T` halten, S1.5/S2.1) oder Sitzung verlassen und neu beitreten | Kein Cross-Lead-Glitch (Modell-Wächter verhindert Lucias Kits auf Jason); die neue Puppe übernimmt sofort das aktuelle Partner-Aussehen, die eigene neue Figur sendet sofort ihren frischen Look | offen |
| O06 | `Shift+F9` (Aufnahme mit Wasser/Umziehen) → `Shift+F10` abspielen; außerdem `LuzHook.dll` nach Spielneustart prüfen | Aufnahme spielt Outfit & Oberfläche zeitgerecht ab; nach Spielneustart meldet Diagnose `Bridge: LuzHook-SDK` statt `Direkt-Fallback` | offen |

### S2.7 Gesundheit, Rüstung, Ausdauer

[Konzept & Protokoll](vitalwerte.md). Allein prüfbar mit `fakepeer --listen --port 27320 --scenario vitals --verbose`
(16-s-Durchlauf) sowie mit `--health/--armour/--stamina` oder normalem Echo.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| V01 | `fakepeer --listen --port 27320 --scenario vitals --verbose`, beitreten | Namensschild zeigt grünen Lebensbalken + Cyan-Rüstungsbalken darunter; beim Rüstungsabbau leert sich Cyan, danach sinkt der Lebensbalken grün → gelb → rot mit kurzem roten Rahmenblitz; bei 0 steht `TOT` + Feed-Meldung „… ist am Boden“; nach 3 s Respawn + Feed-Meldung „… ist wieder auf den Beinen“ | offen |
| V02 | Während V01: **F4** → Sitzung & Verbindung → Zeile **Partner-Vitalwerte** markieren | Live-Prozent (`LP … % · Rüst … % · Ausd … %`) mit farbigem Balken; im Detailbereich exakte Ist/Max-Werte (z. B. `Leben 140/200 · Rüstung 50/100 · Ausdauer 28,0/44,2`) und darunter deine eigenen Vitalwerte | offen |
| V03 | Normaler Echo (`fakepeer --listen --port 27320 --verbose`): sprinten, Sturzschaden nehmen, Rüstung anlegen (z. B. über LuzMenu / Laden) | Im `LuzHook.log` erscheint genau einmal pro Änderung `LuzLink: vitals: armour zones: …; hp …/…, stamina …/…`; F4-Diagnose zeigt `Vitalwerte` unter Zuständen/Ereignissen; bei angelegter Rüstung erscheint der Cyan-Balken am Namensschild | offen |
| V04 | Auf die Puppe schießen / schlagen / mit Auto anfahren | Die Puppe verliert lokal kein Leben und stirbt nie (unverwundbar); im `LuzHook.log` erscheint `LuzLink: vitals: puppet hit observed (invincible, S5.6 hook): local=1 …` | offen |
| V05 | Mit halb leerer Ausdauer (und ggf. Rüstung) Charakter tauschen (T halten) oder Sitzung verlassen (`Body` S2.1) | Leben, Ausdauer-Anteil und aktive Rüstungszonen werden sauber auf die neue/alte Figur mitgenommen | offen |
| V06 | `Shift+F9` (Aufnahme inkl. Schaden/Sprint) → `Shift+F10` abspielen; außerdem alte Aufnahme von vor S2.7 abspielen | Neue Aufnahme spielt Vitalwerte sauber ab; alte Aufnahme bleibt 100 % kompatibel (Fallback über `PedState::health`) | offen |

### S3.1 Gemeinsame Welt

[Konzept und Befehle](entities.md) · [SDK und Befunde](research/entities.md). Beide Seiten aus
demselben Build laden. Auf einer freien Fläche starten. Zuerst fakepeer als Host, F4 → Beitreten
→ `127.0.0.1 27331`. Pro Versuch Uhrzeit, Szene, ID, Verhalten und Auffälligkeiten im Log festhalten.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| E01 | `--scenario entity`, beitreten und um das Auto gehen | Ein Sultan neben dem Partner. Ein Spawn der ID 1, keine zweite Kopie | offen |
| E02 | Im Sultan Fahrersitz übernehmen, wegfahren, aussteigen | Ask, Give, Confirm in der Ausgabe. Wagen steuerbar, kein Zurückspringen, nach Ausstieg bleibt genau ein Auto | offen |
| E03 | Ohne Einstieg zu Fuß über 150 m weg, auf 145 m zurück, dann unter 140 m | Erst weg, im Zwischenbereich noch weg, dann genau einmal mit derselben ID zurück | offen |
| E04 | `--scenario entities` auf freier Fläche, Pause und weiter | Ein Auto, ein Ped, ein Korb, ein sichtbarer Ball. Keine autonome Flucht und kein lokaler Pickup-Gewinn | offen |
| E05 | `--scenario crowd --net dsl` mit Netz-Log, F4 → Diagnose | 50 IDs, flüssige Figur, keine doppelten Kopien. Framezeiten, Fehler und Spawnzeiten protokollieren | offen |
| E06 | E01 wiederholen, nach 10 s Diagnose ansehen, dann mit `--desync entity` wiederholen | Beide Bestände stimmen nach dem Einschwingen überein. Mit absichtlichem Fehler schlägt die Entity-Achse an | offen |
| E07 | Verbindung unterbrechen, erneut verbinden, dann verlassen und separat Einfg testen | Keine verwaisten Kopien. Eigene Originale bleiben, Neuaufbau ohne Altzustände. Beim Verlassen auch besetztes Auto prüfen | offen |
| E08 | Zwei PCs, Auto übernehmen und zurückgeben, Passanten und Objekt durch Interaktion teilen | Dieselbe ID, ein Fahrer, keine zweite Puppenkarosse. Modell, Sitz, Gangart, Lenkung und tatsächliche Bindung für A04 prüfen | offen |

## 2. Der Weg bis zum fertigen Koop

**Der große Plan steht in [masterplan.md](masterplan.md)**: zwölf Säulen (Netz, Figuren, gemeinsame Welt, Fahrzeuge, Kampf, Überfälle, Läden, Story, unabhängig spielen, HUD, Präsentation, Stabilität) und fünf Ausbaustufen. Wir sind in **Stufe 1, „Zusammen in einer Welt“**. Die Tabelle unten ist der ältere Fahrplan.

| Phase | Was gebaut wird | Was du testest | Fertig, wenn |
|---|---|---|---|
| **M1** Geist *(jetzt)* | Puppe aus deiner eigenen Bewegung | Abschnitt 1 | Jason folgt glaubwürdig, zu Fuß und im Auto |
| **M2** Netz | Verbindung zwischen zwei PCs (UDP, einer hostet), Handshake (gleicher Build, gleiche Versionen), die echte Bewegung des anderen statt deiner eigenen | N01–N05 (unten) | ihr seht euch, über LAN und über Tailscale |
| **M3** Freeroam zu zweit | Beifahrer, Blips auf der Karte, Namensschild, Zeit und Wetter vom Host, „zum anderen teleportieren“, Chat | F01–F06 | 30 Minuten zusammen ohne Absturz |
| **M4** Kampf | Waffen, Zielen, Treffer, Tod und Wiederbeleben, gemeinsame Fahndung | K01–K05 | eine Schießerei zu zweit fühlt sich fair an |
| **M5** Story zu zweit | Rollen (Host = Story-Figur, Gast = die andere), Spielstand des Hosts für den Gast, Missions-Figuren beim Gast, Figurenwechsel | S01–S08 | eine Mission zu zweit durchgespielt |

### Offene Forschung

| Frage | Stand |
|---|---|
| **Geparkten Jason sichtbar machen** (Story hat ihn woanders) | **Gelöst über eine eigene Figur (T32, 0.1.12).** Offen nur noch, ob die Story ihn sich holen lässt (für M5 interessant): Ob Jason in der Welt ist, entscheidet die **Story** über das PERSCHAR-System, nicht ein Flag am Ped. Das Spiel selbst holt ihn mit Tagesplan 0 + Force-Spawn (T26); nach dem Laden klappt das auch bei uns (T27), aber hält die Story ihn fern (nach „verpasst“), kommt wieder nur eine Hülle (T28). LuzLink kann es versuchen (`wake=1` unter `[ghost]`, aus als Standard). Neu (2026-12-12): Alle öffentlichen Native-Listen sind in LuzHook übernommen, 125 PERSCHAR-Befehle statt 17, darunter Platzieren an Koordinaten und Spawn-Erlaubnis (T30). Daneben: eine **eigene** sichtbare Jason-Figur statt der des Spiels: herausfinden, warum ein gespawnter Lead unsichtbar ist (vermutlich fehlt das Outfit, `VI_REQUEST_PED_OUTFIT_ASYNC`). Für M2 nötig, für M1 nicht |

### Was wir dafür brauchen

| Was | Ab | Stand |
|---|---|---|
| Ein Spielstand zum Verlieren | jetzt | hast du |
| **Eine zweite Person** mit eigenem PC, eigener Kopie und **VODKA mit demselben Build** (1.0.2.1) | M2 | offen: wer, wann? |
| Eine Verbindung zwischen euch: **Tailscale** (einfach, kostenlos, keine Portfreigabe) oder Portfreigabe für einen UDP-Port beim Host | M2 | offen: Tailscale auf beiden PCs installieren |
| Die Netzbibliothek ENet (klein, freie Lizenz), in LuzLink eingebaut | M2 | baue ich; das Herunterladen frage ich vorher |
| Bei dir zuerst: **zwei Spiele auf einem PC** oder zweiter PC im LAN, um M2 ohne Mitspieler zu prüfen | M2 | prüfen wir mit N01 |

### M2: Netz (wenn M1 fertig ist)

| # | Was tun | Wofür |
|---|---|---|
| N01 | LuzLink im Loopback-Modus (sendet an sich selbst über echtes UDP statt über die simulierte Leitung) | Der Netzweg ohne zweiten PC |
| N02 | Zwei PCs im selben LAN: einer hostet, der andere tritt bei | Verbindung, Handshake, ihr seht euch |
| N03 | Dasselbe über Tailscale | Über das Internet |
| N04 | Einer verlässt das Spiel, kommt wieder | Wiederverbinden, Puppe verschwindet und kommt zurück |
| N05 | Einer öffnet das Pausemenü (T06: seine Welt steht) | Was der andere sieht; wie LuzLink das zeigt |

### M3–M5: kommt später dazu

Hier stehen nur die Fragen, damit nichts vergessen wird. Die genauen Schritte kommen, wenn die Phase dran ist.

- **F01–F06 (M3):** Beifahrer im Auto des anderen · Blip des anderen auf der Karte · Zeit und Wetter folgen dem
  Host · Teleport zum anderen · Chat (braucht Texteingabe in LuzHook, H5) · 30 Minuten Dauerlauf.
- **K01–K05 (M4):** Waffe des anderen sichtbar · Zielen und Schießen sichtbar · Treffer zählen beim Opfer · Tod und
  Wiederbeleben · Fahndung gemeinsam.
- **S01 (M5):** `SET_PLAYER_MODEL` auf die andere Hauptfigur (die Gast-Seite: der Gast spielt Jason, wenn der Host
  Lucia ist). Was wird aus der zweiten Hauptfigur des Gasts? (research/duo.md, Frage 4)
- **S02:** Speichert das Spiel eine geänderte Figur mit? (Frage 6; nur mit Sicherung)
- **S03:** Figurenwechsel der Story mit Geist an: was passiert mit Puppe und Rollen? (Frage 5)
- **S04:** Eine Mission starten mit Geist an: stört die Übernahme von Jason die Missionsskripte?
- **S05:** Den Spielstand des Hosts beim Gast laden (Kopie, eigener vorher gesichert)
- **S06:** Missions-Figuren und -Fahrzeuge des Hosts beim Gast zeigen
- **S07:** Autosave während des Koop sperren (H10)
- **S08:** Eine ganze Mission zu zweit

---

## 3. Erledigt

| # | Was | Ergebnis |
|---|---|---|
| T01 | `GET_ENTITY_MODEL me` als Lucia und als Jason | **Lucia = `0x6B13B6B43F959856`** (lead A), **Jason = `0xFBF1DAE41545B75D`** (lead B) |
| T02 | `VI_GET_SECONDARY_PLAYER_PED`, Modell und Position | Gibt es immer, gleicher Handle. Nicht in der Welt: geparkt bei (4000, 4000, 2500); sonst an seiner echten Stelle |
| T03, T03b | Jason 10 m wegsetzen, 10 s warten | Er lässt sich setzen, **kommt aber zurückgelaufen** (Begleiter-Verhalten) |
| T03c | `trace TASK_*` während er zurückläuft | Kein Skript ruft ein TASK_-Native: Das Folgen ist Engine-Verhalten. Der Geist überstimmt es jeden Frame (reicht) |
| T04 | Sitz als Fahrer und Beifahrer | Fahrer `-1`, Beifahrer `0` |
| T05 | `GET_ENTITY_HEADING me` | **Radiant** (3,03 und 1,41). LuzLink, Konsolen-`spawn` und LuzMenu-Kompass umgestellt |
| T06, T06b | Alt-Tab, Pausemenü, `GET_GAME_TIMER` | **Alt-Tab pausiert nicht**; **im Pausemenü steht das Spiel** |
| T07 | F9 mit gespawntem Jason (0.1.1) | Nur das Namensschild, **kein Körper** (fehlendes Outfit). Seit 0.1.2 ist die Puppe der Jason des Spiels |
| T07b | F9 als Lucia mit Jason in der Welt (0.1.2) | **Der echte Jason folgt sichtbar.** Nach F9 aus wurde er zum Startpunkt zurückgesetzt; seit 0.1.3 bleibt er stehen (T17 prüft das) |
| T08, T08b | P1 teleport | Konstant ~1 m daneben; mit dem echten Jason **fliegt er hinterher** ohne Laufanimation. P1 nur zum Messen |
| T09, T09b | P2 velocity: gehen, rennen, sprinten | **Er läuft und rennt mit den normalen Animationen.** Ruckeln und kleine Sprünge beim Wechsel Gehen/Rennen, Rutschen nach dem Umfallen: in 0.1.3 angegangen (T15, T16) |
| T10 | Fahren (0.1.2) | Geist-Auto mit Jason am Steuer folgt, **schwebt aber ~0,9 m** über dem Boden (height +0,91). In 0.1.3 behoben, T10c prüft das |
| T14 | Namensschild über der Puppe | Steht an der richtigen Stelle |
| T15 | Gehen/Rennen mit 0.1.3 | **Bewegung „echt relativ clean“**, läuft und rennt; manchmal leichtes Rutschen (weiter in T15b) |
| T16 | Umfallen (0.1.4) | Er geht **kurz in eine komische Pose**; manchmal teleportiert er sich noch. In 0.1.5 angegangen (T16b, T21) |
| T17 | F9 aus (0.1.3) | **Er bleibt genau, wo er ist** |
| T22, T10e | Laufen und Fahren mit 0.1.10 | **„Nahezu perfekt.“** Beim Laufen dreht er sich noch manchmal; das Auto rutscht seitlich weg, um nicht in dich zu fahren. In 0.1.11 angegangen (T22b, T10f) |
| T61 | Beitrittsflug zum Fake-Host 6 km weg (0.5.0) | **Bestanden**: sah echt gut aus, stand danach neben ihm. Gewünscht: der orange Rausch-Filter des Figurenwechsels dazu (T62) |
| T60 | Als Gast beim Fake-Host (0.4.1) | **Direkt Tag**, viel anders, Jason da. Nach Leave bleibt die Zeit (gewollt: jede Uhr läuft weiter) |
| T50d | Ziel-Versuch (0.3.3) | Zielt nicht. Log: der Task zielt nur unterwegs (1 m Weg → zielt nach 1,5 s, endet bei Ankunft). **Zielen zurückgestellt** ("scheiß drauf erstmal, schießen geht"), Funde in `docs/research/combat.md` |
| T50c | Log aller Ziel-Abfragen (0.3.2) | Dein Zielen kommt durchgehend an (IS_AIM_CAM_ACTIVE und _IS_PED_AIMING halten, IS_PLAYER_FREE_AIMING flackert), Zielrichtung passt. Die Puppe: `_SET_PED_FORCE_AIM` → _IS_PED_AIMING 0. Dazu: der Geh-Task wurde in 0.3.1/0.3.2 auch beim Zielen alle 0,4 s neu gesetzt. Die GTA-V-Zielbefehle (TASK_AIM_GUN_AT_COORD, TASK_SHOOT_AT_COORD, …) gibt es in VI nicht mehr |
| T50b | Zielen mit Zielhaltung erzwingen (0.3.1) | **Zielt nicht**, läuft beim Bewegen weiter. Im Log fehlt die Prüfzeile nach 1 s: Das Zielen kam bei der Puppe nie 1 s am Stück an |
| T50 | Waffen (0.3.0) | **Hält seine Waffe und schießt mit**, zielt aber nicht mit (der Ziel-Task griff nicht). Log: Waffe 0x9FCAD864 gegeben und gehalten, Schüsse über `SHOOT_SINGLE_BULLET_BETWEEN_COORDS` |
| T43, T44 | Co-op-Fenster (0.2.1): Host, Fake-Mitspieler auf 27316, fahren, Leave | **Alles klappt:** Jason da und läuft, Fahren gut, Leave super |
| T41 | F4 nach dem Neuladen | **„port 27315 is taken (10048)“**: Das Neuladen ließ den Socket offen. 0.2.1 schließt Sockets beim Entladen und nimmt sonst den nächsten freien Port; dazu das Co-op-Fenster |
| T40 | Co-op mit `fakepeer echo` über echtes UDP (0.2.0) | **Jason ist da und läuft rum.** Taste danach auf **F4** gelegt (F8 gehört World Smith) |
| T22b, T10f, T23 | 0.1.14 | Dreht sich sehr selten (egal, später echte Daten), **bremst sauber**, Kollisionen noch nicht ganz richtig, **springt und klettert** |
| T36b | Fahren mit dem eigenen Jason (0.1.14) | **„Klappt super.“** Das Wackeln kam vom Gehbefehl (fuhr mit) und/oder der Restdrehung |
| T24 | Aussteigen | **Steigt sauber aus** (T33, mit dem eigenen Jason) |
| T35, T36 | Eigener Jason mit 0.1.13 | **Er läuft jetzt.** Das Auto wackelt weiter. In 0.1.14 angegangen (T36b) |
| T33 | F9 mit geparktem Jason (0.1.12: eigener Jason) | Er **spawnt sichtbar**, steigt sauber aus, verschwindet bei F9 aus. Aber zu Fuß **steht er nur und springt ~20 m hinterher**; im Auto fährt er relativ gut, **wackelt aber stark**. Ursache zu Fuß: kein eigener Bewegungsauftrag (der Jason des Spiels hat den des Begleiters) |
| T34 | Per Schnittstelle: `TASK_GO_TO_COORD_ANY_MEANS` am gespawnten Jason aus T32 | **Er läuft los** (5,6 bis 8,2 m/s, auf einem Weg). Ohne Auftrag nur Stehen. 0.1.13 nutzt das |
| T32 | Eigener Jason per `spawn ped`, sichtbar geschaltet (visible, Alpha 255) | **Jason mit Kleidung, vollständig.** Ein gespawnter Lead war nur versteckt (visible aus, Alpha 0), nicht ohne Outfit: Das war T07s „nur das Namensschild“. LuzLink 0.1.12 nimmt ihn, wenn der Jason des Spiels geparkt ist. Das löst den geparkten Fall und macht M2 möglich |
| T31 | Nach Neustart: Ausräumen + Position neben dich + synchron spawnen (ein Frame); dann Tagesplan 0 + Ausräumen + Spawnen | **Beides nur Hülle.** Die Position springt auf den Plan-Ort zurück, Tagesplan war schon 0. Die Story hält ihn fern; kein PERSCHAR-Befehl überstimmt das bisher. Weiter mit einer eigenen Figur (T32) |
| T30 | Per Schnittstelle nach dem Neustart (19:32–19:37): Jason geparkt (Hülle), sein PERSCHAR-Eintrag | **Der Grund fürs Parken:** Sein Eintrag steht an seinem Plan-Ort (-473, 1234), ~6 km weg; `_IS_PERSISTENT_CHARACTER_ENTITY_READY` false, Plan aktiv, erlaubt und aktiviert, Outfit 0x9D26590D (Griff 0x10012). `_SET_PERSCHAR_POSITION` neben dich wird übernommen, spawnt ihn aber nicht; Ausräumen setzt die Position auf den Plan-Ort zurück, auch mit eingefrorenem Plan. **`_FORCE_SPAWN_PERSCHAR_ASYNC` mit Delegate 0 ließ das Spiel abstürzen** (Zugriff auf das Task-Objekt, Absturzbericht 20261212-193736): nie wieder mit 0 |
| T29 | Per Schnittstelle Jason und Lucia per `spawn ped` erzeugt | Beide **unsichtbar, Alpha 0**; `SET_ENTITY_VISIBLE` + Alpha 255 setzen wirkt (anders als bei der Hülle). Ob sie dann zu sehen sind: offen |
| T26 | Neu laden, Jason per **Handy** rufen, Aufzeichnung aller PERSCHAR-Befehle | Beim Laden legt ein Story-Skript beide an: `_CREATE_PERSISTENT_CHARACTER "PLAYER_JASON"`, `_SET_PERSCHAR_SCHEDULE "PLAYER_JASON" 0`, `_FORCE_SPAWN_PERSCHAR` → Jason sichtbar an seinem Ort (-473, 1234), kommt auf den Anruf zu dir |
| T27 | Per Schnittstelle: Jason ausräumen, dann Tagesplan 0 + Despawn + Spawn im selben Frame | Sichtbar, an seinem Plan-Ort. **Nebenwirkung:** F9 war an, die Puppe (der gerufene Jason) wurde gelöscht; die Story schrieb „think i missed you“ |
| T28 | Danach (Story hält ihn fern) dasselbe Rezept | Wieder nur eine **Hülle** bei (4000, 4000, 2500). Das Rezept wirkt nur, wenn die Story ihn in der Welt haben will. 0.1.10: Aufwecken nur mit `wake=1` |
| T25b–f | Per Schnittstelle (LuzConsole.run), 2026-12-12 18:59–19:00 | `_FORCE_DESPAWN_PERSCHAR` löscht die Hülle, das System legt **sofort eine neue** bei (4000, 4000, 2500) an. Der Name im System ist **`PLAYER_JASON`** / **`PLAYER_LUCIA`** (`VI_GET_PERSISTENT_CHARACTER "PLAYER_JASON"` = Jasons Index; `_GET_PERSCHAR_MODEL_NAME` = sein Modell). `_GET_PERSCHAR_OUTFIT` ist bei beiden 0. `_RESET_PERSCHAR_SCHEDULE "PLAYER_JASON"` + Force-Spawn: weiter geparkt, unsichtbar, ohne Kollision. 0.1.9: unsichtbar zählt als geparkt |
| T25 | `_FORCE_SPAWN_PERSCHAR` auf den geparkten Jason (Geist war noch an) | Index `…200056b1d7a68`; Force-Spawn gibt **dieselbe Hülle** zurück (`…200066b1d7a68`), weiter **unsichtbar**. Weiter mit T25b |
| T18c | F9, Jason geparkt (0.1.8: jeden Frame sichtbar gemacht) | **Weiter unsichtbar.** Log nach 1,5 s: „visible 0, to script 0, collision off, hidden again 36 times“, obwohl jeden Frame gesetzt; die Position folgt (-5337 1087 57). Das Spiel **ignoriert** Sichtbarkeit und Kollision bei ihm: Er ist eine leere Hülle, das PERSCHAR-System hat ihn nicht geladen. Weiter mit T25 |
| T18b | F9, Jason geparkt (0.1.7: einmal sichtbar gemacht) | **Weiter unsichtbar.** Log: „parked: visible 0, alpha 255, collision off, at 4000 4000 2504“. Das Spiel versteckt ihn also wirklich; einmal Zeigen reicht nicht. Weiter in T18c, T25 |
| T18 | F9, während Jason geparkt ist (0.1.6) | **Er erscheint nicht.** Übernommen wird er (Log: „the game's own Jason“), aber nicht sichtbar. In 0.1.7 angegangen (T18b) |
| T15b, T21, T16b | Laufen mit 0.1.5 | Läuft an sich; kommt manchmal von der Spur ab und **rutscht seitlich** zurück; gleitet nach dem Klettern zu dir; im Stehen wirkt er komisch; **springt nicht mit**. In 0.1.6 angegangen (T22, T23) |
| T10d | Fahren mit 0.1.4 | **Fahren „echt super“**, Reifen und Abstand ok; einmal hat sich das Auto für einen Moment gedreht; beim **Aussteigen teleportiert er sich heraus**. In 0.1.6 angegangen (T10e, T24) |
| T10c | Fahren mit 0.1.3 | **Höhe ok.** Aber: das Auto rutscht stark, die **Reifen drehen sich nicht**, und es **fährt immer in dich hinein**. In 0.1.4 angegangen (T10d) |
