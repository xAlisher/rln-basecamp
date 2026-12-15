#include "DeliveryNodeBackend.h"

#include "logos_sdk.h"  // generated: modules().delivery_module / rln_module / rln_lez_module

#include <QDateTime>
#include <QJsonDocument>
#include <QTimer>

#include <memory>

using rln_status::Registry;

namespace {

constexpr int kRefreshMs = 10 * 1000;
// rln_module answers get_membership_state within 90 s (one registry read, wire-binding.md "Time
// budgets"); delivery_module's reads are local.
const Timeout kMembershipTimeout{95 * 1000};
const Timeout kDeliveryTimeout{15 * 1000};

QJsonObject objectOf(const QVariant& v)
{
    if (v.canConvert<QVariantMap>() && v.typeId() != QMetaType::QString)
        return QJsonObject::fromVariantMap(v.toMap());
    return QJsonDocument::fromJson(v.toString().toUtf8()).object();
}

// getNodeInfo / getAvailableNodeInfoIDs answer with a JSON value; strings come back as strings, the
// rest (a list, an object) as their JSON text, which is what the parsers read.
QString textOf(const QVariant& v)
{
    if (v.typeId() == QMetaType::QString)
        return v.toString();
    if (v.canConvert<QVariantList>() && v.typeId() != QMetaType::QString && v.typeId() != QMetaType::QVariantMap)
        return QString::fromUtf8(QJsonDocument::fromVariant(v).toJson(QJsonDocument::Compact));
    if (v.typeId() == QMetaType::QVariantMap)
        return QString::fromUtf8(QJsonDocument::fromVariant(v).toJson(QJsonDocument::Compact));
    return v.toString();
}

QString callErrorText(const logos::CallError& e)
{
    return QString::fromStdString(e.message.empty() ? e.code : e.message);
}

QVariantMap unreachableRow(const QString& why)
{
    return {{QStringLiteral("kind"), QString::fromLatin1(rln_status::kUnknown)},
            {QStringLiteral("title"), QStringLiteral("Can't check")},
            {QStringLiteral("detail"), QStringLiteral("Couldn't reach the messaging module: %1").arg(why)}};
}

}  // namespace

// One read: every part fills its piece; the last one to answer publishes it.
struct DeliveryNodeBackend::Snapshot {
    QVariantMap node;
    QVariantList nodeInfo;
    QVariantList traffic;
    QVariantMap messaging, mix;
    int left = 0;
};

DeliveryNodeBackend::DeliveryNodeBackend(QObject* parent)
    : DeliveryNodeBackendSimpleSource(parent)
{
}

void DeliveryNodeBackend::onContextReady()
{
    m_timer = new QTimer(this);
    m_timer->setInterval(kRefreshMs);
    connect(m_timer, &QTimer::timeout, this, [this] { refresh(); });
    m_timer->start();
    refresh();
}

void DeliveryNodeBackend::refresh()
{
    if (!isContextReady() || checking())
        return;
    setChecking(true);
    modules().delivery_module.rlnStateAsyncResult(
        [this](logos::AsyncResult<LogosResult> r) {
            auto snap = std::make_shared<Snapshot>();
            if (!r.ok() || !r.value.success) {
                // The module itself didn't answer: say so in every section, show nothing else.
                const QString why = !r.ok() ? callErrorText(r.error) : r.value.error.toString();
                snap->node = {{QStringLiteral("state"), QStringLiteral("unreachable")},
                              {QStringLiteral("detail"), QStringLiteral("Couldn't reach the messaging module: %1").arg(why)}};
                snap->messaging = snap->mix = unreachableRow(why);
                m_noMembership.clear();
                show(*snap);
                return;
            }
            const QJsonObject rlnState = objectOf(r.value.value);
            const QVariantMap rln = node_status::rlnLine(rlnState);
            // Is there a node at all? getConnectionStatus fails before createNode has run. This app never
            // creates one; the next poll picks it up.
            modules().delivery_module.getConnectionStatusAsyncResult(
                [this, snap, rlnState, rln](logos::AsyncResult<LogosResult> c) {
                    const bool nodeCreated = c.ok() && c.value.success;
                    if (!nodeCreated) {
                        snap->node = {{QStringLiteral("state"), QStringLiteral("noNode")}};
                        m_noMembership.clear();
                        snap->messaging = rln_status::rowBeforeQuery(rlnState, Registry::Messaging, false);
                        snap->mix = rln_status::rowBeforeQuery(rlnState, Registry::Mix, false);
                        show(*snap);
                        return;
                    }
                    listenForConnection();
                    snap->node = {{QStringLiteral("state"), QStringLiteral("running")},
                                  {QStringLiteral("connection"), node_status::connection(c.value.value.toString())}};
                    if (!rln.isEmpty())
                        snap->node.insert(QStringLiteral("rln"), rln);
                    // Three parts in parallel: node info, metrics, RLN rows. The last one publishes.
                    snap->left = 3;
                    readNode(snap);
                    readRln(rlnState, true, [this, snap](const QVariantMap& messaging, const QVariantMap& mix) {
                        snap->messaging = messaging;
                        snap->mix = mix;
                        if (--snap->left == 0)
                            show(*snap);
                    });
                },
                kDeliveryTimeout);
        },
        kDeliveryTimeout);
}

