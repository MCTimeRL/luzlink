# S3.7: Feuer, Explosionen & Zerstörung

Stand: 2026-12-13 · Protokoll 5 · Reserviert: `Ev::ProjectileExplosion = 18`, INI `[world]`, Testport `27329`.
Engine- & Disassembly-Belege: [docs/research/explosionen.md](research/explosionen.md).

---

## 1. Ziel & Prinzip

Explosionen (z. B. explodierende Autos, Fässer oder Waffenwirkung) und Brände (Bodenfeuer und brennende geteilte Entities) sind bei beiden Spielern synchron sichtbar und hörbar — **ohne doppelte Kettenreaktion** und ohne versehentlichen Friendly-Fire-Explosionsschaden im Standardmodus.

---

## 2. Protokoll (`Ev::ProjectileExplosion = 18`)

Über den zuverlässigen, geordneten Kanal (`Link::post`) nutzt S3.7 einen expliziten Sub-Tag, sodass **S5.4 (Werfen)** später denselben Event-Slot bruchfrei mitbenutzen kann:

| Sub-Tag | Name | Zweck |
|---|---|---|
| `1` | `Explosion` | Autoritative Explosion (`eventId`, `timeMs`, cm-quantisierte `pos`, `explosionType` `0..127`, `damageScale` `[0..1]`, `cameraShake` `[0..5]`, optional `sourceNetId`, `flags`: Audible / Invisible / NoDamage / VehicleBlast) |
| `2` | `FireStart` | Skript-Bodenfeuer mit 16-Bit-`fireId` (`1..65535`), `pos`, `ttlMs` (`2000..60000 ms`, Standard `20000 ms`) und `radius` |
| `3` | `FireStop` | Explizites Löschen einer synchronisierten `fireId` (`STOP_FIRE_IN_RANGE`) |
| `4` | `EntityFire` | Brandzustand (`onFire = true/false`) einer geteilten S3.1-Entity (`sourceNetId`) |
| `5`, `6` | `ThrowStart` / `ThrowCancel` | Reserviert für **S5.4 Werfen** |

Alle Decoder in `core/src/explosions.cpp` prüfen Längen, Weltgrenzen (`|pos| <= kWorldLimit`), Enum-/Flag-Masken und fehlende/überzählige Bytes streng gegen Junk- und abgeschnittene Pakete.

---

## 3. Kettenreaktions- & Sicherheitsschutz

1. **Sicherer Standard (`[world] explosion_damage=0`):** Empfangene Explosionen werden über `FIRE::ADD_EXPLOSION` mit `damageScale = 0.0f` abgespielt — voller Knall, Feuerball, Rauch und Kamerawackeln, aber **kein** unkontrollierter Fremdschaden auf Partner oder Kopien (und S3.1-Kopien sind ohnehin `INVINCIBLE=TRUE`). Mit `[world] explosion_damage=1` kann skalierter lokaler Explosionsschaden optional aktiviert werden.
2. **Echo-Unterdrückung:** Jede beim Empfänger abgespielte Partner-Explosion trägt ein räumlich-zeitliches Unterdrückungsfenster (`12 m`, `1500 ms`) in `ExplosionSync` ein, sodass der lokale `IS_EXPLOSION_IN_SPHERE`-Scanner die gerade erzeugte Partner-Explosion niemals zurückspiegelt.
3. **Deduplizierung, Replay-Schutz & Ratenlimit:** Monotone 32-Bit-`eventId` gegen Replays (64er-Ring), lokale 6-m-/600-ms-Deduplizierung und Ratenbegrenzung (`max 10 Explosionen/s`) verhindern Flooding bei Kettenexplosionen.
4. **TTL-Feuer & sauberes Aufräumen:** Maximal 32 parallele Skript-Feuer pro Richtung; abgelaufene Feuer erlöschen automatisch über `FIRE::STOP_FIRE_IN_RANGE(pos, radius)`, und bei Sitzungsende oder `Einfg`-Reload löscht `ExplosionController::reset()` alle aktiven Remote-Feuer sauber.
5. **S3.4-Fahndungs-Kopplung:** Empfängt der Host eine Explosion des Gasts, ruft `ExplosionController::onEvent` direkt `WantedController::reportCrime(2, pos, now)` auf, sodass die Host-Polizei im Nahbereich realistisch mitreagiert.
6. **GTA-VI-1.0.2.1-ABI-Sicherheit:** `FIRE::START_SCRIPT_FIRE` erhält strikt `0` für den 3. Parameter (Managed-Pointer, kein GTA-V-Integer!), und `FIRE::GET_CLOSEST_FIRE_POS` schreibt ausschließlich in einen `alignas(16) float buf[4]` (`vmovaps`-Pflicht).

---

## 4. Einstellungen, Diagnose & Ein-PC-Tests

- **INI (`[world]` in `LuzLink.ini` & `LuzLink.luz.json`):** `explosions=1`, `explosion_damage=0`, `fires=1`, `fire_ttl_ms=20000`, `explosion_probe=0`.
- **Diagnose (S1.9):** F4 → Diagnose → **Explosionen & Feuer (S3.7)**, `diag-*.txt` sowie CSV-Spalten `ev_expl_in,ev_expl_out`.
- **Ein-PC-Test (`fakepeer`):**
  - `fakepeer.exe --listen --port 27329 --scenario explosion --verbose`
  - Automatisierter 2-Prozess-UDP-Test (freier Port `0`, 12 % Paketverlust): `python -I tools/test-explosion.py build/s3789`
