// delivery_node_ui: this Basecamp's Logos Messaging (delivery) node — connection, node info, peers and
// traffic — and its RLN memberships, with what to top up when the node couldn't get one for free.
//
// The view holds no logic: the backend (delivery_node_ui_backend, src/DeliveryNodeBackend.*) reads the
// modules and publishes what they said; this file renders it and asks for a refresh (G4).
// Read-only: nothing here starts the node, sends or signs.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Logos.Controls
import Logos.Theme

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
    readonly property bool wide: root.windowClass === "desktop"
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
            width: Math.min(scroll.availableWidth - 2 * margin, 1200)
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

            LogosText {
                objectName: "dnCheckedAt"
                Layout.fillWidth: true
                visible: root.checkedAtMs > 0
                text: qsTr("Checked at %1. Checks again every 10 seconds.").arg(Qt.formatTime(new Date(root.checkedAtMs), "hh:mm:ss"))
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.WordWrap
            }

            // Desktop: node on the left, RLN on the right. Narrower: one column, node first.
            GridLayout {
                Layout.fillWidth: true
                columns: root.wide ? 2 : 1
                columnSpacing: Theme.spacing.large
                rowSpacing: Theme.spacing.large

                ColumnLayout {
                    id: nodeColumn
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    spacing: Theme.spacing.large

                    NodeCard {
                        objectName: "dnNodeCard"
                        Layout.fillWidth: true
                    }

                    // Peers and traffic: only the numbers the node's metrics carry.
                    SectionTitle {
                        visible: root.traffic.length > 0
                        text: qsTr("Peers and traffic")
                    }
                    GridLayout {
                        id: trafficGrid
                        objectName: "dnTraffic"
                        Layout.fillWidth: true
                        visible: root.traffic.length > 0
                        // Stat cards 4 / 2 / 1 across (never 3 + 1), from the width this column gets and a
                        // minimum card width of 120 (two across still fit a phone-wide column).
                        columns: nodeColumn.width >= 4 * 150 ? 4 : nodeColumn.width >= 2 * 120 ? 2 : 1
                        columnSpacing: Theme.spacing.medium
                        rowSpacing: Theme.spacing.medium
                        Repeater {
                            model: root.traffic
                            delegate: LogosStatCard {
                                id: statCard
                                required property var modelData
                                objectName: "dnStat." + statCard.modelData.id
                                required property int index
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                // The last card of a short row takes the rest of it, so no row ends in a gap.
                                Layout.columnSpan: statCard.index === root.traffic.length - 1
                                                   ? trafficGrid.columns - (root.traffic.length - 1) % trafficGrid.columns : 1
                                label: statCard.modelData.label
                                value: statCard.modelData.value
                                caption: statCard.modelData.caption ?? ""
                            }
                        }
                    }
                    LogosText {
                        Layout.fillWidth: true
                        visible: root.traffic.length > 0
                        text: qsTr("Totals since the node started.")
                        color: Theme.palette.textTertiary
                        font.pixelSize: Theme.typography.secondaryText
                        wrapMode: Text.WordWrap
                    }

                    SectionTitle {
                        visible: root.nodeInfo.length > 0
                        text: qsTr("Node info")
                    }
                    Rectangle {
                        objectName: "dnInfoCard"
                        Layout.fillWidth: true
                        visible: root.nodeInfo.length > 0
                        color: Theme.palette.backgroundSecondary
                        border.color: Theme.palette.border
                        border.width: Theme.size.borderWidth
                        radius: Theme.spacing.radiusLarge
                        implicitHeight: infoCol.implicitHeight + 2 * Theme.spacing.large

                        ColumnLayout {
                            id: infoCol
                            anchors.fill: parent
                            anchors.margins: Theme.spacing.large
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
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    spacing: Theme.spacing.large

                    RowLayout {
                        Layout.fillWidth: true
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

                    // Both rows wait for the same account: say the total once, with the address.
                    Rectangle {
                        objectName: "rlnSharedTopUp"
                        Layout.fillWidth: true
                        visible: root.shared.totalTokens !== undefined
                        color: Theme.palette.backgroundSecondary
                        border.color: Theme.palette.errorBorder
                        border.width: Theme.size.borderWidth
                        radius: Theme.spacing.radiusLarge
                        implicitHeight: sharedCol.implicitHeight + 2 * Theme.spacing.large

                        ColumnLayout {
                            id: sharedCol
                            anchors.fill: parent
                            anchors.margins: Theme.spacing.large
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

                    StatusRow {
                        objectName: "rlnMessagingRow"
                        Layout.fillWidth: true
                        name: qsTr("Messaging")
                        purpose: qsTr("To send messages on Logos Messaging.")
                        row: root.messagingRow
                        sharedTopUp: root.shared.totalTokens !== undefined
                    }

                    StatusRow {
                        objectName: "rlnMixRow"
                        Layout.fillWidth: true
                        name: qsTr("Mix")
                        purpose: qsTr("To send through Mix, which hides who sent a message.")
                        row: root.mixRow
                        sharedTopUp: root.shared.totalTokens !== undefined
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

    // The node: is there one, is it connected (as the node says), and where its RLN stands.
    component NodeCard: Rectangle {
        id: card

        readonly property string tone: root.conn.tone ?? ""

        color: Theme.palette.backgroundSecondary
        border.color: Theme.palette.border
        border.width: Theme.size.borderWidth
        radius: Theme.spacing.radiusLarge
        implicitHeight: cardCol.implicitHeight + 2 * Theme.spacing.large

        ColumnLayout {
            id: cardCol
            anchors.fill: parent
            anchors.margins: Theme.spacing.large
            spacing: Theme.spacing.small

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.small
                LogosText {
                    Layout.fillWidth: true
                    text: qsTr("Node")
                    font.pixelSize: Theme.typography.subtitleText
                    font.weight: Theme.typography.weightBold
                    elide: Text.ElideRight
                }
                LogosBadge {
                    objectName: "dnConnBadge"
                    text: root.nodeState === "running" ? (root.conn.label ?? qsTr("Unknown"))
                        : root.nodeState === "noNode" ? qsTr("Not started")
                        : root.nodeState === "stopped" ? qsTr("Stopped")
                        : qsTr("Can't check")
                    color: root.nodeState !== "running" ? Theme.palette.textSecondary
                        : card.tone === "good" ? Theme.palette.success
                        : card.tone === "warn" ? Theme.palette.warning
                        : card.tone === "bad" ? Theme.palette.error
                        : Theme.palette.textSecondary
                }
            }
            LogosText {
                objectName: "dnNodeState"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.palette.textSecondary
                text: root.nodeState === "running" ? qsTr("Running. Connection: %1, as the node reports it.").arg(root.conn.label ?? qsTr("unknown"))
                    : root.nodeState === "noNode" ? qsTr("The messaging node isn't running yet. It starts when you open an app that sends messages, such as Chat, Radio or Feedback. This page updates by itself.")
                    : root.nodeState === "stopped" ? qsTr("The node was created but is stopped. The app that started it can start it again.")
                    : (root.node.detail ?? "")
            }
            RowLayout {
                Layout.fillWidth: true
                visible: root.node.rln !== undefined
                spacing: Theme.spacing.small
                LogosText {
                    text: qsTr("RLN")
                    color: Theme.palette.textTertiary
                    font.weight: Theme.typography.weightBold
                }
                LogosText {
                    objectName: "dnRlnLine"
                    Layout.fillWidth: true
                    text: root.node.rln ? root.node.rln.text : ""
                    color: Theme.palette.textSecondary
                    wrapMode: Text.WordWrap
                }
            }
        }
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

    // One registry: name, badge, what it means, and for a top-up the account and amount.
    component StatusRow: Rectangle {
        id: statusRow

        property string name
        property string purpose
        property var row: ({})
        property bool sharedTopUp: false

        readonly property string kind: statusRow.row.kind ?? ""
        readonly property bool topUp: statusRow.kind === "topup"

        color: Theme.palette.backgroundSecondary
        border.color: Theme.palette.border
        border.width: Theme.size.borderWidth
        radius: Theme.spacing.radiusLarge
        implicitHeight: rowCol.implicitHeight + 2 * Theme.spacing.large

        ColumnLayout {
            id: rowCol
            anchors.fill: parent
            anchors.margins: Theme.spacing.large
            spacing: Theme.spacing.small

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.small
                LogosText {
                    Layout.fillWidth: true
                    text: statusRow.name
                    font.pixelSize: Theme.typography.subtitleText
                    font.weight: Theme.typography.weightBold
                    elide: Text.ElideRight
                }
                LogosBadge {
                    objectName: statusRow.objectName + ".badge"
                    text: ({
                            active: qsTr("Active"),
                            automatic: qsTr("In progress"),
                            topup: qsTr("Needs funds"),
                            refused: qsTr("Refused"),
                            notStarted: qsTr("Not started"),
                            checking: qsTr("Checking"),
                            waiting: qsTr("Waiting")
                        })[statusRow.kind] ?? qsTr("Unknown")
                    color: statusRow.kind === "active" ? Theme.palette.success : statusRow.kind === "automatic" ? Theme.palette.warning : (statusRow.kind === "topup" || statusRow.kind === "refused") ? Theme.palette.error : Theme.palette.textSecondary
                }
            }
            LogosText {
                Layout.fillWidth: true
                text: statusRow.purpose
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.WordWrap
            }
            LogosText {
                objectName: statusRow.objectName + ".title"
                Layout.fillWidth: true
                // The badge already says "Needs funds".
                visible: !statusRow.topUp
                Layout.topMargin: Theme.spacing.tiny
                text: statusRow.row.title ?? ""
                font.weight: Theme.typography.weightMedium
                wrapMode: Text.WordWrap
            }
            LogosText {
                objectName: statusRow.objectName + ".detail"
                Layout.fillWidth: true
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                text: statusRow.topUp && statusRow.sharedTopUp ? qsTr("%1 TestToken of the total above is for this one.").arg(statusRow.row.requiredTokens) : (statusRow.row.detail ?? "")
                color: Theme.palette.textSecondary
            }
            TopUpDetails {
                Layout.fillWidth: true
                visible: statusRow.topUp && !statusRow.sharedTopUp
                amountTokens: statusRow.row.requiredTokens ?? ""
                amountLabel: qsTr("Needs to hold")
                payer: statusRow.row.payer ?? ""
                payerAddress: statusRow.row.payerAddress ?? ""
                balanceTokens: statusRow.row.balanceTokens ?? ""
                hasBalance: statusRow.row.balanceTokens !== undefined
                baseUnits: statusRow.row.send ?? ""
                sendTokens: statusRow.row.sendTokens ?? ""
                initialKey: statusRow.row.initialKey ?? ""
                neverFunded: statusRow.row.balanceIsZero ?? true
                breakdown: statusRow.row.breakdown ?? ""
                allocatorAnswer: statusRow.row.note ?? ""
            }
            LogosText {
                Layout.fillWidth: true
                visible: text.length > 0 && !statusRow.topUp
                text: statusRow.row.breakdown ?? ""
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.WordWrap
            }
            LogosText {
                Layout.fillWidth: true
                visible: text.length > 0 && !statusRow.topUp
                text: statusRow.row.note ?? ""
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            }
            // What the fallback reason means, after the reason line.
            LogosText {
                objectName: statusRow.objectName + ".hint"
                Layout.fillWidth: true
                visible: text.length > 0
                text: statusRow.row.hint ?? ""
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.WordWrap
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
        readonly property string cliCommand: "wallet auth-transfer send --from Public/<your account> --to-initial-key "
                                             + details.initialKey + " --amount " + details.baseUnits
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
            text: details.covered
                  ? qsTr("The account holds enough. Basecamp registers by itself shortly.")
                  : details.hasBalance
                  ? qsTr("Basecamp registers by itself once the funds arrive. Balance now: %1 TestToken.").arg(details.balanceTokens)
                  : qsTr("Basecamp registers by itself once the funds arrive.")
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
