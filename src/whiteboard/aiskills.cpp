// The know-how an AI gets with Whiteboard's tools (aitools.h): the MCP server's
// instructions, whiteboard_guide's topics, and the Agent Skills (SKILL.md)
// Connect to AI… writes for the apps that read them. One text, three ways in.
#include "aitools.h"

#include <QStringList>

namespace Wb::Ai
{
namespace
{
const char *kStart = R"(# Whiteboard: start here

You are drawing on a person's Whiteboard board. Everything you add is
ordinary, editable board content, and each of your tool calls is one undo
step with your name on it. While you work, the person sees a bot sign with
your name, a glow on what you changed, and a Stop button.

## The way to work
1. `get_board` first: what's there, the page shown, and (in Whiteboard) the
   part in sight. Coordinates are board pixels, x right, y down.
2. Pick the highest-level tool that fits:
   - a flow, sequence, class, state, ER, gantt, mind map… → `add_mermaid`
     (one call draws the whole thing, laid out, linked to its text)
   - a chip's architecture → `add_template` (soc, multicore, axi, noc,
     pipeline, memory, npu, domains, pcie, ddr), then rename and extend
   - a circuit → `add_part` for each part, then `connect` pins ("U1.Y" → "U2.A")
   - timing or analog signals → `add_waveform`
   - anything else → `add_shape` + `connect`
3. Leave out x and y and things go in sight where there's room; give them
   when the layout matters (a grid of 200 px is a good rhythm).
4. `view_board` to look at the result; fix what's off with `update_items`,
   `move_items`, `arrange`.
5. Never delete or rewrite the person's own work unless asked. `undo` takes
   back only your own steps.

## Being forgiving goes both ways
Items can be named by id, by their words ("the box that says Start"), or for
parts by ref and pin ("U3.CLK"). Colours by name (red, blue, green, orange,
purple, grey) or #hex. If a call fails, the error says what to change.
)";

const char *kDiagrams = R"(# Diagrams on Whiteboard

## Prefer Mermaid for anything with a layout
`add_mermaid` takes Mermaid text and draws it laid out, as real board shapes
and arrows that stay linked to the text: change the diagram later with
`update_items` {ids:[diagramId], code:"…"}. Mistakes come back with line
numbers and nothing is drawn: fix the line and call again.

Good flowchart habits:
- `flowchart LR` for processes, `TD` for hierarchies.
- Short ids, words in brackets: `ingest[Ingest events] --> clean{Valid?}`.
- Label decisions' arrows: `clean -->|yes| store[(Warehouse)]`.
- Group with `subgraph Name … end`; style sparingly with `classDef`.

## By hand
When you need exact placement (a slide, a poster, a layout the person
described), use `add_shape` and `connect`:
- Shapes: rectangle (process), diamond (decision), ellipse (start/end),
  cylinder/database (storage), cloud, person, sticky (notes), text, title,
  frame (a slide or an area).
- `connect` from/to by id or words; arrows by default between shapes;
  `route: "elbow"` for tidy right angles, `"curve"` for a softer link;
  `label` for words on the line.
- Keep 60–100 px between shapes; align with `arrange` (row, column, grid,
  align-left/top/center).
- Colour with meaning: one accent for the main path, grey for the rest;
  fills are light by name (fill: "blue" is a pale blue).

## Check your work
Call `view_board` after a big change and look: overlaps, arrows through
shapes, words cut off. Fix and look again.
)";

const char *kCircuits = R"(# Circuits on Whiteboard

## Parts
`add_part` places library parts, numbered by themselves (U1, U2… for
logic, R1 for resistors, C1 for capacitors…). Ask by name or a short phrase:
- Gates: and, or, nand, nor, xor, xnor, not, buffer; inputs 2–8 with a
  number ("nand3", "or4"), or settings {"inputs": 5}; tri-state buffers.
- Storage: "dff", "jk", "t flip-flop", "sr latch", "d latch"; settings for
  clock edge, enable, set/reset.
- Blocks: "mux4", "demux", "decoder 3:8", "encoder", "adder 8", "comparator",
  "alu", "register 16", "shift register", "counter", "ram", "rom", "fifo",
  "register file".
- Analog: resistor, capacitor, inductor, diode, LED, transistor (npn, pnp,
  nmos, pmos), op-amp, voltage source, ground, vcc.
`search_shapes` lists what's there; `get_board` with detail "full" shows a
part's pins and settings.

## Wires
`connect` between parts makes right-angle wires joined to the pins, routed
around parts in the way, with junction dots where wires meet. Name pins
"U1.Y" → "U2.A" (or from_pin/to_pin). Leave a pin out and Whiteboard picks
the output for the start and the nearest free input for the end.
- A net name as the label: "CLK", "RESET_N".
- A bus: label it like "D[7:0]" (or bus: 8): drawn thick with a slash and
  its width.
