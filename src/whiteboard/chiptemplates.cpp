// Ready-made chip-architecture diagrams (chiptemplates.h), laid out on a
// grid of board pixels and built from the parts library's blocks.
#include "chiptemplates.h"
#include "board.h"
#include "parts.h"
#include "render.h"

#include <QCoreApplication>
#include <algorithm>

namespace Wb::ChipTemplates
{
namespace
{
QString tr(const char *s) { return QCoreApplication::translate("Whiteboard", s); }

struct Link {
    Ends ends = Ends::End;
    QString label;
    bool dashed = false;
    QColor colour;
    bool curved = false;    // a curve, not right angles
    int bus = 0;
    qreal mid = 0.5;        // where its middle run goes (elbowPath)
    // (a constructor, so the ones that say only the first few don't warn)
    Link(Ends e = Ends::End, QString l = {}, bool d = false, QColor c = {}, bool cu = false, int b = 0, qreal m = 0.5)
        : ends(e), label(std::move(l)), dashed(d), colour(c), curved(cu), bus(b), mid(m) {}
};

// Places blocks and joins them
struct T {
    Board &b;
    Element style;

    int block(const QString &item, qreal x, qreal y, qreal w, qreal h, const QString &text = QString(), const QJsonObject &settings = {})
    {
        Parts::Item it;
        if (const Parts::Item *known = Parts::item(item)) it = *known;
        else it = Parts::quick(item);
        for (auto i = settings.begin(); i != settings.end(); ++i) it.settings.insert(i.key(), i.value());
        Element e = Parts::make(it, QPointF(x + w / 2, y + h / 2), style);
        e.box = QRectF(x, y, w, h);
        if (!text.isNull()) e.text = text;
        e.seed = 0;
        e.id = 0;
        return b.add(e);
    }
    int words(qreal x, qreal y, const QString &text, qreal size, QColor colour = QColor())
    {
        Element e = style;
        e.id = 0;
        e.seed = 0;
        e.type = Type::Text;
        e.text = text;
        e.fontSize = size;
        e.fillKind = Fill::None;
        e.points.clear();
        e.extra = {};
        e.symbol.clear();
        if (colour.isValid()) e.stroke = colour;
        e.box = QRectF(QPointF(x, y), Renderer::measure(text, Renderer::font(e, Look()), 0));
        return b.add(e);
    }
    QRectF box(int id) const
    {
        const Element *e = b.find(id);
        return e ? e->box : QRectF();
    }
    // From a spot on one to a spot on the other (fractions of their boxes)
    int link(int from, QPointF fromAt, int to, QPointF toAt, const Link &how = {})
    {
        const Element *a = b.find(from), *z = b.find(to);
        if (!a || !z) return 0;
        Element e = style;
        e.id = 0;
        e.seed = 0;
        e.type = how.ends == Ends::None ? Type::Line : Type::Arrow;
        e.ends = how.ends == Ends::None ? Ends::End : how.ends;
        e.fillKind = Fill::None;
        e.text = how.label;
        e.fontSize = 16;
        e.dash = how.dashed ? Dash::Dashed : Dash::Solid;
        e.curved = how.curved;
        e.elbow = !how.curved;
        e.bend = 0;
        e.symbol.clear();
        e.extra = {};
        if (how.mid != 0.5) e.extra.insert(QStringLiteral("mid"), how.mid);
        if (how.bus > 1) {
            e.extra.insert(QStringLiteral("bus"), how.bus);
            e.width = 3.5;
        }
        if (how.colour.isValid()) e.stroke = how.colour;
        e.start = Bind{from, fromAt};
        e.end = Bind{to, toAt};
        e.points = {anchorPoint(*a, fromAt), anchorPoint(*z, toAt)};
        fitBoxToPoints(e);
        return b.add(e);
    }
    // Straight down from one to the other below it, where they overlap
    int down(int from, int to, const Link &how = {})
    {
        const QRectF a = box(from), z = box(to);
        const qreal lo = std::max(a.left(), z.left()), hi = std::min(a.right(), z.right());
        const qreal x = lo < hi ? (lo + hi) / 2 : (a.center().x() + z.center().x()) / 2;
        return link(from, QPointF(std::clamp((x - a.left()) / a.width(), 0.05, 0.95), 1), to,
                    QPointF(std::clamp((x - z.left()) / z.width(), 0.05, 0.95), 0), how);
    }
    // Straight across from one to the other on its right, where they overlap
    int across(int from, int to, const Link &how = {})
    {
        const QRectF a = box(from), z = box(to);
        const qreal lo = std::max(a.top(), z.top()), hi = std::min(a.bottom(), z.bottom());
        const qreal y = lo < hi ? (lo + hi) / 2 : (a.center().y() + z.center().y()) / 2;
        return link(from, QPointF(1, std::clamp((y - a.top()) / a.height(), 0.05, 0.95)), to,
                    QPointF(0, std::clamp((y - z.top()) / z.height(), 0.05, 0.95)), how);
    }
    void title(const QString &text) { words(0, -86, text, 40); }
};

const QPointF kTop(0.5, 0), kBottom(0.5, 1), kLeft(0, 0.5), kRight(1, 0.5);

// ---- the templates ------------------------------------------------------------------------------

void soc(T &t)
{
    t.title(tr("System on chip"));
    t.block("soc", 0, 0, 1240, 780, tr("SoC"));
    t.block("cpuCluster", 30, 60, 480, 300, tr("CPU cluster"));
    QList<int> cores;
    for (int i = 0; i < 4; ++i) cores << t.block("cpuCore", 50 + i * 115, 110, 100, 72, tr("Core %1").arg(i));
    const int l2 = t.block("cacheL2", 50, 250, 445, 60, tr("Shared L2 cache"));
    for (int c : cores) t.down(c, l2);
    const int gpu = t.block("gpu", 550, 90, 160, 100, tr("GPU"));
    const int npu = t.block("npu", 730, 90, 160, 100, tr("NPU"));
    const int dsp = t.block("dsp", 910, 90, 140, 100, tr("DSP"));
    const int sec = t.block("crypto", 1070, 90, 140, 100, tr("Security"));
    const int fabric = t.block("interconnect", 30, 400, 1180, 56, tr("Coherent interconnect"), {{"ports", 8}});
    t.down(l2, fabric, {Ends::Both});
    for (int m : {gpu, npu, dsp, sec}) t.down(m, fabric, {Ends::Both});
    const int mc = t.block("memController", 50, 500, 200, 80, tr("Memory controller"));
    const int phy = t.block("ddrPhy", 50, 630, 200, 70, tr("DDR PHY"));
    const int dram = t.block("dram", 50, 840, 200, 90, tr("LPDDR5 DRAM"));
    t.down(fabric, mc, {Ends::Both});
    t.down(mc, phy, {Ends::Both, QStringLiteral("DFI")});
    t.down(phy, dram, {Ends::Both});
    const int rom = t.block("bootRom", 280, 500, 120, 70, tr("Boot ROM"));
    const int sram = t.block("sram", 420, 500, 120, 70, tr("On-chip SRAM"));
    const int dma = t.block("dma", 560, 500, 120, 70, tr("DMA"));
    const int pcie = t.block("pcie", 700, 500, 120, 70, tr("PCIe"));
    const int usb = t.block("usb", 700, 610, 120, 70, tr("USB"));
    t.down(fabric, rom);
    t.down(fabric, sram, {Ends::Both});
    t.down(fabric, dma, {Ends::Both});
    t.down(fabric, pcie, {Ends::Both});
    t.link(fabric, QPointF((690 - 30) / 1180.0, 1), usb, kLeft, {Ends::Both});
    const int bridge = t.block("bridge", 860, 500, 150, 60, tr("AXI → APB"));
    t.down(fabric, bridge);
    const int apb = t.block("apbBus", 830, 600, 380, 44, tr("APB"), {{"ports", 4}});
    t.down(bridge, apb);
    const QStringList names = {tr("UART"), tr("SPI"), tr("I²C"), tr("GPIO")};
    const QStringList items = {"uart", "spi", "i2c", "gpio"};
    for (int i = 0; i < 4; ++i) {
        const qreal cx = 830 + 380.0 * (i + 1) / 5;
        t.down(apb, t.block(items[i], cx - 38, 690, 76, 60, names[i]));
    }
    t.block("clockGen", 290, 710, 160, 50, tr("Clocks and PLLs"));
    t.block("pmu", 470, 710, 160, 50, tr("Power management"));
}

void multicore(T &t)
{
    t.title(tr("Multicore CPU with its cache hierarchy"));
    QList<int> l2s;
    for (int i = 0; i < 4; ++i) {
        const qreal x = i * 240;
        t.block("cpuCluster", x, 0, 210, 330, QStringLiteral(""));
        const int core = t.block("cpuCore", x + 20, 40, 170, 70, tr("Core %1").arg(i));
        const int l1i = t.block("cacheL1", x + 20, 150, 78, 60, tr("L1 I"));
        const int l1d = t.block("cacheL1", x + 112, 150, 78, 60, tr("L1 D"));
        t.down(core, l1i, {Ends::Both});
        t.down(core, l1d, {Ends::Both});
        const int l2 = t.block("cacheL2", x + 20, 250, 170, 56, tr("L2 (private)"));
        t.link(l1i, kBottom, l2, QPointF(0.23, 0), {Ends::Both});
        t.link(l1d, kBottom, l2, QPointF(0.77, 0), {Ends::Both});
        l2s << l2;
    }
    const int ring = t.block("interconnect", 0, 380, 930, 56, tr("Coherent interconnect (snooping)"), {{"ports", 4}});
    for (int l2 : l2s) t.down(l2, ring, {Ends::Both});
    const int l3 = t.block("cacheL3", 120, 490, 460, 64, tr("Shared L3 cache (last level)"));
    const int snoop = t.block("cacheL3", 620, 490, 200, 64, tr("Snoop filter"));
    t.down(ring, l3, {Ends::Both});
    t.down(ring, snoop, {Ends::Both});
    const int mc = t.block("memController", 200, 610, 300, 70, tr("Memory controller"));
    t.down(l3, mc, {Ends::Both});
    const int dram = t.block("dram", 200, 730, 300, 80, tr("DRAM"));
    t.down(mc, dram, {Ends::Both, QString(), false, QColor(), false, 64});
}

void axi(T &t)
{
    t.title(tr("AXI interconnect fabric"));
    const QStringList mItems = {"cpuCore", "gpu", "dma", "display"};
    const QStringList mNames = {tr("CPU"), tr("GPU"), tr("DMA"), tr("Display controller")};
    QList<int> masters;
    for (int i = 0; i < 4; ++i) masters << t.block(mItems[i], i * 200, 0, 160, 70, mNames[i]);
    t.words(0, -34, tr("Managers (masters)"), 18, QColor(0x64, 0x74, 0x8B));
    const int axi = t.block("axiBus", -20, 130, 800, 60, tr("AXI interconnect (crossbar)"), {{"ports", 4}});
    for (int m : masters) t.down(m, axi, {Ends::End, QString(), false, QColor(), false, 64});
    const QStringList sItems = {"memController", "sram", "bootRom", "bridge"};
    const QStringList sNames = {tr("DDR controller"), tr("SRAM"), tr("Boot ROM"), tr("AXI → AHB bridge")};
    QList<int> subs;
    for (int i = 0; i < 4; ++i) subs << t.block(sItems[i], i * 200, 250, 160, 70, sNames[i]);
    for (int s : subs) t.down(axi, s, {Ends::End, QString(), false, QColor(), false, 64});
    t.words(0, 330, tr("Subordinates (slaves)"), 18, QColor(0x64, 0x74, 0x8B));
    const int ahb = t.block("ahbBus", 420, 390, 480, 48, tr("AHB"), {{"ports", 3}});
    t.down(subs[3], ahb, {Ends::End, QString(), false, QColor(), false, 32});
    const int flash = t.block("flash", 450, 490, 140, 70, tr("Flash controller"));
    const int toApb = t.block("bridge", 720, 490, 160, 60, tr("AHB → APB bridge"));
    t.down(ahb, flash);
    t.down(ahb, toApb);
    const int apb = t.block("apbBus", 420, 610, 620, 48, tr("APB"), {{"ports", 5}});
    t.down(toApb, apb);
    const QStringList pItems = {"uart", "spi", "i2c", "gpio", "timer"};
    const QStringList pNames = {tr("UART"), tr("SPI"), tr("I²C"), tr("GPIO"), tr("Timers")};
    for (int i = 0; i < 5; ++i) {
        const qreal cx = 420 + 620.0 * (i + 1) / 6;
        t.down(apb, t.block(pItems[i], cx - 46, 710, 92, 60, pNames[i]));
    }
}

void noc(T &t)
{
    t.title(tr("Network on chip: a 3 × 3 mesh"));
    const QStringList items = {"cpuCore", "cacheL2", "memController", "gpu", "npu", "cpuCore", "io", "cacheL2", "pcie"};
    const QStringList names = {tr("CPU"), tr("L2 slice"), tr("Memory controller"), tr("GPU"), tr("NPU"), tr("CPU"),
                               tr("I/O"), tr("L2 slice"), tr("PCIe")};
    int r[3][3];
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) {
            const qreal x = 170 + i * 280, y = j * 220;
            r[j][i] = t.block("nocRouter", x, y, 76, 76, QStringLiteral("R%1%2").arg(j).arg(i));
            const int tile = t.block(items[j * 3 + i], x - 160, y + 100, 140, 64, names[j * 3 + i]);
            t.link(r[j][i], QPointF(0.2, 1), tile, QPointF(1, 0.3), {Ends::Both});
        }
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) {
            if (i < 2) t.link(r[j][i], kRight, r[j][i + 1], kLeft, {Ends::Both});
            if (j < 2) t.link(r[j][i], kBottom, r[j + 1][i], kTop, {Ends::Both});
        }
}

