#include "NodeStatus.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>

#include <cmath>

namespace node_status {

namespace {

const QString kRelayProtocol = QStringLiteral("/vac/waku/relay/2.0.0");

// Reads `name{labels}` and the value after it; false on anything malformed.
bool parseLine(const QString& line, Sample& out)
{
    int i = 0;
    const int n = line.size();
    while (i < n && (line[i].isLetterOrNumber() || line[i] == u'_' || line[i] == u':'))
        ++i;
    if (i == 0)
        return false;
    out.name = line.left(i);
    out.labels.clear();
    if (i < n && line[i] == u'{') {
        ++i;
        for (;;) {
            while (i < n && (line[i] == u' ' || line[i] == u','))
                ++i;
            if (i < n && line[i] == u'}') {
                ++i;
                break;
            }
            const int keyStart = i;
            while (i < n && line[i] != u'=' && line[i] != u'}')
                ++i;
            if (i >= n || line[i] != u'=')
                return false;
            const QString key = line.mid(keyStart, i - keyStart).trimmed();
            ++i;
            if (i >= n || line[i] != u'"')
                return false;
            ++i;
            QString value;
            bool closed = false;
            while (i < n) {
                const QChar c = line[i++];
                if (c == u'\\' && i < n) {
                    const QChar e = line[i++];
                    value += e == u'n' ? QChar(u'\n') : e;
                } else if (c == u'"') {
                    closed = true;
                    break;
                } else {
                    value += c;
                }
            }
            if (!closed || key.isEmpty())
                return false;
            out.labels.insert(key, value);
        }
    }
    // The value, then an optional timestamp.
    const QStringList rest = line.mid(i).trimmed().split(u' ', Qt::SkipEmptyParts);
    if (rest.isEmpty())
        return false;
    bool ok = false;
    const QString v = rest.first();
    if (v == QLatin1String("NaN") || v.endsWith(QLatin1String("Inf")))
        return false;
    out.value = v.toDouble(&ok);
    return ok;
}

QString shortAddr(const QString& addr)
{
    // "/ip4/1.2.3.4/tcp/1/p2p/16Uiu…": the peer id is on its own row, so the address shows without it.
    const int p2p = addr.indexOf(QLatin1String("/p2p/"));
    return p2p > 0 ? addr.left(p2p) : addr;
}

QString storeHost(const QString& addr)
{
    // "/dns4/<host>/tcp/…" -> "<host>"; any other shape -> the address without its peer id.
    const QStringList parts = addr.split(u'/', Qt::SkipEmptyParts);
    if (parts.size() >= 2 && (parts[0] == QLatin1String("dns4") || parts[0] == QLatin1String("dns6")
                              || parts[0] == QLatin1String("dns") || parts[0] == QLatin1String("ip4")
                              || parts[0] == QLatin1String("ip6")))
        return parts[1];
    return shortAddr(addr);
}

QVariantMap row(const QString& id, const QString& label, const QStringList& values, const QStringList& shorts,
                const QString& display, bool copy)
{
    return {{QStringLiteral("id"), id},
            {QStringLiteral("label"), label},
            {QStringLiteral("values"), values},
            {QStringLiteral("shorts"), shorts},
            {QStringLiteral("display"), display},
            {QStringLiteral("copy"), copy}};
}

QVariantMap stat(const QString& id, const QString& label, const QString& value, const QString& caption = {})
{
    QVariantMap m{{QStringLiteral("id"), id}, {QStringLiteral("label"), label}, {QStringLiteral("value"), value}};
    if (!caption.isEmpty())
        m.insert(QStringLiteral("caption"), caption);
    return m;
}

}  // namespace

QList<Sample> parseOpenMetrics(const QString& text)
{
    QList<Sample> out;
    const QStringList lines = text.split(u'\n');
    for (const QString& raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(u'#'))
            continue;
        Sample s;
        if (parseLine(line, s))
            out.append(s);
    }
    return out;
}

QVariantMap connection(const QString& status)
{
    const QString s = status.trimmed();
    QString label = s, tone = QStringLiteral("none");
    if (s == QLatin1String("Connected")) {
        tone = QStringLiteral("good");
    } else if (s == QLatin1String("PartiallyConnected")) {
        label = QStringLiteral("Partly connected");
        tone = QStringLiteral("warn");
    } else if (s == QLatin1String("Disconnected")) {
        label = QStringLiteral("Not connected");
        tone = QStringLiteral("bad");
    }
    return {{QStringLiteral("status"), s}, {QStringLiteral("label"), label}, {QStringLiteral("tone"), tone}};
}

QStringList infoIds(const QString& answer)
{
    const QJsonDocument doc = QJsonDocument::fromJson(answer.toUtf8());
    if (!doc.isArray())
        return {};
    QStringList out;
    for (const QJsonValue& v : doc.array()) {
        if (!v.isString())
            return {};
        out.append(v.toString());
    }
    return out;
}

