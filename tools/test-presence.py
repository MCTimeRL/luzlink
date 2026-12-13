"""Automated two-process encrypted UDP test for S9.2 (Interiors & RAGE Portal-Tracker Refresh)
and S9.3 (Parallel Side Activities).

Spawns two real fakepeer.exe processes on a free ephemeral UDP port (0) under 10% packet loss + 25 ms lag
with --scenario presence, verifying:
  - S9.2 : InteriorEnter -> pinInterior, InteriorRoomChange -> portal refresh, sameInterior convergence,
           InteriorExit -> unpinInterior
  - S9.3 : Simultaneous independent parallel side activities (Host StreetRace + Guest HuntingFishing),
           30 s ActivityInvite + ActivityInviteReply(accepted), ActivityResult score sharing
  - S1.9 : CSV columns ev_pres_in, ev_pres_out
"""

import csv
import os
import re
import socket
import subprocess
import sys
import tempfile


def free_udp_port() -> int:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def parse_last(out: str, pat: str):
    hits = re.findall(pat, out)
    return hits[-1] if hits else None


def read_csv_sums(path: str):
    if not os.path.isfile(path):
        return {}
    sums = {}
    with open(path, newline="", encoding="utf-8") as f:
        r = csv.DictReader(f)
        for col in ("ev_pres_in", "ev_pres_out"):
            assert col in (r.fieldnames or []), f"missing CSV column {col} in {path}"
            sums[col] = 0
        for row in r:
            for col in sums:
                sums[col] += int(row[col])
    return sums


def main() -> int:
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s9"
    exe = os.path.join(build_dir, "Release", "fakepeer.exe")
    if not os.path.isfile(exe):
        print(f"ERROR: {exe} not found", file=sys.stderr)
        return 2

    port = free_udp_port()
    with tempfile.TemporaryDirectory(prefix="lz_presence_") as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")

        host = subprocess.Popen(
            [exe, "--listen", "--port", str(port), "--scenario", "presence",
             "--loss", "10", "--lag", "25", "--seconds", "7", "--verbose", "--netlog", h_csv],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
        )
        guest = subprocess.Popen(
            [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "presence",
             "--loss", "10", "--lag", "25", "--seconds", "7", "--verbose", "--netlog", g_csv],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
        )
        h_out, _ = host.communicate(timeout=30)
        g_out, _ = guest.communicate(timeout=30)

        if host.returncode != 0 or guest.returncode != 0:
            print("HOST:\n", h_out)
            print("GUEST:\n", g_out)
            raise AssertionError(f"fakepeer exit host={host.returncode} guest={guest.returncode}")

        pat = (
            r"presence ent=(\d+)/(\d+) room=(\d+)/(\d+) same=(\d+) pin=(\d+)/(\d+) ref=(\d+) "
            r"act=(\d+)/(\d+) par=(\d+) inv=(\d+)/(\d+)\(acc=(\d+)\) res=(\d+) dup=(\d+)"
        )
        hs = parse_last(h_out, pat)
        gs = parse_last(g_out, pat)
        if not hs or not gs:
            print("HOST:\n", h_out)
            print("GUEST:\n", g_out)
            raise AssertionError("missing presence summary line")

        h_es, h_er, h_rs, h_rr, h_same, h_pin, h_unpin, h_ref, h_as, h_ar, h_par, h_is, h_ir, h_acc, h_res, h_dup = map(int, hs)
        g_es, g_er, g_rs, g_rr, g_same, g_pin, g_unpin, g_ref, g_as, g_ar, g_par, g_is, g_ir, g_acc, g_res, g_dup = map(int, gs)

        # S9.2 assertions: interiors entered, doorway room change, sameInterior convergence, pin/unpin & portal refreshes
        assert h_es >= 1 and g_er >= 1, f"S9.2 host enter -> guest rx failed: H={hs} G={gs}"
        assert g_es >= 1 and h_er >= 1, f"S9.2 guest enter -> host rx failed: H={hs} G={gs}"
        assert h_rs >= 1 and g_rr >= 1, f"S9.2 room change failed: H={hs} G={gs}"
        assert h_same == 1 and g_same == 1, f"S9.2 sameInterior convergence failed: H={hs} G={gs}"
        assert g_pin >= 1 and g_unpin >= 1, f"S9.2 guest pin/unpin lifecycle failed: G={gs}"
        assert h_pin >= 1 and h_unpin >= 1, f"S9.2 host pin/unpin lifecycle failed: H={hs}"
        assert h_ref >= 1 and g_ref >= 1, f"S9.2 portal-tracker refresh failed: H={hs} G={gs}"

        # S9.3 assertions: simultaneous parallel independent activities, 30 s invite accept & score results
        assert h_as >= 1 and g_ar >= 1 and g_as >= 1 and h_ar >= 1, f"S9.3 activity state sync failed: H={hs} G={gs}"
        assert h_par == 1 and g_par == 1, f"S9.3 simultaneous parallel activities failed: H={hs} G={gs}"
        assert h_is >= 1 and g_ir >= 1 and h_acc >= 1 and g_acc >= 1, f"S9.3 invite/accept failed: H={hs} G={gs}"
        assert h_res >= 1 and g_res >= 1, f"S9.3 activity result sharing failed: H={hs} G={gs}"

        # S1.9 CSV diagnostics verification
        hc = read_csv_sums(h_csv)
        gc = read_csv_sums(g_csv)
        assert hc["ev_pres_out"] > 0 and hc["ev_pres_in"] > 0, f"Host CSV ev_pres missing: {hc}"
        assert gc["ev_pres_out"] > 0 and gc["ev_pres_in"] > 0, f"Guest CSV ev_pres missing: {gc}"

        print(
            f"PASS presence_full_cycle  ent(H={h_es}/{h_er},G={g_es}/{g_er}) room(H={h_rs},G={g_rr}) "
            f"same={h_same}/{g_same} pin(H={h_pin}/{h_unpin},G={g_pin}/{g_unpin}) ref(H={h_ref},G={g_ref}) "
            f"par={h_par}/{g_par} inv_acc={h_acc}/{g_acc} res={h_res}/{g_res} "
            f"csv(H={hc['ev_pres_in']}/{hc['ev_pres_out']},G={gc['ev_pres_in']}/{gc['ev_pres_out']})"
        )
        print("ALL S9.2/S9.3 PRESENCE UDP TESTS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
