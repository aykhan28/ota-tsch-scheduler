#!/usr/bin/env python3
"""Generate the Cooja simulation: 1 BR + N randomly placed nodes (UDGM).

The BR (mote id 1) is placed in the middle of the area, the other nodes
uniformly at random. Placements are re-drawn until the connectivity graph
(transmitting range) is connected, so every node can reach the BR.

    python3 gen-csc.py                     # defaults -> ota-sim.csc
    python3 gen-csc.py --nodes 49 --seed 7 --area 250 --biterr 20
"""
import argparse
import math
import random
from collections import deque

MOTE_INTERFACES = """\
      <moteinterface>org.contikios.cooja.interfaces.Position</moteinterface>
      <moteinterface>org.contikios.cooja.interfaces.Battery</moteinterface>
      <moteinterface>org.contikios.cooja.contikimote.interfaces.ContikiVib</moteinterface>
      <moteinterface>org.contikios.cooja.contikimote.interfaces.ContikiMoteID</moteinterface>
      <moteinterface>org.contikios.cooja.contikimote.interfaces.ContikiRS232</moteinterface>
      <moteinterface>org.contikios.cooja.contikimote.interfaces.ContikiBeeper</moteinterface>
      <moteinterface>org.contikios.cooja.interfaces.RimeAddress</moteinterface>
      <moteinterface>org.contikios.cooja.interfaces.IPAddress</moteinterface>
      <moteinterface>org.contikios.cooja.contikimote.interfaces.ContikiRadio</moteinterface>
      <moteinterface>org.contikios.cooja.contikimote.interfaces.ContikiButton</moteinterface>
      <moteinterface>org.contikios.cooja.contikimote.interfaces.ContikiPIR</moteinterface>
      <moteinterface>org.contikios.cooja.contikimote.interfaces.ContikiClock</moteinterface>
      <moteinterface>org.contikios.cooja.contikimote.interfaces.ContikiLED</moteinterface>
      <moteinterface>org.contikios.cooja.contikimote.interfaces.ContikiCFS</moteinterface>
      <moteinterface>org.contikios.cooja.interfaces.Mote2MoteRelations</moteinterface>
      <moteinterface>org.contikios.cooja.interfaces.MoteAttributes</moteinterface>"""

# Cooja script: forwards OTA/Energest lines to the test log and stops once
# the BR has sent END and every node has reported its END line.
SCRIPT = """\
TIMEOUT({timeout_ms}, log.log("TIMEOUT\\n"));
var total = {total};
var ended = 0;
var allDone = false;
while(true) {{
  YIELD();
  if({log_all} || msg.indexOf("OTA") >= 0 || msg.indexOf("Energest") >= 0 || msg.indexOf("TSCH-WD") >= 0) {{
    log.log(time + "\\tID:" + id + "\\t" + msg + "\\n");
  }}
  if(id == 1 && msg.indexOf("ALL DONE") >= 0) {{
    allDone = true;
  }}
  if(msg.indexOf("END v=") >= 0) {{
    ended++;
  }}
  if(allDone && ended >= total) {{
    log.log("SIMULATION FINISHED\\n");
    log.testOK();
  }}
}}"""


def connected(pos, rng):
    n = len(pos)
    seen = {0}
    q = deque([0])
    while q:
        a = q.popleft()
        for b in range(n):
            if b not in seen and math.dist(pos[a], pos[b]) <= rng:
                seen.add(b)
                q.append(b)
    return len(seen) == n


def hops(pos, rng):
    n = len(pos)
    d = {0: 0}
    q = deque([0])
    while q:
        a = q.popleft()
        for b in range(n):
            if b not in d and math.dist(pos[a], pos[b]) <= rng:
                d[b] = d[a] + 1
                q.append(b)
    return d


