#!/bin/bash

CSV_FILE="results.csv"
cd ~/ns-allinone-3.38/ns-3.38

# ── Write CSV header only if file does not exist ──────
if [ ! -f "$CSV_FILE" ]; then
    echo "Run,EndDevices,Routers,Distance_m,TxPackets,RxPackets,Throughput_kbps,AvgDelay_ms,PDR_%" \
        > $CSV_FILE
fi

# ── Add timestamp separator in CSV ───────────────────
echo "# ---- NEW RUN : $(date) ----" >> $CSV_FILE

RUN=1

run_sim() {
    local devices=$1
    local pkt=$2
    local distance=$3
    local nrouters=$4

    echo "Running: devices=$devices routers=$nrouters distance=${distance}m ..."

    # Run simulation
    OUTPUT=$(./ns3 run \
        "scratch/throughput \
        --nEndDevices=$devices \
        --nRouters=$nrouters \
        --packetSize=$pkt \
        --distance=$distance" 2>&1)

    # Extract Aggregate Throughput
    TPUT=$(echo "$OUTPUT" | \
        grep "Aggregate Throughput" | \
        grep -oP '\d+\.?\d*' | \
        head -1)

    # Extract PDR average across all flows
    PDR=$(echo "$OUTPUT" | \
        grep "  PDR" | \
        grep -oP '\d+\.?\d*' | \
        awk 'BEGIN{sum=0;count=0}
             {sum+=$1;count++}
             END{if(count>0) printf "%.2f",sum/count;
                 else print "0"}')

    # Extract Avg Delay average across all flows
    DELAY=$(echo "$OUTPUT" | \
        grep "  Avg Delay" | \
        grep -oP '\d+\.?\d*' | \
        awk 'BEGIN{sum=0;count=0}
             {sum+=$1;count++}
             END{if(count>0) printf "%.2f",sum/count;
                 else print "0"}')

    # Extract Total Rx Packets
    RXPKT=$(echo "$OUTPUT" | \
        grep "Total Rx Packets" | \
        grep -oP '\d+' | \
        head -1)

    # Extract Total Tx Packets (sum of all flows)
    TXPKT=$(echo "$OUTPUT" | \
        grep "  Tx Packets" | \
        grep -oP '\d+' | \
        awk '{sum+=$1} END{print sum}')

    # Handle empty values
    [ -z "$TPUT" ]  && TPUT="0"
    [ -z "$PDR" ]   && PDR="0"
    [ -z "$DELAY" ] && DELAY="0"
    [ -z "$RXPKT" ] && RXPKT="0"
    [ -z "$TXPKT" ] && TXPKT="0"

    # Append to CSV
    echo "$RUN,$devices,$nrouters,$distance,$TXPKT,$RXPKT,$TPUT,$DELAY,$PDR" \
        >> $CSV_FILE

    
}

echo "========================================"
echo "     STARTING SIMULATION RUNS           "
echo "========================================"
echo ""

# ── Vary end devices ──────────────────────────────────
run_sim 500  80 30 8  // end devices, packet size , distance, routers
RUN=$((RUN + 1))
run_sim 600  80 30 8
RUN=$((RUN + 1))
run_sim 700  80 30 8
RUN=$((RUN + 1))
run_sim 750  80 30 8
RUN=$((RUN + 1))
run_sim 800 80 30 8
RUN=$((RUN + 1))
run_sim 900  80 30 8
RUN=$((RUN + 1))
run_sim 1000 80 30 8
RUN=$((RUN + 1))

echo ""
echo "========================================"
echo "      ALL RUNS COMPLETE!                "
echo "========================================"
echo ""

# ════════════════════════════════════════════
# PRINT TABLE USING PYTHON
# ════════════════════════════════════════════
python3 << 'PYEOF'

import csv
from datetime import datetime

# ── Read CSV skipping comments ────────────────────────
rows = []
all_batches = []
current_batch = []

with open('results.csv', 'r') as f:
    for line in f:
        line = line.strip()
        if line == '':             continue
        if line.startswith('Run'): continue

        # New timestamp = new batch starts
        if line.startswith('#'):
            if current_batch:
                all_batches.append(current_batch)
            current_batch = []
            continue

        parts = line.split(',')
        if len(parts) == 9:
            current_batch.append(parts)

# Add last batch
if current_batch:
    all_batches.append(current_batch)

# Use ONLY the latest batch
rows = all_batches[-1] if all_batches else []
# ── Column definitions ────────────────────────────────
headers = [
    "Run",
    "End\nDevices",
    "Routers",
    "Distance\n(m)",
    "Tx\nPackets",
    "Rx\nPackets",
    "Throughput\n(kbps)",
    "Avg Delay\n(ms)",
    "PDR\n(%)"
]

# ── Column widths ─────────────────────────────────────
widths = [5, 9, 9, 10, 10, 10, 12, 11, 8]

# ── Helper functions ──────────────────────────────────
def make_separator():
    return "+" + "+".join("-" * (w + 2) for w in widths) + "+"

def make_row(values):
    row = "|"
    for i, val in enumerate(values):
        row += " " + str(val).center(widths[i]) + " |"
    return row

def make_header_row(headers):
    # Split headers by \n for two line headers
    line1 = []
    line2 = []
    for h in headers:
        parts = h.split('\n')
        line1.append(parts[0])
        line2.append(parts[1] if len(parts) > 1 else "")
    return make_row(line1), make_row(line2)

sep = make_separator()
h1, h2 = make_header_row(headers)

# ── Print title ───────────────────────────────────────
title = "THREAD MESH NETWORK - SIMULATION RESULTS"
total_width = sum(widths) + len(widths) * 3 + 1
print("")
print("=" * total_width)
print(title.center(total_width))
print("Generated: " + datetime.now().strftime(
    "%Y-%m-%d %H:%M:%S").center(total_width))
print("=" * total_width)
print("")

# ── Print table ───────────────────────────────────────
print(sep)
print(h1)
print(h2)
print(sep)

for r in rows:
    print(make_row(r))
    print(sep)

# ── Print summary stats ───────────────────────────────
print("")
print("SUMMARY:")
print("-" * total_width)

# Max throughput
max_tput = max(rows, key=lambda x: float(x[6]))
min_tput = min(rows, key=lambda x: float(x[6]))
max_pdr  = max(rows, key=lambda x: float(x[8]))
min_pdr  = min(rows, key=lambda x: float(x[8]))

print(f"  Highest Throughput : {max_tput[6]} kbps "
      f"(EndDevices={max_tput[1]})")
print(f"  Lowest  Throughput : {min_tput[6]} kbps "
      f"(EndDevices={min_tput[1]})")
print(f"  Highest PDR        : {max_pdr[8]}%  "
      f"(EndDevices={max_pdr[1]})")
print(f"  Lowest  PDR        : {min_pdr[8]}%  "
      f"(EndDevices={min_pdr[1]})")
print("-" * total_width)

# ── Save table to file ────────────────────────────────
with open('results_table.txt', 'a') as f:
    f.write("=" * total_width + "\n")
    f.write(title.center(total_width) + "\n")
    f.write(("Generated: " + datetime.now().strftime(
        "%Y-%m-%d %H:%M:%S")).center(total_width) + "\n")
    f.write("=" * total_width + "\n\n")
    f.write(sep + "\n")
    f.write(h1 + "\n")
    f.write(h2 + "\n")
    f.write(sep + "\n")
    for r in rows:
        f.write(make_row(r) + "\n")
        f.write(sep + "\n")
    f.write("\nSUMMARY:\n")
    f.write("-" * total_width + "\n")
    f.write(f"  Highest Throughput : {max_tput[6]} kbps "
            f"(EndDevices={max_tput[1]})\n")
    f.write(f"  Lowest  Throughput : {min_tput[6]} kbps "
            f"(EndDevices={min_tput[1]})\n")
    f.write(f"  Highest PDR        : {max_pdr[8]}%  "
            f"(EndDevices={max_pdr[1]})\n")
    f.write(f"  Lowest  PDR        : {min_pdr[8]}%  "
            f"(EndDevices={min_pdr[1]})\n")
    f.write("-" * total_width + "\n")

print("")
print("Table saved to results_table.txt")
print("")

# ════════════════════════════════════════════
# SAVE GRAPHS
# ════════════════════════════════════════════
import matplotlib.pyplot as plt
import matplotlib.gridspec as gridspec

# Extract data from rows
end_devices  = [int(r[1])   for r in rows]
throughput   = [float(r[6]) for r in rows]
avg_delay    = [float(r[7]) for r in rows]
pdr          = [float(r[8]) for r in rows]
tx_packets   = [int(r[4])   for r in rows]
rx_packets   = [int(r[5])   for r in rows]

# timestamp for filename
timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
graph_file = f"graphs_{timestamp}.png"

# ── Create figure with 4 subplots ─────────────────────
fig = plt.figure(figsize=(16, 12))
fig.suptitle(
    "THREAD MESH NETWORK - SIMULATION RESULTS\n" +
    datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
    fontsize=14,
    fontweight='bold'
)

gs = gridspec.GridSpec(2, 2, figure=fig)
gs.update(hspace=0.4, wspace=0.35)

# ── Graph 1: Throughput vs End Devices ────────────────
ax1 = fig.add_subplot(gs[0, 0])
ax1.plot(end_devices, throughput,
         'bo-', linewidth=2, markersize=8,
         markerfacecolor='cyan')
ax1.fill_between(end_devices, throughput,
                  alpha=0.1, color='blue')
for i, (x, y) in enumerate(zip(end_devices, throughput)):
    ax1.annotate(f'{y:.2f}',
                  xy=(x, y),
                  xytext=(0, 8),
                  textcoords='offset points',
                  ha='center', fontsize=8)
ax1.set_xlabel('Number of End Devices', fontsize=10)
ax1.set_ylabel('Throughput (kbps)', fontsize=10)
ax1.set_title('Throughput vs End Devices', fontsize=11,
               fontweight='bold')
ax1.grid(True, linestyle='--', alpha=0.7)
ax1.set_xticks(end_devices)

# ── Graph 2: PDR vs End Devices ───────────────────────
ax2 = fig.add_subplot(gs[0, 1])
ax2.plot(end_devices, pdr,
         'go-', linewidth=2, markersize=8,
         markerfacecolor='lightgreen')
ax2.fill_between(end_devices, pdr,
                  alpha=0.1, color='green')
for i, (x, y) in enumerate(zip(end_devices, pdr)):
    ax2.annotate(f'{y:.2f}%',
                  xy=(x, y),
                  xytext=(0, 8),
                  textcoords='offset points',
                  ha='center', fontsize=8)
ax2.set_xlabel('Number of End Devices', fontsize=10)
ax2.set_ylabel('PDR (%)', fontsize=10)
ax2.set_title('PDR vs End Devices', fontsize=11,
               fontweight='bold')
ax2.set_ylim([0, max(pdr) + 5])
ax2.grid(True, linestyle='--', alpha=0.7)
ax2.set_xticks(end_devices)

# ── Graph 3: Avg Delay vs End Devices ────────────────
ax3 = fig.add_subplot(gs[1, 0])
ax3.plot(end_devices, avg_delay,
         'ro-', linewidth=2, markersize=8,
         markerfacecolor='lightsalmon')
ax3.fill_between(end_devices, avg_delay,
                  alpha=0.1, color='red')
for i, (x, y) in enumerate(zip(end_devices, avg_delay)):
    ax3.annotate(f'{y:.1f}ms',
                  xy=(x, y),
                  xytext=(0, 8),
                  textcoords='offset points',
                  ha='center', fontsize=8)
ax3.set_xlabel('Number of End Devices', fontsize=10)
ax3.set_ylabel('Avg Delay (ms)', fontsize=10)
ax3.set_title('Avg Delay vs End Devices', fontsize=11,
               fontweight='bold')
ax3.grid(True, linestyle='--', alpha=0.7)
ax3.set_xticks(end_devices)

# ── Graph 4: Tx vs Rx Packets ─────────────────────────
ax4 = fig.add_subplot(gs[1, 1])
width = 3
x = range(len(end_devices))
bars1 = ax4.bar([i - width/2 for i in x],
                 tx_packets,
                 width=width,
                 label='Tx Packets',
                 color='steelblue',
                 alpha=0.8)
bars2 = ax4.bar([i + width/2 for i in x],
                 rx_packets,
                 width=width,
                 label='Rx Packets',
                 color='orange',
                 alpha=0.8)
ax4.set_xlabel('Number of End Devices', fontsize=10)
ax4.set_ylabel('Packet Count', fontsize=10)
ax4.set_title('Tx vs Rx Packets', fontsize=11,
               fontweight='bold')
ax4.set_xticks(list(x))
ax4.set_xticklabels(end_devices)
ax4.legend()
ax4.grid(True, linestyle='--', alpha=0.7, axis='y')

# ── Save graph ────────────────────────────────────────
plt.savefig(graph_file,
            dpi=150,
            bbox_inches='tight',
            facecolor='white')
plt.close()

print(f"Graph saved to {graph_file}")
print("")


PYEOF