void pipeline(T &t)
{
    t.title(tr("5-stage RISC pipeline"));
    const QStringList names = {tr("IF\nFetch"), tr("ID\nDecode"), tr("EX\nExecute"), tr("MEM\nMemory"), tr("WB\nWrite back")};
    const QStringList regs = {QStringLiteral("IF/ID"), QStringLiteral("ID/EX"), QStringLiteral("EX/MEM"), QStringLiteral("MEM/WB")};
    QList<int> stages, latches;
    const int pc = t.block("cpuCore", -180, 140, 110, 70, tr("PC"));
    for (int i = 0; i < 5; ++i) {
        stages << t.block("pipelineStage", i * 260, 100, 170, 150, names[i]);
        if (i < 4) latches << t.block("pipelineRegister", i * 260 + 195, 60, 40, 230, regs[i]);
    }
    t.across(pc, stages[0]);
    for (int i = 0; i < 4; ++i) {
        t.across(stages[i], latches[i]);
        t.across(latches[i], stages[i + 1]);
    }
    const int icache = t.block("cacheL1", 10, 330, 150, 64, tr("I-cache"));
    const int rf = t.block("sram", 270, 330, 150, 64, tr("Register file"));
    const int alu = t.block("alu", 555, 310, 100, 116, QString(), {{"bits", 32}});
    const int dcache = t.block("cacheL1", 790, 330, 150, 64, tr("D-cache"));
    t.down(stages[0], icache, {Ends::Both});
    t.down(stages[1], rf, {Ends::Both});
    t.link(stages[2], kBottom, alu, QPointF(0.5, 0.06), {Ends::Both});
    t.down(stages[3], dcache, {Ends::Both});
    t.link(stages[4], kBottom, rf, kBottom, {Ends::End, tr("write back"), false, QColor(), true});
    t.link(stages[3], QPointF(0.3, 0), stages[2], QPointF(0.7, 0), {Ends::End, tr("forwarding"), true, QColor(0x25, 0x63, 0xEB), true});
    t.link(stages[2], QPointF(0.15, 0), pc, kTop, {Ends::End, tr("branch target"), true, QColor(0xDC, 0x26, 0x26), true});
}

