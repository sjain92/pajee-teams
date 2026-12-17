(() => {
    const hosts = ["teams.cloud.microsoft", "teams.microsoft.com", "teams.live.com"];
    if (location.protocol !== "https:" || !hosts.includes(location.hostname) ||
        !window.RTCPeerConnection || window.__pajeeCallStats) return;
    const peers = new Set();
    const Original = window.RTCPeerConnection;
    window.RTCPeerConnection = new Proxy(Original, {
        construct(target, args, newTarget) {
            const pc = Reflect.construct(target, args, newTarget);
            for (const ref of peers) if (!ref.deref()) peers.delete(ref);
            peers.add(new WeakRef(pc));
            return pc;
        }
    });
    let snapshot = [];
    let generation = 0;
    Object.defineProperty(window, "__pajeeCallStats", {value: {
        refresh() {
            const current = ++generation;
            snapshot = [];
            for (const ref of peers) {
                const pc = ref.deref();
                if (!pc || pc.connectionState === "closed") { peers.delete(ref); continue; }
                pc.getStats().then(report => {
                    if (generation !== current) return;
                    const row = {state: pc.connectionState, packetsIn: 0, packetsLost: 0,
                        bytesOut: 0, jitterMs: null, rttMs: null, availableKbps: null};
                    for (const stat of report.values()) {
                        if (stat.type === "inbound-rtp") {
                            row.packetsIn += stat.packetsReceived || 0;
                            row.packetsLost += stat.packetsLost || 0;
                            if (Number.isFinite(stat.jitter))
                                row.jitterMs = Math.max(row.jitterMs || 0, Math.round(1000 * stat.jitter));
                        }
                        if (stat.type === "outbound-rtp") row.bytesOut += stat.bytesSent || 0;
                        if (stat.type === "candidate-pair" && stat.nominated && stat.state === "succeeded") {
                            if (Number.isFinite(stat.currentRoundTripTime))
                                row.rttMs = Math.round(stat.currentRoundTripTime * 1000);
                            if (Number.isFinite(stat.availableOutgoingBitrate))
                                row.availableKbps = Math.round(stat.availableOutgoingBitrate / 1000);
                        }
                    }
                    snapshot.push(row);
                }).catch(() => {});
            }
        },
        read() { return snapshot; }
    }});
})();