def xml_escape(s):
    return (s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
            .replace('"', "&quot;"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--nodes", type=int, default=49, help="nodes besides the BR")
    ap.add_argument("--area", type=float, default=200.0, help="square side [m]")
    ap.add_argument("--range", type=float, default=50.0, help="TX range [m]")
    ap.add_argument("--interference", type=float, default=100.0)
    ap.add_argument("--rx-ratio", type=float, default=1.0,
                    help="UDGM success_ratio_rx (link loss)")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--biterr", type=int, default=0,
                    help="OTA_BITERR_PER_10K fault injection")
    ap.add_argument("--image-kb", type=int, default=180, help="image size [KiB]")
    ap.add_argument("--timeout-min", type=int, default=420,
                    help="simulated-time limit [min]")
    ap.add_argument("--make-args", default="",
                    help="extra make variables, e.g. 'OTA_RPL_STORING=1'")
    ap.add_argument("--log-all", action="store_true",
                    help="copy every mote log line to COOJA.testlog (debug)")
    ap.add_argument("-o", "--output", default="ota-sim.csc")
    a = ap.parse_args()

    rnd = random.Random(a.seed)
    for attempt in range(10000):
        pos = [(a.area / 2, a.area / 2)]
        pos += [(rnd.uniform(0, a.area), rnd.uniform(0, a.area)) for _ in range(a.nodes)]
        if connected(pos, a.range):
            break
    else:
        raise SystemExit("no connected placement found, increase range/density")

    h = hops(pos, a.range)
    deg = [sum(1 for j in range(len(pos)) if j != i and math.dist(pos[i], pos[j]) <= a.range)
           for i in range(len(pos))]
    print(f"placement attempt {attempt + 1}: max hops from BR = {max(h.values())}, "
          f"avg degree = {sum(deg) / len(deg):.1f}, BR degree = {deg[0]}")

    commands = ("$(MAKE) TARGET=cooja clean\n"
                f"$(MAKE) -j$(CPUS) ota-node.cooja TARGET=cooja OTA_NODES={a.nodes} "
                f"OTA_IMAGE_KB={a.image_kb} OTA_BITERR_PER_10K={a.biterr} {a.make_args}".strip())
    motes = []
    for i, (x, y) in enumerate(pos, start=1):
        motes.append(f"""\
      <mote>
        <interface_config>
          org.contikios.cooja.interfaces.Position
          <pos x="{x:.3f}" y="{y:.3f}" />
        </interface_config>
        <interface_config>
          org.contikios.cooja.contikimote.interfaces.ContikiMoteID
          <id>{i}</id>
        </interface_config>
      </mote>""")

    script = xml_escape(SCRIPT.format(timeout_ms=a.timeout_min * 60 * 1000,
                                      total=len(pos),
                                      log_all="true" if a.log_all else "false"))
    csc = f"""<?xml version="1.0" encoding="UTF-8"?>
<simconf version="2023090101">
  <simulation>
    <title>OTA dissemination: 1 BR + {a.nodes} nodes</title>
    <randomseed>{a.seed}</randomseed>
    <motedelay_us>1000000</motedelay_us>
    <radiomedium>
      org.contikios.cooja.radiomediums.UDGM
      <transmitting_range>{a.range}</transmitting_range>
      <interference_range>{a.interference}</interference_range>
      <success_ratio_tx>1.0</success_ratio_tx>
      <success_ratio_rx>{a.rx_ratio}</success_ratio_rx>
    </radiomedium>
    <events>
      <logoutput>40000</logoutput>
    </events>
    <motetype>
      org.contikios.cooja.contikimote.ContikiMoteType
      <description>OTA node (id 1 = BR)</description>
      <source>[CONFIG_DIR]/ota-node.c</source>
      <commands>{xml_escape(commands)}</commands>
{MOTE_INTERFACES}
{chr(10).join(motes)}
    </motetype>
  </simulation>
  <plugin>
    org.contikios.cooja.plugins.Visualizer
    <plugin_config>
      <moterelations>true</moterelations>
      <skin>org.contikios.cooja.plugins.skins.IDVisualizerSkin</skin>
      <skin>org.contikios.cooja.plugins.skins.UDGMVisualizerSkin</skin>
      <skin>org.contikios.cooja.plugins.skins.TrafficVisualizerSkin</skin>
    </plugin_config>
    <bounds x="1" y="1" height="400" width="400" z="2" />
  </plugin>
  <plugin>
    org.contikios.cooja.plugins.LogListener
    <plugin_config>
      <filter>OTA</filter>
      <formatted_time />
      <coloring />
    </plugin_config>
    <bounds x="400" y="1" height="400" width="900" z="1" />
  </plugin>
  <plugin>
    org.contikios.cooja.plugins.ScriptRunner
    <plugin_config>
      <script>{script}</script>
      <active>true</active>
    </plugin_config>
    <bounds x="1" y="400" height="400" width="600" />
  </plugin>
</simconf>
"""
    with open(a.output, "w") as f:
        f.write(csc)
    print(f"wrote {a.output}")


if __name__ == "__main__":
    main()