void memory(T &t)
{
    t.title(tr("Memory hierarchy"));
    const QStringList names = {tr("Registers"), tr("L1 cache"), tr("L2 cache"), tr("L3 cache"), tr("DRAM"), tr("SSD / flash")};
    const QStringList items = {"cpuCore", "cacheL1", "cacheL2", "cacheL3", "dram", "flash"};
    const QStringList notes = {tr("~0.3 ns · ~1 KB"), tr("~1 ns · 32–64 KB"), tr("~4 ns · 1–2 MB"), tr("~12 ns · 16–64 MB"),
                               tr("~80 ns · 8–64 GB"), tr("~80 µs · 1–4 TB")};
    QList<int> levels;
    for (int i = 0; i < 6; ++i) {
        const qreal w = 180 + i * 90, x = 400 - w / 2, y = i * 100;
        levels << t.block(items[i], x, y, w, 64, names[i]);
        t.words(760, y + 18, notes[i], 20, QColor(0x47, 0x55, 0x69));
        if (i) t.down(levels[i - 1], levels[i], {Ends::Both});
    }
    const int a = t.words(-140, 10, tr("faster,\nsmaller"), 20, QColor(0x47, 0x55, 0x69));
    const int z = t.words(-140, 530, tr("slower,\nlarger"), 20, QColor(0x47, 0x55, 0x69));
    t.down(a, z);
}

