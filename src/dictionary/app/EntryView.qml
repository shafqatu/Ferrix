import QtQuick
import Ferrix.Ui
import Ferrix.Dictionary

// The word: its name, syllables and how it's said (eSpeak NG's IPA, or
// Webster's marks), a speaker; then Meanings (WordNet's, then Webster's
// 1913), Similar words (and opposites) or Word family. A word not found
// here shows near spellings and, unless switched off, Wiktionary's meanings.
// Every word is a link. A language add-on's word shows its translations.
Item {
    id: view
    signal openSettings()
    property string tab: "meanings"
    readonly property var t: Theme.t
    readonly property var e: Dictionary.entry
    readonly property var web: Dictionary.web
    readonly property bool english: Dictionary.language === ""
    readonly property bool found: e.found === true
    readonly property bool started: (e.word || "") !== ""
    readonly property var groups: e.groups || []
    readonly property var webster: e.webster || []
    readonly property int senseCount: groups.reduce((n, g) => n + g.senses.length, 0)
    property string eText: e.word || ""
    onETextChanged: { flick.contentY = 0; showAllWebster = false }
    property bool showAllWebster: false

    function go(w) { if (!w) return; Dictionary.query = ""; Dictionary.open(w) }
    function esc(s) { return String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") }
    function links(words) { return words.map(w => "<a href=\"" + esc(w) + "\">" + esc(w) + "</a>").join(", ") }
    function copyAll() {
        if (!started) return
        let out = (e.word || "") + (e.syllables ? "  (" + e.syllables + ")" : "") + "\n"
        if (english) {
            for (const g of groups) {
                out += "\n" + g.pos + "\n"
                g.senses.forEach((s, i) => { out += (i + 1) + ". " + s.definition + (s.examples.length ? " — “" + s.examples[0] + "”" : "") + "\n" })
            }
            if (!groups.length)
                for (const b of webster) {
                    out += "\n" + b.pos + "\n"
                    b.senses.forEach((s, i) => { out += (s.number || (i + 1)) + ". " + Dictionary.plain(s.html) + "\n" })
                }
        } else {
            for (const b of (e.blocks || [])) out += "\n" + b.head + (b.pos ? " (" + b.pos + ")" : "") + "\n" + b.lines.join("\n") + "\n"
        }
        Dictionary.copy(out.trim())
        Dictionary.message(qsTr("Copied “%1”.").arg(e.word))
    }

    component Small: Text { color: Theme.c.muted; font.family: view.t.font; font.pixelSize: Theme.fs(12); wrapMode: Text.Wrap }
    component Head: Text { color: Theme.c.text; font.family: view.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold }
    component Reading: Text {
        color: Theme.c.text
        font.family: Look.serif; font.pixelSize: Theme.fs(15.5)
        wrapMode: Text.Wrap
        lineHeight: 1.2
        linkColor: Look.link
        onLinkActivated: (l) => view.go(l)
        HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
    }
    component Chip: Rectangle {
        id: chip
        property string word
        property string tag: ""
        property bool strong: false
        width: chipRow.implicitWidth + 20; height: 28
        radius: Look.square ? 0 : 14
        color: chipMouse.containsMouse ? Theme.c.hover : (strong ? Look.accentSoft : Look.chip)
        border.width: 1; border.color: Look.chipBorder
        Accessible.role: Accessible.Button
        Accessible.name: word + (tag ? ", " + tag : "")
        activeFocusOnTab: true
        Keys.onReturnPressed: view.go(word)
        Keys.onSpacePressed: view.go(word)
        Row {
            id: chipRow
            anchors.centerIn: parent
            spacing: 6
            Text { text: chip.word; color: Theme.c.text; font.family: view.t.font; font.pixelSize: Theme.fs(12.5) }
            Text { visible: chip.tag !== ""; anchors.verticalCenter: parent.verticalCenter; text: chip.tag; color: Look.pos; font.family: view.t.font; font.pixelSize: Theme.fs(10.5); font.italic: true }
        }
        Rectangle { visible: chip.activeFocus; anchors.fill: parent; anchors.margins: -3; radius: parent.radius + 3; color: "transparent"; border.width: 2; border.color: Theme.c.accent }
        MouseArea { id: chipMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: view.go(chip.word) }
    }
    component Rule: Rectangle { width: parent ? parent.width : 0; height: 1; color: Look.line }

    // ---- The bar: back, forward; copy, settings ----
    Item {
        id: bar
        x: 16; y: 12
        width: parent.width - 32; height: 32
        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6
            IconBtn { icon: "back"; tip: qsTr("Back (Alt+Left)"); enabled: Dictionary.canBack; onClicked: Dictionary.back() }
            IconBtn { icon: "forward"; tip: qsTr("Forward (Alt+Right)"); enabled: Dictionary.canForward; onClicked: Dictionary.forward() }
        }
        Row {
            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: !Dictionary.online && view.english
                text: qsTr("Offline only")
                color: Theme.c.muted; font.family: view.t.font; font.pixelSize: Theme.fs(11.5)
            }
            IconBtn { icon: "copy"; tip: qsTr("Copy the meanings (Ctrl+Shift+C)"); enabled: view.found; onClicked: view.copyAll() }
            IconBtn { icon: "gear"; tip: qsTr("Dictionary settings (Ctrl+,)"); onClicked: view.openSettings() }
        }
    }

    Flickable {
        id: flick
        anchors.top: bar.bottom; anchors.topMargin: 4
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        anchors.bottomMargin: 4
        visible: view.started
        clip: true
        contentHeight: body.implicitHeight + 40
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: body
            x: Math.max(28, (flick.width - 760) / 2); y: 10
            width: Math.min(760, flick.width - 56)
            spacing: 16

            // ---- The word ----
            Column {
                width: parent.width
                spacing: 6
                Row {
                    spacing: 14
                    Text {
                        id: headword
                        text: view.e.word || ""
                        color: Theme.c.text
                        font.family: Look.serif; font.pixelSize: Theme.fs(40); font.weight: Font.DemiBold
                        width: Math.min(implicitWidth, body.width - 200)
                        elide: Text.ElideRight
                        Accessible.role: Accessible.Heading
                        Accessible.name: text
                    }
                    IconBtn {
                        anchors.verticalCenter: headword.verticalCenter
                        visible: view.found
                        icon: "speaker"
                        primary: Dictionary.saying !== ""
                        text: Dictionary.speechState === "getting" ? (Dictionary.speechProgress > 0 ? qsTr("Getting speech… %1%").arg(Dictionary.speechProgress) : qsTr("Getting speech…")) : ""
                        tip: Dictionary.speech ? qsTr("Say “%1”").arg(view.e.word) : qsTr("Say it (speech comes as an add-on, about 11 MB, the first time)")
                        enabled: Dictionary.speechState !== "getting"
                        onClicked: Dictionary.say(view.english ? view.e.word : (view.e.blocks && view.e.blocks.length ? view.e.blocks[0].head : view.e.word))
                    }
                }
                Text {
                    width: parent.width
                    visible: text !== ""
                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    text: {
                        const bits = []
                        if (view.e.syllables && view.e.syllables !== view.e.word) bits.push(view.esc(view.e.syllables))
                        // (Webster's marks only when they're the whole word's, not "-fȧst")
                        const wp = view.webster.length ? String(view.webster[0].pronunciation || "") : ""
                        const pron = Dictionary.ipa || (wp && !wp.startsWith("-") && !wp.endsWith("-") ? wp : "")
                        if (pron) bits.push(view.esc(pron))
                        if (view.english) {
                            const pos = view.groups.map(g => g.pos)
                            if (!pos.length && view.webster.length) pos.push(view.webster[0].pos)
                            if (pos.length) bits.push("<i>" + view.esc(pos.join(", ")) + "</i>")
                        } else if (view.e.blocks && view.e.blocks.length) {
                            if (view.e.blocks[0].pron) bits.push("/" + view.esc(view.e.blocks[0].pron) + "/")
                            if (view.e.blocks[0].pos) bits.push("<i>" + view.esc(view.e.blocks[0].pos) + "</i>")
                        }
                        return bits.join("  ·  ")
                    }
                    color: Look.quote
                    font.family: Look.serif; font.pixelSize: Theme.fs(17)
                }
                Small {
                    width: parent.width
                    visible: (view.e.shownFor || "") !== ""
                    textFormat: Text.StyledText
                    text: qsTr("Shown for “%1”, a form of <b>%2</b>.").arg(view.esc(view.e.shownFor || "")).arg(view.esc(view.e.word || ""))
                }
                Reading {
                    width: parent.width
                    visible: view.english && (view.e.origin || "") !== ""
                    textFormat: Text.StyledText
                    font.pixelSize: Theme.fs(13.5)
                    color: Look.quote
                    text: "<b>" + qsTr("Origin") + "</b>  " + (view.e.origin || "")
                }
            }

            Segmented {
                visible: view.english && view.found && view.groups.length > 0
                options: [{ label: qsTr("Meanings %1").arg(view.senseCount), value: "meanings" },
                          { label: qsTr("Similar words %1").arg((view.e.similar || []).length + (view.e.opposites || []).length), value: "similar" },
                          { label: qsTr("Word family %1").arg((view.e.family || []).length), value: "family" }]
                current: view.tab
                fontSize: 12.5
                itemHeight: 28
                onPicked: (v) => view.tab = v
            }

            // ---- Meanings (WordNet) ----
            Repeater {
                model: view.english && (view.tab === "meanings" || view.groups.length === 0) ? view.groups : []
                delegate: Column {
                    id: group
                    required property var modelData
                    width: body.width
                    spacing: 10
                    Row {
                        spacing: 10
                        Text { text: group.modelData.pos; color: Look.pos; font.family: Look.serif; font.pixelSize: Theme.fs(19); font.italic: true; font.weight: Font.DemiBold }
                        Small {
                            anchors.baseline: parent.children[0].baseline
                            text: group.modelData.senses.length === 1 ? qsTr("1 meaning") : qsTr("%1 meanings").arg(group.modelData.senses.length)
                        }
                    }
                    Repeater {
                        model: group.modelData.senses
                        delegate: Item {
                            id: sense
                            required property var modelData
                            required property int index
                            width: body.width
                            height: senseCol.implicitHeight
                            Text {
                                width: 26
                                text: (sense.index + 1)
                                horizontalAlignment: Text.AlignRight
                                color: Look.pos; font.family: Look.serif; font.pixelSize: Theme.fs(15.5); font.weight: Font.DemiBold
                            }
                            Column {
                                id: senseCol
                                x: 38; width: parent.width - 38
                                spacing: 4
                                Reading { width: parent.width; text: sense.modelData.definition; textFormat: Text.PlainText }
                                Reading {
                                    width: parent.width
                                    visible: sense.modelData.examples.length > 0
                                    textFormat: Text.PlainText
                                    text: sense.modelData.examples.slice(0, 3).map(x => "“" + x + "”").join("  ·  ")
                                    color: Look.quote; font.italic: true; font.pixelSize: Theme.fs(14.5)
                                }
                                Reading {
                                    width: parent.width
                                    visible: sense.modelData.synonyms.length > 0
                                    textFormat: Text.StyledText
                                    font.family: view.t.font; font.pixelSize: Theme.fs(12.5)
                                    text: "<font color=\"" + Theme.c.muted + "\">" + qsTr("Similar:") + "</font> " + view.links(sense.modelData.synonyms)
                                }
                                Reading {
                                    width: parent.width
                                    visible: sense.modelData.opposites.length > 0
                                    textFormat: Text.StyledText
                                    font.family: view.t.font; font.pixelSize: Theme.fs(12.5)
                                    text: "<font color=\"" + Theme.c.muted + "\">" + qsTr("Opposite:") + "</font> " + view.links(sense.modelData.opposites)
                                }
                                Reading {
                                    width: parent.width
                                    visible: (sense.modelData.kindOf || "") !== "" && sense.modelData.synonyms.length === 0
                                    textFormat: Text.StyledText
                                    font.family: view.t.font; font.pixelSize: Theme.fs(12.5)
                                    text: "<font color=\"" + Theme.c.muted + "\">" + qsTr("A kind of") + "</font> " + view.links([sense.modelData.kindOf || ""])
                                }
                            }
                        }
                    }
                }
            }

            // ---- Webster's 1913 (GCIDE) ----
            Column {
                visible: view.english && (view.tab === "meanings" || view.groups.length === 0) && view.webster.length > 0
                width: body.width
                spacing: 12
                Rule { visible: view.groups.length > 0 }
                Row {
                    spacing: 10
                    PathIcon { anchors.verticalCenter: parent.verticalCenter; path: Look.icons.book; size: 16; lineWidth: 2; color: Look.pos }
                    Text { text: qsTr("Webster’s 1913"); color: Theme.c.text; font.family: Look.serif; font.pixelSize: Theme.fs(19); font.weight: Font.DemiBold }
                    Small { anchors.verticalCenter: parent.verticalCenter; text: view.groups.length ? qsTr("older meanings, phrases and notes") : qsTr("only Webster’s has this word") }
                }
                Repeater {
                    model: view.showAllWebster ? view.webster : view.webster.slice(0, 3)
                    delegate: Column {
                        id: block
                        required property var modelData
                        property bool all: false
                        readonly property var senses: modelData.senses || []
                        width: body.width
                        spacing: 6
                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            textFormat: Text.StyledText
                            // Webster's shortens a sound already given ("-fȧst" after stead): left out
                            readonly property string pron: String(block.modelData.pronunciation || "")
                            readonly property bool wholePron: pron !== "" && !pron.startsWith("-") && !pron.endsWith("-")
                            text: "<b>" + view.esc(block.modelData.syllables || block.modelData.headword) + "</b>"
                                  + (wholePron ? "  <font color=\"" + Look.quote + "\">" + view.esc(pron) + "</font>" : "")
                                  + (block.modelData.pos ? "  <i><font color=\"" + Look.pos + "\">" + view.esc(block.modelData.pos) + "</font></i>" : "")
                            color: Theme.c.text; font.family: Look.serif; font.pixelSize: Theme.fs(16.5)
                        }
                        Reading {
                            width: parent.width
                            visible: (block.modelData.origin || "") !== "" && block.modelData.origin !== view.e.origin
                            textFormat: Text.StyledText
                            font.pixelSize: Theme.fs(13.5); color: Look.quote
                            text: "<b>" + qsTr("Origin") + "</b>  " + (block.modelData.origin || "")
                        }
                        Repeater {
                            model: block.all ? block.senses : block.senses.slice(0, 6)
                            delegate: Item {
                                id: ws
                                required property var modelData
                                required property int index
                                width: body.width
                                height: wsText.implicitHeight
                                Text {
                                    width: 26
                                    text: ws.modelData.number || (block.senses.length > 1 ? String(ws.index + 1) : "•")
                                    horizontalAlignment: Text.AlignRight
                                    color: Look.pos; font.family: Look.serif; font.pixelSize: Theme.fs(14.5); font.weight: Font.DemiBold
                                }
                                Reading {
                                    id: wsText
                                    x: 38; width: parent.width - 38
                                    textFormat: Text.StyledText
                                    font.pixelSize: Theme.fs(14.5)
                                    text: (ws.modelData.label ? "<i><font color=\"" + Theme.c.muted + "\">" + view.esc(ws.modelData.label) + "</font></i>  " : "") + ws.modelData.html
                                }
                            }
                        }
                        Text {
                            visible: block.senses.length > 6
                            x: 38
                            text: block.all ? qsTr("Fewer") : qsTr("All %1 meanings").arg(block.senses.length)
                            color: Look.link; font.family: view.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold
                            MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: block.all = !block.all }
                        }
                        Repeater {
                            model: block.all || block.senses.length <= 6 ? (block.modelData.phrases || []).slice(0, 12) : []
                            delegate: Reading {
                                required property string modelData
                                x: 38; width: body.width - 38
                                textFormat: Text.StyledText
                                font.pixelSize: Theme.fs(13.5)
                                text: modelData
                            }
                        }
                        Repeater {
                            model: block.modelData.synonyms || []
                            delegate: Reading {
                                required property string modelData
                                x: 38; width: body.width - 38
                                textFormat: Text.StyledText
                                font.pixelSize: Theme.fs(13.5)
                                text: "<b>" + qsTr("Synonyms") + "</b>  " + modelData
                            }
                        }
                        Repeater {
                            model: block.modelData.notes || []
                            delegate: Reading {
                                required property string modelData
                                x: 38; width: body.width - 38
                                textFormat: Text.StyledText
                                font.pixelSize: Theme.fs(13.5); color: Look.quote
                                text: "<b>" + qsTr("Note") + "</b>  " + modelData
                            }
                        }
                    }
                }
                IconBtn {
                    visible: view.webster.length > 3 && !view.showAllWebster
                    text: qsTr("All %1 of Webster’s entries").arg(view.webster.length)
                    icon: "down"
                    onClicked: view.showAllWebster = true
                }
            }

            // ---- Similar words and opposites ----
            Column {
                visible: view.english && view.found && view.tab === "similar"
                width: body.width
                spacing: 10
                Head { text: qsTr("Similar words") }
                Small { visible: (view.e.similar || []).length === 0; text: qsTr("WordNet has no similar words for “%1”.").arg(view.e.word || "") }
                Flow {
                    width: parent.width; spacing: 6
                    Repeater { model: view.tab === "similar" ? (view.e.similar || []) : []; delegate: Chip { required property string modelData; word: modelData } }
                }
                Head { visible: (view.e.opposites || []).length > 0; topPadding: 6; text: qsTr("Opposites") }
                Flow {
                    width: parent.width; spacing: 6
                    Repeater { model: view.tab === "similar" ? (view.e.opposites || []) : []; delegate: Chip { required property string modelData; word: modelData; strong: true } }
                }
                Rule {}
                Head { text: qsTr("By meaning") }
                Repeater {
                    model: {
                        if (view.tab !== "similar") return []
                        const out = []
                        for (const g of view.groups)
                            for (const s of g.senses)
                                if (s.synonyms.length || s.opposites.length || s.similar.length) out.push({ pos: g.pos, s: s })
                        return out.slice(0, 24)
                    }
                    delegate: Column {
                        id: bm
                        required property var modelData
                        width: body.width
                        spacing: 5
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            textFormat: Text.StyledText
                            text: "<i><font color=\"" + Look.pos + "\">" + view.esc(bm.modelData.pos) + "</font></i>  " + view.esc(bm.modelData.s.definition)
                            color: Look.quote; font.family: Look.serif; font.pixelSize: Theme.fs(14)
                        }
                        Flow {
                            width: parent.width; spacing: 6
                            Repeater { model: bm.modelData.s.synonyms.concat(bm.modelData.s.similar); delegate: Chip { required property string modelData; word: modelData } }
                            Repeater { model: bm.modelData.s.opposites; delegate: Chip { required property string modelData; word: modelData; tag: qsTr("opposite"); strong: true } }
                        }
                    }
                }
            }

            // ---- Word family ----
            Column {
                visible: view.english && view.found && view.tab === "family"
                width: body.width
                spacing: 10
                Head { text: qsTr("Word family") }
                Small {
                    width: parent.width
                    text: (view.e.family || []).length ? qsTr("Words made from “%1”, or that it’s made from.").arg(view.e.word || "")
                                                       : qsTr("WordNet links no other words to “%1”.").arg(view.e.word || "")
                }
                Flow {
                    width: parent.width; spacing: 6
                    Repeater { model: view.tab === "family" ? (view.e.family || []) : []; delegate: Chip { required property var modelData; word: modelData.word; tag: modelData.pos } }
                }
            }

            // ---- A language add-on's word ----
            Repeater {
                model: !view.english && view.found ? (view.e.blocks || []) : []
                delegate: Column {
                    id: lb
                    required property var modelData
                    required property int index
                    width: body.width
                    spacing: 6
                    Rule { visible: lb.index > 0 }
                    Text {
                        visible: lb.index > 0 || lb.modelData.head.toLowerCase() !== String(view.e.word).toLowerCase()
                        text: lb.modelData.head + (lb.modelData.pos ? "  " : "")
                        color: Theme.c.text; font.family: Look.serif; font.pixelSize: Theme.fs(19); font.weight: Font.DemiBold
                    }
                    Repeater {
                        model: lb.modelData.lines.slice(0, 60)
                        delegate: Reading {
                            required property string modelData
                            required property int index
                            width: body.width
                            textFormat: Text.PlainText
                            text: modelData
                            font.pixelSize: Theme.fs(index === 0 ? 16.5 : 14.5)
                            color: index === 0 ? Theme.c.text : Look.quote
                        }
                    }
                }
            }

            // ---- Not found ----
            Column {
                visible: view.started && !view.found
                width: body.width
                spacing: 10
                Reading {
                    width: parent.width
                    textFormat: Text.StyledText
                    text: view.english ? qsTr("“%1” isn’t in the dictionaries on this computer.").arg(view.esc(view.e.query || view.e.word || ""))
                                       : qsTr("“%1” isn’t in %2.").arg(view.esc(view.e.query || view.e.word || "")).arg(view.esc(Dictionary.languageTitle))
                }
                Head { visible: (view.e.suggestions || []).length > 0; text: qsTr("Did you mean") }
                Flow {
                    width: parent.width; spacing: 6
                    Repeater { model: view.e.suggestions || []; delegate: Chip { required property string modelData; word: modelData; strong: true } }
                }
            }

            // ---- Wiktionary ----
            Rectangle {
                visible: view.english && view.started && (view.web.state || "") !== "" || (view.english && view.started && !view.found && !Dictionary.online)
                width: body.width
                height: webCol.implicitHeight + 28
                radius: Look.ir
                color: Look.card
                border.width: 1; border.color: Look.cardBorder
                Column {
                    id: webCol
                    x: 16; y: 14; width: parent.width - 32
                    spacing: 8
                    Row {
                        spacing: 8
                        PathIcon { anchors.verticalCenter: parent.verticalCenter; path: Look.icons.globe; size: 15; lineWidth: 2; color: Theme.c.text }
                        Head { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Wiktionary") }
                        Small { anchors.verticalCenter: parent.verticalCenter; visible: view.web.state === "done"; text: qsTr("online · CC BY-SA 4.0") }
                    }
                    Small {
                        width: parent.width
                        visible: text !== ""
                        text: !Dictionary.online && (view.web.state || "") === "" ? qsTr("Looking online is off, so Wiktionary wasn’t asked.")
                              : view.web.state === "asking" ? qsTr("Asking Wiktionary about “%1”…").arg(view.web.word)
                              : view.web.state === "notfound" ? qsTr("Wiktionary doesn’t have “%1” either.").arg(view.web.word)
                              : view.web.state === "offline" ? qsTr("This computer is offline, so Wiktionary couldn’t be asked.")
                              : view.web.state === "failed" ? qsTr("Wiktionary couldn’t be asked: %1").arg(view.web.detail || qsTr("no answer"))
                              : ""
                    }
                    Row {
                        visible: !Dictionary.online && (view.web.state || "") === ""
                        spacing: 8
                        IconBtn { icon: "globe"; text: qsTr("Ask Wiktionary this once"); onClicked: Dictionary.lookOnline() }
                        IconBtn { icon: "gear"; text: qsTr("Settings"); onClicked: view.openSettings() }
                    }
                    Repeater {
                        model: view.web.state === "done" ? (view.web.entries || []) : []
                        delegate: Column {
                            id: we
                            required property var modelData
                            width: webCol.width
                            spacing: 5
                            Text { text: we.modelData.pos; color: Look.pos; font.family: Look.serif; font.pixelSize: Theme.fs(16); font.italic: true; font.weight: Font.DemiBold }
                            Repeater {
                                model: we.modelData.definitions
                                delegate: Item {
                                    id: wd
                                    required property var modelData
                                    required property int index
                                    width: webCol.width
                                    height: wdCol.implicitHeight
                                    Text { width: 22; horizontalAlignment: Text.AlignRight; text: wd.index + 1; color: Look.pos; font.family: Look.serif; font.pixelSize: Theme.fs(14.5); font.weight: Font.DemiBold }
                                    Column {
                                        id: wdCol
                                        x: 32; width: parent.width - 32
                                        spacing: 3
                                        Reading { width: parent.width; textFormat: Text.PlainText; font.pixelSize: Theme.fs(14.5); text: wd.modelData.text }
                                        Repeater {
                                            model: wd.modelData.examples || []
                                            delegate: Reading { required property string modelData; width: wdCol.width; textFormat: Text.PlainText; font.italic: true; font.pixelSize: Theme.fs(13.5); color: Look.quote; text: "“" + modelData + "”" }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Text {
                        visible: view.web.state === "done" && (view.web.url || "") !== ""
                        text: qsTr("Open the page on Wiktionary")
                        color: Look.link; font.family: view.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold
                        MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: Qt.openUrlExternally(view.web.url) }
                    }
                }
            }

            // ---- Where this comes from ----
            Column {
                visible: view.started && (view.found || !view.english)
                width: body.width
                spacing: 6
                Rule {}
                Row {
                    spacing: 14
                    Small {
                        anchors.verticalCenter: parent.verticalCenter
                        text: view.english ? ((view.e.sources || []).length ? qsTr("From %1, on this computer.").arg(view.e.sources.join(qsTr(" and "))) : "")
                                           : qsTr("From FreeDict: %1, on this computer.").arg(view.e.source || view.e.title || "")
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: view.english && view.found && Dictionary.online && (view.web.state || "") === ""
                        text: qsTr("Also ask Wiktionary")
                        color: Look.link; font.family: view.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold
                        MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: Dictionary.lookOnline() }
                        Accessible.role: Accessible.Button
                        Accessible.name: text
                    }
                }
            }
        }
    }
    ScrollBar { flickable: flick; anchors.right: flick.right; anchors.top: flick.top; anchors.bottom: flick.bottom; visible: view.started }

    // ---- Before the first word ----
    Column {
        visible: !view.started
        anchors.centerIn: parent
        width: Math.min(480, parent.width - 60)
        spacing: 12
        FxIcon { anchors.horizontalCenter: parent.horizontalCenter; iconId: "dictionary"; size: 80 }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
            text: Dictionary.hasData ? qsTr("Look up a word") : qsTr("The dictionaries aren’t here")
            color: Theme.c.text; font.family: Look.serif; font.pixelSize: Theme.fs(24); font.weight: Font.DemiBold
        }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
            text: Dictionary.hasData ? qsTr("Type in the search on the left. Meanings, similar words and word families come from WordNet, older meanings and origins from Webster’s 1913, all on this computer.")
                                     : qsTr("Ferrix Dictionary reads WordNet and Webster’s 1913 from /usr/share/ferrix/dictionary, and they’re missing.")
            color: Theme.c.muted; font.family: view.t.font; font.pixelSize: Theme.fs(13); lineHeight: 1.2
        }
        Flow {
            visible: Dictionary.hasData
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width, 360)
            spacing: 6
            Repeater { model: ["serendipity", "steadfast", "ephemeral", "vault", "candour"]; delegate: Chip { required property string modelData; word: modelData } }
        }
    }
}
