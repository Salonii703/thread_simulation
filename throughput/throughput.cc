#include "ns3/core-module.h" //Includes core ns-3 features like Simulator, Time, CommandLine, NS_LOG. Every ns-3 program needs this.
#include "ns3/network-module.h" //Provides Node, NodeContainer, NetDevice, NetDeviceContainer, Packet. Needed to create network nodes and devices.
#include "ns3/internet-module.h" //Provides InternetStackHelper, Ipv6AddressHelper, Ipv6InterfaceContainer. Needed to install IPv6 protocol stack on nodes.
#include "ns3/sixlowpan-module.h" //Provides SixLowPanHelper. Needed to compress IPv6 packets so they fit inside small IEEE 802.15.4 frames (max 127 bytes).
#include "ns3/lr-wpan-module.h" //Provides LrWpanHelper, LrWpanNetDevice. This is the IEEE 802.15.4 PHY/MAC layer — the actual radio used in Thread networks.
#include "ns3/applications-module.h" //Provides OnOffHelper, PacketSinkHelper, ApplicationContainer. Needed to generate and receive UDP traffic.
#include "ns3/mobility-module.h" //Provides MobilityHelper, GridPositionAllocator. Needed to set physical positions of nodes in the simulation area.
#include "ns3/flow-monitor-module.h" //Provides FlowMonitorHelper, FlowMonitor, Ipv6FlowClassifier. Needed to automatically track per-flow statistics like throughput, delay, PDR.
#include <vector> 
#include <string>
#include <sstream>
#include <iomanip>

using namespace ns3; //Allows using ns-3 classes directly without writing ns3:: prefix every time.


NS_LOG_COMPONENT_DEFINE("ThreadThroughput"); //Allows enabling debug logs for this file specifically using environment variables.

uint32_t totalRxBytes   = 0;  //Global variables to count total bytes and packets received at the border router sink
uint32_t totalRxPackets = 0;

void ReceivePacket(Ptr<const Packet> packet, const Address& addr) //This function is called automatically every time a packet is received at the UDP sink. These values are used later to calculate aggregate throughput.
{
    totalRxBytes += packet->GetSize(); //packet->GetSize() returns the size of received packet in bytes.
    totalRxPackets++;
}