- `jumps: true` hops over wires it crosses.

## Laying out
Signals flow left to right: inputs on the left, outputs on the right, a
column per stage about 200 px apart, rows about 120 px apart. Place all the
parts first (with x, y), then wire them. Rotate or flip with rotate (degrees),
flip_h, flip_v. Look with `view_board` and tidy with `move_items`.
)";

const char *kChip = R"(# Chip architecture on Whiteboard

Draw at the architecture level: blocks, buses, fabrics, domains; not gates.

## Start from a template
`add_template` places an editable diagram of library blocks joined by wires:
- chip.soc: CPU cluster, GPU, NPU, DSP, coherent interconnect, memory
  controller, DDR PHY, peripherals on APB
- chip.multicore: cores with private L1/L2, shared L3, snoop filter, coherent
  interconnect, memory controller
- chip.axi: managers, AXI crossbar, subordinates, AXI→AHB→APB bridges
- chip.noc: a mesh of routers with network interfaces and tiles
- chip.pipeline: IF, ID, EX, MEM, WB with pipeline registers, forwarding and
  hazard unit
- chip.memory: registers → L1 → L2 → L3 → DRAM → storage, with sizes and
  latencies
- chip.npu: DMA, weight/activation buffers, MAC array, accumulators,
  activation unit, control
- chip.domains: PLLs, clock dividers, reset controller, PMU and power
  domains
- chip.pcie: root complex, switch, endpoints, PHY layers
- chip.ddr: controller, scheduler, PHY, DFI, channels and ranks
Rename blocks with `update_items` text; add blocks with `add_part`
("cpu", "cache", "dma", "noc router", "memory controller", "pll",
"interconnect", "bridge", "phy", "fifo") and wire them with `connect`.

## Style
- Group related blocks in a frame or a container shape ("cluster",
  "power domain") with its name.
- Label buses with their protocol and width: "AXI4 128b", "D[63:0]".
- Colour by kind: compute blue, memory green, interconnect purple, I/O
  yellow, clock/reset/power red. Say what the colours mean in a small text.
- Data flows down or right; keep one direction per diagram.
)";

const char *kMermaid = R"(# Mermaid on Whiteboard

`add_mermaid` {code} draws the diagram as board shapes linked to the text.
Kinds: flowchart/graph, sequenceDiagram, classDiagram, stateDiagram-v2,
erDiagram, gantt, pie, mindmap, timeline, journey, gitGraph, quadrantChart,
xychart-beta, C4Context, block-beta, architecture-beta, sankey-beta,
kanban, requirementDiagram, packet-beta, radar-beta, treemap-beta.

- One diagram per call; the first line names the kind.
- Errors come back as {line, message}; nothing is drawn until it reads.
  Lines Whiteboard skips (click handlers, %%{init}%%) come back as
  "skipped" and the rest is drawn.
- Change it later: `update_items` {ids:[id], code:"…"} redraws in place,
  keeping what the person moved by hand where it can.
- In a sequence diagram declare participants first, in the order they
  should stand; use `autonumber` for long ones.
- In a flowchart keep ids short and stable: they're how the board knows
  which shape is which when the text changes.
)";

const char *kWaveforms = R"(# Waveforms on Whiteboard

`add_waveform` draws signals as an editable board item.

## Digital timing (WaveDrom)
Give `timing` as WaveJSON, or a lane a line:

    clk:  p.......
    req:  0.1..0..
    data: x.=.=.x.  addr data
    ack:  0..1.0..

Letters: p/n clock (P/N with arrows), 0 1 low/high, l h sharp low/high,
x unknown, z high impedance, = or 2–9 a value (named by the words after the
wave, or WaveJSON's data), u d pulled up/down, . same as before, | a gap.
WaveJSON's {signal:[…]}, groups ["name", …], {} spacers, head/foot text,
period, phase and config.hscale all work. Edge arrows between lanes
(node/edge) aren't drawn.

## Analog
`wave`: sine, square, triangle, sawtooth, pwm (duty %), damped, am, rc,
step, ramp, noise; `cycles`, `label`, `axes`. Size with width/height.
Put several under one another with the same x and width to compare them.
)";

const char *kStyle = R"(# Style on Whiteboard

- Sketchy (hand-drawn) or clean: `sketchy` true/false per item; the board's
  own setting is the default.
- Colours by name are tuned to look right on the board in light and dark:
  red, orange, yellow, amber, green, teal, cyan, blue, indigo, purple, pink,
  grey, brown, black, white. Fills by the same names are the pale versions.
