.pragma library
// What the top bar's status area shows, in each style and at each width.
// The same rules as the design canvas ("Top bar" boards). build() returns
// groups of cells; TopBar.qml draws them.
//
// style: "symbols" (A), "readings" (B), "island" (C), "custom" (per item)
// level: 0 full width, 1 shorter readings, 2 symbols for the less important
//        items, 3 narrow: Bluetooth, updates and the meters move into the » menu

var SIZES = {
    compact:  { h: 30, icon: 16, big: 18, font: 12.5, cap: 22, small: 9.5 },
    standard: { h: 34, icon: 18, big: 20, font: 13,   cap: 26, small: 10 },
    large:    { h: 40, icon: 21, big: 23, font: 14.5, cap: 30, small: 11 }
};

// One hue per kind of status, toned to each theme
var PALETTES = {
    frosted: { sec: "#16A34A", warn: "#D97706", wifi: "#0284C7", sound: "#DB2777", bt: "#4F46E5", bat: "#16A34A", low: "#D97706", crit: "#DC2626", bell: "#E11D48", upd: "#0D9488", cam: "#16A34A", mic: "#EA580C", red: "#DC2626", cpu: "#6366F1", gpu: "#C026D3", mem: "#0EA5E9", swap: "#0D9488", cal: "#E11D48", tint: 0.12, fill: 0.18, sw: 1.9 },
    glass:   { sec: "#4ADE80", warn: "#FBBF24", wifi: "#38BDF8", sound: "#F472B6", bt: "#A5B4FC", bat: "#4ADE80", low: "#FBBF24", crit: "#F87171", bell: "#FB7185", upd: "#2DD4BF", cam: "#4ADE80", mic: "#FB923C", red: "#F87171", cpu: "#A5B4FC", gpu: "#E879F9", mem: "#67E8F9", swap: "#5EEAD4", cal: "#FB7185", tint: 0.18, fill: 0.25, sw: 1.9 },
    gel:     { sec: "#1E9E48", warn: "#E08A00", wifi: "#1E6FE0", sound: "#D02E7E", bt: "#4B3FD6", bat: "#1E9E48", low: "#E08A00", crit: "#D62828", bell: "#E0284F", upd: "#0E9488", cam: "#1E9E48", mic: "#E35B0E", red: "#D62828", cpu: "#4B3FD6", gpu: "#B02CC4", mem: "#1E6FE0", swap: "#0E9488", cal: "#E0284F", tint: 0.14, fill: 0.22, sw: 2.1 },
    unix:    { sec: "#3F6E4C", warn: "#8A6A1E", wifi: "#35607F", sound: "#6E4A7A", bt: "#46508A", bat: "#3F6E4C", low: "#8A6A1E", crit: "#8E3434", bell: "#8A3F4E", upd: "#2F6B62", cam: "#3F6E4C", mic: "#94562A", red: "#8E3434", cpu: "#46508A", gpu: "#7A4A7E", mem: "#35607F", swap: "#2F6B62", cal: "#8A3F4E", tint: 0, fill: 0.25, sw: 1.8 },
    gray:    { sec: "#008000", warn: "#808000", wifi: "#000080", sound: "#800080", bt: "#000080", bat: "#008000", low: "#808000", crit: "#FF0000", bell: "#800000", upd: "#008080", cam: "#008000", mic: "#800000", red: "#FF0000", cpu: "#000080", gpu: "#800080", mem: "#008080", swap: "#008000", cal: "#000080", tint: 0, fill: 0, sw: 2 },
    mono:    { sec: "#000000", warn: "#000000", wifi: "#000000", sound: "#000000", bt: "#000000", bat: "#000000", low: "#000000", crit: "#000000", bell: "#000000", upd: "#000000", cam: "#000000", mic: "#000000", red: "#000000", cpu: "#000000", gpu: "#000000", mem: "#000000", swap: "#000000", cal: "#000000", tint: 0, fill: 0, sw: 1.9 }
};

var STYLE_LETTER = { symbols: "A", readings: "B", island: "C", custom: "X" };

function sizeOf(name) { return SIZES[name] || SIZES.standard; }