int main(int argc, char* argv[])
{
    uint32_t nEndDevices = 4;
    double   simTime     = 60.0; //in seconds
    uint32_t packetSize  = 80;
    uint32_t nRouters = 1;
    double   distance    = 20.0;

    CommandLine cmd; //Allows changing parameters from command line without recompiling. For example ./ns3 run "scratch/throughput --simTime=120" overrides default values.
    cmd.AddValue("simTime",     "Simulation time",       simTime);
    cmd.AddValue("nEndDevices", "Number of end devices", nEndDevices);
    cmd.AddValue("packetSize",  "UDP payload size",      packetSize);
    cmd.AddValue("nRouters", "Number of routers", nRouters);
    cmd.AddValue("distance",    "Distance between nodes", distance);
    cmd.Parse(argc, argv); //argc = arg count (how many arguments) argv = arg values (array of argument strings)

    // ── Create Nodes ──────────────────────────────────────────
    NodeContainer borderRouter, routers, endDevices, allNodes;
    borderRouter.Create(1); //gateway to external network
    routers.Create(nRouters);
    endDevices.Create(nEndDevices);

    allNodes.Add(borderRouter);
    allNodes.Add(routers); //Combines all nodes into one container so we can install modules on all of them together in one call.
    allNodes.Add(endDevices);

    NS_LOG_UNCOND("Total nodes: " << allNodes.GetN()); //Prints total node count to terminal
    NS_LOG_UNCOND("Distance   : " << distance << " m"); 
    // ── Mobility : 3x3 Grid, 20m spacing ─────────────────────
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");//Tells ns-3 that nodes do not move during simulation. Thread IoT devices are typically fixed (smart home, building automation).
    mobility.SetPositionAllocator(
        "ns3::GridPositionAllocator",
        "MinX",       DoubleValue(0.0), // start X coordinate
        "MinY",       DoubleValue(0.0),  // start Y coordinate
        "DeltaX",     DoubleValue(distance), // horizontal spacing
        "DeltaY",     DoubleValue(distance), // vertical spacing
        "GridWidth",  UintegerValue(3), // nodes per row
        "LayoutType", StringValue("RowFirst"));
    mobility.Install(allNodes);

    // ── IEEE 802.15.4 (lr-wpan) ───────────────────────────────
    LrWpanHelper lrWpanHelper;
    NetDeviceContainer lrwpanDevices = lrWpanHelper.Install(allNodes); //Installs IEEE 802.15.4 radio (PHY + MAC) on every node. This is the actual wireless radio that Thread uses. Operates at 250 kbps on 2.4 GHz.

    // Set PAN ID and short addresses using string format
    // std::vector<std::string> shortAddrs = {
    //     "00:01","00:02","00:03","00:04","00:05", //Defines unique 16-bit MAC addresses for each node as strings. Required because Mac16Address constructor only accepts const char*, not integers.
    //     "00:06","00:07","00:08","00:09"
    // };

    for (uint32_t i = 0; i < lrwpanDevices.GetN(); i++)
    {
        Ptr<LrWpanNetDevice> dev =
            DynamicCast<LrWpanNetDevice>(lrwpanDevices.Get(i)); //DynamicCast converts generic NetDevice to LrWpanNetDevice so we can access 802.15.4 specific functions.
        dev->GetMac()->SetPanId(0x0001); //SetPanId(0x0001) puts all nodes in the same PAN (Personal Area Network) — like a WiFi SSID. 
        std::ostringstream addr;
        addr << std::hex << std::setw(2) << std::setfill('0') << ((i + 1)>>8) << ":" << std::setw(2) << std::setfill('0') << ((i + 1) & 0xff);
        dev->GetMac()->SetShortAddress( //SetShortAddress gives each node a unique MAC address.
            Mac16Address(addr.str().c_str())); //This assigns a **16-bit MAC address** to each wireless device
    }

    // ── 6LoWPAN ───────────────────────────────────────────────
    SixLowPanHelper sixlowpan;
    NetDeviceContainer sixDevices = sixlowpan.Install(lrwpanDevices); // 6LoWPAN compresses IPv6 headers from 40 bytes down to 2–3 bytes so they fit in 802.15.4's 127-byte frame. This is essential — without it IPv6 packets cannot be sent over 802.15.4.

    // ── IPv6 Stack ────────────────────────────────────────────
    InternetStackHelper internetv6; //Installs full IPv6 protocol stack (IP, ICMP, routing) on all nodes. This enables IP-level addressing and routing.
    internetv6.Install(allNodes);

    Ipv6AddressHelper ipv6;
    ipv6.SetBase(Ipv6Address("2001:db8::"), Ipv6Prefix(64)); //Assigns IPv6 addresses from the 2001:db8::/64 subnet to all nodes. 2001:db8:: is a documentation prefix (like 192.168.x.x in IPv4). Each node gets a unique address like 2001:db8::1, 2001:db8::2, etc.
    Ipv6InterfaceContainer interfaces = ipv6.Assign(sixDevices);
    Ipv6Address routerAddr = interfaces.GetAddress(1, 1);
    Ipv6Address borderAddr = interfaces.GetAddress(0, 1);
    interfaces.SetForwarding(0, true); //SetForwarding(0, true) enables IP forwarding on node 0 (border router) so it can route packets between nodes. true  = YES enable forwarding
    //interfaces.SetDefaultRouteInAllNodes(0); //tells all other nodes to send their packets to node 0 as the default gateway — just like a home router. 
    // ── Routing Setup ─────────────────────────────
    for (uint32_t i = 0; i < allNodes.GetN(); i++)
    {
    interfaces.SetForwarding(i, true);
    }
    Ipv6StaticRoutingHelper ipv6RoutingHelper;
    // Configure routing for each end device
    for (uint32_t i = 0; i < nEndDevices; i++)
{
    Ptr<Ipv6StaticRouting> routing =
        ipv6RoutingHelper.GetStaticRouting(
            endDevices.Get(i)->GetObject<Ipv6>());

    routing->SetDefaultRoute(routerAddr, 1);
}

// Routers → border router
for (uint32_t i = 0; i < nRouters; i++)
{
    Ptr<Ipv6StaticRouting> routing =
        ipv6RoutingHelper.GetStaticRouting(
            routers.Get(i)->GetObject<Ipv6>());

    routing->SetDefaultRoute(borderAddr, 1);
}
// for (uint32_t i = 0; i < nEndDevices; i++)
// {
//     Ptr<Node> node = endDevices.Get(i);

    // Ptr<Ipv6StaticRouting> routing =
    //     ipv6RoutingHelper.GetStaticRouting(
    //         node->GetObject<Ipv6>());

    // // Send traffic to router (node 1 assumed router)
    // routing->SetDefaultRoute(
    //     interfaces.GetAddress(1, 1), 1);
//}

// Configure router to forward to border router
// for (uint32_t i = 0; i < nRouters; i++)
// {
//     Ptr<Node> router = routers.Get(i);

//     Ptr<Ipv6StaticRouting> routing =
//         ipv6RoutingHelper.GetStaticRouting(
//             router->GetObject<Ipv6>());

//     routing->SetDefaultRoute(
//         interfaces.GetAddress(0, 1), 1);
// }

    // Example: configure routing for border router
//     Ptr<Ipv6StaticRouting> routing =
//     ipv6RoutingHelper.GetStaticRouting(
//         borderRouter.Get(0)->GetObject<Ipv6>());

// routing->SetDefaultRoute(
//     interfaces.GetAddress(0,1), 1);
    NS_LOG_UNCOND("Border Router IPv6: " << interfaces.GetAddress(0, 1)); //Prints the border router's IPv6 address so we know where to send traffic.

    // ── UDP Sink on Border Router ─────────────────────────────
    uint16_t sinkPort = 9; //Port 9 is the standard discard port, commonly used in ns-3 simulations.
    PacketSinkHelper sinkHelper(
        "ns3::UdpSocketFactory",
        Inet6SocketAddress(Ipv6Address::GetAny(), sinkPort)); //Ipv6Address::GetAny() means listen on all interfaces. 

    ApplicationContainer sinkApp = //Installs the UDP sink on the border router. Starts immediately at t=0 and runs for entire simulation.
        sinkHelper.Install(borderRouter.Get(0));
    sinkApp.Start(Seconds(0.0)); 
    sinkApp.Stop(Seconds(simTime));

    Ptr<PacketSink> sink = //Connects our ReceivePacket callback to the sink's receive trace. Every time a packet arrives, ReceivePacket is automatically called to update our counters.
        DynamicCast<PacketSink>(sinkApp.Get(0));
    sink->TraceConnectWithoutContext(
        "Rx", MakeCallback(&ReceivePacket));

    // ── UDP Sources on End Devices ────────────────────────────
    Ipv6Address sinkAddr = interfaces.GetAddress(0, 1); //Gets the border router's IPv6 address as the destination for all traffic. interfaces = container storing all IPv6 addresses

    for (uint32_t i = 0; i < nEndDevices; i++) //Creates a UDP sender for each end device. OnOffHelper generates traffic in ON/OFF bursts. Here it will be always ON.
    {
        OnOffHelper source(
            "ns3::UdpSocketFactory",
            Inet6SocketAddress(sinkAddr, sinkPort));

        source.SetConstantRate(DataRate("10kb/s"), packetSize); //Each end device sends at 10 kbps with 80-byte packets. Total offered load = 4 × 10 = 40 kbps, well within 802.15.4's 250 kbps limit.
        source.SetAttribute("OnTime", //Sets ON time to constant 1 and OFF time to constant 0. This means the source is always ON — continuously sending traffic for the entire simulation.
            StringValue("ns3::ConstantRandomVariable[Constant=1]"));
        source.SetAttribute("OffTime",
            StringValue("ns3::ConstantRandomVariable[Constant=0]"));

        ApplicationContainer srcApp =
            source.Install(endDevices.Get(i));
        //srcApp.Start(Seconds(1.0 + i * 0.1)); //Each device starts slightly after the previous one (1.0s, 1.1s, 1.2s, 1.3s). This staggers the start times to avoid all devices transmitting simultaneously and causing collisions. Stops at 59s leaving 1s cooldown.
            srcApp.Start(Seconds(1.0)); //sending the data at same time 
            srcApp.Stop(Seconds(simTime - 1.0)); //The 1 second gap is given for the last packets to complete their journey before simulation shuts down.
    }

    // ── FlowMonitor ───────────────────────────────────────────
    FlowMonitorHelper flowMonHelper; //Installs FlowMonitor on every node. It automatically intercepts all packets and records per-flow statistics — no manual coding needed.
    Ptr<FlowMonitor> flowMonitor = flowMonHelper.InstallAll();

    // ── Run ───────────────────────────────────────────────────
    NS_LOG_UNCOND("Running simulation for " << simTime << " seconds...");
    Simulator::Stop(Seconds(simTime));
    Simulator::Run();

    // ── Aggregate Throughput ──────────────────────────────────
    double effectiveTime  = simTime - 1.0;
    double throughputKbps =
        (totalRxBytes * 8.0) / (effectiveTime * 1000.0);

    NS_LOG_UNCOND("\n========== THROUGHPUT RESULTS ==========");
    NS_LOG_UNCOND("Total Rx Packets     : " << totalRxPackets);
    NS_LOG_UNCOND("Total Rx Bytes       : " << totalRxBytes << " bytes");
    NS_LOG_UNCOND("Aggregate Throughput : " << throughputKbps << " kbps");

    // ── Per-Flow Results ──────────────────────────────────────
    flowMonitor->CheckForLostPackets(); //Tells FlowMonitor to finalize its stats and mark any packets still in transit as lost.
    Ptr<Ipv6FlowClassifier> classifier = //Gets the IPv6 flow classifier which maps flow IDs to 5-tuples (source IP, dest IP, source port, dest port, protocol).
        DynamicCast<Ipv6FlowClassifier>( //dynamic cast Safely converts parent type → child type
            flowMonHelper.GetClassifier6()); //GetClassifier gives generuc view but Ipv6FlowClassifier stores child , so DynamicCast convert this generic into specific

    FlowMonitor::FlowStatsContainer stats = //For each flow calculates throughput, PDR (packet delivery ratio), and average end-to-end delay.
        flowMonitor->GetFlowStats();

    NS_LOG_UNCOND("\n========== PER FLOW RESULTS ==========");
    for (auto& flow : stats) //For each flow calculates throughput, PDR (packet delivery ratio), and average end-to-end delay.
    {
        Ipv6FlowClassifier::FiveTuple t =
            classifier->FindFlow(flow.first);

        double duration =
            flow.second.timeLastRxPacket.GetSeconds() -
            flow.second.timeFirstTxPacket.GetSeconds();

        double flowTput = (duration > 0)
            ? (flow.second.rxBytes * 8.0 / duration / 1000.0)
            : 0.0;

        double pdr = (flow.second.txPackets > 0)
            ? ((double)flow.second.rxPackets /
               (double)flow.second.txPackets * 100.0)
            : 0.0;

        double avgDelay = (flow.second.rxPackets > 0)
            ? (flow.second.delaySum.GetMilliSeconds() /
               flow.second.rxPackets)
            : 0.0;

        NS_LOG_UNCOND("Flow " << flow.first
            << "  " << t.sourceAddress
            << " -> " << t.destinationAddress);
        NS_LOG_UNCOND("  Tx Packets  : " << flow.second.txPackets);
        NS_LOG_UNCOND("  Rx Packets  : " << flow.second.rxPackets);
        NS_LOG_UNCOND("  Throughput  : " << flowTput  << " kbps");
        NS_LOG_UNCOND("  PDR         : " << pdr       << " %");
        NS_LOG_UNCOND("  Avg Delay   : " << avgDelay  << " ms");
    }

    flowMonitor->SerializeToXmlFile(
        "throughput-results.xml", true, true);
    NS_LOG_UNCOND("\nResults saved to throughput-results.xml");

    Simulator::Destroy();
    return 0;
}