void npu(T &t)
{
    t.title(tr("NPU subsystem"));
    t.block("subsystem", 0, 0, 960, 580, tr("NPU subsystem"));
    const int cpu = t.block("mcu", 30, 90, 160, 70, tr("Control CPU"));
    const int queue = t.block("queue", 30, 200, 160, 60, tr("Command queue"));
    const int dma = t.block("dma", 30, 310, 160, 70, tr("DMA"));
    t.down(cpu, queue);
    t.down(queue, dma);
    const int wbuf = t.block("sram", 280, 90, 180, 70, tr("Weight buffer"));
    const int abuf = t.block("sram", 280, 220, 180, 70, tr("Activation buffer"));
    const int mac = t.block("npu", 540, 90, 260, 200, tr("MAC array\n32 × 32"));
    const int post = t.block("accelerator", 540, 330, 260, 60, tr("Activation, pooling"));
    const int obuf = t.block("sram", 280, 330, 180, 60, tr("Output buffer"));
    t.across(wbuf, mac, {Ends::End, QString(), false, QColor(), false, 256});
    t.across(abuf, mac, {Ends::End, QString(), false, QColor(), false, 256});
    t.down(mac, post);
    t.link(post, kLeft, obuf, kRight);
    t.link(dma, QPointF(1, 0.2), wbuf, kLeft, {Ends::End, QString(), false, QColor(), false, 0, 0.7});
    t.link(dma, QPointF(1, 0.45), abuf, kLeft, {Ends::End, QString(), false, QColor(), false, 0, 0.35});
    t.link(obuf, kLeft, dma, QPointF(1, 0.8));
    t.link(cpu, kTop, mac, kTop, {Ends::End, tr("control"), true});
    const int bus = t.block("axiBus", 30, 470, 900, 56, tr("AXI to the system"), {{"ports", 4}});
    t.down(dma, bus, {Ends::Both, QString(), false, QColor(), false, 128});
    t.link(cpu, kLeft, bus, kLeft, {Ends::Both});
}

