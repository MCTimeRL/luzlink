# Changelog

## In Arbeit · S2.6 Aussehen (2026-12-13)

- [Aussehen](docs/aussehen.md) ([Engine- & Native-Befunde](docs/research/aussehen.md), `core/include/luzlink/appearance.h`,
  `core/src/appearance.cpp`, `plugin/appearance.h`, `plugin/appearance.cpp`, `dev/luzhook/src/outfit.cpp`):
  - **LuzHook-SDK-Bridge (`getPedOutfitKits`, `applyPedOutfitKits`):** Offline aus `game_scarlett_master.exe` (1.0.2.1)
    verifiziertes ABI ohne feste RVAs — liest alle ausgerüsteten Kits (Kleidung, Frisur, Tattoos, Schmuck, Brille) aus
    dem Managed-Value-Array von `MISC::_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED` (SEH-geschützt) und wendet beliebige
    Kit-Listen + Basis-Outfit über temporäre Outfit-Collections (`_REQUEST_OUTFIT_COLLECTION` →
    `_INSERT_OUTFIT_COLLECTION_ITEM` → `_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED` → `_RELEASE_OUTFIT_COLLECTION`)
    direkt auf die Puppe an; identischer Direkt-Fallback in LuzLink für sofortiges Hot-Reload per `Einfg`.
  - **Protokoll & Drosselung (`Ev::Appearance = 14`, `Msg::Appearance = 11`):** Kanonische, deduplizierte Kit-Liste
    (bis 128 Kits) + Basis-/Appearance-Hash + Dreck, Nässe (inkl. Haar-Nässe & `SET_PED_WETNESS_ENABLED_THIS_FRAME`),
    Schweiß, Blut und Sauberkeit (`0..3`). Zuverlässig im Koop, zeitgestempelt in lokalem Geist (`F9`) und `.lzlg`-Aufnahmen.
    Sofort bei Beitritt, Rollen-/Körpertausch und Kleidungswechsel; reine Oberflächenänderungen ab ≥ 5 % (bzw. `0 ↔ >0`)
    mit max. 1 Hz. Arbeitet strikt am Ped (Story-`PERSCHAR` unberührt), mit Modell-Wächter, 3-stufiger Apply-Kaskade,
    Retry-Backoff und 2-s-Oberflächen-Auffrischung.
  - **Diagnose, Einstellungen & `fakepeer`:** F4-Diagnose-Zeile „Aussehen (S2.6)“, Eintrag in `diag-*.txt`, CSV-Spalten
    (`appear_in/out`, `ev_appear_in/out`), Manifest-/INI-Seite `[appearance]` (`enabled`, `surface`, `probe`), sowie
    `fakepeer --scenario appearance` und `--outfit/--kit/--dirt/--wet/--sweat/--blood/--cleanliness`.
    Offline-Tests (`testAppearance`) grün; [Spieltests O01–O06](docs/live-tests.md#s26-aussehen) offen.

## In Arbeit · S2.7 Gesundheit, Rüstung, Ausdauer (2026-12-13)

- [Vitalwerte](docs/vitalwerte.md) (`core/include/luzlink/vitals.h`, `core/src/vitals.cpp`):
  - **Synchronisation (`Msg::Vitals = 10`, `Ev::Vitals = 13`):** Eigene 18-Byte-Nachricht (1 Hz Heartbeat + sofort bei
    Schaden/Heilung/Rüstungsänderung, Ausdauer auf 5 Hz gedrosselt) mit echten Ist-/Max-Werten für Leben, GTA-VI-Körperzonen-Rüstung
    (`VI_GET_PED_VITAL 0..5`, `-1/-1`-sicher + Einmal-Probe-Log ins `LuzHook.log`) und Ausdauer (`_GET_PED_STAMINA`, Zehntel).
    Kritische Übergänge (`Initial`, `Died`, `Respawned`, `ArmourBroken`) laufen zusätzlich zuverlässig über den Event-Kanal;
    `.lzlg`-Aufnahmen bleiben voll kompatibel (inkl. Fallback auf `PedState::health`).
  - **Puppe, Charakterwechsel & S5.6-Fundament:** Puppe bleibt lokal dauerhaft unverwundbar (`SET_ENTITY_INVINCIBLE` +
    `SET_ENTITY_CAN_BE_DAMAGED=TRUE` + defensiver LP-Schutz); `Puppet::pollHit()` beobachtet lokale Treffer (Waffe, Knochen,
    Schaden) als S5.6-Schnittstelle ohne lokalen LP-Abzug. `Body` (S2.1) nimmt Rüstungszonen und Ausdauer beim Rollenwechsel mit.
  - **Anzeige, Diagnose & `fakepeer`:** Namensschild mit Lebens- und Rüstungsbalken (grün/gelb/rot, „TOT“, 350-ms-Trefferblitz),
    F4-Zeile „Partner-Vitalwerte“ (Sitzung & Verbindung inkl. Ist/Max-Detailansicht), Feed-Meldung bei Tod/Respawn, S1.9-Zähler
    (`vitals_in/out`, `ev_vitals_in/out` im CSV & F4-Diagnose-Tab), `fakepeer --scenario vitals` + `--health/--armour/--stamina`.
    Offline-Tests (`testVitals`) und Live-UDP-Test grün; [Spieltests V01–V06](docs/live-tests.md#s27-gesundheit-rüstung-ausdauer) offen.

## 0.12.0 · S3.1 Gemeinsame Welt (2026-12-13)

- [Entity-Sync](docs/entities.md) für Fahrzeuge, Peds, Objekte und sichtbare Pickup-Kopien.
  Getrennte Netz-IDs, zuverlässiger Lebenszyklus und Übergabe, Zustandsstrom pro ID,
  Sichtbereich, Wiederbeitritt, S1.9-Abgleich und CSV. Die Puppe kann das geteilte Auto benutzen.
- Für beide Teilnehmer denselben Build verwenden. Das Kennzeichen für geteilte Fahrzeuge
  im PedState erfordert die neue Minor-Version. Ältere Aufnahmen bleiben lesbar.
- fakepeer mit `entity`, `entities`, `crowd` und `takeover`, coretest und
  `tools/test-entities.py`. [Spieltests E01–E08](docs/live-tests.md) offen.

## In Arbeit · S2.4 Animationen und Gesten (2026-12-13)

- [Gesten und Interaktionen](docs/animationen.md) (`core/include/luzlink/animation.h`, `plugin/gestures.h/cpp`):
  - Umschalt+F11 **und** F4 → Sitzung („Hände hoch / Hände runter“, Controller-tauglich) schalten Hände hoch/runter;
    echte Interaktionen (Telefon, Sitz, Tür, Gegenstand) lösen den 3-s-Timer sofort ab.
  - Telefon (inkl. sauberem `_DESTROY_MOBILE_PHONE_FOR_PED`-Aufräumen und Probe-Log), Szenariopunkte (inkl.
    500-ms-Prüflog), Tür und Gegenstand (S3.1-ID oder Objekt-/Anker-Facing ohne Heading-Überschreibung sowie
    `_GET_ITEM_INTERACTION_ENTITY_FROM_PED`-Fallback) und Hex-/Dezimal-Clip-Katalog in `[animation]` (`nodes=0` Standard).
  - Zuverlässige Wechsel (`Ev 10`), laufende Zustände (`Msg 8`, Same-Timestamp-Serial-Ersetzung & 32-Bit-Wrap),
    Aufnahmen (inkl. `forceRefresh()` bei Aufnahmestart in laufender Pose, A07), F4-Diagnose-Zähler (`Animation`),
    CSV und `fakepeer --scenario gesture --pose hands|phone|cycle`. Ingame-Abnahme A01–A08 offen.

## 0.11.0 · S1.9 Diagnose, Netz-Log und Desync-Anzeige (2026-12-13)

- **S1.9 Diagnose** ([docs/diagnose.md](docs/diagnose.md), `core/include/luzlink/diag.h`, `core/src/diag.cpp`):
  - **Netz-Log pro Sekunde (`TrafficLog`):** Zählt alle Paket-, Zustands- (`Ped`, `Vehicle`, `Combat`, `World`),
    Ereignis- (`Profile`, `World`, `Probe`, `Notice`, `Role`, `Pause`, `Motion`, `SyncCheck`) und Steuerarten
    (`Hello`, `Welcome`, `Refuse`, `Data`, `Bye`, `Ping`, `Pong`) pro Sekunde nach Anzahl und Bytes (Ein/Aus),
    zusammen mit Retransmits, verworfenen Paketen, S1.8-Budget (`statesHeld`, `statesDropped`, `pacerScale`),
    Playout-Anteilen (`Interp`/`Extrap`/`Held`), Puppenfehler, Sprüngen (`snaps`) und Frame-Rechenzeit (µs, S12.5).
    120-s-Ringpuffer + 64 Vorfälle; optionales CSV-Log (`mods\Luz\LuzLink\netlog-*.csv`, max. 10 Dateien) und
    Ein-Klick-Bericht (`mods\Luz\LuzLink\diag-*.txt`).
  - **Desync-Anzeige & S12.6-Fundament (`SyncMonitor`, `PosHistory`, `Ev::SyncCheck = 9`):** Alle 5 s Abgleich über
    sechs Achsen (Puppe lokal, Playout, latenzfreier Spiegel-Positionsabgleich zum selben Zeitstempel `T`, Rollen,
    Weltzeit/Wetter, Entity-Hash für S3.1/S12.6) mit Ampel (`Synchron` / `Abweichung` / `DESYNC`), Hysterese und
    Schutz gegen Fehlalarme bei Partner-Pause oder SkyCam-Flug.
  - **F4-Karte & Statuspille:** Eigener 4. Tab **Diagnose** (Synchronität, Pakete/s, Leistung, CSV-Log, Bericht
    speichern, optionale Leitungssimulation auch für echte Sitzungen). Statuspille meldet `· DRIFT`, `· DESYNC`,
    `· LOG` und `· SIM`.
  - **SimNet & `fakepeer`:** `SimNet` unterstützt jetzt Doppelpakete (`dup`), periodische Totalaussetzer (`blackout`)
    und getaggte UDP-Ziele. `fakepeer` hat `--net`, `--lag`, `--jitter`, `--loss`, `--dup`, `--blackout`, `--seed`,
    Szenarien (`--scenario circle|drive|shoot|burst|desync`), gezielte Desync-Injektion (`--desync pos|weather|role|entity`),
    `--netlog <pfad.csv>` und `--verbose`. Offline-Tests (`testDiag`, `testSimNetDiag`) grün; Spieltests D01–D06 offen.

## In Arbeit · S2.1 Die eigene Figur (2026-12-13)

- [Die eigene Figur](docs/figur.md) (`core/include/luzlink/body.h`, `plugin/body.cpp`): vollständiger
  Körper-Lebenszyklus mit offline getestetem Zustandsautomaten (`BodyController`, `BodySlotPool`, `WeaponQueue`).
  - **Fahrzeug & Sitz:** Fahrersitz/Beifahrersitz bleiben beim Umwandeln, Tauschen und Wiederherstellen erhalten.
  - **Alle Waffen & Munition:** Vollständiger Katalogtransfer (`weaponlist.h`) inkl. Munition über nicht-blockierende
    Warteschlange – hinein, beim Tausch und beim Sitzungsende zurück auf die Original-Figur. Gesundheit und Fahndung
    kommen mit; `SET_PED_INFINITE_AMMO_CLIP` wird beim Übernehmen einer Puppe sauber zurückgesetzt.
  - **SkyCam-Beitritt:** Gast wird bereits oben in 750 m Höhe unsichtbar umgewandelt und landet nahtlos als seine Figur.
  - **Sicherheit:** Kontext-Gate (Tod, Switch, Cutscene, Ragdoll, Fall, Einsteigen), verzögertes `restore()` ohne
    Original-Verlust, `EmergencyUnpark` bei Respawn auf geparkter Figur, 2-Slot-Pool ohne Leak (`Body::owns` schützt
    vor `Puppet`), automatisches Spielstand-Backup (`savesBackup("before-luzlink-body")`), Autosave-Wächter und
    PERSCHAR-Selbstheilung nach `Insert`-Neuladen (`[body]` in `LuzLink.ini`).
  - F4-Karte: Zeile „Körper“ und Notfall-Aktion „Original-Figur wiederherstellen“. Offline-Tests (`testBody`),
    Spieltests T86–T91 offen.

## In Arbeit · S2.3 Bewegung (2026-12-13)

- [Bewegung](docs/bewegung.md) mit zeitgestempelten Wechseln über `Motion` (Ev 8), auch bei fakepeer.
  Standdrehung, Sprung und Klettern, Leiter, Tauchtiefe, Ducken, Deckungsphasen und Fallschirm in P2.
  F9 hält Abstand und erhält dabei die vertikale Bewegung.
- Offline am 13.12.2026 im separaten Release-Build geprüft. 1.331 Prüfungen im gemeinsamen Stand
  bestanden, Plugin und Manifest geprüft. Keine Installation für diesen Test.
- Spieltests B01–B07 offen. Dauerhafte Deckung, Schleichgang und erzwungene Ragdoll-Pose bleiben offen.

## 0.10.0 · Senderaten und Budget (2026-12-13)

- **S1.8 Bandbreite** (`pacer.h`): Jede Art Zustand hat eine Rate nach Wichtigkeit: deine Figur und dein Auto
  30 Hz, Nahes 20 Hz, Fernes 2 Hz (`Pacer::rateFor` nach Entfernung, für S3.1), die Welt 1 Hz.
  - **Staukontrolle:** Verlust über 3 % (schnelles Maß `recentLoss`, jedes Paket zählt 1/16) oder ein Ping 150 ms über dem besten bremst alles auf 70 % (höchstens
    einmal pro Sekunde, bis ein Viertel, deine Figur nie unter 10 Hz). Jede ruhige Sekunde bringt 10 % zurück.
  - **Budget:** `Link::send` mit Priorität und Schlüssel; `setStateBudget` (Upload-Grenze, Karte und `[net]
    upload`). Was nicht passt, wartet ein Bild als neuester Stand, das Unwichtigste zuerst. Ereignisse, Acks und
    Pings zählen nicht.
  - **Gepackt:** Das Modell (8 Bytes) geht nur bei Änderung und einmal pro Sekunde mit: Figur 30 statt 38 Bytes,
    Auto 31 statt 39. Aufnahmen von vorher lesen sich weiter (an der Länge erkannt).
  - Karte: „Senderate“ (Verbindung), „Upload-Grenze“ (Einstellungen). Offline getestet: Raten, Drosseln und
    Erholen, Budget mit Prioritäten, Schlüssel, altes Format.
- fakepeer: `--drop N` (verwirft N % des Eingangs, 20 s an, 20 s aus).

## 0.9.0 · Pause, Aussetzer, Fortsetzen (2026-12-13)

- **S1.7 Pause:** Läuft das Spiel ohne Skripte (Pausemenü, Ladebildschirm), hält ein eigener LuzLink-Faden die
  Verbindung am Leben und meldet dem Mitspieler „pausiert“ (neues Ereignis `Pause`, Ev 7). Karte: „MITSPIELER
  PAUSIERT“, Namensschild „· pausiert“. Der Faden ruft keine Spielbefehle auf; Zustände aus der Pause verfallen,
  Ereignisse warten auf das nächste Bild.
- **Aussetzer:** Die Verbindung hält jetzt 12 s Stille aus (vorher 5 s). Ab 1,5 s zeigt die Karte „VERBINDUNG HAKT“.
  Bricht sie doch ab, behältst du deine Figur eine Minute lang: kommt der Mitspieler wieder, geht es dort weiter.
- **Fortsetzen nach Neustart:** Die laufende Sitzung steht in `settings\LuzLink.ini` `[session]`. Nach einem
  Neustart oder Absturz innerhalb von 15 Minuten hostet LuzLink wieder bzw. tritt mit dem Flug wieder bei, sobald
  du 3 s in der Welt bist. Absichtliches Verlassen löscht das. Schalter „Nach Neustart fortsetzen“ (`[net] resume`).
- fakepeer: `--pause-every N` (alle N s für 10 s pausiert).

## 0.8.0 · Rollen und Figurentausch (2026-12-13)

- **S1.5 Rollen** ([docs/rollen.md](docs/rollen.md)): Einer ist Lucia, einer Jason. Der Host behält seine Figur,
  der Gast wird automatisch die andere.
  - Allein wechseln ist während der Sitzung gesperrt: LuzLink setzt dich zurück.
  - **Charakter tauschen** nur gemeinsam: neben dem Mitspieler T halten (Pad: Steuerkreuz links) oder in der Karte.
    Fragen beide innerhalb von 20 s, tauschen beide sofort (der Host entscheidet).
  - Neues Ereignis `Role` (Assign, Ask, Cancel, Go). `roles.h` ist offline getestet: Zuteilung, Tausch in beide
    Richtungen, doppeltes Go, Ablauf, Go vom Gast wird ignoriert.
- **S2.1 Die eigene Figur** (`body.h`): `_CHANGE_PLAYER_TO_PED` auf eine eigene, sichtbare Hauptfigur (T73 per
  Konsole geprüft).
  - Die verlassene Figur des Spiels wird geparkt. Die Waffe in der Hand kommt mit.
  - Beim Sitzungsende geht es zurück in die Figur des Spiels.
- Die Puppe folgt der Rolle des Mitspielers und wird nach einem Tausch neu erzeugt.
- Karte: unter Sitzung die Zeilen „Figuren“ und „Charakter tauschen“. Unter dem Namensschild der Tausch-Hinweis mit
  Haltebalken.
- fakepeer: Er teilt als Host die Rollen zu und stimmt einem Tausch nach 2 s zu (`--no-swap`: nie).

## 0.7.0 · Versionen und Kompatibilität (2026-12-12)

- **Protokoll 5** (S1.3, [docs/handshake.md](docs/handshake.md)).
  - Das Hello trägt die LuzLink-Version.
  - Der Host weist ab bei anderem Protokoll, anderem Spiel-Build oder anderer LuzLink-Haupt-/Nebenversion. Ein
    anderer Patch geht durch.
  - Das Refuse nennt jetzt Build, LuzLink- und LuzHook-Version des Hosts. Ein 0.6.0-Gast hört „anderes Protokoll“,
    statt nur zu warten.
  - Der Host meldet, wen er abgewiesen hat und warum.
- **Profil mit Mod-Liste:** Name und Version jedes eingeschalteten Mods aus seinem Luz-Manifest. LuzLink und LuzHook
  stehen auf eigenen Zeilen.
- **Regeln in `compat.h`**, offline getestet: Sperre oder Hinweis für Spiel-Build, LuzLink, LuzHook, Figuren (beide
  dieselbe) und Mods (fehlt / andere Version).
- **Karte:**
  - Neuer Abschnitt **Kompatibilität** unter Verbindung, fünf Zeilen mit grün/gelb/rot. Das Detail nennt beide Seiten
    und jeden Mod-Unterschied.
  - Der Zustand zeigt die Zahl der Hinweise.
  - Abweisungen stehen als deutscher Satz mit beiden Versionen.
- fakepeer: `--as-version`, `--as-build`, `--as-hook`, `--lead lucia|jason`, `--mods "A 1.0,B 2"`.

## 0.6.0 · Der Kanal und die Luz-Karte (2026-12-12)

- **Protokoll 4: ein verschlüsselter, zuverlässiger Kanal** (S1.2, [docs/kanal.md](docs/kanal.md)).
  - Handshake mit ECDH P-256 und HKDF-SHA256 über den ganzen Handshake. Jedes Paket ist AES-256-GCM, alles mit
    Windows-CNG, ohne fremde Bibliothek.
  - Replay-Fenster mit 128 Paketen. Abweisen mit Grund (Protokoll, Spiel-Build, schon besetzt).
  - Sicherheitscode zum Vergleichen (6 Ziffern).
  - Zustände bleiben unzuverlässig. Ereignisse kommen genau einmal und in Reihenfolge an, bis 256 KB, in Teilen.
  - Acks mit 128 Bits, RTO nach RFC 6298, schnelles Neusenden. Alles eines Frames geht am Ende des Frames in einem
    Paket raus. Ping und Pong bei Stille.
  - coretest: Testvektoren, Angriffe, 1000 Ereignisse und 256 KB bei 30 % Verlust.
- Ereignisse (`events.h`): Profil (Name, Figur), Wetterwechsel des Hosts (jetzt sicher), Kanal-Test (Probe und
  Echo), Kurzmeldung.
- **Die F4-Karte im Luz-Design** (luzui, wie Luz und LuzMenu), eine Karte zur Zeit (CardLock 3). Tabs:
  - **Sitzung:** Hosten, Beitreten, Erneut, Zum Mitspieler fliegen (S9.4), Verlassen, deine Adressen (Enter
    kopiert).
  - **Verbindung:** Zustand, Mitspieler, Ping mit Balken, Verlust, Daten, Verschlüsselung, Sicherheitscode,
    Ereignisse, Kanal testen.
  - **Einstellungen:** Name, Port, Statusanzeige, Namensschild.
- Bei geschlossener Karte: Statusanzeige oben links und Namensschild mit Entfernung, beide im Luz-Stil. Meldungen
  gehen in den Luz-Feed.
- Das alte F4-Fenster und das Textfeld (lobby, hud) sind weg.
- Nach T63: Der Kopf heißt „luz LINK“. LuzMenu (LuzHook) blendet seine HUD-Anzeigen unter jeder Luz-Karte aus, nicht
  nur unter Luz. Pad-Tasten zählen nur einmal (LuzHook gibt sie schon als Tasten weiter). Links/rechts wechselt
  immer den Tab, Esc/B geht Schritt für Schritt zurück. Beim Entladen (Neuladen, Spielende) bekommt der Mitspieler
  sofort ein Bye statt 5 s Stille. Das Kanal-Testergebnis steht auf Deutsch. Virtuelle Adapter (Hyper-V, WSL, VirtualBox, VMware) stehen nicht mehr unter „Deine Adressen“.
- fakepeer spricht Protokoll 4: Er zeigt den Sicherheitscode, schickt den Kanal-Test zurück und zeigt Ping, Verlust
  und Ereignisse.

## 0.5.0 · Flug beim Beitreten (2026-12-12)

- Beim Beitreten fliegt eine Skript-Kamera wie beim Figurenwechsel des Spiels in drei Sprüngen hoch (40, 220,
  750 m), wartet oben auf die Verbindung, schwenkt zum Host und springt dort herunter. Oben wirst du unbemerkt neben
  den Host gesetzt (zu Fuß 2 m hinter ihm, im Auto mit dem Auto 4 m neben ihm): Beitreten heißt jetzt, beim Host zu
  landen. Ohne Antwort nach 15 s kommt sie dort herunter, wo du warst.
- fakepeer `--stand X Y Z`: ein Host, der woanders steht.

## 0.4.1 · Adresse tippen (2026-12-12)

- Im Join-Feld kommen Ziffern, Punkt und Doppelpunkt direkt von der Taste, unabhängig vom Layout (deutsches Layout:
  „127.0.0.1:27320“ kam als „127.0.0.1.2320“ an). Der Port darf auch nach Leerzeichen, Komma, Schrägstrich stehen oder
  als fünfte Zahl (`127.0.0.1.27320`).

## 0.4.0 · Gemeinsame Welt: Zeit und Wetter (2026-12-12)

- Neue Nachricht **World** (Protokoll 3): Der Host schickt jede Sekunde Uhrzeit und Wetter (`GET_CURR_WEATHER_STATE`:
  vorher, nachher, Übergang), der Gast übernimmt sie (`SET_CLOCK_TIME` ab 2 Spielminuten Abweichung,
  `SET_CURR_WEATHER_STATE`).
- Zielen der Puppe zurückgestellt (VI hat keinen Ziel-Befehl mehr, siehe `docs/research/combat.md`); Waffe in der Hand
  und Schüsse bleiben.
- fakepeer `--listen --time HH:MM --weather NAME|0xHASH`: ein Fake-Host, dem das Spiel als Gast beitritt.

## 0.3.1 · Zielen (2026-12-12)

- Zielen über `_SET_PED_FORCE_AIM` und `_SET_GAME_AIM_TARGET_FOR_PED` jeden Frame, die Puppe läuft mit ihrem eigenen
  Gang-Task weiter. Der Ziel-Task aus 0.3.0 hielt nur die Waffe (T50).

## 0.3.0 · Waffen (2026-12-12)

- Neue Nachricht **Combat** (Protokoll 2: 0.2.x und 0.3 verbinden sich nicht miteinander): Waffe in der Hand, Zielen,
  Nachladen, Zielpunkt (50 m entlang der Kamera), Schusszähler.
- Die Puppe nimmt die Waffe in die Hand (`giveWeapon`, `SET_CURRENT_PED_WEAPON`), zielt im Stehen und Gehen
  (`TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD`, alle 0,4 s) und schießt mit (`SHOOT_SINGLE_BULLET_BETWEEN_COORDS`, ohne
  Schaden: Treffer kommen später vom Schützen). Das Log schreibt `combat:`-Zeilen, was davon griff.
- fakepeer spiegelt auch Waffe, Zielen und Schüsse.

## 0.2.1 · Co-op-Fenster (2026-12-12)

- **F4 öffnet das Co-op-Fenster**: Host a session, Join (Adresse tippen oder Strg+V, auch `ip:port`), den letzten Host
  wieder, Leave. Zeigt die eigenen Adressen (LAN, Tailscale) mit Port. Hält Tastatur und Pad-Navigation vom Spiel fern.
  Pfeile/Tab, Enter, Rücktaste, Esc; am Pad Steuerkreuz, A, B. `[net] role` entfällt, `host=` merkt den letzten Host.
- Sockets werden beim Entladen geschlossen (nach einem Neuladen war Port 27315 belegt, T41); ist der Port belegt, nimmt
  der Host den nächsten freien (bis +9) und zeigt ihn.

## 0.2.0 · M2: echtes Netz (2026-12-12)

- **F4** (F8 gehört World Smith): Co-op über UDP. `[net] port=27315`, `delay=120`. Handshake mit Protokollversion,
  Keep-alive alle 2 s, nach 5 s Stille verloren und automatisch neu verbunden, Bye beim Verlassen. Nur der eine
  Partner wird gehört. Die Puppe ist die Figur, die der Partner spielt (beide dürfen Lucia sein).
- `core/link.h` (Verbindung, ohne Socket, offline getestet) und `core/udp.h` (Winsock, nicht blockierend, im Fiber).
- `fakepeer.exe`: ein zweiter Spieler ohne zweiten PC. Spiegelt dich 4 m rechts neben dir zurück (`echo`) oder spielt
  eine Aufnahme (`play datei.lzlg`), über echtes UDP.
- coretest: Handshake, Keep-alive, Timeout, Neuverbindung, Bye, fremde Absender, falsches Protokoll, echte Sockets.

## 0.1.14 · aus dem Testabend (2026-12-12)

- Vor dem Einsteigen verliert die eigene Puppe ihren Gehbefehl (der „egal wie“-Befehl fährt sonst womöglich selbst);
  Motor an; die Drehgeschwindigkeit des Geist-Autos wird nach dem Setzen der Rotation genullt. Das Auto wackelte
  ständig (T36).

## 0.1.13 · aus dem Testabend (2026-12-12)

- LuzLinks eigene Puppe bekommt alle 0,4 s `TASK_GO_TO_COORD_ANY_MEANS` zu einem Punkt eine halbe Sekunde voraus,
  Tempo nach der Gangart; angekommen `TASK_STAND_STILL`. Ohne Auftrag stand sie nur und sprang hinterher (T33; T34
  zeigte, dass der Auftrag sie laufen lässt). Der Jason des Spiels braucht das nicht (er hat den des Begleiters).

## 0.1.12 · aus dem Testabend (2026-12-12)

- Eine gespawnte Hauptfigur wird sichtbar geschaltet (`SET_ENTITY_VISIBLE`, Alpha 255): Sie kam versteckt hoch, ist aber
  vollständig angezogen (T32). Damit hat LuzLink immer eine sichtbare Puppe.
- Ist die Hauptfigur des Spiels geparkt (unsichtbare Hülle), nimmt LuzLink eine eigene statt der Hülle.

## 0.1.11 · aus dem Testabend (2026-12-12)

- Zu Fuß blickt die Puppe in deine Richtung, um höchstens 50° zum Nachziehen hin gedreht; ganz in Gehrichtung nur, wenn
  du stehst und sie aufholt (ab 1,2 m/s). Sie drehte sich sonst noch manchmal um (T22).
- Das Geist-Auto hält in 7 m Abstand an, wo es ist, statt seitlich um dich herumzurutschen (T10e).

## 0.1.10 · aus dem Testabend (2026-12-12)

- `[ghost] wake=1` (aus als Standard): Eine geparkte Hauptfigur wird vor der Übernahme wie beim Laden des Spiels in
  die Welt geholt (Tagesplan 0, Hülle ausräumen, spawnen; T26). Wirkt nur, wenn die Story sie in der Welt haben will
  (T27, T28), und ändert ihren Tagesplan, darum aus.

## 0.1.9 · aus dem Testabend (2026-12-12)

- Eine unsichtbare zweite Hauptfigur zählt als geparkt, auch wenn sie neben dir steht (nach einem Neuladen der Plugins
  blieb die Hülle dort stehen); bei F9 aus geht sie in den Parkplatz zurück.

## 0.1.8 · aus dem Testabend (2026-12-12)

- Der übernommene geparkte Jason wird jeden Frame wieder sichtbar gemacht und bekommt Kollision, wenn das Spiel sie ihm
  nimmt (T18b: einmal reichte nicht; Log „visible 0, collision off“). Nach 1,5 s schreibt das Log, was daraus wurde.

## 0.1.7 · aus dem Testabend (2026-12-12)

- Der geparkte Jason (außerhalb der Welt) wird bei der Übernahme sichtbar gemacht, gelöst und bekommt Kollision; bei F9
  aus wird alles wie vorher (versteckt, festgehalten). Übernommen wurde er, aber er erschien nicht (T18).
- Das Log nennt bei der Übernahme, wie das Spiel ihn hatte (geparkt oder neben dir, sichtbar, Alpha, Kollision).

## 0.1.6 · aus dem Testabend (2026-12-12)

- Die Puppe blickt, wohin sie geht, und dreht sich höchstens 8 rad/s: Das Nachziehen lenkt sie auf deine Spur zurück,
  statt sie seitlich zu schieben. Der Nullpunkt der Blickrichtung wird aus deinem eigenen Laufen gelernt.
- Steht sie, wo sie soll, wird sie nicht mehr geschoben (wirkte im Stehen komisch).
- Springst oder kletterst du, tut die Puppe es an derselben Stelle (`TASK_JUMP`, `TASK_CLIMB`); dabei, beim Liegen
  und Aufstehen wird sie nicht geschoben. Neuer Bewegungszustand `Climb` (hinten angefügt, alte Aufnahmen bleiben
  lesbar).
- Aussteigen mit Animation (`TASK_LEAVE_VEHICLE`), nach 3 s notfalls sofort.
- Geist-Auto dreht sich höchstens 20° pro Frame und Achse (drehte sich einmal kurz um).

## 0.1.5 · aus dem Testabend (2026-12-12)

- Liegst du (Ragdoll, tot), wartet die Puppe stehend, statt mitzufallen: Sie ging dabei kurz in eine komische Pose
  (T16).
- Liegt sie weiter zurück, rennt sie nach (Nachziehen bis 8 m/s, je weiter, desto stärker); ein Sprung erst ab 12 m
  statt 5 m (T16: teleportierte sich noch).

## 0.1.4 · aus dem Testabend (2026-12-12)

- Geist-Auto in P2 über seine Geschwindigkeit gefahren (plus Nachziehen bis 6 m/s), versetzt nur ab 8 m Abstand;
  Handbremse jeden Frame aus: Es wurde jeden Frame versetzt, die Reifen drehten sich nicht, es rutschte (T10c).
- Der Geist hält Abstand zu dir (2,5 m zu Fuß, 7 m im Auto) und wartet dort, statt in dich zu fahren. Nur der Geist:
  ein echter Mitspieler bekommt keinen Abstand.

## 0.1.3 · aus dem Testabend (2026-12-12)

- Geist-Auto und Teleports über `SET_ENTITY_COORDS_NO_OFFSET`, plus ein gelernter Höhenausgleich: Das Auto schwebte
  0,9 m über dem Boden (T10).
- Gangart fließend aus dem Tempo statt aus vier Schaltern, über ~0,2 s geglättet; Nachziehen höchstens 3 m/s, ein
  Sprung erst ab 5 m: Ruckeln und kleine Teleports beim Wechsel Gehen/Rennen (T09b).
- Die Puppe fällt nur, wenn du fällst; liegt sie oder steht auf, wird sie nicht geschoben (rutschte am Boden).
- F9 aus: Jason bleibt, wo die Puppe stand, und folgt dir wieder wie im Spiel. Nur wer geparkt war (außerhalb der
  Welt), geht dorthin zurück.

## 0.1.2 · nach dem ersten Testabend (2026-12-12)

- Headings sind Radiant (T05), nicht Grad: Puppe und Spawn rechnen jetzt im Maß des Spiels.
- Die Puppe ist der Jason (bzw. die Lucia) des Spiels selbst, wenn das Spiel ihn gerade hat (`VI_GET_SECONDARY_PLAYER_PED`):
  Ein gespawnter Hauptcharakter zeigt nur sein Namensschild, keinen Körper (T07). Er wird nie gelöscht und steht nach
  F9 wieder, wo er war. `[ghost] puppet=0` spawnt wie bisher.
- Statusfeld: Abweichung getrennt nach waagrecht und Höhe (für T08); die Puppe heißt Jason oder Lucia (T01).

## 0.1.1 · nicht im Spiel getestet

- Das Geist-Auto fährt durch dein Auto hindurch statt hinein (keine Kollision mit deinem Fahrzeug, nicht nur mit dir).
- Autowechsel: Die Puppe steigt erst aus, dann geht das alte Geist-Auto; ist die Puppe trotzdem weg, kommt sie nach
  2 s wieder.
- H2: Puppe und Geist-Auto meldet LuzLink bei LuzHook an (`entityTrack`); beim Neuladen (Einfg) löscht LuzHook sie.
  Braucht den LuzHook vom 2026-12-12 abends.

## 0.1.0 · nicht im Spiel getestet

Der Anfang: Konzept, Forschung und der Geist (M1).

- **luzlink-core**: Spieler- und Fahrzeugzustand, Wire-Format (38 bzw. 39 Bytes, quantisiert, jede Lesung geprüft),
  Puffer mit Hermite-Interpolation und kurzer Extrapolation, Playout mit Uhr-Schätzung, simulierte Leitung (Lag,
  Jitter, Verlust), Aufnahmen (`.lzlg`). `coretest`: 56 Prüfungen, darunter Kreis und Zickzack über LAN, DSL und
  „poor".
- **LuzLink.asi**: der Geist. Deine Bewegung über die simulierte Leitung auf einer Puppe der anderen Hauptfigur;
  Puppen-Modi P1 (teleport) und P2 (velocity + Gangart); Fahrzeuge; Aufnahme und Wiedergabe; Statusfeld und
  Namensschild im LuzHook-Overlay; Manifest für Luz.
- **Forschung** (offline): Die NETWORK-Natives sind Stubs, es gibt nur Spieler 0; `DELETE_ENTITY` nimmt einen Zeiger
  und löscht nur Entities des eigenen Skripts; die zweite Hauptfigur gehört zum PERSCHAR-System.
