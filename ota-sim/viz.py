#!/usr/bin/env python3
"""Build an interactive, self-contained HTML inspector from Cooja runs.

Reads node positions / radio ranges from the .csc and per-node state from the
COOJA.testlog written by the simulation script (NET, STATUS, progress, OTA
events, Energest), then embeds everything into one HTML page.

    python3 viz.py -d "Clean 32 KB|Temiz 32 KB" ota-sim.csc logs/COOJA.testlog \\
                   -d "Bit errors|Bit hatası" biterr.csc logs-b/COOJA.testlog \\
                   --standalone -o ota-viz.html

A dataset label may hold an English and a Turkish variant separated by "|";
the page opens in English and has an EN/TR switch.

Layers: physical (UDGM links, hop distance), MAC/TSCH (Orchestra sender-based
cells and conflicts), RPL (parents, rank, routes, loops), OTA (pages, sources)
and energy (Energest radio duty cycle). Time slider over simulated time.
"""
import argparse
import json
import os
import re
import xml.etree.ElementTree as ET

LINE = re.compile(r"^(\d+)\tID:(\d+)\t(.*)$")
KV = re.compile(r"(\w+)=(\S+)")
ADDR = re.compile(r"fe80::[0-9a-f:]+")


def addr_id(a):
    """fe80::22a:2a:2a:2a -> 42 (Cooja: last byte of the link-layer address)."""
    if not a or not a.startswith("fe80"):
        return 0
    try:
        return int(a.split(":")[-1], 16) & 0xff
    except ValueError:
        return 0


def num(v, default=0):
    try:
        return int(v)
    except (TypeError, ValueError):
        return default


def parse_csc(path):
    root = ET.parse(path).getroot()
    sim = root.find("simulation")
    rm = sim.find("radiomedium")
    meta = {
        "title": (sim.findtext("title") or "").strip(),
        "seed": (sim.findtext("randomseed") or "").strip(),
        "range": float(rm.findtext("transmitting_range") or 50),
        "interference": float(rm.findtext("interference_range") or 100),
        "rx_ratio": float(rm.findtext("success_ratio_rx") or 1),
    }
    cmds = sim.find("motetype").findtext("commands") or ""
    m = re.search(r"OTA_IMAGE_KB=(\d+)", cmds)
    meta["image_kb"] = int(m.group(1)) if m else 180
    m = re.search(r"OTA_BITERR_PER_10K=(\d+)", cmds)
    meta["biterr"] = int(m.group(1)) if m else 0
    nodes = []
    for mote in sim.find("motetype").findall("mote"):
        x = y = None
        nid = None
        for ic in mote.findall("interface_config"):
            pos = ic.find("pos")
            if pos is not None:
                x, y = float(pos.get("x")), float(pos.get("y"))
            if ic.findtext("id"):
                nid = int(ic.findtext("id"))
        nodes.append({"id": nid, "x": round(x, 2), "y": round(y, 2)})
    return meta, nodes