//Simulator::Destroy();
// ```
// Cleans up all simulation objects and frees memory.

// ---

// ## Complete Work Flow
// ```
// START
//   │
//   ▼
// 1. PARSE COMMAND LINE ARGUMENTS
//    (simTime, nEndDevices, packetSize)
//   │
//   ▼
// 2. CREATE NODES
//    [BorderRouter(1)] + [Routers(4)] + [EndDevices(4)] = 9 nodes
//   │
//   ▼
// 3. SET NODE POSITIONS
//    Place all 9 nodes in 3×3 grid, 20m apart (fixed, no movement)
//   │
//   ▼
// 4. INSTALL IEEE 802.15.4 RADIO (lr-wpan)
//    Each node gets a wireless radio
//    Assign PAN ID = 0x0001 (same network)
//    Assign unique MAC addresses (00:01 to 00:09)
//   │
//   ▼
// 5. INSTALL 6LoWPAN
//    Sits on top of 802.15.4
//    Compresses IPv6 headers to fit 127-byte 802.15.4 frames
//   │
//   ▼
// 6. INSTALL IPv6 STACK
//    Each node gets IPv6 address (2001:db8::1 to 2001:db8::9)
//    BorderRouter set as default gateway for all nodes
//   │
//   ▼
// 7. INSTALL UDP SINK on BorderRouter
//    Listens on port 9
//    Callback connected → counts every received packet
//   │
//   ▼
// 8. INSTALL UDP SOURCES on EndDevices
//    Each sends 10 kbps UDP to BorderRouter
//    Staggered start: t=1.0, 1.1, 1.2, 1.3 seconds
//    Always ON for entire simulation
//   │
//   ▼
// 9. INSTALL FLOWMONITOR on all nodes
//    Automatically tracks all packet flows
//   │
//   ▼
// 10. RUN SIMULATION (0 → 60 seconds)
//     ┌─────────────────────────────────┐
//     │ t=0s  : Sink starts listening   │
//     │ t=1.0s: EndDevice 0 starts TX   │
//     │ t=1.1s: EndDevice 1 starts TX   │
//     │ t=1.2s: EndDevice 2 starts TX   │
//     │ t=1.3s: EndDevice 3 starts TX   │
//     │ t=1~59s: Packets flow through   │
//     │          802.15.4 → 6LoWPAN     │
//     │          → IPv6 → UDP → Sink    │
//     │ t=59s : Sources stop TX         │
//     │ t=60s : Simulation ends         │
//     └─────────────────────────────────┘
//   │
//   ▼
// 11. CALCULATE AGGREGATE THROUGHPUT
//     totalRxBytes × 8 / (59s × 1000)  →  kbps
//   │
//   ▼
// 12. CALCULATE PER-FLOW STATS (FlowMonitor)
//     For each of 4 flows:
//     → Throughput (kbps)
//     → PDR (%)
//     → Avg Delay (ms)
//   │
//  
// 13. PRINT RESULTS to terminal
// 14. SAVE XML file (throughput-results.xml)
// 15. DESTROY simulator → END
