// Unit tests for src/NodeStatus.*: the Node section's parsers. Run: tests/run-unit.sh
// Fixtures tests/fixtures/node-* are real answers read from delivery_module 0.4.2 in Basecamp 0.4.2 on
// Testnet v0.4 (logos.test preset, Core node started by Chat) on 2026-12-15.
#include "NodeStatus.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <cstdio>

using namespace node_status;

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)
#define CHECK_EQ(a, b)                                                                     \
    do {                                                                                   \
        const QString _a = (a), _b = (b);                                                  \
        if (_a != _b) {                                                                    \
            std::fprintf(stderr, "FAIL %s:%d: %s\n  got:  %s\n  want: %s\n", __FILE__,     \
                         __LINE__, #a, qPrintable(_a), qPrintable(_b));                    \
            ++failures;                                                                    \
        }                                                                                  \
    } while (0)

static QString fixture(const char* name)
{
    QFile f(QStringLiteral(FIXTURES "/") + QLatin1String(name));
    if (!f.open(QIODevice::ReadOnly)) {
        std::fprintf(stderr, "missing fixture %s\n", name);
        ++failures;
        return {};
    }
    return QString::fromUtf8(f.readAll());
}

static QString f(const QVariantMap& m, const char* k) { return m.value(QLatin1String(k)).toString(); }
static const QString nnbsp = QString(QChar(0x202F));

static QVariantMap statById(const QVariantList& rows, const char* id)
{
    for (const QVariant& r : rows)
        if (r.toMap().value(QStringLiteral("id")).toString() == QLatin1String(id))
            return r.toMap();
    return {};
}

static void testConnection()
{
    const QVariantMap real = connection(fixture("node-connection-status.txt"));
    CHECK_EQ(f(real, "status"), QStringLiteral("Disconnected"));
    CHECK_EQ(f(real, "label"), QStringLiteral("Not connected"));
    CHECK_EQ(f(real, "tone"), QStringLiteral("bad"));
    CHECK_EQ(f(connection(QStringLiteral("Connected")), "tone"), QStringLiteral("good"));
    CHECK_EQ(f(connection(QStringLiteral("PartiallyConnected")), "label"), QStringLiteral("Partly connected"));
    CHECK_EQ(f(connection(QStringLiteral("PartiallyConnected")), "tone"), QStringLiteral("warn"));
    // Unknown status: shown as given, no verdict.
    CHECK_EQ(f(connection(QStringLiteral("Dialing")), "label"), QStringLiteral("Dialing"));
    CHECK_EQ(f(connection(QStringLiteral("Dialing")), "tone"), QStringLiteral("none"));
}

static void testInfoIds()
{
    const QStringList ids = infoIds(fixture("node-info-ids.json"));
    CHECK(ids.size() == 11);
    CHECK(ids.contains(QStringLiteral("PeerId")));
    CHECK(ids.contains(QStringLiteral("Metrics")));
    // Refusals: not an array, or an array with a non-string.
    CHECK(infoIds(QStringLiteral("{\"a\":1}")).isEmpty());
    CHECK(infoIds(QStringLiteral("[\"Version\", 3]")).isEmpty());
    CHECK(infoIds(QString()).isEmpty());
    CHECK(infoIds(QStringLiteral("not json")).isEmpty());

    const QStringList shown = shownIds(ids);
    CHECK_EQ(shown.join(u','), QStringLiteral("Version,PeerId,Multiaddrs,ENR,MixPubKey,BoundPorts,StoreNodes,MaxMessageSize"));
    // An id this app doesn't know is kept, after the known ones; Metrics/IsRunning/MyBoundPorts never get a row.
    CHECK_EQ(shownIds({QStringLiteral("Foo"), QStringLiteral("PeerId"), QStringLiteral("Metrics"),
                       QStringLiteral("IsRunning"), QStringLiteral("MyBoundPorts")})
                 .join(u','),
             QStringLiteral("PeerId,Foo"));
    // Not advertised = not shown.
    CHECK(shownIds({}).isEmpty());
}

static void testInfoRows()
{
    const QVariantMap version = infoRow(QStringLiteral("Version"), fixture("node-info-Version.txt"));
    CHECK_EQ(f(version, "display"), QStringLiteral("v0.41.1-g7c4423"));
    CHECK(!version.value(QStringLiteral("copy")).toBool());

    const QVariantMap peer = infoRow(QStringLiteral("PeerId"), fixture("node-info-PeerId.txt"));
    CHECK_EQ(f(peer, "label"), QStringLiteral("Peer ID"));
    CHECK_EQ(f(peer, "display"), QStringLiteral("16Uiu2HA…uanhoBWW"));
    CHECK_EQ(peer.value(QStringLiteral("values")).toStringList().value(0),
             QStringLiteral("16Uiu2HAmJq1WQx7JC6Gpq8HybASPDYDHt9CAdxJpYQrzuanhoBWW"));
    CHECK(peer.value(QStringLiteral("copy")).toBool());

    const QVariantMap enr = infoRow(QStringLiteral("ENR"), fixture("node-info-ENR.txt"));
    CHECK(f(enr, "display").startsWith(QStringLiteral("enr:-K24")));
    CHECK(enr.value(QStringLiteral("values")).toStringList().value(0).startsWith(QStringLiteral("enr:")));

    const QVariantMap addrs = infoRow(QStringLiteral("Multiaddrs"), fixture("node-info-Multiaddrs.txt"));
    CHECK_EQ(f(addrs, "label"), QStringLiteral("Listening on"));
    const QStringList shorts = addrs.value(QStringLiteral("shorts")).toStringList();
    CHECK(shorts.size() == 2);
    CHECK_EQ(shorts.value(0), QStringLiteral("/ip4/192.168.1.100/tcp/46645"));
    CHECK_EQ(shorts.value(1), QStringLiteral("/ip4/192.168.1.100/udp/38100/quic-v1"));
    // The copy carries the whole address, peer id included.
    CHECK(addrs.value(QStringLiteral("values")).toStringList().value(0).endsWith(QStringLiteral("/p2p/16Uiu2HAmJq1WQx7JC6Gpq8HybASPDYDHt9CAdxJpYQrzuanhoBWW")));

    const QVariantMap ports = infoRow(QStringLiteral("BoundPorts"), fixture("node-info-BoundPorts.txt"));
    // Port 0 (webSocket, rest, metrics) = not bound: not listed.
    CHECK_EQ(f(ports, "display"), QStringLiteral("TCP 46645 · QUIC 38100 · Discovery UDP 52948"));
    CHECK(infoRow(QStringLiteral("BoundPorts"), QStringLiteral("{\"tcp\":0}")).isEmpty());
    // MyBoundPorts gets no row of its own: on this node it is the same answer as BoundPorts.
    CHECK_EQ(f(infoRow(QStringLiteral("MyBoundPorts"), fixture("node-info-MyBoundPorts.txt")), "display"), f(ports, "display"));

    const QVariantMap store = infoRow(QStringLiteral("StoreNodes"), fixture("node-info-StoreNodes.txt"));
    CHECK_EQ(f(store, "display"), QStringLiteral("6 store nodes"));
    CHECK_EQ(store.value(QStringLiteral("shorts")).toStringList().value(0), QStringLiteral("node-01.do-ams3.logos.test.status.im"));
    CHECK(infoRow(QStringLiteral("StoreNodes"), QStringLiteral("[]")).isEmpty());

    const QVariantMap size = infoRow(QStringLiteral("MaxMessageSize"), fixture("node-info-MaxMessageSize.txt"));
    CHECK_EQ(f(size, "display"), QStringLiteral("153.6 KB"));
    CHECK_EQ(f(infoRow(QStringLiteral("MaxMessageSize"), QStringLiteral("big")), "display"), QStringLiteral("big"));

    const QVariantMap mix = infoRow(QStringLiteral("MixPubKey"), fixture("node-info-MixPubKey.txt"));
    CHECK_EQ(f(mix, "display"), QStringLiteral("0x8bc8be…7f4a5316"));

    // An advertised item with no value (feature unconfigured) gets no row.
    CHECK(infoRow(QStringLiteral("ENR"), QStringLiteral("  ")).isEmpty());
    // An unknown id: shown as given.
    CHECK_EQ(f(infoRow(QStringLiteral("Foo"), QStringLiteral("bar")), "display"), QStringLiteral("bar"));
    CHECK_EQ(f(infoRow(QStringLiteral("Foo"), QStringLiteral("bar")), "label"), QStringLiteral("Foo"));

    CHECK(isRunning(fixture("node-info-IsRunning.txt")) == 1);
    CHECK(isRunning(QStringLiteral("false")) == 0);
    CHECK(isRunning(QStringLiteral("")) == -1);
    CHECK(isRunning(QStringLiteral("yes")) == -1);
}

static void testMetrics()
{
    const QList<Sample> samples = parseOpenMetrics(fixture("node-metrics.txt"));
    CHECK(samples.size() > 500);

    const QVariantList rows = trafficRows(samples);
    CHECK(rows.size() == 7);
    CHECK_EQ(f(statById(rows, "peers"), "value"), QStringLiteral("10"));
    CHECK_EQ(f(statById(rows, "relayPeers"), "value"), QStringLiteral("6"));  // In 0 + Out 6
    CHECK_EQ(f(statById(rows, "knownPeers"), "value"), QStringLiteral("14"));
    CHECK_EQ(f(statById(rows, "received"), "value"), QStringLiteral("95.4 KB"));
    CHECK_EQ(f(statById(rows, "sent"), "value"), QStringLiteral("34.1 KB"));
    CHECK_EQ(f(statById(rows, "relayed"), "value"), QStringLiteral("42"));
    CHECK_EQ(f(statById(rows, "relayed"), "caption"), QStringLiteral("messages"));
    CHECK_EQ(f(statById(rows, "delivered"), "value"), QStringLiteral("2"));
    CHECK_EQ(f(statById(rows, "delivered"), "caption"), QStringLiteral("messages: 2 live, 0 caught up"));

    // Labels with escapes and commas inside quotes.
    const QList<Sample> odd = parseOpenMetrics(
        QStringLiteral("x_total{a=\"q\\\"u,o}te\",b=\"2\"} 3.5 1700000000\n# c\n\nbad line here\ny{unterminated=\"v} 1\nz NaN\n"));
    CHECK(odd.size() == 1);
    CHECK_EQ(odd.value(0).labels.value(QStringLiteral("a")).toString(), QStringLiteral("q\"u,o}te"));
    CHECK(odd.value(0).value == 3.5);

    // Nothing present = nothing shown (no zeros made up).
    CHECK(trafficRows(parseOpenMetrics(QString())).isEmpty());
    CHECK(trafficRows(parseOpenMetrics(QStringLiteral("process_open_fds 51.0\n"))).isEmpty());
    // Only what's there: a scrape with only libp2p_peers gives only that row.
    const QVariantList one = trafficRows(parseOpenMetrics(QStringLiteral("libp2p_peers 3\n")));
    CHECK(one.size() == 1);
    CHECK_EQ(f(statById(one, "peers"), "value"), QStringLiteral("3"));
    // A labelled libp2p_peers isn't the total: ignored.
    CHECK(trafficRows(parseOpenMetrics(QStringLiteral("libp2p_peers{x=\"1\"} 3\n"))).isEmpty());
    // A count that isn't a whole number isn't shown.
    CHECK(trafficRows(parseOpenMetrics(QStringLiteral("libp2p_peers 2.5\n"))).isEmpty());
}

static void testRlnLine()
{
    const QJsonObject ready = QJsonDocument::fromJson(fixture("node-rlnState-ready.json").toUtf8()).object();
    CHECK_EQ(f(rlnLine(ready), "text"), QStringLiteral("Ready, Core node"));
    CHECK_EQ(f(rlnLine(QJsonObject{{"state", "Failed"}, {"message", "no chain"}}), "text"), QStringLiteral("Failed: no chain"));
    CHECK_EQ(f(rlnLine(QJsonObject{{"state", "Initializing"}, {"message", ""}}), "text"), QStringLiteral("Starting up"));
    CHECK_EQ(f(rlnLine(QJsonObject{{"state", "Disabled"}, {"message", ""}}), "state"), QStringLiteral("Disabled"));
    CHECK(rlnLine(QJsonObject{}).isEmpty());
}

static void testHelpers()
{
    CHECK_EQ(bytesText(0), QStringLiteral("0 B"));
    CHECK_EQ(bytesText(999), QStringLiteral("999 B"));
    CHECK_EQ(bytesText(1000), QStringLiteral("1.0 KB"));
    CHECK_EQ(bytesText(999960), QStringLiteral("1.0 MB"));
    CHECK_EQ(bytesText(3400000000.0), QStringLiteral("3.4 GB"));
    CHECK_EQ(bytesText(-1), QString());
    CHECK_EQ(countText(1234567), QStringLiteral("1") + nnbsp + QStringLiteral("234") + nnbsp + QStringLiteral("567"));
    CHECK_EQ(countText(0), QStringLiteral("0"));
    CHECK_EQ(countText(-3), QString());
    CHECK_EQ(middle(QStringLiteral("short")), QStringLiteral("short"));
}

int main()
{
    testConnection();
    testInfoIds();
    testInfoRows();
    testMetrics();
    testRlnLine();
    testHelpers();
    if (failures) {
        std::fprintf(stderr, "%d node_status check(s) failed\n", failures);
        return 1;
    }
    std::printf("node_status: all checks passed\n");
    return 0;
}
