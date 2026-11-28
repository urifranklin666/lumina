import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Lumina 1.0

ApplicationWindow {
    id: win
    width: 1280
    height: 800
    minimumWidth: 940
    minimumHeight: 620
    visible: true
    title: backend.dirty ? ("Lumina — " + backend.title + " *") : ("Lumina — " + backend.title)
    color: "#0b0b0e"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool codeVisible: false
    property bool exportSheetVisible: false
    property bool addLayerPopupVisible: false
    property bool confirmQuitVisible: false
    property bool quitConfirmed: false
    property int leftTab: 0       // 0 = Studio Stack, 1 = SnapKam Folder
    property int rightTab: 0      // 0 = Layer, 1 = Lens Warp, 2 = Polish
    property int codeFormatTab: 0 // 0 = SnapKam, 1 = Standalone GLES3, 2 = Shadertoy
    property real lastPointerX: -1
    property real lastPointerY: -1
    property real addPopupX: -1
    property real addPopupY: -1

    function openAddLayerPopup() {
        const w = 420
        const h = 460
        if (win.lastPointerX > 0 && win.lastPointerY > 0) {
            win.addPopupX = Math.max(16, Math.min(rootArea.width - w - 16, win.lastPointerX + 12))
            win.addPopupY = Math.max(58, Math.min(rootArea.height - h - 16, win.lastPointerY - 20))
        } else {
            win.addPopupX = (rootArea.width - w) * 0.5
            win.addPopupY = (rootArea.height - h) * 0.5
        }
        win.addLayerPopupVisible = true
    }

    readonly property bool textEditing: activeFocusItem !== null &&
        (activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit)
    readonly property int smallRadius: Math.min(4, theme.radius)

    onClosing: function(close) {
        if (backend.dirty && !win.quitConfirmed) {
            close.accepted = false
            win.confirmQuitVisible = true
        }
    }

    function requestQuit() {
        if (backend.dirty) {
            win.confirmQuitVisible = true
        } else {
            Qt.quit()
        }
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !win.textEditing; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.textEditing; onActivated: win.requestQuit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: !win.textEditing; onActivated: backend.primaryAction() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: !win.textEditing; onActivated: backend.surpriseMe() }
    Shortcut { sequence: "M"; context: Qt.ApplicationShortcut; enabled: !win.textEditing; onActivated: backend.mutate() }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; enabled: !win.textEditing; onActivated: win.codeVisible = !win.codeVisible }
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; enabled: !win.textEditing; onActivated: win.rightTab = 0 }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; enabled: !win.textEditing; onActivated: win.rightTab = 1 }
    Shortcut { sequence: "3"; context: Qt.ApplicationShortcut; enabled: !win.textEditing; onActivated: win.rightTab = 2 }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.confirmQuitVisible) win.confirmQuitVisible = false
            else if (win.helpVisible) win.helpVisible = false
            else if (win.exportSheetVisible) win.exportSheetVisible = false
            else if (win.addLayerPopupVisible) win.addLayerPopupVisible = false
            else if (win.codeVisible) win.codeVisible = false
        }
    }
    Shortcut { sequences: [StandardKey.Save]; context: Qt.ApplicationShortcut; onActivated: backend.saveToSnapKam() }
    Shortcut { sequence: "Ctrl+Shift+S"; context: Qt.ApplicationShortcut; onActivated: win.exportSheetVisible = true }
    Shortcut { sequences: [StandardKey.Open]; context: Qt.ApplicationShortcut; onActivated: backend.openGlslDialog() }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; onActivated: backend.redo() }

    // Right-to-left languages mirror the window; Translator sets layoutDirection.
    Item {
        id: rootArea
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        HoverHandler {
            id: windowHover
            onPointChanged: {
                win.lastPointerX = point.position.x
                win.lastPointerY = point.position.y
            }
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // ================= TOP STUDIO HEADER =================
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 54
                color: "#121217"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 10

                    // Brand mark
                    Rectangle {
                        width: 30
                        height: 30
                        radius: win.smallRadius
                        color: theme.accent

                        Label {
                            anchors.centerIn: parent
                            text: "✦"
                            color: theme.accentForeground
                            font.pixelSize: 16
                            font.weight: Font.Bold
                        }
                    }

                    ColumnLayout {
                        spacing: 0
                        Label {
                            text: "LUMINA"
                            color: "#fafafa"
                            font.pixelSize: 13
                            font.weight: Font.ExtraBold
                            font.letterSpacing: 1.2
                        }
                        Label {
                            text: backend.targetFileName + (backend.dirty ? " •" : "")
                            color: backend.dirty ? theme.accent : "#71717a"
                            font.pixelSize: 10
                            font.family: "monospace"
                        }
                    }

                    // Compact Effect Title input pill (never clips at header top)
                    Rectangle {
                        Layout.preferredWidth: 196
                        height: 34
                        radius: win.smallRadius
                        color: "#1a1a23"
                        border.width: titleInput.activeFocus ? 2 : 1
                        border.color: titleInput.activeFocus ? theme.accent : "#2c2c3a"

                        TextInput {
                            id: titleInput
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            verticalAlignment: TextInput.AlignVCenter
                            color: "#fafafa"
                            selectionColor: theme.accent
                            selectedTextColor: theme.accentForeground
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            clip: true
                            selectByMouse: true
                            text: backend.title
                            onEditingFinished: backend.title = text
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Creative serendipity & transport controls
                    Button {
                        Material.roundedScale: theme.radius
                        flat: true
                        text: backend.playing ? qsTr("Pause") : qsTr("Play")
                        onClicked: backend.togglePlay()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Play or pause animation (Space)")
                    }

                    Button {
                        Material.roundedScale: theme.radius
                        text: qsTr("Surprise Me")
                        onClicked: backend.surpriseMe()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Roll a random shader recipe (R)")
                    }

                    Button {
                        Material.roundedScale: theme.radius
                        flat: true
                        text: qsTr("Mutate")
                        onClicked: backend.mutate()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Gently evolve sliders by 15% (M)")
                    }

                    Button {
                        Material.roundedScale: theme.radius
                        flat: true
                        enabled: backend.canUndo
                        text: qsTr("Undo")
                        onClicked: backend.undo()
                    }

                    Button {
                        Material.roundedScale: theme.radius
                        flat: true
                        text: qsTr("GLSL Code")
                        highlighted: win.codeVisible
                        onClicked: win.codeVisible = !win.codeVisible
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Inspect generated GLSL ES 3.0 code (C)")
                    }

                    Button {
                        Material.roundedScale: theme.radius
                        flat: true
                        text: "?"
                        onClicked: win.helpVisible = !win.helpVisible
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Beginner guide & keyboard shortcuts (?)")
                    }

                    Item { Layout.fillWidth: true }

                    // Primary SnapKam CTA pill in Omarchy accent + accentForeground
                    Rectangle {
                        height: 34
                        implicitWidth: saveSnapLbl.implicitWidth + 24
                        radius: theme.radius
                        color: saveSnapArea.pressed ? Qt.darker(theme.accent, 1.15)
                             : saveSnapArea.containsMouse ? Qt.lighter(theme.accent, 1.08)
                             : theme.accent

                        Label {
                            id: saveSnapLbl
                            anchors.centerIn: parent
                            text: qsTr("Save to SnapKam")
                            color: theme.accentForeground
                            font.pixelSize: 12
                            font.weight: Font.Bold
                        }

                        MouseArea {
                            id: saveSnapArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.saveToSnapKam()
                        }

                        ToolTip.visible: saveSnapArea.containsMouse
                        ToolTip.text: qsTr("Write .glsl directly to ~/.config/snapkam/effects/ (Ctrl+S)")
                    }

                    Button {
                        Material.roundedScale: theme.radius
                        text: qsTr("Export…")
                        onClicked: win.exportSheetVisible = true
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Export .glsl file or 1080p PNG snapshot (Ctrl+Shift+S)")
                    }
                }

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: "#23232c"
                }
            }

            // ================= MAIN THREE-PANE WORKSPACE =================
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // -------- LEFT PANE: Presets, Layer Stack & SnapKam Folder --------
                Rectangle {
                    Layout.preferredWidth: 284
                    Layout.fillHeight: true
                    color: "#101015"

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Left mode switcher: Build vs SnapKam Library
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.margins: 10
                            spacing: 6

                            Repeater {
                                model: [
                                    qsTr("Build"),
                                    qsTr("SnapKam (%1)").arg(backend.snapkamEffects.length)
                                ]
                                delegate: Rectangle {
                                    required property int index
                                    required property string modelData
                                    Layout.fillWidth: true
                                    height: 30
                                    radius: win.smallRadius
                                    color: win.leftTab === index ? theme.accent : "#1a1a22"
                                    border.width: 1
                                    border.color: win.leftTab === index ? theme.accent : "#272732"

                                    Label {
                                        anchors.centerIn: parent
                                        text: parent.modelData
                                        color: win.leftTab === parent.index ? theme.accentForeground : "#d4d4d8"
                                        font.pixelSize: 12
                                        font.weight: win.leftTab === parent.index ? Font.Bold : Font.Medium
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.leftTab = parent.index
                                    }
                                }
                            }
                        }

                        // ---- Left Tab 0: Presets + Layer Stack ----
                        ColumnLayout {
                            visible: win.leftTab === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 0

                            // Starter Presets strip
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: 10
                                Layout.rightMargin: 10
                                Layout.bottomMargin: 8
                                spacing: 6

                                Label {
                                    text: qsTr("Starter Presets")
                                    color: "#a1a1aa"
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                }

                                ComboBox {
                                    id: presetCombo
                                    Layout.fillWidth: true
                                    Material.accent: theme.accent
                                    Material.roundedScale: theme.radius
                                    model: backend.presets
                                    textRole: "label"
                                    font.pixelSize: 11
                                    onActivated: function(idx) {
                                        const item = backend.presets[idx]
                                        if (item) backend.loadPreset(item.id)
                                    }
                                }
                            }

                            Rectangle { Layout.fillWidth: true; height: 1; color: "#23232c" }

                            // Layer Stack header
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.margins: 10
                                spacing: 6

                                Label {
                                    text: {
                                        void(translator.language);
                                        return qsTr("%n layers", "", backend.layers.length);
                                    }
                                    color: "#e4e4e7"
                                    font.pixelSize: 12
                                    font.weight: Font.Bold
                                    Layout.fillWidth: true
                                }

                                Button {
                                    id: addLayerBtn
                                    Material.roundedScale: theme.radius
                                    flat: true
                                    text: qsTr("+ Add Layer")
                                    font.pixelSize: 12
                                    onClicked: {
                                        if (win.addLayerPopupVisible)
                                            win.addLayerPopupVisible = false
                                        else
                                            win.openAddLayerPopup()
                                    }
                                }
                            }

                            // Layer cards list
                            ListView {
                                id: layerListView
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.leftMargin: 10
                                Layout.rightMargin: 10
                                Layout.bottomMargin: 10
                                clip: true
                                spacing: 8
                                model: backend.layers

                                delegate: Item {
                                    required property int index
                                    required property var modelData
                                    width: layerListView.width
                                    height: 82

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: theme.radius
                                        color: backend.selectedLayerIndex === parent.index ? "#1c1c26" : "#15151c"
                                        border.width: backend.selectedLayerIndex === parent.index ? 2 : 1
                                        border.color: backend.selectedLayerIndex === parent.index ? theme.accent : "#262632"

                                        MouseArea {
                                            anchors.fill: parent
                                            preventStealing: true
                                            onClicked: backend.selectLayer(parent.parent.index)
                                        }

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            spacing: 4

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                CheckBox {
                                                    Layout.preferredWidth: 28
                                                    Layout.preferredHeight: 24
                                                    Material.accent: theme.accent
                                                    checked: modelData.enabled
                                                    onToggled: backend.setLayerField(index, "enabled", checked)
                                                }

                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 0
                                                    Label {
                                                        text: modelData.name
                                                        color: modelData.enabled ? "#f4f4f5" : "#71717a"
                                                        font.pixelSize: 12
                                                        font.weight: Font.DemiBold
                                                        elide: Text.ElideRight
                                                        Layout.fillWidth: true
                                                    }
                                                    Label {
                                                        text: modelData.kind + " · " + modelData.blendMode
                                                        color: "#a1a1aa"
                                                        font.pixelSize: 10
                                                        elide: Text.ElideRight
                                                        Layout.fillWidth: true
                                                    }
                                                }

                                                ToolButton {
                                                    Layout.preferredWidth: 24
                                                    Layout.preferredHeight: 24
                                                    enabled: index > 0
                                                    text: "↑"
                                                    font.pixelSize: 12
                                                    onClicked: backend.moveLayer(index, -1)
                                                }
                                                ToolButton {
                                                    Layout.preferredWidth: 24
                                                    Layout.preferredHeight: 24
                                                    enabled: index < backend.layers.length - 1
                                                    text: "↓"
                                                    font.pixelSize: 12
                                                    onClicked: backend.moveLayer(index, 1)
                                                }
                                                ToolButton {
                                                    Layout.preferredWidth: 24
                                                    Layout.preferredHeight: 24
                                                    text: "⎘"
                                                    font.pixelSize: 12
                                                    onClicked: backend.duplicateLayer(index)
                                                    ToolTip.visible: hovered
                                                    ToolTip.text: qsTr("Duplicate layer")
                                                }
                                                ToolButton {
                                                    Layout.preferredWidth: 24
                                                    Layout.preferredHeight: 24
                                                    enabled: backend.layers.length > 1
                                                    text: "✕"
                                                    font.pixelSize: 11
                                                    onClicked: backend.removeLayer(index)
                                                    ToolTip.visible: hovered
                                                    ToolTip.text: qsTr("Remove layer")
                                                }
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                Label {
                                                    text: qsTr("Mix")
                                                    color: "#71717a"
                                                    font.pixelSize: 10
                                                }

                                                Slider {
                                                    Layout.fillWidth: true
                                                    Layout.preferredHeight: 18
                                                    Material.accent: theme.accent
                                                    from: 0.0
                                                    to: 1.0
                                                    value: modelData.opacity
                                                    onMoved: backend.setLayerField(index, "opacity", value)
                                                }

                                                Label {
                                                    text: {
                                                        void(translator.language);
                                                        return Math.round(modelData.opacity * 100).toLocaleString(Qt.locale(), 'f', 0) + "%";
                                                    }
                                                    color: "#a1a1aa"
                                                    font.pixelSize: 10
                                                    font.family: "monospace"
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // ---- Left Tab 1: Installed SnapKam Effects (`~/.config/snapkam/effects`) ----
                        ColumnLayout {
                            visible: win.leftTab === 1
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.margins: 10
                            spacing: 8

                            Label {
                                text: qsTr("Effects in SnapKam ('Yours')")
                                color: "#e4e4e7"
                                font.pixelSize: 12
                                font.weight: Font.Bold
                            }

                            Label {
                                text: backend.snapkamFolder
                                color: "#71717a"
                                font.pixelSize: 10
                                font.family: "monospace"
                                wrapMode: Text.WrapAnywhere
                                Layout.fillWidth: true
                            }

                            Button {
                                Layout.fillWidth: true
                                Material.roundedScale: theme.radius
                                text: qsTr("Open .glsl File…")
                                onClicked: backend.openGlslDialog()
                            }

                            ListView {
                                id: snapkamList
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 6
                                model: backend.snapkamEffects

                                delegate: Item {
                                    required property var modelData
                                    width: snapkamList.width
                                    height: 52

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: theme.radius
                                        color: "#16161e"
                                        border.width: 1
                                        border.color: "#272733"

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            spacing: 8

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Label {
                                                    text: modelData.name
                                                    color: "#f4f4f5"
                                                    font.pixelSize: 12
                                                    font.weight: Font.DemiBold
                                                    elide: Text.ElideRight
                                                    Layout.fillWidth: true
                                                }
                                                Label {
                                                    text: modelData.fileName
                                                    color: "#71717a"
                                                    font.pixelSize: 10
                                                    font.family: "monospace"
                                                    elide: Text.ElideRight
                                                    Layout.fillWidth: true
                                                }
                                            }

                                            Rectangle {
                                                radius: win.smallRadius
                                                color: modelData.hasRecipe ? "#1e293b" : "#27272a"
                                                implicitWidth: badgeText.implicitWidth + 10
                                                implicitHeight: 20

                                                Label {
                                                    id: badgeText
                                                    anchors.centerIn: parent
                                                    text: modelData.hasRecipe ? qsTr("Visual") : qsTr("GLSL")
                                                    color: modelData.hasRecipe ? theme.accent : "#a1a1aa"
                                                    font.pixelSize: 10
                                                }
                                            }
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            preventStealing: true
                                            onClicked: backend.loadGlslFile(modelData.path)
                                        }
                                    }
                                }

                                Label {
                                    anchors.centerIn: parent
                                    visible: backend.snapkamEffects.length === 0
                                    width: parent.width - 24
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.WordWrap
                                    text: qsTr("No custom SnapKam effects yet.\nClick 'Save to SnapKam' to install your first shader!")
                                    color: "#71717a"
                                    font.pixelSize: 12
                                }
                            }
                        }
                    }

                    Rectangle {
                        anchors.right: parent.right
                        width: 1
                        height: parent.height
                        color: "#23232c"
                    }
                }

                // -------- CENTER PANE: Live Preview Canvas + Code Drawer --------
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 0

                    // Preview Backdrop & SnapKam Mask toolbar
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 42
                        color: "#111116"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 8

                            Label {
                                text: qsTr("Preview:")
                                color: "#a1a1aa"
                                font.pixelSize: 11
                            }

                            Repeater {
                                model: [
                                    { mode: 0, label: qsTr("Portrait") },
                                    { mode: 1, label: qsTr("Grid") },
                                    { mode: 2, label: qsTr("Dark") }
                                ]
                                delegate: Rectangle {
                                    required property var modelData
                                    height: 26
                                    implicitWidth: modeLabel.implicitWidth + 16
                                    radius: win.smallRadius
                                    color: backend.backdropMode === modelData.mode ? theme.accent : "#1b1b24"

                                    Label {
                                        id: modeLabel
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: backend.backdropMode === modelData.mode ? theme.accentForeground : "#d4d4d8"
                                        font.pixelSize: 11
                                        font.weight: Font.Medium
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.backdropMode = modelData.mode
                                    }
                                }
                            }

                            Rectangle {
                                height: 26
                                implicitWidth: photoBtnLbl.implicitWidth + 16
                                radius: win.smallRadius
                                color: backend.backdropMode === 3 ? theme.accent : "#1b1b24"

                                Label {
                                    id: photoBtnLbl
                                    anchors.centerIn: parent
                                    text: qsTr("Photo…")
                                    color: backend.backdropMode === 3 ? theme.accentForeground : "#d4d4d8"
                                    font.pixelSize: 11
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.openBackdropDialog()
                                }
                            }

                            Rectangle {
                                visible: backend.cameras.length > 0
                                height: 26
                                implicitWidth: camBtnLbl.implicitWidth + 16
                                radius: win.smallRadius
                                color: backend.backdropMode === 4 ? theme.accent : "#1b1b24"

                                Label {
                                    id: camBtnLbl
                                    anchors.centerIn: parent
                                    text: qsTr("Webcam")
                                    color: backend.backdropMode === 4 ? theme.accentForeground : "#d4d4d8"
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        backend.refreshCameras()
                                        backend.backdropMode = 4
                                    }
                                }
                            }

                            ComboBox {
                                id: cameraPicker
                                visible: backend.backdropMode === 4 && backend.cameras.length > 0
                                Layout.preferredWidth: 175
                                Layout.preferredHeight: 30
                                Material.accent: theme.accent
                                Material.roundedScale: theme.radius
                                model: backend.cameras
                                textRole: "description"
                                font.pixelSize: 11
                                currentIndex: backend.selectedCameraIndex
                                onActivated: function(idx) {
                                    backend.selectedCameraIndex = idx
                                }
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Choose which webcam device to preview")
                            }

                            ToolButton {
                                visible: backend.backdropMode === 4
                                Layout.preferredWidth: 26
                                Layout.preferredHeight: 26
                                text: "↻"
                                font.pixelSize: 13
                                onClicked: backend.refreshCameras()
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Rescan connected webcams")
                            }

                            Item { Layout.fillWidth: true }

                            // SnapKam `uWhere` segmentation preview switcher
                            Label {
                                text: qsTr("On:")
                                color: "#a1a1aa"
                                font.pixelSize: 11
                            }

                            Repeater {
                                model: [
                                    { whereVal: 0, label: qsTr("All") },
                                    { whereVal: 1, label: qsTr("Person") },
                                    { whereVal: 2, label: qsTr("Background") }
                                ]
                                delegate: Rectangle {
                                    required property var modelData
                                    height: 26
                                    implicitWidth: whereLbl.implicitWidth + 14
                                    radius: win.smallRadius
                                    color: backend.whereMode === modelData.whereVal ? "#272736" : "transparent"
                                    border.width: 1
                                    border.color: backend.whereMode === modelData.whereVal ? theme.accent : "#272732"

                                    Label {
                                        id: whereLbl
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: backend.whereMode === modelData.whereVal ? theme.accent : "#a1a1aa"
                                        font.pixelSize: 11
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.whereMode = modelData.whereVal
                                    }
                                }
                            }

                            Label {
                                text: {
                                    void(translator.language);
                                    return qsTr("%1 FPS").arg(backend.fps.toLocaleString(Qt.locale(), 'f', 0));
                                }
                                color: "#71717a"
                                font.pixelSize: 11
                                font.family: "monospace"
                            }
                        }

                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 1
                            color: "#23232c"
                        }
                    }

                    // Custom code mode notice bar
                    Rectangle {
                        visible: backend.customCodeMode
                        Layout.fillWidth: true
                        Layout.preferredHeight: 34
                        color: "#1e1b4b"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            Label {
                                text: qsTr("Previewing custom GLSL code directly. Moving any visual slider returns to Layer Builder.")
                                color: "#e0e7ff"
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Button {
                                flat: true
                                text: qsTr("Use Visual Sliders")
                                font.pixelSize: 11
                                onClicked: backend.exitCustomCodeMode()
                            }
                        }
                    }

                    // Helpful banner when an opaque generative preset hides the webcam/portrait in 'All' mode
                    Rectangle {
                        visible: !backend.customCodeMode && backend.cameraOccluded && backend.whereMode === 0 && backend.backdropMode !== 2
                        Layout.fillWidth: true
                        Layout.preferredHeight: 34
                        color: "#181824"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 8

                            Label {
                                text: qsTr("This generative layer is 100% opaque — blend it over your camera or switch 'On:' to Background.")
                                color: "#d4d4d8"
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Button {
                                flat: true
                                text: qsTr("Blend Over Camera")
                                font.pixelSize: 11
                                onClicked: backend.blendOverCamera()
                            }

                            Button {
                                flat: true
                                text: qsTr("Use as Background")
                                font.pixelSize: 11
                                onClicked: backend.whereMode = 2
                            }
                        }
                    }

                    // Live GPU Shader Canvas
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        PreviewItem {
                            id: previewCanvas
                            anchors.fill: parent
                            frame: backend.frame

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.reseed()
                            }
                        }

                        // Compiler error banner (reported right in the window, never silent)
                        Rectangle {
                            visible: backend.shaderError.length > 0
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: 12
                            implicitHeight: errCol.implicitHeight + 20
                            radius: theme.radius
                            color: "#3b0a14"
                            border.width: 1
                            border.color: "#f43f5e"

                            ColumnLayout {
                                id: errCol
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 4

                                Label {
                                    text: qsTr("GLSL Shader Error")
                                    color: "#fda4af"
                                    font.pixelSize: 12
                                    font.weight: Font.Bold
                                }
                                Label {
                                    text: backend.shaderError
                                    color: "#ffe4e6"
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    wrapMode: Text.WrapAnywhere
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }

                    // Collapsible Live GLSL Code Drawer (`C`)
                    Rectangle {
                        visible: win.codeVisible
                        Layout.fillWidth: true
                        Layout.preferredHeight: 240
                        color: "#0d0d12"

                        Rectangle {
                            anchors.top: parent.top
                            width: parent.width
                            height: 1
                            color: "#272732"
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: 12
                                Layout.rightMargin: 12
                                Layout.preferredHeight: 36
                                spacing: 8

                                Repeater {
                                    model: [
                                        qsTr("SnapKam (.glsl)"),
                                        qsTr("Standalone GLES 3.0"),
                                        qsTr("Shadertoy")
                                    ]
                                    delegate: Button {
                                        required property int index
                                        required property string modelData
                                        flat: win.codeFormatTab !== index
                                        text: modelData
                                        font.pixelSize: 11
                                        onClicked: win.codeFormatTab = index
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                Button {
                                    flat: true
                                    text: qsTr("Copy Code")
                                    font.pixelSize: 11
                                    onClicked: backend.copyCode(win.codeFormatTab)
                                }

                                ToolButton {
                                    text: "✕"
                                    font.pixelSize: 12
                                    onClicked: win.codeVisible = false
                                }
                            }

                            ScrollView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true

                                TextArea {
                                    id: codeEditor
                                    readOnly: win.codeFormatTab !== 0
                                    selectByMouse: true
                                    font.family: "monospace"
                                    font.pixelSize: 11
                                    color: "#e4e4e7"
                                    background: Rectangle { color: "#09090d" }
                                    text: win.codeFormatTab === 0 ? backend.generatedGlsl
                                        : win.codeFormatTab === 1 ? backend.standaloneGlsl
                                                                  : backend.shadertoyGlsl
                                    onTextEdited: {
                                        if (win.codeFormatTab === 0)
                                            backend.setCustomGlsl(text)
                                    }
                                }
                            }
                        }
                    }

                    // Bottom SnapKam Strength & Status Strip
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        color: "#121217"

                        Rectangle {
                            anchors.top: parent.top
                            width: parent.width
                            height: 1
                            color: "#23232c"
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 14

                            Label {
                                text: qsTr("SnapKam Strength")
                                color: "#d4d4d8"
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }

                            Slider {
                                Layout.preferredWidth: 110
                                Material.accent: theme.accent
                                from: 0.0
                                to: 1.0
                                value: backend.strength
                                onMoved: backend.strength = value
                            }

                            Label {
                                text: {
                                    void(translator.language);
                                    return Math.round(backend.strength * 100).toLocaleString(Qt.locale(), 'f', 0) + "%";
                                }
                                color: theme.accent
                                font.pixelSize: 11
                                font.family: "monospace"
                            }

                            Label {
                                text: qsTr("Speed")
                                color: "#a1a1aa"
                                font.pixelSize: 11
                            }

                            Slider {
                                Layout.preferredWidth: 80
                                Material.accent: theme.accent
                                from: 0.0
                                to: 3.0
                                value: backend.speed
                                onMoved: backend.speed = value
                            }

                            Button {
                                flat: true
                                text: qsTr("Reseed")
                                font.pixelSize: 11
                                onClicked: backend.reseed()
                            }

                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignRight
                                elide: Text.ElideMiddle
                                text: backend.statusMessage.length > 0
                                    ? backend.statusMessage
                                    : qsTr("Click the picture to roll a fresh seed · Ready for SnapKam")
                                color: backend.statusIsError ? "#fb7185" : "#a1a1aa"
                                font.pixelSize: 11
                            }
                        }
                    }
                }

                // -------- RIGHT PANE: Visual Layer, Warp & Polish Controls --------
                Rectangle {
                    Layout.preferredWidth: 332
                    Layout.fillHeight: true
                    color: "#101015"

                    Rectangle {
                        anchors.left: parent.left
                        width: 1
                        height: parent.height
                        color: "#23232c"
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Right tab bar: 1 Layer | 2 Lens Warp | 3 Polish
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.margins: 10
                            spacing: 6

                            Repeater {
                                model: [
                                    qsTr("Layer"),
                                    qsTr("Lens Warp"),
                                    qsTr("Polish")
                                ]
                                delegate: Rectangle {
                                    required property int index
                                    required property string modelData
                                    Layout.fillWidth: true
                                    height: 30
                                    radius: win.smallRadius
                                    color: win.rightTab === index ? theme.accent : "#1a1a22"
                                    border.width: 1
                                    border.color: win.rightTab === index ? theme.accent : "#272732"

                                    Label {
                                        anchors.centerIn: parent
                                        text: parent.modelData
                                        color: win.rightTab === parent.index ? theme.accentForeground : "#d4d4d8"
                                        font.pixelSize: 12
                                        font.weight: win.rightTab === parent.index ? Font.Bold : Font.Medium
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.rightTab = parent.index
                                    }
                                }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#23232c" }

                        // Scrollable inspector controls
                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            contentWidth: availableWidth
                            clip: true

                            ColumnLayout {
                                width: parent.width
                                spacing: 12

                                // ===== TAB 0: SELECTED LAYER =====
                                ColumnLayout {
                                    visible: win.rightTab === 0
                                    Layout.fillWidth: true
                                    Layout.margins: 14
                                    spacing: 12

                                    TextField {
                                        Layout.fillWidth: true
                                        Material.accent: theme.accent
                                        Material.roundedScale: theme.radius
                                        placeholderText: qsTr("Layer Name")
                                        text: backend.selectedLayer.name || ""
                                        font.pixelSize: 12
                                        selectByMouse: true
                                        onEditingFinished: backend.setLayerField(backend.selectedLayerIndex, "name", text)
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        ComboBox {
                                            Layout.fillWidth: true
                                            Material.accent: theme.accent
                                            Material.roundedScale: theme.radius
                                            model: backend.layerKinds
                                            textRole: "name"
                                            valueRole: "id"
                                            font.pixelSize: 12
                                            currentIndex: {
                                                const k = backend.selectedLayer.kind
                                                for (let i = 0; i < backend.layerKinds.length; ++i)
                                                    if (backend.layerKinds[i].id === k) return i
                                                return 0
                                            }
                                            onActivated: function(idx) {
                                                backend.setLayerField(backend.selectedLayerIndex, "kind", backend.layerKinds[idx].id)
                                            }
                                        }

                                        ComboBox {
                                            Layout.preferredWidth: 118
                                            Material.accent: theme.accent
                                            Material.roundedScale: theme.radius
                                            model: backend.blendModes
                                            textRole: "name"
                                            valueRole: "id"
                                            font.pixelSize: 12
                                            currentIndex: {
                                                const b = backend.selectedLayer.blendMode
                                                for (let i = 0; i < backend.blendModes.length; ++i)
                                                    if (backend.blendModes[i].id === b) return i
                                                return 0
                                            }
                                            onActivated: function(idx) {
                                                backend.setLayerField(backend.selectedLayerIndex, "blendMode", backend.blendModes[idx].id)
                                            }
                                        }
                                    }

                                    // Color Palette Swatches
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Label {
                                            text: qsTr("Color Palette")
                                            color: "#e4e4e7"
                                            font.pixelSize: 12
                                            font.weight: Font.Bold
                                            Layout.fillWidth: true
                                        }
                                        CheckBox {
                                            Material.accent: theme.accent
                                            text: qsTr("Invert")
                                            font.pixelSize: 11
                                            checked: Boolean(backend.selectedLayer.invertPalette)
                                            onToggled: backend.setLayerField(backend.selectedLayerIndex, "invertPalette", checked)
                                        }
                                    }

                                    GridLayout {
                                        Layout.fillWidth: true
                                        columns: 2
                                        columnSpacing: 6
                                        rowSpacing: 6

                                        Repeater {
                                            model: backend.palettes
                                            delegate: Rectangle {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                height: 40
                                                radius: win.smallRadius
                                                color: backend.selectedLayer.paletteId === modelData.id ? "#20202c" : "#16161e"
                                                border.width: backend.selectedLayer.paletteId === modelData.id ? 2 : 1
                                                border.color: backend.selectedLayer.paletteId === modelData.id ? theme.accent : "#272732"

                                                ColumnLayout {
                                                    anchors.fill: parent
                                                    anchors.margins: 6
                                                    spacing: 3

                                                    Label {
                                                        text: modelData.name
                                                        color: "#f4f4f5"
                                                        font.pixelSize: 10
                                                        font.weight: Font.Medium
                                                        elide: Text.ElideRight
                                                        Layout.fillWidth: true
                                                    }

                                                    RowLayout {
                                                        Layout.fillWidth: true
                                                        Layout.fillHeight: true
                                                        spacing: 0
                                                        Repeater {
                                                            model: modelData.stops
                                                            delegate: Rectangle {
                                                                required property string modelData
                                                                Layout.fillWidth: true
                                                                Layout.fillHeight: true
                                                                color: modelData
                                                            }
                                                        }
                                                    }
                                                }

                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    preventStealing: true
                                                    onClicked: backend.setLayerField(backend.selectedLayerIndex, "paletteId", modelData.id)
                                                }
                                            }
                                        }
                                    }

                                    StudioSlider {
                                        label: qsTr("Pattern Size")
                                        hint: qsTr("Zoom the pattern in or out")
                                        from: 0.3; to: 8.0; stepSize: 0.05
                                        value: backend.selectedLayer.scale ?? 2.5
                                        onMoved: function(v) { backend.setLayerField(backend.selectedLayerIndex, "scale", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Layer Speed")
                                        hint: qsTr("How fast this layer flows and animates")
                                        from: 0.0; to: 3.0; stepSize: 0.05
                                        value: backend.selectedLayer.speed ?? 1.0
                                        onMoved: function(v) { backend.setLayerField(backend.selectedLayerIndex, "speed", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Glow & Radiance")
                                        hint: qsTr("Boost brightness and neon energy")
                                        from: 0.3; to: 3.0; stepSize: 0.05
                                        value: backend.selectedLayer.glow ?? 1.2
                                        onMoved: function(v) { backend.setLayerField(backend.selectedLayerIndex, "glow", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Liquid Flow / Warp")
                                        hint: qsTr("Bend shapes into organic marble swirls")
                                        from: 0.0; to: 2.5; stepSize: 0.05
                                        value: backend.selectedLayer.warp ?? 0.6
                                        onMoved: function(v) { backend.setLayerField(backend.selectedLayerIndex, "warp", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Edge Crispness")
                                        hint: qsTr("Soft mist on the left, sharp contours on the right")
                                        from: 0.25; to: 2.8; stepSize: 0.05
                                        value: backend.selectedLayer.sharpness ?? 1.0
                                        onMoved: function(v) { backend.setLayerField(backend.selectedLayerIndex, "sharpness", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Detail Octaves")
                                        hint: qsTr("Number of fine texture harmonics")
                                        from: 1; to: 6; stepSize: 1; decimals: 0
                                        value: backend.selectedLayer.detail ?? 4
                                        onMoved: function(v) { backend.setLayerField(backend.selectedLayerIndex, "detail", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Color Cycles")
                                        hint: qsTr("How many rainbow bands repeat across the layer")
                                        from: 0.5; to: 6.0; stepSize: 0.1
                                        value: backend.selectedLayer.colorCycles ?? 2.0
                                        onMoved: function(v) { backend.setLayerField(backend.selectedLayerIndex, "colorCycles", v) }
                                    }
                                }

                                // ===== TAB 1: LENS & SPACE WARP =====
                                ColumnLayout {
                                    visible: win.rightTab === 1
                                    Layout.fillWidth: true
                                    Layout.margins: 14
                                    spacing: 12

                                    Label {
                                        text: qsTr("Kaleidoscope Mirrors")
                                        color: "#e4e4e7"
                                        font.pixelSize: 12
                                        font.weight: Font.Bold
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Repeater {
                                            model: [0, 2, 4, 6, 8, 12]
                                            delegate: Rectangle {
                                                required property int modelData
                                                Layout.fillWidth: true
                                                height: 28
                                                radius: win.smallRadius
                                                color: backend.warp.mirrorWedges === modelData ? theme.accent : "#1a1a23"
                                                border.width: 1
                                                border.color: backend.warp.mirrorWedges === modelData ? theme.accent : "#272732"

                                                Label {
                                                    anchors.centerIn: parent
                                                    text: modelData === 0 ? qsTr("Off") : (modelData + "×")
                                                    color: backend.warp.mirrorWedges === modelData ? theme.accentForeground : "#d4d4d8"
                                                    font.pixelSize: 11
                                                    font.weight: Font.DemiBold
                                                }
                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    preventStealing: true
                                                    onClicked: backend.setWarpField("mirrorWedges", modelData)
                                                }
                                            }
                                        }
                                    }

                                    StudioSlider {
                                        label: qsTr("Swirl / Vortex Twist")
                                        hint: qsTr("Spiral the picture around its center")
                                        from: -3.0; to: 3.0; stepSize: 0.05
                                        value: backend.warp.swirl ?? 0.0
                                        onMoved: function(v) { backend.setWarpField("swirl", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Liquid Ripple")
                                        hint: qsTr("Gentle water waves across the frame")
                                        from: 0.0; to: 1.0; stepSize: 0.02
                                        value: backend.warp.ripple ?? 0.0
                                        onMoved: function(v) { backend.setWarpField("ripple", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Fisheye Lens")
                                        hint: qsTr("Wide-angle bubble or pinch distortion")
                                        from: -0.7; to: 0.9; stepSize: 0.02
                                        value: backend.warp.fisheye ?? 0.0
                                        onMoved: function(v) { backend.setWarpField("fisheye", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("VHS Tape Tear")
                                        hint: qsTr("Horizontal analog glitch bands")
                                        from: 0.0; to: 1.0; stepSize: 0.02
                                        value: backend.warp.tapeTear ?? 0.0
                                        onMoved: function(v) { backend.setWarpField("tapeTear", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Pixel Mosaic")
                                        hint: qsTr("0 = sharp HD, lower numbers = chunky retro blocks")
                                        from: 0; to: 160; stepSize: 8; decimals: 0
                                        value: backend.warp.pixelate ?? 0
                                        onMoved: function(v) { backend.setWarpField("pixelate", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Camera Zoom")
                                        from: 0.5; to: 2.5; stepSize: 0.05; suffix: "×"
                                        value: backend.warp.zoom ?? 1.0
                                        onMoved: function(v) { backend.setWarpField("zoom", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Auto-Spin")
                                        hint: qsTr("Continuously rotate space")
                                        from: -1.5; to: 1.5; stepSize: 0.05
                                        value: backend.warp.spinSpeed ?? 0.0
                                        onMoved: function(v) { backend.setWarpField("spinSpeed", v) }
                                    }

                                    Button {
                                        Layout.fillWidth: true
                                        Material.roundedScale: theme.radius
                                        flat: true
                                        text: qsTr("Reset Lens Warp")
                                        onClicked: backend.resetWarp()
                                    }
                                }

                                // ===== TAB 2: MASTER POLISH =====
                                ColumnLayout {
                                    visible: win.rightTab === 2
                                    Layout.fillWidth: true
                                    Layout.margins: 14
                                    spacing: 12

                                    StudioSlider {
                                        label: qsTr("Prism RGB Split")
                                        hint: qsTr("Chromatic lens fringing toward screen edges")
                                        from: 0.0; to: 1.0; stepSize: 0.02
                                        value: backend.polish.rgbSplit ?? 0.15
                                        onMoved: function(v) { backend.setPolishField("rgbSplit", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Neon Bloom")
                                        hint: qsTr("Soft dreamy halo on bright highlights")
                                        from: 0.0; to: 1.5; stepSize: 0.03
                                        value: backend.polish.bloom ?? 0.25
                                        onMoved: function(v) { backend.setPolishField("bloom", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("CRT Scanlines")
                                        hint: qsTr("Retro monitor raster lines")
                                        from: 0.0; to: 1.0; stepSize: 0.02
                                        value: backend.polish.scanlines ?? 0.0
                                        onMoved: function(v) { backend.setPolishField("scanlines", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Film Grain")
                                        hint: qsTr("Subtle cinema texture")
                                        from: 0.0; to: 0.35; stepSize: 0.01
                                        value: backend.polish.grain ?? 0.03
                                        onMoved: function(v) { backend.setPolishField("grain", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Vignette")
                                        hint: qsTr("Darken outer corners to frame the subject")
                                        from: 0.0; to: 1.0; stepSize: 0.02
                                        value: backend.polish.vignette ?? 0.25
                                        onMoved: function(v) { backend.setPolishField("vignette", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Contrast")
                                        from: 0.6; to: 1.8; stepSize: 0.02
                                        value: backend.polish.contrast ?? 1.05
                                        onMoved: function(v) { backend.setPolishField("contrast", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Color Saturation")
                                        from: 0.0; to: 2.0; stepSize: 0.02
                                        value: backend.polish.saturation ?? 1.1
                                        onMoved: function(v) { backend.setPolishField("saturation", v) }
                                    }

                                    StudioSlider {
                                        label: qsTr("Master Hue Turn")
                                        from: 0.0; to: 1.0; stepSize: 0.01
                                        value: backend.polish.hueTurn ?? 0.0
                                        onMoved: function(v) { backend.setPolishField("hueTurn", v) }
                                    }

                                    Button {
                                        Layout.fillWidth: true
                                        Material.roundedScale: theme.radius
                                        flat: true
                                        text: qsTr("Reset Master Polish")
                                        onClicked: backend.resetPolish()
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // ================= ADD LAYER OVERLAY (placed near pointer when inside window) =================
        Rectangle {
            visible: win.addLayerPopupVisible
            anchors.fill: parent
            color: "#80000000"

            MouseArea {
                anchors.fill: parent
                onClicked: win.addLayerPopupVisible = false
            }

            Rectangle {
                id: addCard
                width: 420
                height: 460
                x: win.addPopupX >= 0
                    ? Math.max(16, Math.min(rootArea.width - width - 16, win.addPopupX))
                    : (rootArea.width - width) * 0.5
                y: win.addPopupY >= 0
                    ? Math.max(58, Math.min(rootArea.height - height - 16, win.addPopupY))
                    : (rootArea.height - height) * 0.5
                radius: theme.radius
                color: "#16161d"
                border.width: 1
                border.color: theme.accent

                // Absorb clicks inside the card so margins/scrollbars never dismiss the popup.
                MouseArea {
                    anchors.fill: parent
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Choose a Visual Layer")
                            color: "#fafafa"
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            Layout.fillWidth: true
                        }
                        ToolButton {
                            text: "✕"
                            font.pixelSize: 12
                            onClicked: win.addLayerPopupVisible = false
                        }
                    }

                    ListView {
                        id: kindPickerList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 6
                        model: backend.layerKinds

                        delegate: Item {
                            required property var modelData
                            width: kindPickerList.width
                            height: 50

                            Rectangle {
                                anchors.fill: parent
                                radius: win.smallRadius
                                color: kindItemMouse.containsMouse ? "#272736" : "#1f1f29"
                                border.width: 1
                                border.color: kindItemMouse.containsMouse ? theme.accent : "#2e2e3d"

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 2
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Label {
                                            text: modelData.name
                                            color: theme.accent
                                            font.pixelSize: 12
                                            font.weight: Font.Bold
                                            Layout.fillWidth: true
                                        }
                                        Label {
                                            text: modelData.role || ""
                                            color: "#a1a1aa"
                                            font.pixelSize: 10
                                            font.family: "monospace"
                                        }
                                    }
                                    Label {
                                        text: modelData.hint
                                        color: "#a1a1aa"
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }

                                MouseArea {
                                    id: kindItemMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    preventStealing: true
                                    onClicked: {
                                        backend.addLayer(modelData.id)
                                        win.addLayerPopupVisible = false
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // ================= EXPORT DIALOG OVERLAY =================
        Rectangle {
            visible: win.exportSheetVisible
            anchors.fill: parent
            color: "#99000000"

            MouseArea {
                anchors.fill: parent
                onClicked: win.exportSheetVisible = false
            }

            Rectangle {
                width: 500
                implicitHeight: exportCol.implicitHeight + 32
                anchors.centerIn: parent
                radius: theme.radius
                color: "#16161d"
                border.width: 1
                border.color: "#323242"

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: exportCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Export Shader & Snapshot")
                            color: "#fafafa"
                            font.pixelSize: 15
                            font.weight: Font.Bold
                            Layout.fillWidth: true
                        }
                        ToolButton {
                            text: "✕"
                            font.pixelSize: 12
                            onClicked: win.exportSheetVisible = false
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 36
                        radius: theme.radius
                        color: theme.accent

                        Label {
                            anchors.centerIn: parent
                            text: qsTr("Install Directly into SnapKam (%1)").arg(backend.targetFileName)
                            color: theme.accentForeground
                            font.pixelSize: 12
                            font.weight: Font.Bold
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                backend.saveToSnapKam()
                                win.exportSheetVisible = false
                            }
                        }
                    }

                    Button {
                        Layout.fillWidth: true
                        Material.roundedScale: theme.radius
                        text: qsTr("Save SnapKam .glsl File As…")
                        onClicked: {
                            win.exportSheetVisible = false
                            backend.exportGlslDialog(0)
                        }
                    }

                    Button {
                        Layout.fillWidth: true
                        Material.roundedScale: theme.radius
                        text: qsTr("Save Standalone OpenGL ES 3.0 .glsl File As…")
                        onClicked: {
                            win.exportSheetVisible = false
                            backend.exportGlslDialog(1)
                        }
                    }

                    Button {
                        Layout.fillWidth: true
                        Material.roundedScale: theme.radius
                        text: qsTr("Save Shadertoy .glsl File As…")
                        onClicked: {
                            win.exportSheetVisible = false
                            backend.exportGlslDialog(2)
                        }
                    }

                    Button {
                        Layout.fillWidth: true
                        Material.roundedScale: theme.radius
                        text: qsTr("Save 1080p PNG Frame Snapshot…")
                        onClicked: {
                            win.exportSheetVisible = false
                            backend.saveSnapshotDialog()
                        }
                    }
                }
            }
        }

        // ================= KEYBOARD SHORTCUTS & BEGINNER GUIDE OVERLAY (`?`) =================
        Rectangle {
            visible: win.helpVisible
            anchors.fill: parent
            color: "#ad000000"

            MouseArea {
                anchors.fill: parent
                onClicked: win.helpVisible = false
            }

            Rectangle {
                width: 600
                implicitHeight: helpCol.implicitHeight + 36
                anchors.centerIn: parent
                radius: theme.radius
                color: "#16161d"
                border.width: 1
                border.color: theme.accent

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: helpCol
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("How Lumina + SnapKam Work Together")
                            color: "#fafafa"
                            font.pixelSize: 15
                            font.weight: Font.Bold
                            Layout.fillWidth: true
                        }
                        ToolButton {
                            text: "✕"
                            font.pixelSize: 12
                            onClicked: win.helpVisible = false
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: "#d4d4d8"
                        font.pixelSize: 12
                        text: qsTr("Stack visual layers on the left, bend space in Lens Warp, and tune colors on the right. Press 'Save to SnapKam' (Ctrl+S) and your effect appears immediately inside SnapKam under Effects → Yours!")
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: "#272733" }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 18
                        rowSpacing: 6

                        Repeater {
                            model: [
                                ["Space", qsTr("Play / Pause animation")],
                                ["Ctrl+S", qsTr("Save .glsl straight into SnapKam")],
                                ["Ctrl+Shift+S", qsTr("Export .glsl or PNG snapshot")],
                                ["Ctrl+O", qsTr("Open an existing .glsl file")],
                                ["R", qsTr("Surprise Me (random recipe)")],
                                ["M", qsTr("Mutate current sliders by 15%")],
                                ["C", qsTr("Toggle live GLSL code drawer")],
                                ["1 / 2 / 3", qsTr("Switch Layer / Warp / Polish tabs")],
                                ["Ctrl+Z / Ctrl+Shift+Z", qsTr("Undo / Redo")],
                                ["? / Q", qsTr("Toggle this guide / Quit")]
                            ]
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 8
                                Rectangle {
                                    radius: win.smallRadius
                                    color: "#242430"
                                    implicitWidth: keyLbl.implicitWidth + 12
                                    implicitHeight: 22
                                    Label {
                                        id: keyLbl
                                        anchors.centerIn: parent
                                        text: modelData[0]
                                        color: theme.accent
                                        font.pixelSize: 11
                                        font.family: "monospace"
                                    }
                                }
                                Label {
                                    text: modelData[1]
                                    color: "#e4e4e7"
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }
            }
        }

        // ================= UNSAVED WORK QUIT PROMPT (`Q`) =================
        Rectangle {
            visible: win.confirmQuitVisible
            anchors.fill: parent
            color: "#ad000000"

            Rectangle {
                width: 420
                implicitHeight: quitCol.implicitHeight + 32
                anchors.centerIn: parent
                radius: theme.radius
                color: "#16161d"
                border.width: 1
                border.color: "#f43f5e"

                ColumnLayout {
                    id: quitCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12

                    Label {
                        text: qsTr("Unsaved Shader Changes")
                        color: "#fafafa"
                        font.pixelSize: 14
                        font.weight: Font.Bold
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: "#d4d4d8"
                        font.pixelSize: 12
                        text: qsTr("'%1' has changes that haven't been saved to SnapKam or exported yet.").arg(backend.title)
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Button {
                            Material.roundedScale: theme.radius
                            flat: true
                            text: qsTr("Cancel")
                            onClicked: win.confirmQuitVisible = false
                        }

                        Item { Layout.fillWidth: true }

                        Button {
                            Material.roundedScale: theme.radius
                            text: qsTr("Discard & Quit")
                            onClicked: {
                                win.quitConfirmed = true
                                Qt.quit()
                            }
                        }

                        Rectangle {
                            height: 34
                            implicitWidth: saveQuitLbl.implicitWidth + 20
                            radius: theme.radius
                            color: theme.accent

                            Label {
                                id: saveQuitLbl
                                anchors.centerIn: parent
                                text: qsTr("Save to SnapKam & Quit")
                                color: theme.accentForeground
                                font.pixelSize: 12
                                font.weight: Font.Bold
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (backend.saveToSnapKam()) {
                                        win.quitConfirmed = true
                                        Qt.quit()
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