void domains(T &t)
{
    t.title(tr("Clock, reset and power domains"));
    const QColor clock(0x25, 0x63, 0xEB), reset(0xDC, 0x26, 0x26), power(0x16, 0xA3, 0x4A);
    t.block("powerDomain", 0, 0, 300, 540, tr("Always-on domain"));
    const int pll = t.block("pll", 30, 60, 240, 70, tr("PLLs"));
    const int pmu = t.block("pmu", 30, 180, 240, 64, tr("Power management"));
    t.block("rtc", 30, 290, 240, 56, tr("RTC"));
    const int rst = t.block("resetController", 30, 400, 240, 64, tr("Reset controller"));
    const int cpuDomain = t.block("powerDomain", 380, 0, 420, 170, tr("CPU domain (DVFS)"));
    const int cpu = t.block("cpuCore", 410, 50, 170, 90, tr("CPU cores"));
    const int l2 = t.block("cacheL2", 610, 50, 160, 90, tr("L2 cache"));
    t.across(cpu, l2, {Ends::Both});
    const int gpuDomain = t.block("powerDomain", 380, 200, 420, 150, tr("GPU domain"));
    const int gpu = t.block("gpu", 410, 250, 360, 76, tr("GPU"));
    const int perDomain = t.block("powerDomain", 380, 380, 700, 160, tr("Peripheral domain"));
    const QStringList items = {"uart", "spi", "i2c", "gpio", "timer"};
    const QStringList names = {tr("UART"), tr("SPI"), tr("I²C"), tr("GPIO"), tr("Timers")};
    QList<int> per;
    for (int i = 0; i < 5; ++i) per << t.block(items[i], 410 + i * 132, 440, 112, 64, names[i]);
    // Clocks fan out from the PLLs; resets and power from their controllers
    t.link(pll, QPointF(1, 0.3), cpu, kLeft, {Ends::End, QString(), false, clock, false, 0, 0.75});
    t.link(pll, QPointF(1, 0.5), gpu, kLeft, {Ends::End, QString(), false, clock, false, 0, 0.6});
    t.link(pll, QPointF(1, 0.7), per[0], kLeft, {Ends::End, QString(), false, clock, false, 0, 0.45});
    t.link(pmu, kRight, gpuDomain, QPointF(0, 0.12), {Ends::End, QString(), true, power, false, 0, 0.3});
    t.link(rst, QPointF(1, 0.3), cpuDomain, QPointF(0, 0.85), {Ends::End, QString(), true, reset, false, 0, 0.1});
    t.link(rst, QPointF(1, 0.5), gpuDomain, QPointF(0, 0.85), {Ends::End, QString(), true, reset, false, 0, 0.2});
    t.link(rst, QPointF(1, 0.7), perDomain, QPointF(0, 0.85), {Ends::End, QString(), true, reset, false, 0, 0.3});
    t.words(0, 580, tr("blue: clocks · red dashes: resets · green dashes: power"), 18, QColor(0x64, 0x74, 0x8B));
}

