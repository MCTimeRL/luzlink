"""Automated two-process UDP tests for S7.1 (Cash & Guest Co-op Profile), S7.6 (Safehouses & Garages)
and S7.7 (Inventory Items & Partner Sharing).

Tests over real encrypted loopback UDP (always binding a free ephemeral port 0):
1. `economy_cash_lan` & `economy_cash_loss15`:
   - Host ($10,000) sends $1,500 transfer + intentional duplicate txId replay + $500 RobberySplit grant to Guest ($2,500).
   - Verifies exact cash conservation ($8,500 Host, $4,500 Guest), duplicate blocked (dup >= 1), and CSV `ev_econ_in/out`.
2. `property_shared_invite_udp`:
   - Host registers Safehouse (InviteOnly) & Garage (Everyone), sends PropertySync & PropertyInvite.
   - Guest accepts invite & saves 2 garage vehicle slots -> verifies props >= 2, inv_acc >= 1, gar == 2, CSV `ev_econ_in/out`.
3. `inventory_share_loss15`:
   - Host (5 Medkits, 4 Snacks) sends 2 Medkits + duplicate txId replay to Guest (3 Snacks, 1 Medkit, 1 Light Armor).
   - Guest sends 1 Snack back to Host -> verifies strict conservation (Host 3 Medkits / 5 Snacks, Guest 3 Medkits / 2 Snacks)
     and duplicate blocked under 15% DSL loss!

Usage: python -I tools/test-economy.py [build_dir]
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


def parse_last_economy(text: str) -> dict:
    matches = re.findall(
        r"economy cash=(-?\d+)/(-?\d+) tx=(\d+)/(\d+) gr=(\d+)/(\d+) dup=(\d+) rb=(\d+) "
        r"props=(\d+)/(\d+) gar=(\d+) inv=(\d+)/(\d+)/(\d+) items=(\d+)\(tx=(\d+)/(\d+),med=(\d+),snk=(\d+)\)",
        text,
    )
    if not matches:
        return {}
    m = matches[-1]
    return {
        "cash": int(m[0]),
        "peer_cash": int(m[1]),
        "tx_s": int(m[2]),
        "tx_r": int(m[3]),
        "gr_s": int(m[4]),
        "gr_r": int(m[5]),
        "dup": int(m[6]),
        "rb": int(m[7]),
        "props": int(m[8]),
        "peer_props": int(m[9]),
        "gar": int(m[10]),
        "inv_s": int(m[11]),
        "inv_r": int(m[12]),
        "inv_acc": int(m[13]),
        "items": int(m[14]),
        "it_s": int(m[15]),
        "it_r": int(m[16]),
        "med": int(m[17]),
        "snk": int(m[18]),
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


def run_pair(exe: str, scenario: str, label: str, loss_pct: int, secs: int = 5):
    port = free_udp_port()
    extra = ["--net", "dsl", "--loss", str(loss_pct), "--seed", "7176"] if loss_pct > 0 else []
    with tempfile.TemporaryDirectory() as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")
        p_host = subprocess.Popen(
            [exe, "--listen", "--port", str(port), "--scenario", scenario, "--seconds", str(secs), "--verbose",
             "--netlog", h_csv] + extra,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        time.sleep(0.25)
        p_guest = subprocess.Popen(
            [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", scenario, "--seconds", str(secs),
             "--verbose", "--netlog", g_csv] + extra,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        h_out, _ = p_host.communicate(timeout=20)
        g_out, _ = p_guest.communicate(timeout=20)
        assert p_host.returncode == 0, f"[{label}] host rc={p_host.returncode}\n{h_out}"
        assert p_guest.returncode == 0, f"[{label}] guest rc={p_guest.returncode}\n{g_out}"
        hs = parse_last_economy(h_out)
        gs = parse_last_economy(g_out)
        assert hs and gs, f"[{label}] missing economy summary\nHOST:\n{h_out}\nGUEST:\n{g_out}"
        check_csv(h_csv, label, "host", {"ev_econ_in": 1, "ev_econ_out": 1})
        check_csv(g_csv, label, "guest", {"ev_econ_in": 1, "ev_econ_out": 1})
        return hs, gs


def test_economy_cash(exe: str, label: str, loss_pct: int) -> None:
    hs, gs = run_pair(exe, "economy", label, loss_pct, secs=6 if loss_pct > 0 else 5)
    assert hs["cash"] == 8500, f"[{label}] expected host cash 8500, got {hs}"
    assert gs["cash"] == 4500, f"[{label}] expected guest cash 4500, got {gs}"
    assert gs["dup"] >= 1, f"[{label}] guest did not block duplicate txId: {gs}"
    assert hs["tx_s"] >= 1 and gs["tx_r"] >= 1 and gs["gr_r"] >= 1, f"[{label}] bad tx/grant counters: {hs} {gs}"
    print(f"PASS {label}: host=${hs['cash']} guest=${gs['cash']} dup_blocked={gs['dup']}")


def test_property_shared(exe: str) -> None:
    label = "property_shared_invite_udp"
    hs, gs = run_pair(exe, "property", label, loss_pct=0, secs=5)
    assert hs["props"] >= 2 and gs["props"] >= 2, f"[{label}] properties not synced: {hs} {gs}"
    assert hs["inv_acc"] >= 1 and gs["inv_acc"] >= 1, f"[{label}] invite not accepted: {hs} {gs}"
    assert gs["gar"] == 2, f"[{label}] expected 2 guest garage slots, got {gs}"
    print(f"PASS {label}: props={hs['props']}/{gs['props']} inv_acc={hs['inv_acc']}/{gs['inv_acc']} gar={gs['gar']}")


def test_inventory_share(exe: str) -> None:
    label = "inventory_share_loss15"
    hs, gs = run_pair(exe, "inventory", label, loss_pct=15, secs=6)
    assert hs["med"] == 3 and gs["med"] == 3, f"[{label}] medkit conservation failed: {hs} {gs}"
    assert hs["snk"] == 5 and gs["snk"] == 2, f"[{label}] snack conservation failed: {hs} {gs}"
    assert gs["dup"] >= 1, f"[{label}] guest did not block duplicate item transfer: {gs}"
    print(f"PASS {label}: host(med={hs['med']},snk={hs['snk']}) guest(med={gs['med']},snk={gs['snk']}) dup={gs['dup']}")


def main() -> int:
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s7"
    exe = find_fakepeer(root, build_dir)
    test_economy_cash(exe, "economy_cash_lan", 0)
    test_economy_cash(exe, "economy_cash_loss15", 15)
    test_property_shared(exe)
    test_inventory_share(exe)
    print("ALL S7 ECONOMY / PROPERTY / INVENTORY UDP TESTS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