QStringList shownIds(const QStringList& advertised)
{
    static const QStringList known = {
        QStringLiteral("Version"),    QStringLiteral("PeerId"),     QStringLiteral("Multiaddrs"),
        QStringLiteral("ENR"),        QStringLiteral("MixPubKey"),  QStringLiteral("BoundPorts"),
        QStringLiteral("StoreNodes"), QStringLiteral("MaxMessageSize")};
    static const QStringList skipped = {QStringLiteral("Metrics"), QStringLiteral("IsRunning"),
                                        QStringLiteral("MyBoundPorts")};
    QStringList out;
    for (const QString& id : known)
        if (advertised.contains(id))
            out.append(id);
    for (const QString& id : advertised)
        if (!known.contains(id) && !skipped.contains(id) && !out.contains(id))
            out.append(id);
    return out;
}

QVariantMap infoRow(const QString& id, const QString& valueIn)
{
    const QString value = valueIn.trimmed();
    if (value.isEmpty())
        return {};

    if (id == QLatin1String("Version"))
        return row(id, QStringLiteral("Version"), {value}, {value}, value, false);
    if (id == QLatin1String("PeerId"))
        return row(id, QStringLiteral("Peer ID"), {value}, {middle(value)}, middle(value), true);
    if (id == QLatin1String("ENR"))
        return row(id, QStringLiteral("ENR"), {value}, {middle(value)}, middle(value), true);
    if (id == QLatin1String("MixPubKey"))
        return row(id, QStringLiteral("Mix public key"), {value}, {middle(value)}, middle(value), true);

    if (id == QLatin1String("Multiaddrs")) {
        QStringList values, shorts;
        for (const QString& a : value.split(u',', Qt::SkipEmptyParts)) {
            values.append(a.trimmed());
            shorts.append(shortAddr(a.trimmed()));
        }
        if (values.isEmpty())
            return {};
        return row(id, QStringLiteral("Listening on"), values, shorts, shorts.join(QStringLiteral(", ")), true);
    }

    if (id == QLatin1String("StoreNodes")) {
        const QJsonDocument doc = QJsonDocument::fromJson(value.toUtf8());
        if (!doc.isArray())
            return row(id, QStringLiteral("Store nodes"), {value}, {middle(value)}, middle(value), true);
        QStringList values, shorts;
        for (const QJsonValue& v : doc.array()) {
            if (!v.isString() || v.toString().isEmpty())
                continue;
            values.append(v.toString());
            shorts.append(storeHost(v.toString()));
        }
        if (values.isEmpty())
            return {};
        const QString display = values.size() == 1 ? QStringLiteral("1 store node")
                                                   : QStringLiteral("%1 store nodes").arg(values.size());
        return row(id, QStringLiteral("Store nodes"), values, shorts, display, true);
    }

    if (id == QLatin1String("BoundPorts") || id == QLatin1String("MyBoundPorts")) {
        const QJsonDocument doc = QJsonDocument::fromJson(value.toUtf8());
        if (!doc.isObject())
            return row(id, QStringLiteral("Ports"), {value}, {value}, value, false);
        // Port 0 = not bound: nothing to show for it.
        static const QList<QPair<QString, QString>> names = {
            {QStringLiteral("tcp"), QStringLiteral("TCP")},
            {QStringLiteral("quic"), QStringLiteral("QUIC")},
            {QStringLiteral("webSocket"), QStringLiteral("WebSocket")},
            {QStringLiteral("discv5Udp"), QStringLiteral("Discovery UDP")},
            {QStringLiteral("rest"), QStringLiteral("REST")},
            {QStringLiteral("metrics"), QStringLiteral("Metrics")}};
        const QJsonObject o = doc.object();
        QStringList parts;
        for (const auto& [key, name] : names) {
            const double port = o.value(key).toDouble(0);
            if (port > 0 && port < 65536 && std::floor(port) == port)
                parts.append(QStringLiteral("%1 %2").arg(name).arg(static_cast<int>(port)));
        }
        if (parts.isEmpty())
            return {};
        const QString display = parts.join(QStringLiteral(" · "));
        return row(id, QStringLiteral("Ports"), {display}, {display}, display, false);
    }

    if (id == QLatin1String("MaxMessageSize")) {
        bool ok = false;
        const double bytes = value.toDouble(&ok);
        const QString display = ok && bytes >= 0 ? bytesText(bytes) : value;
        return row(id, QStringLiteral("Largest message"), {display}, {display}, display, false);
    }

    // An id this app doesn't know: shown as the node gave it.
    const bool longValue = value.size() > 24;
    return row(id, id, {value}, {longValue ? middle(value) : value}, longValue ? middle(value) : value, longValue);
}

int isRunning(const QString& value)
{
    const QString v = value.trimmed().toLower();
    if (v == QLatin1String("true"))
        return 1;
    if (v == QLatin1String("false"))
        return 0;
    return -1;
}