void pcie(T &t)
{
    t.title(tr("PCIe subsystem (endpoint)"));
    const int host = t.block("cpuCore", 0, 140, 170, 90, tr("Host\n(root complex)"));
    t.block("subsystem", 230, 0, 690, 420, tr("PCIe endpoint"));
    const int phy = t.block("ddrPhy", 260, 140, 160, 90, tr("PHY (SerDes)"));
    t.across(host, phy, {Ends::Both, tr("×4 link")});
    const int ctrl = t.block("pcie", 470, 140, 180, 90, tr("PCIe controller\nTL · DLL · PL"));
    t.across(phy, ctrl, {Ends::Both, QStringLiteral("PIPE")});
    const int cfg = t.block("sram", 470, 290, 180, 60, tr("Config space"));
    t.down(ctrl, cfg, {Ends::Both});
    const int dma = t.block("dma", 700, 60, 170, 70, tr("DMA engine"));
    const int bridge = t.block("bridge", 700, 170, 170, 70, tr("AXI bridge"));
    const int msi = t.block("irqController", 700, 290, 170, 60, tr("MSI-X interrupts"));
    t.link(ctrl, QPointF(1, 0.25), dma, kLeft, {Ends::Both});
    t.across(ctrl, bridge, {Ends::Both});
    t.link(ctrl, QPointF(1, 0.85), msi, kLeft);
    const int axi = t.block("axiBus", 1000, 60, 60, 300, tr("AXI"), {{"ports", 2}});
    t.across(dma, axi, {Ends::Both, QString(), false, QColor(), false, 128});
    t.across(bridge, axi, {Ends::Both, QString(), false, QColor(), false, 128});
    t.across(msi, axi);
}

