#pragma once

// What the Node section shows, worked out from delivery_module's own answers (0.4.2):
//  - getConnectionStatus(): "Connected" | "PartiallyConnected" | "Disconnected";
//  - getAvailableNodeInfoIDs() then getNodeInfo(id) for each id the node advertises;
//  - collectOpenMetricsText(): the node's Prometheus/OpenMetrics exposition text;
//  - rlnState(): the node's RLN bring-up.
//
// Plain functions over QtCore only, so tests/run-unit.sh covers every shape without a running
// Basecamp. Nothing here guesses: a value the node didn't give is left out, never filled in (G8).

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace node_status {

// One sample line of an OpenMetrics text: `name{label="v",...} value`.
struct Sample {
    QString name;
    QVariantMap labels;
    double value = 0;
};

// Every well-formed sample line; comments, blank and malformed lines are skipped.
QList<Sample> parseOpenMetrics(const QString& text);

// The connection status in plain words: {status, label, tone}. tone is good | warn | bad | none.
// An unknown status is shown as the node gave it, with tone none.
QVariantMap connection(const QString& status);

// The node info ids the node advertises (a JSON array of strings). Empty for anything else.
QStringList infoIds(const QString& answer);

// The ids worth a row, in the order shown: the advertised ones this app knows first (Version,
// PeerId, Multiaddrs, ENR, MixPubKey, BoundPorts, StoreNodes, MaxMessageSize), then any other
// advertised id as the node names it. Metrics (read separately), IsRunning (the status line) and
// MyBoundPorts (the same as BoundPorts on this node) get no row.
QStringList shownIds(const QStringList& advertised);

// One node info row for `id` and the value getNodeInfo gave: {id, label, values (list of strings),
// display (one line), copy (bool: long ids get a copy action and elide in the middle)}.
// Empty map when the value is empty (an advertised item whose feature is unconfigured).
QVariantMap infoRow(const QString& id, const QString& value);

// IsRunning's answer: "true" -> 1, "false" -> 0, anything else -> -1 (unknown).
int isRunning(const QString& value);

// Peers and traffic read from the metrics text: [{id, label, value, caption?}]. Only metrics that are
// present produce a row; no row is computed from a guess.
//   peers       libp2p_peers                                         connected peers
//   relayPeers  logos_delivery_connected_peers{protocol=relay}, In+Out
//   knownPeers  logos_delivery_peer_store_size
//   received    libp2p_network_bytes_total{direction="in"}
//   sent        libp2p_network_bytes_total{direction="out"}
//   relayed     logos_delivery_node_messages_total{type="relay"}         (caption: messages)
//   delivered   logos_delivery_recv_messages_total, all sources (caption: live / history)
QVariantList trafficRows(const QList<Sample>& samples);

// rlnState in one line: {state, text}. "Ready" (+ mode), "Initializing", "Disabled", "Failed: <msg>".
QVariantMap rlnLine(const QJsonObject& rlnState);

// --- helpers, exposed for tests ---

// Bytes as text: "950 B", "95.5 KB", "1.2 MB", "3.4 GB" (1000-based, one decimal).
QString bytesText(double bytes);
// A whole count with thin grouping: "1 234 567". Empty for a negative or non-integral value.
QString countText(double v);
// The first 8 and last 8 characters around an ellipsis when longer than 24.
QString middle(const QString& s);

}  // namespace node_status
