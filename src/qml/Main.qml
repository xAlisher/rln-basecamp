// rln_ui: is this Basecamp's messaging node allowed to send (an RLN membership per registry), and
// if it couldn't get one for free, which account to top up and by how much.
//
// The view holds no logic about RLN: the backend (rln_ui_backend, src/RlnUiBackend.*) reads the
// modules and publishes one row per registry; this file renders rows and asks for a refresh (G4).
// Read-only: nothing here sends or signs.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Logos.Controls
import Logos.Theme

Rectangle {
    id: root
    objectName: "rlnRoot"
    color: Theme.palette.background

    readonly property var backend: logos.module("rln_ui")
    // `ready` is driven by viewModuleReadyChanged: isViewModuleReady() is a method, so a binding on
    // it would never refresh.
    property bool ready: false

    // Data in. Plain properties bound to the backend, so a test can also set them directly.
    property var messagingRow: root.ready ? root.backend.messaging : ({})
    property var mixRow: root.ready ? root.backend.mix : ({})
    property var shared: root.ready ? root.backend.sharedTopUp : ({})
    readonly property real checkedAtMs: root.ready ? root.backend.checkedAtMs : 0
    readonly property bool checking: root.ready && root.backend.checking
    // Someone asked for a membership (the intent rln.membership.get): {requester, network, reason}.
    readonly property var asked: root.ready ? root.backend.asked : ({})
    // A pasted gift link and its redeem: {state, gifter, peerShort, addr, rate, kind, title, message}.
    property var gift: root.ready ? root.backend.gift : ({})
    property bool restartNeeded: root.ready && root.backend.restartNeeded
    readonly property bool messagingActive: (root.messagingRow.kind ?? "") === "active"
    // U5: nothing is shown until the first read finished.
    readonly property bool loaded: root.checkedAtMs > 0 || root.messagingRow.kind !== undefined

    function refresh() {
        if (root.ready)
            root.backend.refresh();
    }

    Connections {
        target: logos
        function onViewModuleReadyChanged(moduleName, isReady) {
            if (moduleName === "rln_ui")
                root.ready = isReady && root.backend !== null;
        }
    }
    Component.onCompleted: root.ready = root.backend !== null && logos.isViewModuleReady("rln_ui")

    LogosStateView {
        objectName: "rlnLoading"
        anchors.fill: parent
        visible: !root.loaded
        kind: LogosStateView.Loading
        title: qsTr("Checking the messaging node…")
        message: qsTr("This takes a few seconds.")
    }

    LogosScrollView {
        id: scroll
        objectName: "rlnScroll"
        anchors.fill: parent
        visible: root.loaded
        contentWidth: availableWidth

        ColumnLayout {
            readonly property real margin: Theme.pageMargin(root.width)
            width: Math.min(scroll.availableWidth - 2 * margin, Theme.layouts.form.maximumWidth)
            x: (scroll.availableWidth - width) / 2
            spacing: Theme.spacing.large

            Item {
                Layout.preferredHeight: Theme.spacing.small
            }

            // Opened by a request for rln.membership.get: say who asked and why, above the status.
            Rectangle {
                objectName: "rlnAsked"
                visible: (root.asked.requester || "") !== ""
                Layout.fillWidth: true
                implicitHeight: askedText.implicitHeight + 2 * Theme.spacing.medium
                radius: Theme.spacing.radiusLarge
                color: Theme.palette.backgroundSecondary
                border.width: Theme.size.borderWidth
                border.color: Theme.palette.border
                LogosText {
                    id: askedText
                    anchors.fill: parent
                    textFormat: Text.PlainText
                    anchors.margins: Theme.spacing.medium
                    wrapMode: Text.WordWrap
                    text: {
                        const who = root.asked.requester === "main_ui" ? qsTr("Basecamp") : (root.asked.requester || "");
                        const why = root.asked.reason === "allocator_timeout" ? qsTr("the allocator did not answer") : root.asked.reason === "no_membership" ? qsTr("there is no membership yet") : (root.asked.reason || "");
                        return why !== "" ? qsTr("%1 asked for a membership: %2. Its progress is below.").arg(who).arg(why) : qsTr("%1 asked for a membership. Its progress is below.").arg(who);
                    }
                }
            }

            // Refresh sits beside the heading, or under it on a phone-wide page so the heading
            // and its (i) keep one line.
            GridLayout {
                Layout.fillWidth: true
                columns: Theme.windowClass(root.width) === "phone" ? 1 : 2
                columnSpacing: Theme.spacing.medium
                rowSpacing: Theme.spacing.medium

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing.tiny
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacing.small
                        // Wraps rather than pushing Refresh off a phone-wide page.
                        LogosText {
                            Layout.fillWidth: true
                            Layout.maximumWidth: implicitWidth
                            text: qsTr("RLN membership")
                            font.pixelSize: Theme.typography.panelTitleText
                            font.weight: Theme.typography.weightBold
                            wrapMode: Text.WordWrap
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
                        objectName: "rlnGateText"
                        text: qsTr("A membership is Logos Messaging's anti-spam rule: each member may send a set number of messages in a time window, without saying who they are. This Basecamp needs one before any app on it can send.")
                        color: Theme.palette.textSecondary
                        wrapMode: Text.WordWrap
                    }
                }
                LogosButton {
                    id: refreshButton
                    objectName: "rlnRefresh"
                    Layout.alignment: Qt.AlignTop | Qt.AlignLeft
                    // As wide as its wider label, so the text beside it doesn't re-wrap every check. Measured
                    // with two hidden copies of the same button, so the design system's own sizing decides.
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
                objectName: "rlnCheckedAt"
                Layout.fillWidth: true
                visible: root.checkedAtMs > 0
                text: qsTr("Checked at %1. Checks again every 10 seconds.").arg(Qt.formatTime(new Date(root.checkedAtMs), "hh:mm:ss"))
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.WordWrap
            }

            // A membership that turned active while the messaging node kept running: Delivery takes it
            // up when its node starts, so sending works after a restart. Shown only when the backend
            // saw that happen (RestartWatch), never on a guess.
            LogosNotice {
                objectName: "rlnRestartNotice"
                Layout.fillWidth: true
                visible: root.restartNeeded
                severity: LogosNotice.Warning
                title: qsTr("Restart Basecamp to start sending")
                message: qsTr("Your membership is active, but the messaging node only picks up a membership when it starts. Quit Basecamp and open it again; then apps can send.")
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

            GetMembership {
                objectName: "rlnGet"
                Layout.fillWidth: true
                visible: !root.messagingActive
            }

            GiveMembership {
                objectName: "rlnGive"
                Layout.fillWidth: true
                visible: root.messagingActive
            }

            Item {
                Layout.preferredHeight: Theme.spacing.large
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

    // Ways to get a membership while Messaging isn't active (issue #11). Each way opens under its
    // row; one is open at a time. Nothing here decides anything about RLN: the gift link is checked
    // and redeemed by the backend (GiftLink.h), the payment steps are the Messaging row's own.
    component GetMembership: ColumnLayout {
        id: get
        property string open: "gift"
        readonly property string giftState: root.gift.state ?? ""
        readonly property bool giftBusy: get.giftState === "redeeming" || get.giftState === "confirming"
        readonly property string gifterUrl: "https://github.com/vpavlin/rln-gifter-basecamp"
        readonly property string askText: qsTr("Could you gift me an RLN membership? I need one to send on Logos Messaging. If you run RLN Gifter (%1), make a gift link for one use and send it to me in a private message.").arg(get.gifterUrl)
        spacing: Theme.spacing.small

        LogosText {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spacing.medium
            text: qsTr("Get a membership")
            font.pixelSize: Theme.typography.subtitleText
            font.weight: Theme.typography.weightBold
        }
        LogosText {
            Layout.fillWidth: true
            text: qsTr("Any of these works. Whichever comes first, the status above turns Active.")
            color: Theme.palette.textSecondary
            wrapMode: Text.WordWrap
        }

        Way {
            objectName: "rlnWayGift"
            key: "gift"
            title: qsTr("Use a gift link")
            subtitle: qsTr("Someone with RLN Gifter pays for yours")

            LogosText {
                Layout.fillWidth: true
                text: qsTr("Paste the link you were sent. It stays hidden here: the code in it works for whoever holds it.")
                color: Theme.palette.textSecondary
                wrapMode: Text.WordWrap
            }
            LogosTextField {
                id: giftField
                objectName: "rlnGiftField"
                Layout.fillWidth: true
                placeholderText: qsTr("logos-rln-gift:1?…")
                echoMode: TextInput.Password
                enabled: !get.giftBusy && get.giftState !== "active"
                onTextChanged: if (root.ready && get.giftState !== "")
                    root.backend.clearGift()
            }
            LogosButton {
                objectName: "rlnGiftCheck"
                visible: get.giftState === "" || get.giftState === "refused"
                enabled: root.ready && giftField.text.trim().length > 0
                text: qsTr("Check link")
                onClicked: root.backend.checkGift(giftField.text)
            }
            // Where it comes from, as the link says: before anything is sent.
            ColumnLayout {
                objectName: "rlnGiftFrom"
                Layout.fillWidth: true
                visible: get.giftState !== "" && get.giftState !== "refused"
                spacing: Theme.spacing.tiny
                LogosText {
                    Layout.fillWidth: true
                    text: qsTr("From gifter %1").arg(root.gift.gifter ?? "")
                    font.weight: Theme.typography.weightMedium
                    wrapMode: Text.WrapAnywhere
                }
                LogosText {
                    Layout.fillWidth: true
                    text: (root.gift.addr ?? "") !== "" ? qsTr("At %1, peer %2, as the link says. The app asks that address first, then looks the gifter up by name.").arg(root.gift.addr).arg(root.gift.peerShort) : qsTr("The link gives no address: the app looks the gifter up by name on the network.")
                    color: Theme.palette.textSecondary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                }
                LogosText {
                    Layout.fillWidth: true
                    text: qsTr("%1 messages per epoch. The gifter pays; nothing is taken from your accounts.").arg(root.gift.rate ?? "")
                    color: Theme.palette.textSecondary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.WordWrap
                }
            }
            LogosButton {
                objectName: "rlnGiftRedeem"
                visible: get.giftState === "ready"
                text: qsTr("Redeem gift")
                onClicked: root.backend.redeemGift(giftField.text)
            }
            LogosNotice {
                objectName: "rlnGiftProgress"
                Layout.fillWidth: true
                visible: get.giftBusy
                severity: LogosNotice.Info
                title: get.giftState === "redeeming" ? qsTr("Asking the gifter…") : qsTr("Granted. Waiting for the chain…")
                message: get.giftState === "redeeming" ? qsTr("Its Basecamp registers a membership for yours. This takes a minute or a few.") : qsTr("The gifter registered it. It counts once the chain shows it, usually within a few minutes.")
            }
            LogosNotice {
                objectName: "rlnGiftDone"
                Layout.fillWidth: true
                visible: get.giftState === "active"
                severity: LogosNotice.Success
                title: qsTr("You have a membership")
                message: qsTr("The chain confirmed it (leaf %1).").arg(root.gift.leafIndex ?? "")
            }
            LogosNotice {
                objectName: "rlnGiftRefused"
                Layout.fillWidth: true
                visible: get.giftState === "refused"
                severity: LogosNotice.Error
                title: root.gift.title ?? ""
                message: root.gift.message ?? ""
            }
        }

        Way {
            objectName: "rlnWayPay"
            key: "pay"
            title: qsTr("Pay from your own account")
            subtitle: qsTr("The node registers itself with TestToken you send it")
            LogosText {
                Layout.fillWidth: true
                text: (root.messagingRow.kind ?? "") === "topup" ? qsTr("The node pays from its own LEZ account once it holds enough. The Messaging row above says how much to send and how.") : qsTr("The node pays from its own LEZ account when no free membership comes. Once it waits for funds, the Messaging row above says how much to send and how.")
                color: Theme.palette.textSecondary
                wrapMode: Text.WordWrap
            }
        }

        Way {
            objectName: "rlnWayAsk"
            key: "ask"
            title: qsTr("Ask someone")
            subtitle: qsTr("Send a friend this request")
            LogosText {
                objectName: "rlnAskText"
                Layout.fillWidth: true
                text: get.askText
                color: Theme.palette.textSecondary
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.small
                LogosCopyButton {
                    objectName: "rlnAskCopy"
                    value: get.askText
                }
                LogosText {
                    Layout.fillWidth: true
                    text: qsTr("Copy the request, or let them scan it:")
                    color: Theme.palette.textTertiary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.WordWrap
                }
            }
            LogosQrCode {
                objectName: "rlnAskQr"
                Layout.alignment: Qt.AlignLeft
                text: get.askText
            }
            // RLN 0.5's prepare_membership: a design, labelled as one, until those modules ship.
            Rectangle {
                objectName: "rlnAskDesign"
                Layout.fillWidth: true
                Layout.topMargin: Theme.spacing.small
                color: "transparent"
                border.color: Theme.palette.border
                border.width: Theme.size.borderWidth
                radius: Theme.spacing.radiusLarge
                implicitHeight: designCol.implicitHeight + 2 * Theme.spacing.medium
                ColumnLayout {
                    id: designCol
                    anchors.fill: parent
                    anchors.margins: Theme.spacing.medium
                    spacing: Theme.spacing.small
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacing.small
                        LogosText {
                            Layout.fillWidth: true
                            text: qsTr("Coming with RLN 0.5")
                            font.weight: Theme.typography.weightMedium
                            wrapMode: Text.WordWrap
                        }
                        LogosBadge {
                            objectName: "rlnAskDesignBadge"
                            text: qsTr("Design, not live")
                            color: Theme.palette.textSecondary
                        }
                    }
                    LogosText {
                        Layout.fillWidth: true
                        text: qsTr("Your Basecamp prepares a membership ID first. You share the ID, and anyone can pay for it: a friend, a gifter app, a game. No secret travels, so the ID is safe to post.")
                        color: Theme.palette.textSecondary
                        font.pixelSize: Theme.typography.secondaryText
                        wrapMode: Text.WordWrap
                    }
                    Item {
                        implicitWidth: designQr.implicitWidth
                        implicitHeight: designQr.implicitHeight
                        LogosQrCode {
                            id: designQr
                            objectName: "rlnAskDesignQr"
                            opacity: 0.35
                            text: "logos-rln-prepared:1?example"
                        }
                        LogosBadge {
                            anchors.centerIn: parent
                            text: qsTr("Example")
                            color: Theme.palette.textSecondary
                        }
                    }
                }
            }
        }
    }

    // Shown while Messaging is active (issue #14): hand off to RLN Gifter, which makes gift links. This
    // app makes none itself. basecamp.apps.launch opens it; when Basecamp can't, say why and link it.
    component GiveMembership: ColumnLayout {
        id: give
        readonly property string gifterUrl: "https://github.com/vpavlin/rln-gifter-basecamp"
        property string launchError: ""
        spacing: Theme.spacing.small

        LogosText {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spacing.medium
            text: qsTr("Give a membership")
            font.pixelSize: Theme.typography.subtitleText
            font.weight: Theme.typography.weightBold
        }
        LogosText {
            Layout.fillWidth: true
            text: qsTr("RLN Gifter pays for someone else's membership from this Basecamp: it makes a gift link, you send it privately, and their Basecamp redeems it in this app.")
            color: Theme.palette.textSecondary
            wrapMode: Text.WordWrap
        }
        LogosButton {
            objectName: "rlnGiveOpen"
            text: qsTr("Open RLN Gifter")
            onClicked: {
                give.launchError = "";
                logos.request("basecamp.apps.launch", {
                    app: "rln_gifter"
                }, function (res) {
                    const ok = res && res.ok === true;
                    give.launchError = ok ? "" : ((res && res.error) ? String(res.error) : "failed");
                });
            }
        }
        // basecamp.apps.launch answers ok even when the app isn't installed (Basecamp then shows its
        // own "Couldn't Load App" dialog), so this app can't tell; it says so instead of guessing (G8).
        LogosNotice {
            objectName: "rlnGiveMissing"
            Layout.fillWidth: true
            visible: give.launchError !== ""
            severity: LogosNotice.Info
            title: qsTr("Basecamp couldn't open RLN Gifter")
            message: qsTr("It answered: %1. Install it from its page below, then try again.").arg(give.launchError)
        }
        LogosText {
            Layout.fillWidth: true
            text: qsTr("Not installed yet? Basecamp then says it couldn't load the app. RLN Gifter isn't in the app catalog; get it from its page:")
            color: Theme.palette.textTertiary
            font.pixelSize: Theme.typography.secondaryText
            wrapMode: Text.WordWrap
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacing.small
            LogosLink {
                objectName: "rlnGiveLink"
                Layout.fillWidth: true
                text: give.gifterUrl
                font.pixelSize: Theme.typography.secondaryText
                elide: Text.ElideMiddle
                onActivated: giveCopy.copy()
            }
            LogosCopyButton {
                id: giveCopy
                Layout.alignment: Qt.AlignVCenter
                value: give.gifterUrl
            }
        }
    }

    // One way to get a membership: a row that opens its body under it.
    component Way: Rectangle {
        id: way
        property string key
        property string title
        property string subtitle
        default property alias content: wayBody.data
        readonly property bool isOpen: way.parent && way.parent.open === way.key
        Layout.fillWidth: true
        color: Theme.palette.backgroundSecondary
        border.color: Theme.palette.border
        border.width: Theme.size.borderWidth
        radius: Theme.spacing.radiusLarge
        implicitHeight: wayCol.implicitHeight + 2 * Theme.spacing.small
        ColumnLayout {
            id: wayCol
            anchors.fill: parent
            anchors.margins: Theme.spacing.small
            spacing: Theme.spacing.small
            LogosListRow {
                objectName: way.objectName + ".row"
                Layout.fillWidth: true
                title: way.title
                subtitle: way.subtitle
                showChevron: !way.isOpen
                showSeparator: false
                onClicked: way.parent.open = way.isOpen ? "" : way.key
            }
            ColumnLayout {
                id: wayBody
                Layout.fillWidth: true
                Layout.leftMargin: Theme.spacing.medium
                Layout.rightMargin: Theme.spacing.medium
                Layout.bottomMargin: Theme.spacing.small
                visible: way.isOpen
                spacing: Theme.spacing.small
            }
        }
    }
}