// d: { style, size, activity, meters, custom, level, themeStyle, ink, white,
//      net, sound, bat, bt, sec, privacy, act, notes, updates, time, date, day }
function build(d) {
    var z = sizeOf(d.size);
    var P = PALETTES[d.themeStyle] || PALETTES.frosted;
    // Dark versions: the colours made for Glass's dark bar (the classic themes
    // keep their flat drawing); Mono Inverted draws in white
    if (d.night) {
        if (d.themeStyle === "mono") {
            var inv = {};
            for (var key in P) inv[key] = typeof P[key] === "string" ? "#FFFFFF" : P[key];
            P = inv;
        } else {
            // (not "lit": a var of that name would replace the lit() below)
            var dark = {};
            for (var g in PALETTES.glass) dark[g] = PALETTES.glass[g];
            dark.tint = P.tint; dark.fill = P.fill; dark.sw = P.sw;
            P = dark;
        }
    }
    var mono = d.themeStyle === "mono";
    var level = d.level || 0;
    var ink = d.ink, sw = P.sw;
    var style = STYLE_LETTER[d.style] || "C";

    // ---- symbol parts: { d, s, f, w, o, fo, dash } in a 24 × 24 box ----
    function part(path, stroke, extra) {
        var p = { d: path, s: stroke || "transparent", f: "transparent", w: sw, o: 1, fo: 1, dash: false };
        for (var k in (extra || {})) p[k] = extra[k];
        return p;
    }
    function lit(path, c, extra) { return part(path, c, extra); }
    function faint(path, extra) {
        var p = mono ? part(path, ink, { dash: true }) : part(path, ink, { o: 0.28 });
        for (var k in (extra || {})) p[k] = extra[k];
        return p;
    }
    function tinted(path, c) { return part(path, c, mono ? { f: "#FFFFFF" } : (P.fill > 0 ? { f: c, fo: P.fill } : {})); }
    // Ink for a solid capsule: white on dark colours, near-black on light ones (Glass's amber)
    function onHue(hex) {
        var h = String(hex);
        if (h.length !== 7 || h[0] !== "#") return d.white;
        var r = parseInt(h.substr(1, 2), 16) / 255, g = parseInt(h.substr(3, 2), 16) / 255, b = parseInt(h.substr(5, 2), 16) / 255;
        return 0.2126 * r + 0.7152 * g + 0.0722 * b > 0.6 ? "#111827" : d.white;
    }
    function white(parts, ink2) {
        var on = ink2 || d.white;
        return parts.map(function (p) {
            var q = {}; for (var k in p) q[k] = p[k];
            if (q.s !== "transparent") q.s = on;
            if (q.f !== "transparent") { q.f = on; q.fo = 1; }
            q.o = 1; q.dash = false;
            return q;
        });
    }

    var SHIELD = "M12 3l8 3v6c0 4.5-3.4 8.3-8 9-4.6-.7-8-4.5-8-9V6z";
    var checks = d.sec.checks || 0;
    var secC = checks === 0 ? P.sec : P.warn;
    function shield() {
        return [tinted(SHIELD, secC), checks === 0 ? lit("M8.6 12.1l2.4 2.4 4.5-4.7", secC) : lit("M12 7.8v4.6 M12 15.9h.01", secC, { w: sw + 0.5 })];
    }
    var ARCS = ["M8.7 15.6a4.8 4.8 0 0 1 6.6 0", "M5.6 12.4a9.2 9.2 0 0 1 12.8 0", "M2.6 9.2a13.5 13.5 0 0 1 18.8 0"];
    // Block all network (Quick settings) shows as offline, in red
    var blockedAll = d.net.offline === true;
    var online = d.net.up === true && !blockedAll;
    var wired = d.net.type === "wired";
    var signal = online ? (d.net.signal === undefined ? 3 : d.net.signal) : 0;
    function network() {
        if (!online) return [faint(ARCS[2]), faint(ARCS[1]), faint(ARCS[0]), faint("M12 18.6h.01", { w: 3 }), lit("M4 4l16 16", P.red, { w: sw + 0.3 })];
        var out;
        if (wired) out = [tinted("M4 8h16v9H4z", P.wifi), lit("M8 17v-3 M12 17v-3 M16 17v-3 M9 8V5.5h6V8", P.wifi)];
        else {
            out = ARCS.map(function (a, i) { return signal > i ? lit(a, P.wifi) : faint(a); });
            out.push(lit("M12 18.6h.01", P.wifi, { w: 3 }));
        }
        if (d.net.vpn) {
            out.push(part("M15.8 17.2h6.4v5h-6.4z", P.wifi, { f: P.wifi, w: 1.2 }));
            out.push(lit("M17.3 17.2v-1.4a1.7 1.7 0 0 1 3.4 0v1.4", P.wifi, { w: 1.4 }));
        }
        return out;
    }
    var SPK = "M4 9.5h3.5L12 5.6v12.8L7.5 14.5H4z";
    var muted = d.sound.muted === true || d.sound.percent === 0;
    var vol = d.sound.percent || 0;
    function speaker() {
        if (muted) return [tinted(SPK, P.red), lit("M16 9.5l5 5 M21 9.5l-5 5", P.red)];
        return [tinted(SPK, P.sound),
                vol > 0 ? lit("M15.6 9.6a3.5 3.5 0 0 1 0 4.8", P.sound) : faint("M15.6 9.6a3.5 3.5 0 0 1 0 4.8"),
                vol >= 50 ? lit("M18.2 7.1a7.2 7.2 0 0 1 0 9.8", P.sound) : faint("M18.2 7.1a7.2 7.2 0 0 1 0 9.8")];
    }
    var BT = "M7 7.6l10 8.9-5 4.4V3.1l5 4.4-10 8.9";
    var btOn = (d.bt.connected || 0) > 0;
    function bluetooth() { return [btOn ? lit(BT, P.bt) : faint(BT)]; }
    var pct = d.bat.percent || 0;
    var charging = d.bat.charging === true;
    var batC = pct <= 15 && !charging ? P.crit : pct <= 30 && !charging ? P.low : P.bat;
    function battery() {
        var w = Math.max(1, Math.round(12 * pct / 100 * 10) / 10);
        var out = [lit("M5 7.5h12a2 2 0 0 1 2 2v5a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-5a2 2 0 0 1 2-2z", batC, { w: 1.5 }),
                   lit("M21 10.6v2.8", batC, { w: 1.8 }),
                   part("M5 9.5h" + w + "v5H5z", "transparent", { f: batC, w: 0 })];
        if (charging && !d.bat.full) out.push(lit("M11.6 8.3l-2.6 4h3.4l-1.8 3.5", d.white, { w: 1.6 }));
        return out;
    }
    var BELL = "M6 16.4V11a6 6 0 0 1 12 0v5.4l1.8 1.8H4.2z";
    var notes = d.notes || 0;
    function bell() { return notes === 0 ? [faint(BELL), faint("M10 20.4a2 2 0 0 0 4 0")] : [tinted(BELL, P.bell), lit("M10 20.4a2 2 0 0 0 4 0", P.bell)]; }
    var upd = d.updates || 0;
    function updates() { return [tinted("M5 4.5h14a1 1 0 0 1 1 1v13a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1v-13a1 1 0 0 1 1-1z", P.upd), lit("M12 7.5v7.5 M8.6 11.8L12 15.2l3.4-3.4", P.upd)]; }
    function camera(c) { return [part("M3.5 7.5h11v9h-11z", c, { f: c }), part("M14.5 10.8l6-3.3v9l-6-3.3z", c, { f: c })]; }
    function micro(c) { return [part("M12 3.5a3 3 0 0 1 3 3v4.5a3 3 0 0 1-6 0V6.5a3 3 0 0 1 3-3z", c, { f: c }), lit("M6 11a6 6 0 0 0 12 0 M12 17v3.5", c)]; }
    function more() { return [lit("M6.5 7l5 5-5 5 M12.5 7l5 5-5 5", ink)]; }

    // ---- words ----
    var sigWord = ["no signal", "weak signal", "good signal", "strong signal"][signal] || "";
    var netName = d.net.ssid || (wired ? "Wired" : "Wi-Fi");
    var tips = {
        sec: checks === 0 ? "Security: everything checks out" : "Security: " + checks + (checks === 1 ? " thing" : " things") + " to check",
        net: blockedAll ? "All network blocked. Quick settings turns it back on" : !online ? "Network: offline" : (wired ? "Wired network" : "Wi-Fi: " + netName + ", " + sigWord) + (d.net.vpn ? ", through a VPN" : ""),
        sound: muted ? "Sound: muted" : "Sound: " + vol + "%",
        bt: btOn ? "Bluetooth: " + (d.bt.names && d.bt.names.length ? d.bt.names.join(", ") : d.bt.connected + " connected") : "Bluetooth: nothing connected",
        bat: charging ? (d.bat.full ? "Battery: full" : "Battery: " + pct + "%, charging" + (d.bat.left ? ", full in " + d.bat.left : ""))
                      : "Battery: " + pct + "%" + (d.bat.left ? ", about " + d.bat.left + " left" : ""),
        bell: notes > 0 ? notes + " notifications" : "No notifications",
        upd: upd + " updates ready to install"
    };
    var priv = d.privacy.camera === true || d.privacy.mic === true;
    var privC = d.privacy.mic ? P.mic : P.cam;
    var privWho = d.privacy.by || "an app";
    tips.priv = (d.privacy.camera && d.privacy.mic ? "Camera and microphone" : d.privacy.camera ? "Camera" : "Microphone") + " in use by " + privWho;
    // Remote access (Control Panel > Sharing): amber "Remote · 2" while it's on
    // (with how many are connected), red "Screen shared" while someone sees the
    // screen, like the camera. Always in words, in every style.
    var rem = d.remote || {};
    tips.remote = rem.on ? (rem.count > 0 ? "Remote access is on · " + rem.count + " connected" : "Remote access is on") : "";
    tips.shared = rem.shared > 0 ? "Someone is seeing your screen (remote desktop)" : "";
    function remoteGroups() {
        var out = [];
        if (rem.shared > 0)
            out.push(solid(P.red, [cell({ parts: white([lit("M3 4h18v12H3z M8 20h8 M12 16v4", P.red)], onHue(P.red)), text: level < 3 ? "Screen shared" : "",
                                         fg: onHue(P.red), bold: true, action: "screenshared", tip: tips.shared })]));
        if (rem.on)
            out.push(solid(P.warn, [cell({ parts: white([lit("M4 5h16v14H4z M7.5 9.5l3 2.5-3 2.5 M12.5 15h4", P.warn)], onHue(P.warn)),
                                          text: level < 2 ? "Remote" + (rem.count > 0 ? " · " + rem.count : "") : "",
                                          fg: onHue(P.warn), bold: true, action: "sharing", tip: tips.remote })]));
        return out;
    }
    var dateWords = (d.date || "").split(" ");
    var clock = level >= 3 ? d.time : level >= 2 ? (dateWords[0] + " " + d.time) : (d.date + "  " + d.time);

    // ---- cells ----
    function cell(o) {
        var c = { parts: [], size: z.icon, text: "", fg: ink, bold: false, label: "", badge: "", badgeDot: false, badgeColor: P.red,
                  cal: false, day: "", bars: [], graph: null, pad: 3, action: "", tip: "" };
        for (var k in o) c[k] = o[k];
        return c;
    }
    function badge(n, color) { return n > 0 ? { badge: n > 99 ? "99+" : String(n), badgeColor: color, pad: 7 } : {}; }
    function merge(a, b) { var o = {}; for (var k in a) o[k] = a[k]; for (var j in b) o[j] = b[j]; return o; }
    function cal() { return cell({ cal: level < 3, day: String(d.day), text: clock, pad: 5, action: "clock", tip: d.longDate }); }

    // ---- activity meters ----
    var a = d.act || {};
    var meterDefs = [
        { k: "cpu", label: "CPU", v: a.cpu, hist: a.cpuHist, c: P.cpu },
        { k: "gpu", label: "GPU", v: a.gpu, hist: a.gpuHist, c: P.gpu },
        { k: "mem", label: "MEM", v: a.mem, hist: a.memHist, c: P.mem },
        { k: "swap", label: "SWAP", v: a.swap, hist: a.swapHist, c: P.swap },
        // Network: in and out together, against the recent peak; the number is the speed
        { k: "net", label: "NET", v: a.net, hist: a.netHist, c: P.wifi, text: a.netShort, action: "network" }
    ].filter(function (m) {
        return d.meters[m.k] !== false && m.v !== undefined && m.v >= 0 && (level < 2 || m.k === "cpu" || m.k === "mem");
    });
    function hot(m) { return m.k === "net" ? m.c : m.v >= 90 ? P.crit : m.v >= 75 ? P.low : m.c; }
    var actTip = "Processor " + (a.cpu || 0) + "%" + (a.gpu >= 0 ? " · Graphics " + a.gpu + "%" : "")
               + " · Memory " + (a.memText || (a.mem || 0) + "%") + (a.swap >= 0 ? " · Swap " + (a.swapText || a.swap + "%") : "")
               + " (click for Task Manager)";
    var netTip = "Network " + (a.netText || "") + " (click for Network Monitor)";
    var mode = d.activity || "off";
    if (level >= 1 && mode === "graphs") mode = "bars";
    if (level >= 3) mode = "off";
    function actCells() {
        if (mode === "off" || !meterDefs.length || a.cpu === undefined) return [];
        if (mode === "bars")
            return [cell({ bars: meterDefs.map(function (m) { return { v: m.v, c: hot(m) }; }), pad: 4, action: "activity", tip: actTip })];
        if (mode === "graphs")
            return meterDefs.map(function (m) { return cell({ label: m.label, graph: { hist: m.hist || [], c: hot(m) }, pad: 3, action: m.action || "activity", tip: m.k === "net" ? netTip : actTip }); });
        return meterDefs.map(function (m) { return cell({ label: m.label, text: m.text !== undefined ? m.text : m.v + "%", fg: hot(m) === m.c ? ink : hot(m), bold: true, pad: 3, action: m.action || "activity", tip: m.k === "net" ? netTip : actTip }); });
    }

    // ---- groups ----
    function plain(cells) { return { kind: "plain", hue: ink, cells: cells }; }
    function capsule(hue, cells) { return { kind: "tint", hue: hue, cells: cells }; }
    function solid(hue, cells) { return { kind: "solid", hue: hue, cells: cells }; }
    function island(cells) { return { kind: "island", hue: ink, cells: cells }; }

    var hasSound = d.sound.present === true;
    var hasBattery = d.bat.present === true;
    var hasBt = d.bt.present === true;
    var hasBell = d.notesPresent === true;
    var item = {
        sec: { sym: function () { return cell(merge({ parts: shield(), action: "security", tip: tips.sec }, badge(checks, P.warn))); },
               read: function () { return capsule(secC, [cell({ parts: shield(), text: checks === 0 ? "Protected" : checks + " to check", action: "security", tip: tips.sec })]); } },
        upd: { sym: function () { return cell(merge({ parts: updates(), action: "updates", tip: tips.upd }, badge(upd, P.upd))); },
               read: function () { return capsule(P.upd, [cell({ parts: updates(), text: upd + " updates", action: "updates", tip: tips.upd })]); } },
        net: { sym: function () { return cell({ parts: network(), action: "quick", tip: tips.net }); },
               read: function () { return capsule(online ? P.wifi : P.red, [cell({ parts: network(), text: level < 2 ? (online ? netName + (d.net.vpn && level < 1 ? " · VPN" : "") : "Offline") : "", action: "quick", tip: tips.net })]); } },
        sound: { sym: function () { return cell({ parts: speaker(), action: "quick", tip: tips.sound }); },
                 read: function () { return capsule(muted ? P.red : P.sound, [cell({ parts: speaker(), text: level < 2 ? (muted ? "Muted" : vol + "%") : "", action: "quick", tip: tips.sound })]); } },
        bt: { sym: function () { return cell({ parts: bluetooth(), action: "quick", tip: tips.bt }); },
              read: function () { return capsule(P.bt, [cell({ parts: bluetooth(), text: btOn && level < 2 ? String(d.bt.connected) : "", action: "quick", tip: tips.bt })]); } },
        bat: { sym: function () { return cell({ parts: battery(), size: z.big, text: charging && d.bat.full ? "Full" : pct + "%", action: "quick", tip: tips.bat }); },
               read: function () {
                   var words = charging ? (d.bat.full ? "Full" : "Charging") : (level < 1 && d.bat.left ? pct + "% · " + d.bat.left : pct + "%");
                   return capsule(batC, [cell({ parts: battery(), size: z.big, text: words, action: "quick", tip: tips.bat })]);
               } },
        bell: { sym: function () { return cell(merge({ parts: bell(), action: "clock", tip: tips.bell }, badge(notes, P.bell))); },
                read: function () { return capsule(P.bell, [cell(merge({ parts: bell(), text: notes > 0 && level < 2 ? String(notes) : "", action: "clock", tip: tips.bell }, level >= 2 ? badge(notes, P.bell) : {}))]); } }
    };
    var available = { sec: true, upd: upd > 0, net: true, sound: hasSound, bt: hasBt, bat: hasBattery, bell: hasBell, act: true };
    var overflowKeys = level >= 3 ? ["bt", "upd", "act"] : [];
    function shown(k) { return available[k] && overflowKeys.indexOf(k) < 0; }
    var custom = d.custom || {};
    function how(k) { return style === "A" ? "symbol" : style === "B" ? "reading" : style === "X" ? (custom[k] || "symbol") : "symbol"; }

    var groups = [];
    var act = actCells();
    var privCells = function (forSolid) {
        var c = [];
        if (d.privacy.camera) c.push(cell({ parts: forSolid ? white(camera(privC), onHue(privC)) : camera(P.cam), action: "quick", tip: tips.priv }));
        if (d.privacy.mic) c.push(cell({ parts: forSolid ? white(micro(privC), onHue(privC)) : micro(P.mic), action: "quick", tip: tips.priv }));
        return c;
    };
    function privRead(words) {
        var c = privCells(true);
        if (level < 3) c.push(cell({ text: words, fg: onHue(privC), bold: true, pad: 2, action: "quick", tip: tips.priv }));
        return solid(privC, c);
    }
    if (style === "C") {
        if (priv) groups.push(privRead((d.privacy.camera ? "Camera" : "Mic") + " · " + privWho));
        groups = groups.concat(remoteGroups());
        groups.push(solid(secC, [cell({ parts: white(shield(), onHue(secC)), text: level < 2 ? (checks === 0 ? "Secure" : "Check " + checks) : "", fg: onHue(secC), bold: true, action: "security", tip: tips.sec })]));
        if (shown("upd")) groups.push(plain([item.upd.sym()]));
        if (act.length && shown("act")) groups.push(island(act));
        var dev = [item.net.sym()];
        if (shown("sound")) dev.push(item.sound.sym());
        if (shown("bt")) dev.push(item.bt.sym());
        if (shown("bat")) dev.push(item.bat.sym());
        groups.push(island(dev));
        var tail = [];
        if (shown("bell")) tail.push(item.bell.sym());
        tail.push(cal());
        groups.push(plain(tail));
    } else {
        if (priv) groups.push(how("priv") === "reading" ? privRead(privWho) : plain(privCells(false)));
        groups = groups.concat(remoteGroups());
        var order = [["sec", "upd"], ["act"], ["net", "sound", "bt", "bat"], ["bell"]];
        for (var i = 0; i < order.length; ++i) {
            var run = [];
            var flush = function () { if (run.length) { groups.push(plain(run)); run = []; } };
            for (var j = 0; j < order[i].length; ++j) {
                var k = order[i][j];
                if (!shown(k)) continue;
                var h = how(k);
                if (h === "hidden") continue;
                if (k === "act") {
                    if (!act.length) continue;
                    if (h === "reading") { flush(); groups.push(capsule(P.cpu, act)); }
                    else run = run.concat(act);
                    continue;
                }
                if (h === "reading") { flush(); groups.push(item[k].read()); }
                else run.push(item[k].sym());
            }
            flush();
        }
        var last = groups.length ? groups[groups.length - 1] : null;
        if (last && last.kind === "plain") last.cells.push(cal());
        else groups.push(plain([cal()]));
    }
    var overflow = [];
    if (overflowKeys.length) {
        var hidden = (hasBt ? 1 : 0) + (upd > 0 ? 1 : 0) + (mode !== "off" || d.activity !== "off" ? 1 : 0);
        if (hidden > 0) {
            var moreCell = cell({ parts: more(), action: "more", tip: "More" });
            if (upd > 0) { moreCell.badgeDot = true; moreCell.badgeColor = P.upd; moreCell.pad = 6; }
            groups.splice(groups.length - 1, 0, plain([moreCell]));
        }
        if (hasBt) overflow.push({ parts: bluetooth(), text: tips.bt, action: "quick" });
        if (upd > 0) overflow.push({ parts: updates(), text: tips.upd, action: "updates" });
        if (d.activity !== "off" && a.cpu !== undefined) overflow.push({ parts: [], bars: meterDefs.map(function (m) { return { v: m.v, c: hot(m) }; }), text: actTip.replace(" (click for Task Manager)", ""), action: "activity" });
    }
    // The power button: always the last thing on the bar, at every width
    // (lock, sleep, log out, restart, shut down; the canvas board "Power menu")
    groups.push(plain([cell({ parts: [lit("M12 3v8 M6.4 6.4a8 8 0 1 0 11.2 0", ink, { w: sw + 0.3 })], action: "power", pad: 4,
                              tip: "Power: lock, sleep, log out, restart, shut down" })]));
    return { groups: groups, overflow: overflow, z: z, palette: P };
}
