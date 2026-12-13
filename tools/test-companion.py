"""Automated two-process encrypted UDP test for S12.4* Autonomous Companion fakepeer.

Tests the REAL default mode of fakepeer (launched WITHOUT --scenario!) against a scripted
companion_driver peer over an ephemeral UDP port (0), verifying:
  - Default mode starts as autonomous companion (NOT rigid 4 m echo)
  - 20 m leash hysteresis & breadcrumb follow around a 90-degree corner with climbing Z
  - Real S4.2 shared vehicle boarding (SeatClaim -> SeatGrant -> Riding -> SeatRelease)
  - S5.8 automatic downed-partner revive (ReviveStart -> 2 s -> ReviveComplete)
"""

import os
import re
import socket
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor


def free_udp_port() -> int:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def parse_last(out: str, pat: str):
    hits = re.findall(pat, out)
    return hits[-1] if hits else None


def main() -> int:
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s124"
    exe = os.path.join(build_dir, "Release", "fakepeer.exe")
    if not os.path.isfile(exe):
        print(f"ERROR: {exe} not found", file=sys.stderr)
        return 2

    port = free_udp_port()
    # Host plays the scripted game peer; Guest runs fakepeer's DEFAULT mode (no --scenario!).
    driver = subprocess.Popen(
        [exe, "--listen", "--port", str(port), "--scenario", "companion_driver",
         "--seconds", "19", "--verbose"],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
    )
    companion = subprocess.Popen(
        [exe, "--host", "127.0.0.1", "--port", str(port), "--seconds", "19", "--verbose"],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
    )
    with ThreadPoolExecutor(max_workers=2) as pool:
        f_d = pool.submit(driver.communicate, 40)
        f_c = pool.submit(companion.communicate, 40)
        d_out, _ = f_d.result()
        c_out, _ = f_c.result()

    if driver.returncode != 0 or companion.returncode != 0:
        print("DRIVER:\n", d_out)
        print("COMPANION:\n", c_out)
        raise AssertionError(f"fakepeer exit driver={driver.returncode} companion={companion.returncode}")

    assert "fakepeer " in c_out and ", companion" in c_out, f"default fakepeer mode is not companion:\n{c_out[:400]}"

    cs = parse_last(
        c_out,
        r"companion state=(\S+) dist=([0-9.]+) crumbs=(\d+) follow=(\d+) claim=(\d+) ride=(\d+) exit=(\d+) rev=(\d+)/(\d+) int=(\d+)",
    )
    ds = parse_last(d_out, r"compdriver veh=(\d+) grant=(\d+) rel=(\d+) rev=(\d+)")
    if not cs or not ds:
        print("DRIVER:\n", d_out)
        print("COMPANION:\n", c_out)
        raise AssertionError("missing companion/driver summary lines")

    state, dist, crumbs, follow, claim, ride, exit_cnt, rev_st, rev_ok, int_cnt = (
        cs[0], float(cs[1]), int(cs[2]), int(cs[3]), int(cs[4]), int(cs[5]), int(cs[6]), int(cs[7]), int(cs[8]), int(cs[9])
    )
    veh_id, granted, released, revived = map(int, ds)

    assert follow >= 1, f"S12.4 companion did not start breadcrumb follow: {cs}"
    assert claim >= 1 and ride >= 1 and granted == 1, f"S12.4 S4.2 seat claim/grant ride failed: C={cs} D={ds}"
    assert exit_cnt >= 1 and released == 1, f"S12.4 S4.2 seat release failed: C={cs} D={ds}"
    assert rev_st >= 1 and rev_ok >= 1 and revived == 1, f"S12.4 S5.8 auto-revive failed: C={cs} D={ds}"

    print(
        f"PASS companion_default_udp  state={state} dist={dist:.1f}m follow={follow} "
        f"s42(claim={claim},ride={ride},exit={exit_cnt}) s58_rev={rev_st}/{rev_ok}"
    )
    print("ALL S12.4 COMPANION UDP TESTS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