QVariantList trafficRows(const QList<Sample>& samples)
{
    bool hasPeers = false, hasRelay = false, hasStore = false, hasIn = false, hasOut = false, hasRelayed = false,
         hasDelivered = false;
    double peers = 0, relay = 0, store = 0, in = 0, out = 0, relayed = 0, live = 0, history = 0, delivered = 0;
    for (const Sample& s : samples) {
        if (s.name == QLatin1String("libp2p_peers") && s.labels.isEmpty()) {
            hasPeers = true;
            peers = s.value;
        } else if (s.name == QLatin1String("logos_delivery_connected_peers")
                   && s.labels.value(QStringLiteral("protocol")).toString() == kRelayProtocol) {
            hasRelay = true;
            relay += s.value;
        } else if (s.name == QLatin1String("logos_delivery_peer_store_size")) {
            hasStore = true;
            store = s.value;
        } else if (s.name == QLatin1String("libp2p_network_bytes_total")) {
            const QString dir = s.labels.value(QStringLiteral("direction")).toString();
            if (dir == QLatin1String("in")) {
                hasIn = true;
                in = s.value;
            } else if (dir == QLatin1String("out")) {
                hasOut = true;
                out = s.value;
            }
        } else if (s.name == QLatin1String("logos_delivery_node_messages_total")
                   && s.labels.value(QStringLiteral("type")).toString() == QLatin1String("relay")) {
            hasRelayed = true;
            relayed = s.value;
        } else if (s.name == QLatin1String("logos_delivery_recv_messages_total")) {
            hasDelivered = true;
            delivered += s.value;
            const QString src = s.labels.value(QStringLiteral("source")).toString();
            if (src == QLatin1String("live"))
                live += s.value;
            else if (src == QLatin1String("history"))
                history += s.value;
        }
    }

    QVariantList rows;
    if (hasPeers)
        rows.append(stat(QStringLiteral("peers"), QStringLiteral("Connected peers"), countText(peers)));
    if (hasRelay)
        rows.append(stat(QStringLiteral("relayPeers"), QStringLiteral("Relay peers"), countText(relay)));
    if (hasStore)
        rows.append(stat(QStringLiteral("knownPeers"), QStringLiteral("Known peers"), countText(store)));
    if (hasIn)
        rows.append(stat(QStringLiteral("received"), QStringLiteral("Received"), bytesText(in)));
    if (hasOut)
        rows.append(stat(QStringLiteral("sent"), QStringLiteral("Sent"), bytesText(out)));
    if (hasRelayed)
        rows.append(stat(QStringLiteral("relayed"), QStringLiteral("Relayed"), countText(relayed),
                         QStringLiteral("messages")));
    if (hasDelivered)
        rows.append(stat(QStringLiteral("delivered"), QStringLiteral("To apps"), countText(delivered),
                         QStringLiteral("messages: %1 live, %2 caught up").arg(countText(live), countText(history))));
    // A row whose number couldn't be written (negative, fractional count) is left out.
    QVariantList kept;
    for (const QVariant& r : rows)
        if (!r.toMap().value(QStringLiteral("value")).toString().isEmpty())
            kept.append(r);
    return kept;
}

QVariantMap rlnLine(const QJsonObject& rlnState)
{
    const QString state = rlnState.value(QStringLiteral("state")).toString();
    const QString message = rlnState.value(QStringLiteral("message")).toString().trimmed();
    const QString mode = rlnState.value(QStringLiteral("mode")).toString();
    QString text;
    if (state == QLatin1String("Ready"))
        text = mode.isEmpty() ? QStringLiteral("Ready") : QStringLiteral("Ready, %1 node").arg(mode);
    else if (state == QLatin1String("Initializing"))
        text = QStringLiteral("Starting up");
    else if (state == QLatin1String("Disabled"))
        text = QStringLiteral("Off: this network has no RLN, or no node yet");
    else if (state == QLatin1String("Failed"))
        text = message.isEmpty() ? QStringLiteral("Failed") : QStringLiteral("Failed: %1").arg(message);
    else if (state.isEmpty())
        return {};
    else
        text = state;
    return {{QStringLiteral("state"), state}, {QStringLiteral("text"), text}};
}

QString bytesText(double bytes)
{
    if (!(bytes >= 0) || std::isinf(bytes))
        return {};
    if (bytes < 1000)
        return QStringLiteral("%1 B").arg(static_cast<qint64>(bytes));
    static const char* units[] = {"KB", "MB", "GB", "TB"};
    double v = bytes;
    int u = -1;
    while (v >= 1000 && u < 3) {
        v /= 1000;
        ++u;
    }
    // One decimal, rounded; "1000.0 KB" rolls over to the next unit.
    double rounded = std::round(v * 10) / 10;
    if (rounded >= 1000 && u < 3) {
        rounded = std::round(rounded / 1000 * 10) / 10;
        ++u;
    }
    return QStringLiteral("%1 %2").arg(QString::number(rounded, 'f', 1), QLatin1String(units[u]));
}

QString countText(double v)
{
    if (!(v >= 0) || std::isinf(v) || std::floor(v) != v || v > 9e15)
        return {};
    QString digits = QString::number(static_cast<qint64>(v));
    for (int i = digits.size() - 3; i > 0; i -= 3)
        digits.insert(i, QChar(0x202F));  // narrow no-break space
    return digits;
}

QString middle(const QString& s)
{
    return s.size() > 24 ? s.left(8) + QStringLiteral("…") + s.right(8) : s;
}

}  // namespace node_status
