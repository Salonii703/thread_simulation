Thread Mesh Network Throughput Simulation
ns-3 (v3.38) | IEEE 802.15.4 | 6LoWPAN | IPv6 | UDP

Overview
This simulation models a Thread-like IoT mesh network using ns-3. It measures network performance (throughput, PDR, delay) as end devices send UDP traffic to a central border router through IEEE 802.15.4 radio links with 6LoWPAN IPv6 compression.

Network Architecture
EndDevice1 ──┐
EndDevice2 ──┤                        ┌──────────────┐
EndDevice3 ──┼──→ Router(s) ──────→  │ BorderRouter │ ← UDP Sink
   ...       ┤    (forward)           │  (receiver)  │
EndDeviceN ──┘                        └──────────────┘

Protocol Stack:
┌───────────────────────┐
│   UDP Application     │  ← Traffic source/sink
├───────────────────────┤
│       IPv6            │  ← Network layer
├───────────────────────┤
│      6LoWPAN          │  ← Header compression
├───────────────────────┤
│  IEEE 802.15.4 MAC    │  ← 250 kbps, 2.4 GHz
├───────────────────────┤
│  IEEE 802.15.4 PHY    │
└───────────────────────┘


File Structure
ns-3.38/
├── scratch/
│   └── throughput.cc        ← Main simulation file
├── run_multiple.sh           ← Script to run multiple experiments
├── results.csv               ← Auto-generated results (appended)
├── results_table.txt         ← Auto-generated table (appended)
└── graphs_TIMESTAMP.png      ← Auto-generated graphs (per run)

Simulation Parameters
Parameter           Default              Description
simTime             60.0s                Total simulation duration
nEndDevices         4                    Number of IoT sensor nodes
nRouters            1                    Number of Thread Router nodes
packetSize          80 bytes             UDP payload size (CoAP-like)
distance            20.0 m               Spacing between nodes in grid


Fixed Parameters (inside code)
Parameter                   Value
Data Rate per device        10 kbps
Channel                     IEEE 802.15.4, 2.4 GHz
Max Channel Rate            250 kbps
PAN ID                      0x0001
Packet Interval             64 ms (80B @ 10kbps)
Sink Port                   9 (UDP)
IPv6 Subnet                 2001:db8::/64
Node Layout                 Grid 

How to Build
# Navigate to ns-3 root
cd ~/ns-allinone-3.38/ns-3.38

# Configure (first time only)
./ns3 configure --enable-examples --enable-tests

# Build the simulation
./ns3 build scratch/throughput

How to Run
Single Run (Custom Parameters)
# Default parameters
./ns3 run scratch/throughput

# Custom parameters
./ns3 run "scratch/throughput \
    --nEndDevices=50 \
    --nRouters=1 \
    --packetSize=80 \
    --distance=20 \
    --simTime=60"
Multiple Runs with Auto Table + Graphs
# Run all experiments automatically
./run_multiple.sh
This runs simulations with varying end devices (30, 55, 60, 70, 80, 90, 100) and saves all results.

Output
Terminal Output (Single Run)
Total nodes: 6
Distance   : 20 m
Border Router IPv6: 2001:db8::1
Running simulation for 60 seconds...

========== THROUGHPUT RESULTS ==========
Total Rx Packets     : 1807
Total Rx Bytes       : 144560 bytes
Aggregate Throughput : 19.60 kbps

========== PER FLOW RESULTS ==========
Flow 1  2001:db8::3 -> 2001:db8::1
  Tx Packets  : 906
  Rx Packets  : 903
  Throughput  : 15.96 kbps
  PDR         : 99.67 %
  Avg Delay   : 16 ms
Table Output (Multiple Runs)
=============================================================================
           THREAD MESH NETWORK - SIMULATION RESULTS