void DeliveryNodeBackend::readNode(const std::shared_ptr<Snapshot>& snap)
{
    auto partDone = [this, snap] {
        if (--snap->left == 0)
            show(*snap);
    };

    // Metrics: the exposition text, verbatim; empty when the node has none (then no traffic rows).
    modules().delivery_module.collectOpenMetricsTextAsyncResult(
        [snap, partDone](logos::AsyncResult<QString> r) {
            if (r.ok())
                snap->traffic = node_status::trafficRows(node_status::parseOpenMetrics(r.value));
            partDone();
        },
        kDeliveryTimeout);

    // Node info: the ids the node advertises, then each one worth a row (and IsRunning), in parallel.
    modules().delivery_module.getAvailableNodeInfoIDsAsyncResult(
        [this, snap, partDone](logos::AsyncResult<LogosResult> r) {
            if (!r.ok() || !r.value.success) {
                partDone();
                return;
            }
            const QStringList advertised = node_status::infoIds(textOf(r.value.value));
            QStringList ids = node_status::shownIds(advertised);
            const bool askRunning = advertised.contains(QStringLiteral("IsRunning"));
            if (askRunning)
                ids.append(QStringLiteral("IsRunning"));
            if (ids.isEmpty()) {
                partDone();
                return;
            }
            struct Info {
                QStringList ids;
                QHash<QString, QString> values;
                int left = 0;
            };
            auto info = std::make_shared<Info>();
            info->ids = ids;
            info->left = ids.size();
            for (const QString& id : ids) {
                modules().delivery_module.getNodeInfoAsyncResult(
                    id,
                    [snap, info, id, partDone](logos::AsyncResult<LogosResult> v) {
                        if (v.ok() && v.value.success)
                            info->values.insert(id, textOf(v.value.value));
                        if (--info->left > 0)
                            return;
                        for (const QString& i : info->ids) {
                            if (i == QLatin1String("IsRunning")) {
                                const int running = node_status::isRunning(info->values.value(i));
                                if (running == 0)
                                    snap->node.insert(QStringLiteral("state"), QStringLiteral("stopped"));
                                continue;
                            }
                            const QVariantMap row = node_status::infoRow(i, info->values.value(i));
                            if (!row.isEmpty())
                                snap->nodeInfo.append(row);
                        }
                        partDone();
                    },
                    kDeliveryTimeout);
            }
        },
        kDeliveryTimeout);
}

void DeliveryNodeBackend::readRln(const QJsonObject& rlnState, bool nodeCreated, const RowsDone& done)
{
    if (rlnState.value(QStringLiteral("state")).toString() == QLatin1String("Ready")) {
        readMemberships(rlnState, done);
        return;
    }
    m_noMembership.clear();
    done(rln_status::rowBeforeQuery(rlnState, Registry::Messaging, nodeCreated),
         rln_status::rowBeforeQuery(rlnState, Registry::Mix, nodeCreated));
}