def parse_log(path):
    d = {"net": {}, "status": {}, "progress": {}, "energy": {}, "events": [],
         "stats": {}, "t_end": 0, "t_update": None, "t_alldone": None}
    etx = {}
    for raw in open(path, errors="replace"):
        m = LINE.match(raw.rstrip("\n"))
        if not m:
            continue
        t = int(m.group(1)) / 1e6
        nid = int(m.group(2))
        msg = m.group(3)
        d["t_end"] = max(d["t_end"], t)
        key = str(nid)
        if "] NET " in msg:
            kv = dict(KV.findall(msg))
            d["net"].setdefault(key, []).append(
                [round(t, 1), num(kv.get("assoc")), num(kv.get("nbrs")), num(kv.get("routes")),
                 num(kv.get("rank"), 65535), addr_id(kv.get("parent", ""))])
        elif "] STATUS " in msg:
            kv = dict(KV.findall(msg))
            pg = kv.get("pages", "0/0").split("/")
            d["status"].setdefault(key, []).append(
                [round(t, 1), num(pg[0]), num(pg[1]), addr_id(kv.get("parent", "")),
                 num(kv.get("alt")), num(kv.get("src_switch")), num(kv.get("rank"), 65535),
                 num(kv.get("rx")), num(kv.get("timeouts")), num(kv.get("notready")),
                 num(kv.get("req_rx")), num(kv.get("tx")), num(kv.get("qfree"))])
        elif "] progress " in msg:
            mm = re.search(r"progress (\d+)/(\d+)", msg)
            d["progress"].setdefault(key, []).append([round(t, 1), int(mm.group(1))])
        elif "] UPDATE v=" in msg:
            d["events"].append([round(t, 1), nid, "update", ""])
            if nid == 1:
                d["t_update"] = t
        elif "] IMAGE OK" in msg:
            d["events"].append([round(t, 1), nid, "image_ok", dict(KV.findall(msg)).get("time_ms", "")])
        elif "] END v=" in msg:
            d["events"].append([round(t, 1), nid, "end", "OK" if "image=OK" in msg else "INCOMPLETE"])
        elif "source stalled" in msg:
            a = ADDR.search(msg)
            d["events"].append([round(t, 1), nid, "alt_source", addr_id(a.group(0)) if a else 0])
        elif "missed announcement" in msg:
            d["events"].append([round(t, 1), nid, "missed_announce", ""])
        elif "] ALL DONE" in msg:
            d["t_alldone"] = t
            d["events"].append([round(t, 1), nid, "all_done", msg.split("ALL DONE", 1)[1].strip()])
        elif "] STATS " in msg:
            d["stats"][key] = {k: num(v) for k, v in KV.findall(msg) if k != "pages"}
        elif "TSCH-WD" in msg:
            d["events"].append([round(t, 1), nid, "wd_drop", ""])
        elif "Energest" in msg and "permil" in msg:
            mm = re.search(r"Radio (Tx|Rx)\s*:\s*\d+/\s*\d+ \((\d+) permil\)", msg)
            if mm:
                if mm.group(1) == "Tx":
                    etx[key] = int(mm.group(2))
                else:
                    d["energy"].setdefault(key, []).append(
                        [round(t, 1), etx.pop(key, 0), int(mm.group(2))])
    d["events"].sort()
    return d


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-d", "--dataset", nargs=3, action="append", required=True,
                    metavar=("LABEL", "CSC", "LOG"))
    ap.add_argument("-o", "--output", default="ota-viz.html")
    ap.add_argument("--standalone", action="store_true",
                    help="write a complete HTML document (doctype, head) for hosting "
                         "on a web server; default is the fragment the Artifact viewer wraps")
    a = ap.parse_args()

    datasets = []
    for label, csc, log in a.dataset:
        meta, nodes = parse_csc(csc)
        d = parse_log(log)
        d.update({"label": label, "meta": meta, "nodes": nodes})
        datasets.append(d)
        print(f"{label}: {len(nodes)} nodes, t_end {d['t_end']:.0f} s, "
              f"NET {sum(len(v) for v in d['net'].values())}, "
              f"STATUS {sum(len(v) for v in d['status'].values())}, "
              f"events {len(d['events'])}")

    data = json.dumps({"datasets": datasets, "orchestra": {
        "unicast_period": 17, "ch_min": 2, "ch_max": 15, "br": 1}},
        separators=(",", ":"))
    html = TEMPLATE.replace("/*__DATA__*/null", data)
    if a.standalone:
        html = ('<!doctype html>\n<html lang="en">\n<head>\n<meta charset="utf-8">\n'
                '<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">\n'
                '<style>body{margin:0}[hidden]{display:none!important}img{max-width:100%}</style>\n'
                '</head>\n<body>\n' + html + '\n</body>\n</html>\n')
    with open(a.output, "w") as f:
        f.write(html)
    print(f"wrote {a.output} ({len(html) / 1024:.0f} KiB)")


TEMPLATE = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "viz-template.html")).read()

if __name__ == "__main__":
    main()
