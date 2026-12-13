# S8.1 / S8.5 · Native- und Containerbefunde

13.12.2026 · GTA VI 1.0.2.1 / 1794606036 · [Konzept](../story.md)

## F9 und H10

- [LuzHook-Schnittstelle](../../../luzhook/sdk/inc/main.h) und [Implementierung](../../../luzhook/src/saves.cpp) stellen `getSavesPath` und `savesBackup` bereit. `savesRestore` plant einen Austausch des gesamten Ordners beim nächsten Start. Es eignet sich nicht für die Rückkehr aus einer laufenden Sitzung.
- Der lokale VODKA-Quelltext unter `crates/larp-hle/src/modules/xgamesave/layout.rs` beschreibt die Felder als UTF-8 mit u32-LE-Längen und optionaler Zählerdatei. Die geprüften lokalen SARC-Manifeste enthalten den Slotnamen zweimal, gefolgt von `Save Game Data` und `Save Game Header`. Die Dateien heißen 0 und 1. Versionen mit und ohne vier Byte lange Datei `blobs` kommen vor. Die automatische Prüfung bildet diese Struktur in einem temporären Verzeichnis nach.
- [SDK](../../../luzhook/sdk/inc/natives.h) · `_IS_AUTO_SAVE_PENDING` (0xCAF5A18E7A234107) beobachtet einen Zustand. `_SAVEGAME_IS_AUTOSAVE_ENABLED` (0x3CFB9100DA269303) hat einen widersprüchlichen Alias. `_SAVEGAME_IS_LOAD_PENDING` (0x91C7DC428878E14F) ist eine Abfrage. Keiner dieser Einträge bestätigt eine Schreibsperre oder einen Live-Load. Ein Spieltest mit einem separaten Wegwerfprofil bleibt erforderlich.

## F12

- `native_handler.py 0xAD6886E212DF34E0` · Die Hülle von `IS_PLAYER_SWITCH_IN_PROGRESS` ruft bei 0x0445FE1E die Abfrage auf und schreibt den booleschen Rückgabewert in die Ergebniszelle. Bereits vom Körpercontroller verwendet.
- `native_handler.py 0xF863094301664992` · `DISABLE_CONTROL_ACTION` liest ab 0x04BC9511 drei Eingabezellen für Gruppe, Aktion und Schalter. JOAAT des kleingeschriebenen Namens INPUT_CHARACTER_WHEEL ergibt 0x972F8D1E. Die Zuordnung dieses Namens zum VI-Rad ist eine Hypothese. Die lokale Tabelle in native_actions.rs bestätigt nur eine Auswahl der Eingaben.
- `_START_PLAYER_HANDOFF_SWITCH` (0x418326E5C44A0CB2) erwartet einen Parameterblock. `SUPPRESS_CHARACTER_SWITCH` ist ein Alias von `_REVOKE_SCRIPT_TAG_ENTRY`. Die Wirksamkeit eines frühen Abbruchs ist unbekannt. Kein erzwungener STOP und kein Überschreiben des Parameterblocks.
- Bei einem erzwungenen Missionswechsel die Aufrufe der PLAYER_SWITCH-Gruppe und Zeitpunkte von lokalem Spieler-Handle, Beginn, Ende und Wiederübernahme vergleichen. Frühe Wechsel vor dem ersten beobachtbaren Tick sowie gleichzeitige Wechsel beider Seiten gezielt prüfen.
