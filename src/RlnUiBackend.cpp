#include "RlnUiBackend.h"

#include "RlnStatus.h"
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

QString callErrorText(const logos::CallError& e)
{
    return QString::fromStdString(e.message.empty() ? e.code : e.message);
}

QVariantMap unreachable(const QString& why)
{
    return {{QStringLiteral("kind"), QString::fromLatin1(rln_status::kUnknown)},
            {QStringLiteral("title"), QStringLiteral("Can't check")},
            {QStringLiteral("detail"), QStringLiteral("Couldn't reach the messaging module: %1").arg(why)}};
}

}  // namespace

RlnUiBackend::RlnUiBackend(QObject* parent)
    : RlnUiBackendSimpleSource(parent)
{
}

void RlnUiBackend::onContextReady()
{
    m_timer = new QTimer(this);
    m_timer->setInterval(kRefreshMs);
    connect(m_timer, &QTimer::timeout, this, [this] { refresh(); });
    m_timer->start();
    refresh();
}

QString RlnUiBackend::deliver(const QString& dispatch, const QString& intent,
                              const QString& paramsJson, const QString& requester)
{
    if (intent == QStringLiteral("rln.ensure_membership")) {
        // One at a time: a second ask while one is open is refused, the first one stands.
        if (!m_ensureDispatch.isEmpty() || dispatch.isEmpty())
            return QStringLiteral("{\"ok\":false}");
        const QJsonObject params = QJsonDocument::fromJson(paramsJson.toUtf8()).object();
        m_ensureDispatch = dispatch;
        setEnsuring(true);
        setAsked({{QStringLiteral("requester"), requester},
                  {QStringLiteral("network"), params.value(QStringLiteral("network")).toString().left(64)},
                  {QStringLiteral("reason"), params.value(QStringLiteral("reason")).toString().left(64)},
                  {QStringLiteral("ensure"), true}});
        refresh();
        return QStringLiteral("{\"ok\":true}");   // shown: this app's screen opens on it
    }
    if (intent != QStringLiteral("rln.membership.get"))
        return QStringLiteral("{\"ok\":false}");
    const QJsonObject params = QJsonDocument::fromJson(paramsJson.toUtf8()).object();
    setAsked({{QStringLiteral("requester"), requester},
              {QStringLiteral("network"), params.value(QStringLiteral("network")).toString()},
              {QStringLiteral("reason"), params.value(QStringLiteral("reason")).toString()}});
    refresh();
    // The answer is "shown": the status screen is open on it. Getting the membership is the
    // node's own work; this app shows its progress.
    if (isContextReady())
        modules().bind_intents(QStringLiteral("intents_module"))
            .respondAsync(dispatch, true, QStringLiteral("{\"shown\":true}"), QString(),
                          [](QString) {}, Timeout(10000));
    return QStringLiteral("{\"ok\":true}");
}

void RlnUiBackend::refresh()
{
    if (!isContextReady() || checking())
        return;
    setChecking(true);
    modules().delivery_module.rlnStateAsyncResult(
        [this](logos::AsyncResult<LogosResult> r) {
            if (!r.ok()) {
                const QVariantMap row = unreachable(callErrorText(r.error));
                publish(row, row);
                return;
            }
            if (!r.value.success) {
                const QVariantMap row = unreachable(r.value.error.toString());
                publish(row, row);
                return;
            }
            const QJsonObject state = objectOf(r.value.value);
            if (state.value(QStringLiteral("state")).toString() == QLatin1String("Ready")) {
                readMemberships(state);
                return;
            }
            m_noMembership.clear();
            // Not Ready: find out whether there is a node at all (getConnectionStatus fails before
            // createNode has run). This app never creates one; the next poll picks it up.
            modules().delivery_module.getConnectionStatusAsyncResult(
                [this, state](logos::AsyncResult<LogosResult> c) {
                    const bool nodeCreated = c.ok() && c.value.success;
                    publish(rln_status::rowBeforeQuery(state, Registry::Messaging, nodeCreated),
                            rln_status::rowBeforeQuery(state, Registry::Mix, nodeCreated));
                },
                kDeliveryTimeout);
        },
        kDeliveryTimeout);
}

void RlnUiBackend::readMemberships(const QJsonObject& rlnState)
{
    // Both rows are asked in parallel; publish once both answered.
    struct Pending {
        QVariantMap messaging, mix;
        int left = 2;
    };
    auto pending = std::make_shared<Pending>();
    auto finish = [this, pending] {
        if (--pending->left == 0)
            publish(pending->messaging, pending->mix);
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

qint64 RlnUiBackend::tryingFor(const QString& registryId, const QVariantMap& row)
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

void RlnUiBackend::publish(const QVariantMap& messaging, const QVariantMap& mixIn)
{
    const QVariantMap mix = rln_status::mixWhileMessagingPending(messaging, mixIn);
    // A row that asks for funds also gets the payer's initial key, the only thing a first transfer
    // into a never-funded account can name. rln_lez_module.wallet_status answers from local state.
    const QString topUp = QString::fromLatin1(rln_status::kTopUp);
    const QString kind = QStringLiteral("kind");
    if (messaging.value(kind).toString() != topUp && mix.value(kind).toString() != topUp) {
        show(messaging, mix);
        return;
    }
    modules().rln_lez_module.wallet_statusAsyncResult(
        [this, messaging, mix](logos::AsyncResult<QString> r) {
            QVariantMap m = messaging, x = mix;
            for (QVariantMap* row : {&m, &x}) {
                if (!r.ok() || row->value(QStringLiteral("kind")).toString() != QLatin1String(rln_status::kTopUp))
                    continue;
                const QString key =
                    rln_status::initialKeyFor(row->value(QStringLiteral("payer")).toString(), r.value);
                if (!key.isEmpty())
                    row->insert(QStringLiteral("initialKey"), key);
            }
            show(m, x);
        },
        kDeliveryTimeout);
}

void RlnUiBackend::answerEnsure(bool ok, const QString& data, const QString& error)
{
    if (m_ensureDispatch.isEmpty() || !isContextReady())
        return;
    const QString dispatch = m_ensureDispatch;
    m_ensureDispatch.clear();
    setEnsuring(false);
    setAsked({});
    modules().bind_intents(QStringLiteral("intents_module"))
        .respondAsync(dispatch, ok, data, error, [](QString) {}, Timeout(10000));
}

void RlnUiBackend::completeEnsureStub()
{
    qWarning().noquote() << "rln_ui: PROTOTYPE STUB answered rln.ensure_membership as registered";
    answerEnsure(true, QStringLiteral("{\"registered\":true,\"stub\":true}"), QString());
}

void RlnUiBackend::declineEnsure()
{
    answerEnsure(false, QString(), QStringLiteral("declined"));
}

void RlnUiBackend::show(const QVariantMap& messaging, const QVariantMap& mix)
{
    // The real answer: the messaging membership reads active.
    if (!m_ensureDispatch.isEmpty()
        && messaging.value(QStringLiteral("kind")).toString() == QLatin1String(rln_status::kActive))
        answerEnsure(true, QStringLiteral("{\"registered\":true}"), QString());
    setMessaging(messaging);
    setMix(mix);
    setSharedTopUp(rln_status::sharedTopUp(messaging, mix));
    setCheckedAtMs(static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
    setChecking(false);
}
