"""Automated two-process UDP tests for S5.8 (Niederschlag, Wiederbeleben & Koop-Respawn) and S5.10 (Nachladen).

Tests over real encrypted loopback UDP (always binding a free ephemeral port 0):
1. `downed_revive_and_both_down_lan` & `downed_revive_and_both_down_loss15`:
   - Phase 1: Guest goes Downed -> Host holds E (< 2.5 m) -> ReviveStart -> ReviveComplete -> Guest stands up
     (revivesGiven == 1 on Host, revivesReceived == 1 on Guest).
   - Phase 2: Guest goes Downed a 2nd time -> Host also goes Downed -> immediate BothDownRespawn on BOTH sides
     (both >= 1, resp >= 1) without waiting 30 s.
   - CSV column alignment & `ev_down_in/out` verified.
2. `reload_sync_udp`:
   - Host alternates `CombatState` `kArmed` / `kArmed | kReloading` over 15% DSL loss -> Guest observes `reloads >= 2`.
   - CSV column alignment & `combat_in/out` verified.

Usage: python -I tools/test-downed.py [build_dir]
"""
import csv
import os
import re
import socket
import subprocess
import sys
import tempfile
import time


def free_udp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def find_fakepeer(root: str, build_dir: str) -> str:
    cand = os.path.join(root, build_dir, "Release", "fakepeer.exe")
    if os.path.isfile(cand):
        return cand
    raise FileNotFoundError(f"fakepeer.exe not found at {cand}")


def parse_last_downed(text: str) -> dict:
    matches = re.findall(
        r"downed lp=(\d+) pp=(\d+) downs=(\d+)/(\d+) rev=(\d+)/(\d+) can=(\d+) resp=(\d+) both=(\d+) "
        r"bleed=(\d+) give=(\d+) reloads=(\d+)",
        text,
    )
    if not matches:
        return {}
    m = matches[-1]
    return {
        "lp": int(m[0]),
        "pp": int(m[1]),
        "downs_l": int(m[2]),
        "downs_p": int(m[3]),
        "rev_given": int(m[4]),
        "rev_recv": int(m[5]),
        "can": int(m[6]),
        "resp": int(m[7]),
        "both": int(m[8]),
        "bleed": int(m[9]),
        "give": int(m[10]),
        "reloads": int(m[11]),
    }


def check_csv(path: str, label: str, side: str, required_min: dict) -> None:
    with open(path, newline="", encoding="utf-8") as f:
        rows = list(csv.reader(f))
    assert len(rows) >= 2, f"[{label}] {side} CSV empty"
    hdr = rows[0]
    totals = {}
    for col in required_min:
        assert col in hdr, f"[{label}] {side} CSV missing column {col}"
        totals[col] = 0
    for r in rows[1:]:
        assert len(r) == len(hdr), f"[{label}] {side} CSV column mismatch: {len(r)} vs {len(hdr)}"
        for col in required_min:
            totals[col] += int(r[hdr.index(col)])
    for col, min_val in required_min.items():
        assert totals[col] >= min_val, f"[{label}] {side} CSV {col}={totals[col]} < {min_val}"


def run_downed_test(exe: str, label: str, loss_pct: int) -> None:
    port = free_udp_port()
    secs = "8" if loss_pct > 0 else "6"
    extra = ["--net", "dsl", "--loss", str(loss_pct), "--seed", "5801"] if loss_pct > 0 else []
    with tempfile.TemporaryDirectory() as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")
        p_host = subprocess.Popen(
            [exe, "--listen", "--port", str(port), "--scenario", "downed", "--seconds", secs, "--verbose",
             "--netlog", h_csv] + extra,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        time.sleep(0.25)
        p_guest = subprocess.Popen(
            [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "downed", "--seconds", secs, "--verbose",
             "--netlog", g_csv] + extra,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        h_out, _ = p_host.communicate(timeout=20)
        g_out, _ = p_guest.communicate(timeout=20)
        assert p_host.returncode == 0, f"[{label}] host rc={p_host.returncode}\n{h_out}"
        assert p_guest.returncode == 0, f"[{label}] guest rc={p_guest.returncode}\n{g_out}"

        hs = parse_last_downed(h_out)
        gs = parse_last_downed(g_out)
        assert hs and gs, f"[{label}] missing downed summary\nHOST:\n{h_out}\nGUEST:\n{g_out}"

        # Phase 1: Partner revive completed.
        assert hs["rev_given"] >= 1, f"[{label}] host did not complete revive: {hs}"
        assert gs["rev_recv"] >= 1, f"[{label}] guest did not receive revive: {gs}"
        # Phase 2: Both-Down immediate joint co-op respawn.
        assert hs["both"] >= 1 and hs["resp"] >= 1, f"[{label}] host did not trigger BothDownRespawn: {hs}"
        assert gs["both"] >= 1 and gs["resp"] >= 1, f"[{label}] guest did not receive BothDownRespawn: {gs}"

        check_csv(h_csv, label, "host", {"ev_down_in": 2, "ev_down_out": 3})
        check_csv(g_csv, label, "guest", {"ev_down_in": 3, "ev_down_out": 2})
        print(f"PASS {label}: rev={hs['rev_given']}/{gs['rev_recv']} both={hs['both']}/{gs['both']} "
              f"resp={hs['resp']}/{gs['resp']}")


def run_reload_test(exe: str) -> None:
    label = "reload_sync_udp"
    port = free_udp_port()
    with tempfile.TemporaryDirectory() as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")
        p_host = subprocess.Popen(
            [exe, "--listen", "--port", str(port), "--scenario", "reload", "--seconds", "5", "--verbose",
             "--net", "dsl", "--loss", "15", "--seed", "5101", "--netlog", h_csv],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        time.sleep(0.25)
        p_guest = subprocess.Popen(
            [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "reload", "--seconds", "5", "--verbose",
             "--net", "dsl", "--loss", "15", "--seed", "5102", "--netlog", g_csv],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        h_out, _ = p_host.communicate(timeout=20)
        g_out, _ = p_guest.communicate(timeout=20)
        assert p_host.returncode == 0, f"[{label}] host rc={p_host.returncode}\n{h_out}"
        assert p_guest.returncode == 0, f"[{label}] guest rc={p_guest.returncode}\n{g_out}"

        gs = parse_last_downed(g_out)
        assert gs and gs["reloads"] >= 2, f"[{label}] guest did not observe >=2 reloads: {gs}\nGUEST:\n{g_out}"
        check_csv(h_csv, label, "host", {"combat_out": 10})
        check_csv(g_csv, label, "guest", {"combat_in": 10})
        print(f"PASS {label}: reloads={gs['reloads']}")


def main() -> int:
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s58"
    exe = find_fakepeer(root, build_dir)
    run_downed_test(exe, "downed_revive_and_both_down_lan", 0)
    run_downed_test(exe, "downed_revive_and_both_down_loss15", 15)
    run_reload_test(exe)
    print("test-downed.py: ALL PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
