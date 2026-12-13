# S2.8 · Stimme & Ambient Speech

Stand 13.12.2026 · [Engine-Befunde](research/s28s8.md) · [Spieltests](live-tests.md#s25-s28-s81--s85--blick-stimme-host-stand-aktivierung--figurenwechsel-schutz-ports-27324--27334)

Spontane Kommentare der Spielerfigur (Grüße, Reaktionen im Kampf, Rufe) werden über das reservierte Ereignis `Ev::Speech = 12` an den Partner übertragen und direkt aus dem Mund der Partner-Puppe abgespielt. Standardmäßig **aktiv** (`[ghost] speech=1`, im F4-Menü umschaltbar).

## Ursache & Lösung des stillen `T95`-Verhaltens (`0x02AAA9E0`)

Im früheren Spieltest `T95` lieferte `PLAY_PED_AMBIENT_SPEECH_NATIVE` (`0xD72BDB9D71FB0122`) bei korrektem 112-Byte-Struct still `0` zurück. Das Disassembly von `game_scarlett_master.exe` (1.0.2.1) bei `0x04C0D280 → 0x02AAA9E0 → 0x02A9E610 → 0x0591B310` klärte die Ursache:

1. Bei Offset `p + 0x1C` (intern `rdi + 0x14`) liest die Engine den **`speechParamHash`** und schlägt darüber Lautstärke, Hörbarkeit und Priorität nach. Mit `0` wurde die gesamte Parameterauflösung übersprungen.
2. Bei Offset `p + 0x45` (`[rsi + 0x1A2]`) liest die Engine das **`allowRepeat`**-Flag; mit `0` unterdrückte die Audio-Engine Wiederholungen derselben Zeile.

`game::speak()` (`plugin/game.cpp`) setzt daher `p + 0x45 = 1` und probiert eine sichere Fallback-Kette für `p + 0x1C`:

1. `SPEECH_PARAMS_FORCE_NORMAL` (`0x5BDE1482`)
2. `SPEECH_PARAMS_ALLOW_REPEAT` (`0xB53AC261`)
3. `SPEECH_PARAMS_STANDARD` (`0x3CA9FB81`)

## Spielunabhängiger Core (`core/include/luzlink/speech.h`, `core/src/speech.cpp`)

`SpeechSync` kapselt alle Regeln mit überlaufsicherer `uint32_t`-Zeitdifferenz:

- **Baseline-Erkennung:** Die erste Beobachtung von `_GET_LAST_PLAYED_SPEECH_FOR_PED` speichert den Ausgangszustand, ohne alte Vor-Sitzungs-Zeilen zu versenden.
- **Sende-Ratenlimit & Wiederholschutz:** mindestens `1200 ms` zwischen Zeilen, `4000 ms` Sperrzeit für denselben Kontext-Hash.
- **35-m-Hörbarkeitsfilter:** Fernere `Ev::Speech`-Ereignisse (`> 35 m`) werden verworfen (`rangeFiltered++`), damit man weit entfernte Partner nicht unnatürlich im Kopf hört.
- **Dedup-Ring (16 Einträge) & Empfangs-Drossel (`800 ms`):** Verhindert Doppelwiedergaben bei Retransmits oder schnellen Bursts.

## Bedienung, Diagnose & automatisierte Prüfung

- **F4 → Einstellungen:** *Stimme der Puppe (S2.8)* (`[ghost] speech=1`).
- **F4 → Sitzung:** *Test-Sprachzeile senden (S2.8)* schickt sofort eine definierte `GENERIC_HI`-Zeile (`0x6D36D6C7`) zum Partner.
- **Diagnose:** Zähler für `tx`, `rx`, `played`, `silent`, `dup`, `rng`, `rate` in F4 → *Diagnose* und `diag-*.txt`.
- **Reproduzierbarer Zwei-Prozess-UDP-Test (10 % Verlust + 25 ms Latenz):**
  ```powershell
  python -I tools/test-s28s8.py build/s28s8
  ```
  (nutzt `--scenario speech` in `tools/fakepeer.cpp` auf einem freien ephemeren Port).