- thickness: thin, medium, bold; line: solid, dashed, dotted.
- font_size: S, M, L, XL (16, 24, 32, 48 px).
- A title: add_shape shape "title". A note to the reader: a sticky.
- Frames make slides: present with the person's Present button.
)";

struct Topic {
    const char *name;
    const char *text;
};
const QList<Topic> &topics()
{
    static const QList<Topic> t = {{"start", kStart},   {"diagrams", kDiagrams},   {"circuits", kCircuits}, {"chip", kChip},
                                   {"mermaid", kMermaid}, {"waveforms", kWaveforms}, {"style", kStyle}};
    return t;
}
}

QString instructions()
{
    return QString::fromUtf8(kStart) + QStringLiteral("\nMore: whiteboard_guide with topic diagrams, circuits, chip, mermaid, waveforms or style.\n");
}

QStringList guideTopics()
{
    QStringList names;
    for (const Topic &t : topics()) names << QString::fromLatin1(t.name);
    return names;
}

QString guide(const QString &topic)
{
    const QString want = topic.trimmed().toLower();
    for (const Topic &t : topics())
        if (want == QLatin1String(t.name) || (want.size() > 2 && QString::fromLatin1(t.name).startsWith(want))) return QString::fromUtf8(t.text);
    if (want.contains("circuit") || want.contains("gate") || want.contains("logic")) return QString::fromUtf8(kCircuits);
    if (want.contains("chip") || want.contains("soc") || want.contains("arch")) return QString::fromUtf8(kChip);
    if (want.contains("wave") || want.contains("timing")) return QString::fromUtf8(kWaveforms);
    return QString::fromUtf8(kStart);
}

QList<Skill> skills()
{
    const QString tools = QStringLiteral(
        "\n\n## Tools\nThese come from the Whiteboard MCP server (Whiteboard › Connect to AI… adds it): get_board, add_shape, add_part, "
        "connect, add_mermaid, add_template, add_waveform, update_items, move_items, arrange, delete_items, pages, search_shapes, "
        "view_board, show_items, undo, whiteboard_guide. If they aren't there, say so and suggest Whiteboard › Connect to AI….\n");
    auto body = [&](const char *a, const char *b = nullptr) {
        QString s = QString::fromUtf8(a);
        if (b) s += QStringLiteral("\n") + QString::fromUtf8(b);
        return s + tools;
    };
    return {
        {QStringLiteral("whiteboard-diagrams"), QStringLiteral("Whiteboard diagrams"),
         QStringLiteral("Draw and edit diagrams on the person's Whiteboard board (flowcharts, architecture, processes, mind maps, slides) "
                        "with the Whiteboard MCP tools. Use when asked to draw, sketch, diagram or lay something out on the whiteboard or board."),
         body(kStart, kDiagrams)},
        {QStringLiteral("whiteboard-circuits"), QStringLiteral("Whiteboard circuits"),
         QStringLiteral("Draw digital and analog circuits on Whiteboard: gates, flip-flops, MUXes, registers, counters, RAM, resistors, "
                        "transistors, op-amps, wired pin to pin with buses and net names. Use for logic diagrams and schematics on the whiteboard."),
         body(kCircuits, kStyle)},
        {QStringLiteral("whiteboard-chip-architecture"), QStringLiteral("Whiteboard chip architecture"),
         QStringLiteral("Draw chip and SoC architecture on Whiteboard: SoCs, multicore CPUs and caches, AXI and NoC fabrics, pipelines, "
                        "memory hierarchies, NPUs, clock/reset/power domains, PCIe and DDR. Use for hardware block diagrams on the whiteboard."),
         body(kChip, kCircuits)},
        {QStringLiteral("whiteboard-mermaid"), QStringLiteral("Whiteboard Mermaid"),
         QStringLiteral("Put Mermaid diagrams on Whiteboard as editable shapes linked to their text, and change them later. Use when the "
                        "person gives or wants Mermaid, or a flow/sequence/class/state/ER/gantt diagram on the whiteboard."),
         body(kMermaid)},
        {QStringLiteral("whiteboard-waveforms"), QStringLiteral("Whiteboard waveforms"),
         QStringLiteral("Draw digital timing diagrams (WaveDrom WaveJSON) and analog waves (sine, square, PWM, damped, RC…) on Whiteboard. "
                        "Use for signal timing, protocols and waveform sketches on the whiteboard."),
         body(kWaveforms)},
    };
}

QString skillFile(const Skill &s)
{
    QString d = s.description;
    d.replace(QLatin1Char('"'), QLatin1Char('\''));
    return QStringLiteral("---\nname: %1\ndescription: \"%2\"\n---\n\n%3").arg(s.name, d, s.body);
}
}