void DeliveryNodeBackend::readMemberships(const QJsonObject& rlnState, const RowsDone& done)
{
    // Both rows are asked in parallel; go on once both answered.
    struct Pending {
        QVariantMap messaging, mix;
        int left = 2;
    };
    auto pending = std::make_shared<Pending>();
    auto finish = [this, pending, done] {
        if (--pending->left == 0)
            withInitialKeys(pending->messaging, rln_status::mixWhileMessagingPending(pending->messaging, pending->mix), done);
    };

    for (const Registry which : {Registry::Messaging, Registry::Mix}) {
        QVariantMap& slot = which == Registry::Messaging ? pending->messaging : pending->mix;
        const QVariantMap before = rln_status::rowBeforeQuery(rlnState, which, true);
        if (!before.isEmpty()) {
            slot = before;
            finish();
            continue;
        }
        const rln_status::Scope scope = rln_status::scopeFor(rlnState, which);
        modules().rln_module.get_membership_stateAsyncResult(
            scope.registryId, scope.rlnIdentifier,
            [this, pending, which, scope, finish](logos::AsyncResult<QString> r) {
                QVariantMap& out = which == Registry::Messaging ? pending->messaging : pending->mix;
                if (!r.ok()) {
                    out = {{QStringLiteral("kind"), QString::fromLatin1(rln_status::kUnknown)},
                           {QStringLiteral("title"), QStringLiteral("Can't check")},
                           {QStringLiteral("detail"),
                            QStringLiteral("Couldn't reach the RLN module: %1").arg(callErrorText(r.error))}};
                } else {
                    // Two passes: the first tells whether it is delegating, the second words it
                    // with how long this app has seen that.
                    const QVariantMap first = rln_status::rowFromMembership(r.value, scope.epochSizeSec, 0);
                    const QVariantMap row = rln_status::rowFromMembership(r.value, scope.epochSizeSec,
                                                                          tryingFor(scope.registryId, first));
                    // Ready, but no membership and none coming: may be the gap before the node
                    // starts this registry's search; "Checking" for up to a minute.
                    out = m_noMembership.apply(scope.registryId, row, QDateTime::currentMSecsSinceEpoch());
                }
                finish();
            },
            kMembershipTimeout);
    }
}

qint64 DeliveryNodeBackend::tryingFor(const QString& registryId, const QVariantMap& row)
{
    if (row.value(QStringLiteral("step")).toString() != QLatin1String("delegating")) {
        m_delegatingSinceMs.remove(registryId);
        return 0;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 since = m_delegatingSinceMs.value(registryId, now);
    m_delegatingSinceMs.insert(registryId, since);
    return (now - since) / 1000;
}

void DeliveryNodeBackend::withInitialKeys(const QVariantMap& messaging, const QVariantMap& mix, const RowsDone& done)
{
    // A row that asks for funds also gets the payer's initial key, the only thing a first transfer
    // into a never-funded account can name. rln_lez_module.wallet_status answers from local state.
    const QString topUp = QString::fromLatin1(rln_status::kTopUp);
    const QString kind = QStringLiteral("kind");
    if (messaging.value(kind).toString() != topUp && mix.value(kind).toString() != topUp) {
        done(messaging, mix);
        return;
    }
    modules().rln_lez_module.wallet_statusAsyncResult(
        [messaging, mix, done](logos::AsyncResult<QString> r) {
            QVariantMap m = messaging, x = mix;
            for (QVariantMap* row : {&m, &x}) {
                if (!r.ok() || row->value(QStringLiteral("kind")).toString() != QLatin1String(rln_status::kTopUp))
                    continue;
                const QString key =
                    rln_status::initialKeyFor(row->value(QStringLiteral("payer")).toString(), r.value);
                if (!key.isEmpty())
                    row->insert(QStringLiteral("initialKey"), key);
            }
            done(m, x);
        },
        kDeliveryTimeout);
}

void DeliveryNodeBackend::listenForConnection()
{
    // Subscribed once a node exists (events of a node not yet created don't reach a listener). The event
    // only updates the status line between reads; the next read confirms it.
    if (m_listening)
        return;
    m_listening = true;
    modules().delivery_module.on("connectionStateChanged", [this](const QVariantList& d) {
        if (d.isEmpty() || node().value(QStringLiteral("state")).toString() != QLatin1String("running"))
            return;
        QVariantMap n = node();
        n.insert(QStringLiteral("connection"), node_status::connection(d.value(0).toString()));
        setNode(n);
    });
}

void DeliveryNodeBackend::show(const Snapshot& snap)
{
    setNode(snap.node);
    setNodeInfo(snap.nodeInfo);
    setTraffic(snap.traffic);
    setMessaging(snap.messaging);
    setMix(snap.mix);
    setSharedTopUp(rln_status::sharedTopUp(snap.messaging, snap.mix));
    setCheckedAtMs(static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
    setChecking(false);
}