void ddr(T &t)
{
    t.title(tr("DDR memory subsystem"));
    const Link wide{Ends::End, QString(), false, QColor(), false, 256};
    const int ports = t.block("axiBus", 0, 0, 760, 52, tr("AXI ports from the SoC"), {{"ports", 3}});
    t.block("subsystem", 0, 100, 760, 360, tr("DDR memory controller"));
    const int queues = t.block("queue", 30, 160, 200, 64, tr("Command queues"));
    const int wbuf = t.block("sram", 280, 160, 200, 64, tr("Write data buffer"));
    const int rbuf = t.block("sram", 530, 160, 200, 64, tr("Read reorder buffer"));
    t.down(ports, queues, {Ends::End, QString(), false, QColor(), false, 64});
    t.down(ports, wbuf, wide);
    t.link(rbuf, kTop, ports, QPointF(630.0 / 760, 1), wide);
    const int sched = t.block("memController", 30, 280, 200, 64, tr("Scheduler (bank-aware)"));
    const int refresh = t.block("clockGen", 30, 380, 120, 56, tr("Refresh"));
    const int ecc = t.block("crypto", 280, 280, 200, 64, tr("ECC"));
    t.down(queues, sched);
    t.link(refresh, kTop, sched, QPointF(0.3, 1));
    t.down(wbuf, ecc, wide);
    t.link(ecc, kRight, rbuf, kBottom, wide);
    const int phy = t.block("ddrPhy", 30, 510, 700, 70, tr("DDR PHY"));
    t.link(sched, QPointF(0.8, 1), phy, QPointF(160.0 / 700, 0), {Ends::End, QStringLiteral("DFI")});
    t.down(ecc, phy, {Ends::Both, QString(), false, QColor(), false, 64});
    const int a = t.block("dram", 60, 650, 260, 80, tr("DRAM channel A"));
    const int b = t.block("dram", 440, 650, 260, 80, tr("DRAM channel B"));
    t.down(phy, a, {Ends::Both, QString(), false, QColor(), false, 32});
    t.down(phy, b, {Ends::Both, QString(), false, QColor(), false, 32});
}
}

// The Shapes library's section for them
[[maybe_unused]] const char *const kCategory = QT_TRANSLATE_NOOP("Whiteboard", "Chip templates");

const QList<Info> &list()
{
    static const QList<Info> l = {
        {"chip.soc", QT_TRANSLATE_NOOP("Whiteboard", "System on chip"), "soc cpu gpu npu interconnect ddr apb peripherals"},
        {"chip.multicore", QT_TRANSLATE_NOOP("Whiteboard", "Multicore CPU and caches"), "cores l1 l2 l3 coherent cache hierarchy"},
        {"chip.axi", QT_TRANSLATE_NOOP("Whiteboard", "AXI fabric"), "amba axi ahb apb bus master slave bridge"},
        {"chip.noc", QT_TRANSLATE_NOOP("Whiteboard", "Network on chip (mesh)"), "noc mesh router tiles"},
        {"chip.pipeline", QT_TRANSLATE_NOOP("Whiteboard", "5-stage RISC pipeline"), "risc fetch decode execute memory writeback hazard forwarding"},
        {"chip.memory", QT_TRANSLATE_NOOP("Whiteboard", "Memory hierarchy"), "registers cache dram ssd latency"},
        {"chip.npu", QT_TRANSLATE_NOOP("Whiteboard", "NPU subsystem"), "neural accelerator mac array ai"},
        {"chip.domains", QT_TRANSLATE_NOOP("Whiteboard", "Clock, reset, power domains"), "clock reset power domain pll pmu dvfs"},
        {"chip.pcie", QT_TRANSLATE_NOOP("Whiteboard", "PCIe subsystem"), "pcie serdes phy endpoint dma msi"},
        {"chip.ddr", QT_TRANSLATE_NOOP("Whiteboard", "DDR subsystem"), "ddr dram memory controller phy dfi"},
    };
    return l;
}

bool isTemplate(const QString &id)
{
    for (const Info &i : list())
        if (i.id == id) return true;
    return false;
}

bool build(Board &b, const QString &id, const Element &style)
{
    T t{b, style};
    t.style.id = 0;
    t.style.group = 0;
    t.style.parent = 0;
    t.style.angle = 0;
    t.style.opacity = 1;
    t.style.dash = Dash::Solid;
    if (id == QLatin1String("chip.soc")) soc(t);
    else if (id == QLatin1String("chip.multicore")) multicore(t);
    else if (id == QLatin1String("chip.axi")) axi(t);
    else if (id == QLatin1String("chip.noc")) noc(t);
    else if (id == QLatin1String("chip.pipeline")) pipeline(t);
    else if (id == QLatin1String("chip.memory")) memory(t);
    else if (id == QLatin1String("chip.npu")) npu(t);
    else if (id == QLatin1String("chip.domains")) domains(t);
    else if (id == QLatin1String("chip.pcie")) pcie(t);
    else if (id == QLatin1String("chip.ddr")) ddr(t);
    else return false;
    b.refresh();
    return true;
}
}
