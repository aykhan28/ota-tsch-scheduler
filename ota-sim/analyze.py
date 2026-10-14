#!/usr/bin/env python3
"""Summarise an OTA simulation log (COOJA.testlog written by ota-sim.csc).

    python3 analyze.py logs/COOJA.testlog [--csv nodes.csv]
"""
import argparse
import csv
import re
import statistics

LINE = re.compile(r"^(\d+)\s+ID:(\d+)\s+(.*)$")
KV = re.compile(r"(\w+)=([0-9a-fA-F]+)")


def kv(s):
    return {k: v for k, v in KV.findall(s)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--csv", help="write per-node table to this file")
    a = ap.parse_args()

    nodes = {}
    t_update = t_all_done = t_end = None
    for raw in open(a.log, errors="replace"):
        m = LINE.match(raw.strip())
        if not m:
            continue
        t_us, nid, msg = int(m.group(1)), int(m.group(2)), m.group(3)
        n = nodes.setdefault(nid, {"id": nid})
        if "] UPDATE v=" in msg:
            n["t_update_s"] = t_us / 1e6
            if nid == 1:
                t_update = t_us / 1e6
        elif "] IMAGE OK" in msg:
            n["t_image_ok_s"] = t_us / 1e6
            n["ota_ms"] = int(kv(msg)["time_ms"])
        elif "] ALL DONE" in msg:
            t_all_done = t_us / 1e6
        elif "] END v=" in msg:
            n["t_end_s"] = t_us / 1e6
            n["image"] = "OK" if "image=OK" in msg else "INCOMPLETE"
            if nid == 1:
                t_end = t_us / 1e6
        elif "] STATS " in msg:
            d = kv(msg)
            for k in ("rx", "dup", "stale", "crc_err", "parity_fix", "page_err",
                      "img_err", "req_tx", "req_rx", "timeouts", "notready", "tx"):
                n[k] = int(d[k])
        elif "] ENERGY update-total" in msg:
            d = kv(msg)
            for k in ("total_ms", "cpu_ms", "tx_ms", "rx_ms"):
                n["e_" + k] = int(d[k])

    others = [n for k, n in sorted(nodes.items()) if k != 1]
    ok = [n for n in others if "ota_ms" in n]
    print(f"nodes: {len(others)} (+BR), image verified: {len(ok)}")
    if t_update is not None:
        print(f"update started at BR: {t_update:.1f} s")
    if t_all_done is not None and t_update is not None:
        print(f"BR ALL DONE after: {t_all_done - t_update:.1f} s")
    if ok:
        times = [n["ota_ms"] / 1000 for n in ok]
        print(f"per-node OTA time [s]: min {min(times):.1f} / median "
              f"{statistics.median(times):.1f} / max {max(times):.1f}")
    for key, label in (("rx", "chunks received"), ("dup", "duplicates"),
                       ("crc_err", "chunk CRC errors"), ("parity_fix", "parity recoveries"),
                       ("page_err", "page CRC errors"), ("img_err", "image CRC errors"),
                       ("timeouts", "request timeouts"), ("notready", "NOTREADY"),
                       ("tx", "chunks sent")):
        vals = [n.get(key, 0) for n in others + [nodes.get(1, {})]]
        print(f"  total {label:18s}: {sum(vals)}")
    rx = [n["e_rx_ms"] for n in others if "e_rx_ms" in n]
    tx = [n["e_tx_ms"] for n in others if "e_tx_ms" in n]
    tot = [n["e_total_ms"] for n in others if "e_total_ms" in n]
    if rx and tot:
        duty = [(r + t) / T * 100 for r, t, T in zip(rx, tx, tot) if T]
        print(f"radio during update: avg rx {statistics.mean(rx) / 1000:.1f} s, "
              f"avg tx {statistics.mean(tx) / 1000:.1f} s, avg duty cycle "
              f"{statistics.mean(duty):.2f} % (max {max(duty):.2f} %)")
    missing = [n["id"] for n in others if "ota_ms" not in n]
    if missing:
        print(f"nodes WITHOUT verified image: {missing}")

    if a.csv:
        cols = sorted({k for n in nodes.values() for k in n}, key=lambda c: (c != "id", c))
        with open(a.csv, "w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=cols)
            w.writeheader()
            for k in sorted(nodes):
                w.writerow(nodes[k])
        print(f"wrote {a.csv}")


if __name__ == "__main__":
    main()
