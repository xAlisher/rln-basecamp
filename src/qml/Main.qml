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
                        text: qsTr("A membership lets this Basecamp send on Logos Messaging. The node gets one for each registry by itself.")
                        color: Theme.palette.textSecondary
                        wrapMode: Text.WordWrap
                    }
                }
                LogosButton {
                    objectName: "rlnRefresh"
                    Layout.alignment: Qt.AlignTop | Qt.AlignLeft
                    compact: true
                    enabled: root.ready && !root.checking
                    text: root.checking ? qsTr("Checking…") : qsTr("Refresh")
                    onClicked: root.refresh()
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
                        text: qsTr("Both need a top-up from the same account")
                        font.weight: Theme.typography.weightBold
                        wrapMode: Text.WordWrap
                    }
                    TopUpDetails {
                        Layout.fillWidth: true
                        amountTokens: root.shared.totalTokens ?? ""
                        amountLabel: qsTr("Send in total")
                        payer: root.shared.payer ?? ""
                        payerAddress: root.shared.payerAddress ?? ""
                        balanceTokens: root.shared.balanceTokens ?? ""
                        hasBalance: root.shared.balanceTokens !== undefined
                        baseUnits: root.shared.totalBaseUnits ?? ""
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
                            topup: qsTr("Top-up needed"),
                            refused: qsTr("Refused"),
                            notStarted: qsTr("Not started"),
                            checking: qsTr("Checking")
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
                amountLabel: qsTr("Amount")
                payer: statusRow.row.payer ?? ""
                payerAddress: statusRow.row.payerAddress ?? ""
                balanceTokens: statusRow.row.balanceTokens ?? ""
                hasBalance: statusRow.row.balanceTokens !== undefined
                baseUnits: statusRow.row.required ?? ""
                initialKey: statusRow.row.initialKey ?? ""
                neverFunded: statusRow.row.balanceIsZero ?? true
            }
            LogosText {
                Layout.fillWidth: true
                visible: text.length > 0
                text: statusRow.row.breakdown ?? ""
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.WordWrap
            }
            LogosText {
                Layout.fillWidth: true
                visible: text.length > 0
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

    // Where to send, how much, and what happens next. Copy buttons put the full values on the
    // clipboard: the LEZ address as the LEZ wallet takes it (base58), the amount in TestToken.
    component TopUpDetails: ColumnLayout {
        id: details

        property string amountTokens
        property string amountLabel
        property string payer
        property string payerAddress
        property string balanceTokens
        property bool hasBalance: false
        // Amount in base units, for the wallet CLI's --amount.
        property string baseUnits
        // "00" + key commitment, verified by the backend against the payer; empty when it couldn't be.
        property string initialKey
        // Holds nothing: may never have received anything, so only its initial key can fund it.
        property bool neverFunded: true
        readonly property string docsUrl: "https://docs.logos.co/lez/rln/register-rln-membership-from-basecamp"
        readonly property string cliCommand: "wallet auth-transfer send --from Public/<your account> --to-initial-key "
                                             + details.initialKey + " --amount " + details.baseUnits

        function middle(s) {
            return s.length > 16 ? s.slice(0, 6) + "…" + s.slice(-6) : s;
        }

        spacing: Theme.spacing.small

        GridLayout {
            Layout.fillWidth: true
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
                text: qsTr("To account")
                color: Theme.palette.textSecondary
            }
            LogosCopyableText {
                objectName: "rlnCopyAddress"
                Layout.fillWidth: true
                text: details.middle(details.payerAddress)
                copyText: details.payerAddress
            }
            LogosText {
                text: qsTr("Same, in hex")
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
            }
            LogosCopyableText {
                objectName: "rlnCopyHex"
                Layout.fillWidth: true
                text: details.middle(details.payer)
                copyText: details.payer
                textColor: Theme.palette.textTertiary
            }
            LogosText {
                visible: details.hasBalance
                text: qsTr("Balance now")
                color: Theme.palette.textSecondary
            }
            LogosText {
                objectName: "rlnBalance"
                Layout.fillWidth: true
                visible: details.hasBalance
                text: qsTr("%1 TestToken").arg(details.balanceTokens)
            }
        }
        LogosText {
            Layout.fillWidth: true
            visible: !details.neverFunded
            text: qsTr("Send it from the LEZ wallet app. Basecamp registers by itself once the balance arrives; there is nothing to click here.")
            color: Theme.palette.textSecondary
            font.pixelSize: Theme.typography.secondaryText
            wrapMode: Text.WordWrap
        }
        // A never-funded LEZ account takes its first transfer only by its initial key, and the LEZ
        // app can't send to one yet (logos-execution-zone#1197): only the wallet CLI can.
        ColumnLayout {
            Layout.fillWidth: true
            visible: details.neverFunded
            spacing: Theme.spacing.small

            LogosText {
                Layout.fillWidth: true
                text: details.initialKey.length > 0
                      ? qsTr("This account hasn't received anything yet, so the first transfer must name its initial key, not the address. The LEZ wallet app can't send to an initial key yet; use the LEZ wallet CLI from an account that holds TestToken:")
                      : qsTr("This account hasn't received anything yet, so the first transfer must name its initial key, which this app couldn't confirm. The docs below show how to read it and send with the LEZ wallet CLI.")
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.WordWrap
            }
            GridLayout {
                Layout.fillWidth: true
                visible: details.initialKey.length > 0
                columns: details.width < 400 ? 1 : 2
                columnSpacing: Theme.spacing.medium
                rowSpacing: Theme.spacing.tiny

                LogosText {
                    text: qsTr("Initial key")
                    color: Theme.palette.textSecondary
                }
                LogosCopyableText {
                    objectName: "rlnCopyInitialKey"
                    Layout.fillWidth: true
                    text: details.middle(details.initialKey)
                    copyText: details.initialKey
                }
                LogosText {
                    text: qsTr("Command")
                    color: Theme.palette.textSecondary
                }
                LogosCopyableText {
                    objectName: "rlnCopyCommand"
                    Layout.fillWidth: true
                    text: qsTr("wallet auth-transfer send … --amount %1").arg(details.baseUnits)
                    copyText: details.cliCommand
                }
            }
            LogosText {
                Layout.fillWidth: true
                visible: details.initialKey.length > 0
                text: qsTr("Replace <your account> with your account id. The amount is in base units (%1 TestToken). After this first transfer the address works from any wallet, and Basecamp registers by itself once the balance arrives.").arg(details.amountTokens)
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.WordWrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.small
                // Tapping the link copies it too; it never opens a browser.
                LogosLink {
                    objectName: "rlnTopUpDocsLink"
                    Layout.fillWidth: true
                    text: details.docsUrl
                    font.pixelSize: Theme.typography.secondaryText
                    elide: Text.ElideMiddle
                    onActivated: topUpDocsCopy.copy()
                }
                LogosCopyButton {
                    id: topUpDocsCopy
                    objectName: "rlnTopUpDocsCopy"
                    Layout.alignment: Qt.AlignVCenter
                    value: details.docsUrl
                }
            }
        }
    }
}