=============================================================================
+-------+-----------+-----------+------------+------------+------------+--------------+-------------+----------+
|  Run  |    End    |  Routers  |  Distance  |     Tx     |     Rx     |  Throughput  |  Avg Delay  |   PDR    |
|       |  Devices  |           |    (m)     |  Packets   |  Packets   |   (kbps)     |    (ms)     |   (%)    |
+-------+-----------+-----------+------------+------------+------------+--------------+-------------+----------+
|   1   |    30     |     1     |     20     |   27180    |    2284    |   24.7756    |   105.77    |   9.18   |
+-------+-----------+-----------+------------+------------+------------+--------------+-------------+----------+
Files Generated
results.csv  -->  Raw data, all runs    --> Append
results_table.txt --> Formatted table, all runs --> Append
graphs_TIMESTAMP.png  --> 4 performance graphs --> New file
throughput-results.xml --> FlowMonitor XML for post-processing --> Overwrite

Performance Metrics Explained
# Aggregate Throughput
 Throughput (kbps) = (Total Rx Bytes × 8) / (Effective Time × 1000)
 Effective Time    = simTime - 1.0 seconds  (excludes ramp-up)
# Per-Flow Throughput
Flow Throughput = (rxBytes × 8) / (lastRxTime - firstTxTime) / 1000
# PDR (Packet Delivery Ratio)
PDR (%) = (Rx Packets / Tx Packets) × 100
# Average Delay
Avg Delay = Total Delay Sum / Rx Packets  (in milliseconds)

# Packet Sending Interval
Each end device sends one packet every:
Interval = Packet Size (bits) / Data Rate
         = (80 × 8) / 10000
         = 0.064 seconds = 64 ms
All devices start simultaneously at t = 1.0s and stop at t = 59.0s.


Grid Layout
Nodes are placed in a grid with spacing = distance parameter:
Node6 ── Node7 ── Node8
  |                 |
Node3 ── Node4 ── Node5
  |                 |
Node0 ── Node1 ── Node2
(BorderRouter)

Grid width = ceil(sqrt(total_nodes))
Safe Distance Formula
To ensure all nodes are within 802.15.4 radio range (~100m):
Safe Distance = 100m / Grid Width

Example for 100 nodes:
  Grid Width    = ceil(sqrt(102)) = 11
  Safe Distance = 100 / 11 = 9m maximum

Key Observations
# Effect of End Devices on Throughput
Few devices   → Channel underloaded  → Throughput rises
Optimal point → Channel saturated    → Peak throughput
Many devices  → Collisions dominate  → Throughput drops
# Effect of Routers on Throughput
Dense network (short distance):
More routers → More control overhead → Throughput DROPS

# Sparse network (long distance):
More routers → Better coverage      → Throughput RISES
# Recommended Configuration
DistanceRecommended Routers 10 – 30 m --> 1 router
30 – 60 m --> 2 – 3 routers
60 – 100 m  --> 4+ routers

# Troubleshooting
Problem                                  Cause                                           Fix
RxPackets = 0                     Nodes out of 802.15.4 range (~100m)             Reduce distance parameter
Throughput = 0                    Build messages captured instead of output           Use 2>&1 in script
All zeros in CSV                 2>/dev/null hiding NS_LOG output                 Change to 2>&1
Low PDR (< 10%)                 Too many devices for 1 router                       Add more routers or reduce device count
Build error: AssociateToPan      Not available in ns-3.38                             Use manual SetPanId + SetShortAddress

Simulation Timeline
t = 0.0s  → UDP Sink starts listening on BorderRouter
t = 1.0s  → ALL end devices start sending simultaneously
t = 1~59s → Packets flow through mesh to BorderRouter
t = 59.0s → All sources stop (simTime - 1.0)
t = 59~60s→ Last in-flight packets arrive
t = 60.0s → Simulation ends, results printed

Module Dependencies
cpp#include "ns3/core-module.h"        // Simulator, Time, CommandLine
#include "ns3/network-module.h"     // Node, Packet, NetDevice
#include "ns3/internet-module.h"    // IPv6, InternetStack
#include "ns3/sixlowpan-module.h"   // 6LoWPAN compression
#include "ns3/lr-wpan-module.h"     // IEEE 802.15.4 PHY/MAC
#include "ns3/applications-module.h"// OnOff, PacketSink
#include "ns3/mobility-module.h"    // Node positioning
#include "ns3/flow-monitor-module.h"// Per-flow statistics