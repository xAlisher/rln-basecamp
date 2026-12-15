// delivery_node_ui: this Basecamp's Logos Messaging (delivery) node — where it stands on its way to an
// RLN membership, its peers and traffic, its RLN memberships, and its node info.
//
// The view holds no logic: the backend (delivery_node_ui_backend, src/DeliveryNodeBackend.*) reads the
// modules and publishes what they said; this file renders it and asks for a refresh (G4). The stage
// track's position is a pure function of that data (Stages.js, tested by tests/stages_test.mjs).
// Read-only: nothing here starts the node, sends or signs.
//
// Layout follows the Blockchain app's Node tab: a status hero with the stage track, then tiles in an
// even grid, then the details full width.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Logos.Controls
import Logos.Layouts
import Logos.Theme

import "Stages.js" as Stages

Rectangle {
    id: root
    objectName: "dnRoot"
    color: Theme.palette.background

    readonly property var backend: logos.module("delivery_node_ui")
    // `ready` is driven by viewModuleReadyChanged: isViewModuleReady() is a method, so a binding on
    // it would never refresh.
    property bool ready: false

    // Data in. Plain properties bound to the backend, so a test can also set them directly.
    property var node: root.ready ? root.backend.node : ({})
    property var nodeInfo: root.ready ? root.backend.nodeInfo : []
    property var traffic: root.ready ? root.backend.traffic : []
    property var messagingRow: root.ready ? root.backend.messaging : ({})
    property var mixRow: root.ready ? root.backend.mix : ({})
    property var shared: root.ready ? root.backend.sharedTopUp : ({})
    readonly property real checkedAtMs: root.ready ? root.backend.checkedAtMs : 0
    readonly property bool checking: root.ready && root.backend.checking
    // U5: nothing is shown until the first read finished.
    readonly property bool loaded: root.checkedAtMs > 0 || root.node.state !== undefined

    readonly property string windowClass: Theme.windowClass(root.width)
    readonly property bool phone: root.windowClass === "phone"
    readonly property string nodeState: root.node.state ?? ""
    readonly property var conn: root.node.connection ?? ({})

    function refresh() {
        if (root.ready)
            root.backend.refresh();
    }

    Connections {
        target: logos
        function onViewModuleReadyChanged(moduleName, isReady) {
            if (moduleName === "delivery_node_ui")
                root.ready = isReady && root.backend !== null;
        }
    }
    Component.onCompleted: root.ready = root.backend !== null && logos.isViewModuleReady("delivery_node_ui")

    QtObject {
        id: d

        // Where the track stands: {index, busy, failed, phase} (Stages.js).
        readonly property var stage: Stages.derive(root.nodeState, root.node.rln ? root.node.rln.state : "", root.messagingRow.kind ?? "", root.mixRow.kind ?? "")

        readonly property bool messagingActive: root.messagingRow.kind === "active"
        readonly property bool mixActive: root.mixRow.kind === "active"

        // The hero's headline per phase: `label` the headline, `sub` the line beside it, `color` the
        // headline's, `dots` the pulsing ellipsis on transitional ones, `isError` reddens the sub.
        readonly property var hero: {
            switch (d.stage.phase) {
            case "notStarted":
                return {
                    label: qsTr("Not started"),
                    sub: qsTr("The messaging node isn't running yet. It starts when you open an app that sends messages, such as Chat, Radio or Feedback. This page updates by itself."),
                    color: Theme.palette.textSecondary,
                    dots: false,
                    isError: false
                };
            case "stopped":
                return {
                    label: qsTr("Stopped"),
                    sub: qsTr("The node was created but is stopped. The app that started it can start it again."),
                    color: Theme.palette.textSecondary,
                    dots: false,
                    isError: false
                };
            case "starting":
                return {
                    label: qsTr("Starting"),
                    sub: qsTr("The node answers; its RLN is still coming up."),
                    color: Theme.palette.warning,
                    dots: true,
                    isError: false
                };
            case "rlnOff":
                return {
                    label: qsTr("RLN off"),
                    sub: qsTr("The node runs, but its network has no RLN, so it gets no membership."),
                    color: Theme.palette.textSecondary,
                    dots: false,
                    isError: false
                };
            case "rlnFailed":
                return {
                    label: qsTr("RLN failed"),
                    sub: root.node.rln ? root.node.rln.text : "",
                    color: Theme.palette.error,
                    dots: false,
                    isError: true
                };
            case "needsFunds":
                return {
                    label: qsTr("Needs funds"),
                    sub: qsTr("The node registers a membership itself once its account holds enough. What to send is under RLN memberships."),
                    color: Theme.palette.warning,
                    dots: false,
                    isError: false
                };
            case "registering":
                return {
                    label: qsTr("Getting a membership"),
                    sub: qsTr("The node gets one by itself: usually a few minutes, sometimes much longer."),
                    color: Theme.palette.warning,
                    dots: true,
                    isError: false
                };
            case "noMembership":
                return {
                    label: qsTr("No membership"),
                    sub: qsTr("The node has none and isn't getting one. See RLN memberships."),
                    color: Theme.palette.error,
                    dots: false,
                    isError: true
                };
            case "active":
                return {
                    label: qsTr("Membership active"),
                    sub: d.messagingActive && d.mixActive ? qsTr("Messaging and Mix are active: this Basecamp can send, also through Mix.") : d.messagingActive ? qsTr("Messaging is active: this Basecamp can send.") : qsTr("Mix is active; Messaging isn't yet."),
                    color: Theme.palette.success,
                    dots: false,
                    isError: false
                };
            default:
                return {
                    label: qsTr("Checking"),
                    sub: root.nodeState === "unreachable" ? (root.node.detail ?? "") : qsTr("Reading where the node stands."),
                    color: Theme.palette.textSecondary,
                    dots: false,
                    isError: false
                };
            }
        }

        readonly property int headlineSize: root.phone ? Theme.typography.subtitleText : Theme.typography.titleText

        // The track's busy words for the RLN stage, per phase.
        readonly property string rlnBusyLabel: ({
                checking: qsTr("Checking…"),
                rlnOff: qsTr("RLN off"),
                needsFunds: qsTr("Needs funds"),
                registering: qsTr("Registering")
            })[d.stage.phase] ?? ""

        // Columns for the traffic tiles: 4, 2 or 1 across (never 3), from the width the grid gets.
        function evenColumns(width, cell, spacing) {
            const fit = Math.floor((width + spacing) / (cell + spacing));
            return fit >= 4 ? 4 : fit >= 2 ? 2 : 1;
        }
    }

    LogosStateView {
        objectName: "dnLoading"
        anchors.fill: parent
        visible: !root.loaded
        kind: LogosStateView.Loading
        title: qsTr("Checking the messaging node…")
        message: qsTr("This takes a few seconds.")
    }

    LogosScrollView {
        id: scroll
        objectName: "dnScroll"
        anchors.fill: parent
        visible: root.loaded
        contentWidth: availableWidth

        ColumnLayout {
            id: page
            readonly property real margin: Theme.pageMargin(root.width)
            width: Math.min(scroll.availableWidth - 2 * margin, Theme.layouts.cardGrid.maximumWidth)
            x: (scroll.availableWidth - width) / 2
            spacing: Theme.spacing.large

            Item {
                Layout.preferredHeight: Theme.spacing.small
            }

            // Refresh sits beside the heading, or under it on a phone-wide page.
            GridLayout {
                Layout.fillWidth: true
                columns: root.phone ? 1 : 2
                columnSpacing: Theme.spacing.medium
                rowSpacing: Theme.spacing.medium

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing.tiny
                    LogosText {
                        Layout.fillWidth: true
                        text: qsTr("Delivery node")
                        font.pixelSize: Theme.typography.panelTitleText
                        font.weight: Theme.typography.weightBold
                        wrapMode: Text.WordWrap
                    }
                    LogosText {
                        Layout.fillWidth: true
                        text: qsTr("This Basecamp's Logos Messaging node and its RLN memberships, as the node reports them. Read-only.")
                        color: Theme.palette.textSecondary
                        wrapMode: Text.WordWrap
                    }
                }
                LogosButton {
                    id: refreshButton
                    objectName: "dnRefresh"
                    Layout.alignment: Qt.AlignTop | Qt.AlignLeft
                    // As wide as its wider label, so the text beside it doesn't re-wrap every check.
                    Layout.preferredWidth: Math.max(refreshIdle.implicitWidth, refreshBusy.implicitWidth)
                    compact: true
                    enabled: root.ready && !root.checking
                    text: root.checking ? refreshBusy.text : refreshIdle.text
                    onClicked: root.refresh()

                    LogosButton {
                        id: refreshIdle
                        visible: false
                        compact: true
                        text: qsTr("Refresh")
                    }
                    LogosButton {
                        id: refreshBusy
                        visible: false
                        compact: true
                        text: qsTr("Checking…")
                    }
                }
            }

            // ---- Status hero: headline + stage track (the Blockchain app's Node tab) ----
            LogosFrame {
                objectName: "dnHero"
                Layout.fillWidth: true
                padding: Theme.spacing.medium
                backgroundColor: Theme.palette.surfaceRaised
                borderColor: "transparent"
                radius: Theme.spacing.radiusLarge

                contentItem: ColumnLayout {
                    spacing: Theme.spacing.small

                    // The sub-line moves under the headline when it would leave the headline less
                    // than half the row.
                    LogosItemLayout {
                        id: heroLine
                        Layout.fillWidth: true
                        minimumContentWidth: width / 2

                        RowLayout {
                            spacing: 0

                            LogosText {
                                objectName: "dnHeadline"
                                Layout.fillWidth: true
                                Layout.maximumWidth: Math.ceil(implicitWidth)
                                text: d.hero.label
                                color: d.hero.color
                                // A phone-wide hero holds about a dozen title-size letters; the longer headlines would elide.
                                font.pixelSize: d.headlineSize
                                font.weight: Theme.typography.weightBold
                                elide: Text.ElideRight
                            }

                            Row {
                                visible: d.hero.dots
                                spacing: 0

                                Repeater {
                                    model: 3

                                    LogosText {
                                        id: dot

                                        required property int index

                                        text: "."
                                        color: d.hero.color
                                        font.pixelSize: d.headlineSize
                                        font.weight: Theme.typography.weightBold

                                        SequentialAnimation on opacity {
                                            running: d.hero.dots
                                            loops: Animation.Infinite
                                            NumberAnimation {
                                                to: 0.25
                                                duration: 0
                                            }
                                            PauseAnimation {
                                                duration: dot.index * 260
                                            }
                                            NumberAnimation {
                                                to: 1.0
                                                duration: 180
                                            }
                                            NumberAnimation {
                                                to: 0.25
                                                duration: 180
                                            }
                                            PauseAnimation {
                                                duration: (2 - dot.index) * 260 + 520
                                            }
                                        }
                                    }
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                            }
                        }

                        meta: ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacing.tiny

                            LogosText {
                                objectName: "dnCheckedAt"
                                Layout.alignment: heroLine.wrapped ? Qt.AlignLeft : Qt.AlignRight
                                visible: root.checkedAtMs > 0
                                text: qsTr("Checked at %1, every 10 s").arg(Qt.formatTime(new Date(root.checkedAtMs), "hh:mm:ss"))
                                color: Theme.palette.textSecondary
                                font.pixelSize: Theme.typography.secondaryText
                            }

                            LogosText {
                                objectName: "dnHeroSub"
                                Layout.fillWidth: true
                                visible: text.length > 0
                                text: d.hero.sub
                                color: d.hero.isError ? Theme.palette.error : Theme.palette.textTertiary
                                font.pixelSize: Theme.typography.secondaryText
                                wrapMode: Text.WordWrap
                                horizontalAlignment: heroLine.wrapped ? Text.AlignLeft : Text.AlignRight
                            }
                        }
                    }

                    LogosStageLane {
                        objectName: "dnStageLane"
                        Layout.fillWidth: true
                        Layout.topMargin: Theme.spacing.medium
                        currentIndex: d.stage.index
                        busy: d.stage.busy
                        failed: d.stage.failed
                        // "RLN off" is a standing answer, not work in progress: amber, but no pulse.
                        // 2800 is the lane's own default.
                        pulseDuration: d.stage.phase === "rlnOff" ? 0 : 2800
                        stages: [
                            LogosStage {
                                label: qsTr("Started")
                                busyLabel: d.stage.phase === "checking" ? qsTr("Checking…") : qsTr("Starting")
                            },
                            LogosStage {
                                label: qsTr("RLN membership")
                                busyLabel: d.rlnBusyLabel
                            },
                            LogosStage {
                                label: qsTr("Membership active")
                            }
                        ]
                    }
                }
            }

            // ---- RLN memberships: a status tile per registry, its details under it ----
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spacing.small
                spacing: Theme.spacing.small
                SectionTitle {
                    Layout.fillWidth: false
                    text: qsTr("RLN memberships")
                }
                RlnInfo {
                    objectName: "rlnInfo"
                    Layout.alignment: Qt.AlignVCenter
                }
                Item {
                    Layout.fillWidth: true
                }
            }
            LogosText {
                Layout.fillWidth: true
                Layout.topMargin: -Theme.spacing.medium
                text: qsTr("A membership lets this Basecamp send on Logos Messaging. The node gets one for each registry by itself.")
                color: Theme.palette.textSecondary
                wrapMode: Text.WordWrap
            }

            LogosCardGrid {
                objectName: "dnRlnGrid"
                Layout.fillWidth: true
                minimumCellWidth: 260
                maximumColumns: 2

                Membership {
                    objectName: "rlnMessagingRow"
                    name: qsTr("Messaging")
                    purpose: qsTr("To send messages on Logos Messaging.")
                    row: root.messagingRow
                    sharedTopUp: root.shared.totalTokens !== undefined
                }
                Membership {
                    objectName: "rlnMixRow"
                    name: qsTr("Mix")
                    purpose: qsTr("To send through Mix, which hides who sent a message.")
                    row: root.mixRow
                    sharedTopUp: root.shared.totalTokens !== undefined
                }
            }

            // Both rows wait for the same account: say the total once, with the address.
            LogosFrame {
                objectName: "rlnSharedTopUp"
                Layout.fillWidth: true
                visible: root.shared.totalTokens !== undefined
                padding: Theme.spacing.large
                backgroundColor: Theme.palette.surfaceRaised
                borderColor: Theme.palette.errorBorder
                radius: Theme.spacing.radiusLarge

                contentItem: ColumnLayout {
                    spacing: Theme.spacing.small
                    LogosText {
                        Layout.fillWidth: true
                        text: qsTr("Both need funds from the same account")
                        font.weight: Theme.typography.weightBold
                        wrapMode: Text.WordWrap
                    }
                    TopUpDetails {
                        Layout.fillWidth: true
                        amountTokens: root.shared.totalTokens ?? ""
                        amountLabel: qsTr("Needs to hold in total")
                        payer: root.shared.payer ?? ""
                        payerAddress: root.shared.payerAddress ?? ""
                        balanceTokens: root.shared.balanceTokens ?? ""
                        hasBalance: root.shared.balanceTokens !== undefined
                        baseUnits: root.shared.send ?? ""
                        sendTokens: root.shared.sendTokens ?? ""
                        initialKey: root.shared.initialKey ?? ""
                        neverFunded: root.shared.balanceIsZero ?? true
                    }
                }
            }

            // ---- Peers and traffic: only the numbers the node's metrics carry ----
            SectionTitle {
                Layout.topMargin: Theme.spacing.small
                visible: root.nodeState === "running"
                text: qsTr("Peers and traffic")
            }
            LogosCardGrid {
                id: trafficGrid
                objectName: "dnTraffic"
                Layout.fillWidth: true
                visible: root.nodeState === "running"
                // Two across even on a phone: these values are short, and eight tiles in one column make
                // the page a long scroll.
                minimumCellWidth: root.phone ? Theme.layouts.cardGrid.tileWidthPhone : Theme.layouts.cardGrid.statCardWidth
                maximumColumns: d.evenColumns(trafficGrid.width, trafficGrid.minimumCellWidth, trafficGrid.spacing)

                // The connection status, word for word as the node gives it, tinted by what it means.
                LogosStatCard {
                    objectName: "dnStat.connection"
                    label: qsTr("Connection")
                    value: root.conn.label ?? qsTr("Unknown")
                    valueFontSizeMode: Text.HorizontalFit
                    valueColor: root.conn.tone === "good" ? Theme.palette.success : root.conn.tone === "warn" ? Theme.palette.warning : root.conn.tone === "bad" ? Theme.palette.error : Theme.palette.textSecondary
                    caption: qsTr("as the node reports it")
                }
                Repeater {
                    model: root.traffic
                    delegate: LogosStatCard {
                        id: statCard
                        required property var modelData
                        objectName: "dnStat." + statCard.modelData.id
                        label: statCard.modelData.label
                        value: statCard.modelData.value
                        valueFontSizeMode: Text.HorizontalFit
                        caption: statCard.modelData.caption ?? ""
                    }
                }
            }
            LogosText {
                Layout.fillWidth: true
                visible: trafficGrid.visible && root.traffic.length > 0
                text: qsTr("Totals since the node started.")
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.WordWrap
            }

            // ---- Node info, full width ----
            SectionTitle {
                Layout.topMargin: Theme.spacing.small
                visible: root.nodeInfo.length > 0
                text: qsTr("Node info")
            }
            LogosFrame {
                objectName: "dnInfoCard"
                Layout.fillWidth: true
                visible: root.nodeInfo.length > 0
                padding: Theme.spacing.large
                backgroundColor: Theme.palette.surfaceRaised
                borderColor: "transparent"
                radius: Theme.spacing.radiusLarge

                contentItem: ColumnLayout {
                    spacing: Theme.spacing.medium
                    Repeater {
                        model: root.nodeInfo
                        delegate: InfoRow {
                            required property var modelData
                            Layout.fillWidth: true
                            info: modelData
                        }
                    }
                }
            }

            Item {
                Layout.preferredHeight: Theme.spacing.large
            }
        }
    }

    component SectionTitle: LogosText {
        Layout.fillWidth: true
        font.pixelSize: Theme.typography.subtitleText
        font.weight: Theme.typography.weightBold
        wrapMode: Text.WordWrap
    }

    // One node info item: its label, then each value. Long ids show shortened, with a copy action that
    // copies the whole value.
    component InfoRow: GridLayout {
        id: infoRow

        property var info: ({})
        readonly property var values: infoRow.info.values ?? []
        readonly property var shorts: infoRow.info.shorts ?? []

        objectName: "dnInfo." + (infoRow.info.id ?? "")
        // Label above the values when there is no room beside them.
        columns: infoRow.width < 480 ? 1 : 2
        columnSpacing: Theme.spacing.medium
        rowSpacing: Theme.spacing.tiny

        LogosText {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: infoRow.columns === 2 ? 140 : -1
            text: infoRow.info.label ?? ""
            color: Theme.palette.textSecondary
            wrapMode: Text.WordWrap
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacing.tiny
            // Several values (addresses, store nodes): a count first when it says more than the list.
            LogosText {
                Layout.fillWidth: true
                visible: infoRow.info.id === "StoreNodes"
                text: infoRow.info.display ?? ""
                wrapMode: Text.WordWrap
            }
            // One long id: shortened, with a copy action for the whole value.
            LogosCopyableText {
                objectName: "dnCopy." + (infoRow.info.id ?? "")
                Layout.fillWidth: true
                visible: infoRow.info.copy === true && infoRow.values.length === 1
                text: infoRow.shorts[0] ?? ""
                copyText: infoRow.values[0] ?? ""
            }
            // Several (addresses, store nodes): each on its own line, wrapped rather than cut, and one copy
            // action for all of them, whole, one per line.
            RowLayout {
                Layout.fillWidth: true
                visible: infoRow.info.copy === true && infoRow.values.length > 1
                spacing: Theme.spacing.small
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing.tiny
                    Repeater {
                        model: infoRow.values.length > 1 ? infoRow.shorts : []
                        delegate: LogosText {
                            required property string modelData
                            Layout.fillWidth: true
                            text: modelData
                            wrapMode: Text.WrapAnywhere
                        }
                    }
                }
                LogosCopyButton {
                    objectName: "dnCopyAll." + (infoRow.info.id ?? "")
                    Layout.alignment: Qt.AlignTop
                    value: infoRow.values.join("\n")
                }
            }
            LogosText {
                Layout.fillWidth: true
                visible: !infoRow.info.copy
                text: infoRow.info.display ?? ""
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            }
        }
    }

    // One registry: a status tile (coloured like the Blockchain app's Blend tile), then what it means
    // and, for a top-up, the steps. The tile and its details share a column so both registries line up.
    component Membership: ColumnLayout {
        id: membership

        property string name
        property string purpose
        property var row: ({})
        property bool sharedTopUp: false

        readonly property string kind: membership.row.kind ?? ""
        readonly property bool topUp: membership.kind === "topup"
        readonly property string title: membership.row.title ?? ""
        // The status word on the tile.
        readonly property string status: ({
                active: qsTr("Active"),
                automatic: qsTr("In progress"),
                topup: qsTr("Needs funds"),
                refused: membership.title === "Registration failed" ? qsTr("Failed") : membership.title,
                checking: qsTr("Checking"),
                waiting: qsTr("Waiting")
            })[membership.kind] ?? (membership.title.length > 0 ? membership.title : qsTr("Unknown"))

        spacing: Theme.spacing.medium

        LogosStatCard {
            objectName: membership.objectName + ".tile"
            Layout.fillWidth: true
            label: qsTr("RLN %1").arg(membership.name)
            value: membership.status
            valueFontSizeMode: Text.HorizontalFit
            // Active green, working amber, failed red, the rest grey: the Blockchain app's status tokens.
            valueColor: membership.kind === "active" ? Theme.palette.success : (membership.kind === "automatic" || membership.kind === "topup") ? Theme.palette.warning : membership.kind === "refused" ? Theme.palette.error : Theme.palette.textSecondary
            caption: membership.kind === "active" && membership.row.leafIndex !== undefined ? qsTr("Leaf %1").arg(membership.row.leafIndex) : membership.topUp ? qsTr("Steps below") : membership.kind === "waiting" ? qsTr("After Messaging") : ""
        }

        LogosFrame {
            objectName: membership.objectName + ".details"
            Layout.fillWidth: true
            Layout.fillHeight: true
            padding: Theme.spacing.large
            backgroundColor: Theme.palette.surfaceRaised
            borderColor: "transparent"
            radius: Theme.spacing.radiusLarge

            contentItem: ColumnLayout {
                spacing: Theme.spacing.small

                LogosText {
                    Layout.fillWidth: true
                    text: membership.purpose
                    color: Theme.palette.textTertiary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.WordWrap
                }
                LogosText {
                    objectName: membership.objectName + ".title"
                    Layout.fillWidth: true
                    // Only when it says more than the tile's word.
                    visible: !membership.topUp && text.length > 0 && text !== membership.status
                    Layout.topMargin: Theme.spacing.tiny
                    text: membership.title
                    font.weight: Theme.typography.weightMedium
                    wrapMode: Text.WordWrap
                }
                LogosText {
                    objectName: membership.objectName + ".detail"
                    Layout.fillWidth: true
                    // Not when the headline above already says it (no node yet).
                    visible: text.length > 0 && text !== d.hero.sub
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    text: membership.topUp && membership.sharedTopUp ? qsTr("%1 TestToken of the total below is for this one.").arg(membership.row.requiredTokens) : (membership.row.detail ?? "")
                    color: Theme.palette.textSecondary
                }
                TopUpDetails {
                    Layout.fillWidth: true
                    visible: membership.topUp && !membership.sharedTopUp
                    amountTokens: membership.row.requiredTokens ?? ""
                    amountLabel: qsTr("Needs to hold")
                    payer: membership.row.payer ?? ""
                    payerAddress: membership.row.payerAddress ?? ""
                    balanceTokens: membership.row.balanceTokens ?? ""
                    hasBalance: membership.row.balanceTokens !== undefined
                    baseUnits: membership.row.send ?? ""
                    sendTokens: membership.row.sendTokens ?? ""
                    initialKey: membership.row.initialKey ?? ""
                    neverFunded: membership.row.balanceIsZero ?? true
                    breakdown: membership.row.breakdown ?? ""
                    allocatorAnswer: membership.row.note ?? ""
                }
                LogosText {
                    Layout.fillWidth: true
                    visible: text.length > 0 && !membership.topUp
                    text: membership.row.breakdown ?? ""
                    color: Theme.palette.textTertiary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.WordWrap
                }
                LogosText {
                    Layout.fillWidth: true
                    visible: text.length > 0 && !membership.topUp
                    text: membership.row.note ?? ""
                    color: Theme.palette.textTertiary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                }
                // What the fallback reason means, after the reason line.
                LogosText {
                    objectName: membership.objectName + ".hint"
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: membership.row.hint ?? ""
                    color: Theme.palette.textSecondary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.WordWrap
                }
                // Keeps the text at the top when the other registry's column is taller.
                Item {
                    Layout.fillHeight: true
                }
            }
        }
    }

    // (i) after the heading: what RLN is, why this node needs it, how it gets one, and the docs
    // link as text with a copy button (the Blockchain app's info modal, built from the design
    // system's LogosInfoButton). Nothing opens a browser.
    component RlnInfo: LogosInfoButton {
        id: info

        readonly property string docsUrl: "https://docs.logos.co/lez/rln/register-rln-membership-from-basecamp"

        title: qsTr("What is RLN?")

        dialogItem.body: ColumnLayout {
            spacing: Theme.spacing.medium

            InfoSection {
                heading: qsTr("WHAT IS IT")
                body: qsTr("RLN (Rate Limiting Nullifier) lets Logos Messaging limit how many messages each member sends without revealing who sent them. It keeps spam out.")
            }
            InfoSection {
                heading: qsTr("WHY IT MATTERS")
                body: qsTr("On Testnet v0.4, apps that send messages, like Chat, Radio and Feedback, need a membership: one in the Messaging registry, and one in Mix to send through Mix.")
            }
            InfoSection {
                heading: qsTr("HOW YOU GET ONE")
                body: qsTr("Basecamp asks an allocator for a free one by itself, usually a few minutes, sometimes much longer. If none grants one, the node registers one itself and pays from its own account; this app then shows the account and amount to fund.")
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.tiny
                LogosText {
                    text: qsTr("DOCS")
                    color: Theme.palette.textTertiary
                    font.pixelSize: Theme.typography.secondaryText
                    font.weight: Theme.typography.weightBold
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing.small
                    // Tapping the link copies it too, like the copy button; it never opens a browser.
                    LogosLink {
                        objectName: "rlnInfoDocsLink"
                        Layout.fillWidth: true
                        text: info.docsUrl
                        font.pixelSize: Theme.typography.secondaryText
                        elide: Text.ElideMiddle
                        onActivated: docsCopy.copy()
                    }
                    LogosCopyButton {
                        id: docsCopy
                        objectName: "rlnInfoDocsCopy"
                        Layout.alignment: Qt.AlignVCenter
                        value: info.docsUrl
                    }
                }
            }
        }

        dialogItem.rightActions: [
            LogosButton {
                objectName: "rlnInfoClose"
                text: qsTr("Close")
                onClicked: info.close()
            }
        ]
    }

    component InfoSection: ColumnLayout {
        id: section

        property string heading
        property string body

        Layout.fillWidth: true
        spacing: Theme.spacing.tiny
        LogosText {
            text: section.heading
            color: Theme.palette.textTertiary
            font.pixelSize: Theme.typography.secondaryText
            font.weight: Theme.typography.weightBold
        }
        LogosText {
            Layout.fillWidth: true
            text: section.body
            color: Theme.palette.textSecondary
            font.pixelSize: Theme.typography.secondaryText
            wrapMode: Text.WordWrap
            lineHeight: 1.3
        }
    }

    // What to do, as numbered steps, then the values behind them folded under "Details". The command
    // carries the key and the amount, so a never-funded account needs nothing else on screen.
    component TopUpDetails: ColumnLayout {
        id: details

        property string amountTokens
        property string amountLabel
        property string payer
        property string payerAddress
        property string balanceTokens
        property bool hasBalance: false
        // What to send (what's missing), in base units for the wallet CLI's --amount and in TestToken.
        property string baseUnits
        property string sendTokens
        readonly property bool covered: details.baseUnits === "0"
        // "00" + key commitment, verified by the backend against the payer; empty when it couldn't be.
        property string initialKey
        // Holds nothing: may never have received anything, so only its initial key can fund it.
        property bool neverFunded: true
        property string breakdown
        property string allocatorAnswer
        property bool open: false
        readonly property string cliCommand: "wallet auth-transfer send --from Public/<your account> --to-initial-key " + details.initialKey + " --amount " + details.baseUnits
        readonly property bool byCli: !details.covered && details.neverFunded && details.initialKey.length > 0
        readonly property bool byDocs: !details.covered && details.neverFunded && details.initialKey.length === 0

        function middle(s) {
            return s.length > 16 ? s.slice(0, 6) + "…" + s.slice(-6) : s;
        }

        spacing: Theme.spacing.small

        // 1 · the action
        Step {
            number: "1"
            visible: details.byCli
            text: qsTr("Copy this command:")
            // The whole command, as copied: nothing hidden behind an ellipsis.
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.small
                LogosText {
                    objectName: "rlnCommandText"
                    Layout.fillWidth: true
                    text: details.cliCommand
                    font.family: Theme.typography.mono
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.WrapAnywhere
                }
                LogosCopyButton {
                    objectName: "rlnCopyCommand"
                    Layout.alignment: Qt.AlignTop
                    value: details.cliCommand
                }
            }
        }
        Step {
            number: "2"
            visible: details.byCli
            text: qsTr("Replace <your account> with the account you pay from. This app can't know it: any LEZ account that holds TestToken works, in any wallet. Then run the command with the LEZ wallet CLI; the LEZ app can't send to a new account yet.")
        }
        Step {
            number: "1"
            visible: details.byDocs
            text: qsTr("This account is new, so it can only be funded by its initial key, which this app couldn't read. Follow the docs to read it and send with the LEZ wallet CLI.")
            DocsLink {}
        }
        Step {
            number: "1"
            visible: !details.covered && !details.neverFunded
            text: qsTr("Send %1 TestToken from the LEZ app to this account:").arg(details.sendTokens)
            LogosCopyableText {
                objectName: "rlnCopyAddress"
                Layout.fillWidth: true
                text: details.middle(details.payerAddress)
                copyText: details.payerAddress
            }
        }
        // last · what happens next
        Step {
            number: details.covered ? "1" : details.byCli ? "3" : "2"
            text: details.covered ? qsTr("The account holds enough. Basecamp registers by itself shortly.") : details.hasBalance ? qsTr("Basecamp registers by itself once the funds arrive. Balance now: %1 TestToken.").arg(details.balanceTokens) : qsTr("Basecamp registers by itself once the funds arrive.")
        }

        LogosLink {
            objectName: "rlnDetailsToggle"
            text: details.open ? qsTr("Hide details") : qsTr("Details: account, cost, docs")
            font.pixelSize: Theme.typography.secondaryText
            onActivated: details.open = !details.open
        }
        GridLayout {
            Layout.fillWidth: true
            visible: details.open
            // Labels above the values when there is no room beside them (phone width).
            columns: details.width < 400 ? 1 : 2
            columnSpacing: Theme.spacing.medium
            rowSpacing: Theme.spacing.tiny

            LogosText {
                text: details.amountLabel
                color: Theme.palette.textSecondary
            }
            LogosCopyableText {
                objectName: "rlnCopyAmount"
                Layout.fillWidth: true
                text: qsTr("%1 TestToken").arg(details.amountTokens)
                copyText: details.amountTokens
            }
            LogosText {
                visible: details.breakdown.length > 0
                text: qsTr("Cost")
                color: Theme.palette.textSecondary
            }
            LogosText {
                Layout.fillWidth: true
                visible: details.breakdown.length > 0
                text: details.breakdown
                color: Theme.palette.textSecondary
                wrapMode: Text.WordWrap
            }
            LogosText {
                text: qsTr("Account")
                color: Theme.palette.textSecondary
            }
            LogosCopyableText {
                objectName: "rlnCopyAccount"
                Layout.fillWidth: true
                text: details.middle(details.payerAddress)
                copyText: details.payerAddress
            }
            LogosText {
                text: qsTr("In hex")
                color: Theme.palette.textSecondary
            }
            LogosCopyableText {
                objectName: "rlnCopyHex"
                Layout.fillWidth: true
                text: details.middle(details.payer)
                copyText: details.payer
            }
            LogosText {
                visible: details.initialKey.length > 0
                text: qsTr("Initial key")
                color: Theme.palette.textSecondary
            }
            LogosCopyableText {
                objectName: "rlnCopyInitialKey"
                Layout.fillWidth: true
                visible: details.initialKey.length > 0
                text: details.middle(details.initialKey)
                copyText: details.initialKey
            }
        }
        LogosText {
            Layout.fillWidth: true
            visible: details.open && details.allocatorAnswer.length > 0
            text: details.allocatorAnswer
            color: Theme.palette.textTertiary
            font.pixelSize: Theme.typography.secondaryText
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
        }
        DocsLink {
            visible: details.open && !details.byDocs
        }
    }

    // A numbered step: the number, its sentence, and any control under the sentence.
    component Step: RowLayout {
        id: step

        property string number
        property string text
        default property alias content: stepBody.data

        Layout.fillWidth: true
        spacing: Theme.spacing.small

        LogosText {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: Theme.spacing.large
            text: step.number
            color: Theme.palette.textTertiary
            font.weight: Theme.typography.weightBold
        }
        ColumnLayout {
            id: stepBody

            Layout.fillWidth: true
            spacing: Theme.spacing.tiny
            LogosText {
                Layout.fillWidth: true
                text: step.text
                color: Theme.palette.textSecondary
                wrapMode: Text.WordWrap
            }
        }
    }

    // The docs page for funding the payer by hand. Tapping the link copies it, like the copy button; it
    // never opens a browser.
    component DocsLink: RowLayout {
        readonly property string url: "https://docs.logos.co/lez/rln/register-rln-membership-from-basecamp"

        Layout.fillWidth: true
        spacing: Theme.spacing.small
        LogosLink {
            objectName: "rlnTopUpDocsLink"
            Layout.fillWidth: true
            text: parent.url
            font.pixelSize: Theme.typography.secondaryText
            elide: Text.ElideMiddle
            onActivated: docsCopy.copy()
        }
        LogosCopyButton {
            id: docsCopy
            objectName: "rlnTopUpDocsCopy"
            Layout.alignment: Qt.AlignVCenter
            value: parent.url
        }
    }
}
