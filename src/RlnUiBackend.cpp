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
// register_membership with the delegated keys answers once the allocation client has its reply: the
// discovery look plus the gifter's allocation (it registers on chain before answering). RLN Gifter
// waits 400 s for the same call.
const Timeout kRegisterTimeout{400 * 1000};
// How long a granted gift may take to show on chain before the app stops saying "In progress" and
// says it isn't confirmed yet (it may still land; the row turns Active if it does).
constexpr qint64 kConfirmMs = 15 * 60 * 1000;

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
    if (intent != QStringLiteral("rln.membership.get"))
        return QStringLiteral("{\"ok\":false}");
    const QJsonObject params = QJsonDocument::fromJson(paramsJson.toUtf8()).object();
    // The params are untrusted (G1): shown as plain text, never used as a registry or an address.
    setAsked({{QStringLiteral("requester"), rln_gift::plain(requester, 64)},
              {QStringLiteral("network"), rln_gift::plain(params.value(QStringLiteral("network")).toString(), 64)},
              {QStringLiteral("reason"), rln_gift::plain(params.value(QStringLiteral("reason")).toString(), 160)}});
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
                m_nodeReady = false;
                const QVariantMap row = unreachable(r.value.error.toString());
                publish(row, row);
                return;
            }
            const QJsonObject state = objectOf(r.value.value);
            if (state.value(QStringLiteral("state")).toString() == QLatin1String("Ready")) {
                m_nodeReady = true;
                m_scope = rln_status::scopeFor(state, Registry::Messaging);
                readMemberships(state);
                return;
            }
            m_nodeReady = false;
            m_scope = {};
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
                    if (which == Registry::Messaging)
                        m_messagingAnswer = r.value;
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

void RlnUiBackend::show(const QVariantMap& messaging, const QVariantMap& mix)
{
    m_messagingKind = messaging.value(QStringLiteral("kind")).toString();
    setRestartNeeded(m_restart.observe(m_nodeReady, m_messagingKind));
    followGift(messaging);
    setMessaging(messaging);
    setMix(mix);
    setSharedTopUp(rln_status::sharedTopUp(messaging, mix));
    setCheckedAtMs(static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
    setChecking(false);
}

// ---- gift links ---------------------------------------------------------------------------------
// The link is untrusted (G1): parsed strictly before anything is sent (G3), redeemed only through
// rln_module (which keeps the identity secret), and shown as done only when rln_module reports the
// node's own Messaging membership active (G2, G8). The code never reaches a property or a log.

void RlnUiBackend::checkGift(const QString& text)
{
    if (m_registering || gift().value(QStringLiteral("state")).toString() == QLatin1String("confirming"))
        return;
    QVariantMap r = rln_gift::parse(text, m_nodeReady ? m_scope.registryId : QString());
    if (r.value(QStringLiteral("ok")).toBool() && m_messagingKind == QLatin1String("active"))
        r = rln_gift::refusal(rln_gift::kAlreadyActive);
    r.insert(QStringLiteral("state"), r.value(QStringLiteral("ok")).toBool() ? QStringLiteral("ready")
                                                                            : QStringLiteral("refused"));
    r.remove(QStringLiteral("ok"));
    setGift(r);
}

void RlnUiBackend::clearGift()
{
    if (m_registering || gift().value(QStringLiteral("state")).toString() == QLatin1String("confirming"))
        return;
    setGift({});
}

void RlnUiBackend::setGiftOutcome(const QVariantMap& refusal)
{
    QVariantMap g = gift();
    for (auto it = refusal.cbegin(); it != refusal.cend(); ++it)
        g.insert(it.key(), it.value());
    g.remove(QStringLiteral("ok"));
    g.insert(QStringLiteral("state"), QStringLiteral("refused"));
    setGift(g);
}

void RlnUiBackend::redeemGift(const QString& text)
{
    if (!isContextReady())
        return;
    if (m_registering || gift().value(QStringLiteral("state")).toString() == QLatin1String("confirming")) {
        setGiftOutcome(rln_gift::refusal(rln_gift::kBusy));
        return;
    }
    rln_gift::Link link;
    const QVariantMap parsed = rln_gift::parse(text, m_nodeReady ? m_scope.registryId : QString(), &link);
    if (!parsed.value(QStringLiteral("ok")).toBool()) {
        QVariantMap r = parsed;
        r.insert(QStringLiteral("state"), QStringLiteral("refused"));
        r.remove(QStringLiteral("ok"));
        setGift(r);
        return;
    }
    QVariantMap g = parsed;
    g.remove(QStringLiteral("ok"));
    if (m_messagingKind == QLatin1String("active")) {
        setGift(g);
        setGiftOutcome(rln_gift::refusal(rln_gift::kAlreadyActive));
        return;
    }
    g.insert(QStringLiteral("state"), QStringLiteral("redeeming"));
    g.insert(QStringLiteral("sinceMs"), static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
    setGift(g);
    m_registering = true;
    const rln_status::Scope scope = m_scope;
    modules().rln_module.register_membershipAsyncResult(
        scope.registryId, scope.rlnIdentifier, rln_gift::registerOptionsJson(link),
        [this](logos::AsyncResult<QString> r) {
            m_registering = false;
            if (!r.ok()) {
                // No reply within the wait: the gifter may still be registering. Keep watching the
                // chain rather than calling it refused.
                if (r.error.code == "timeout") {
                    QVariantMap g = gift();
                    g.insert(QStringLiteral("state"), QStringLiteral("confirming"));
                    setGift(g);
                    m_giftSubmittedMs = QDateTime::currentMSecsSinceEpoch();
                    return;
                }
                setGiftOutcome(rln_gift::refusalFrom(callErrorText(r.error)));
                return;
            }
            const QJsonObject o = QJsonDocument::fromJson(r.value.toUtf8()).object();
            QString err;
            const QJsonValue e = o.value(QStringLiteral("error"));
            if (e.isString())
                err = e.toString();
            else if (e.isObject())
                err = e.toObject().value(QStringLiteral("message")).toString(
                    QString::fromUtf8(QJsonDocument(e.toObject()).toJson(QJsonDocument::Compact)));
            if (o.isEmpty() && !r.value.trimmed().isEmpty())
                err = r.value;
            if (err.isEmpty() && o.value(QStringLiteral("state")).toString() == QLatin1String("failed"))
                err = o.value(QStringLiteral("failed_reason")).toString(QStringLiteral("the registration failed"));
            if (!err.isEmpty()) {
                setGiftOutcome(rln_gift::refusalFrom(err));
                return;
            }
            // Accepted: rln_module asks the gifter in the background and answers "pending" at once.
            // The redeem follows its own record by hash; it counts once that record is active.
            m_giftHash = o.value(QStringLiteral("membership_hash")).toString();
            QVariantMap g = gift();
            g.insert(QStringLiteral("state"), QStringLiteral("confirming"));
            setGift(g);
            m_giftSubmittedMs = QDateTime::currentMSecsSinceEpoch();
            refresh();
        },
        kRegisterTimeout);
}

void RlnUiBackend::followGift(const QVariantMap& messaging)
{
    QVariantMap g = gift();
    if (g.value(QStringLiteral("state")).toString() != QLatin1String("confirming"))
        return;
    // The node's own read shows an active membership for the scope: that is the confirmation.
    if (messaging.value(QStringLiteral("kind")).toString() == QLatin1String("active")) {
        g.insert(QStringLiteral("state"), QStringLiteral("active"));
        g.insert(QStringLiteral("leafIndex"), messaging.value(QStringLiteral("leafIndex")));
        setGift(g);
        return;
    }
    if (QDateTime::currentMSecsSinceEpoch() - m_giftSubmittedMs > kConfirmMs) {
        setGiftOutcome(rln_gift::refusal(rln_gift::kNotConfirmed));
        return;
    }
    if (m_following || m_giftHash.isEmpty() || m_scope.registryId.isEmpty())
        return;
    m_following = true;
    modules().rln_module.get_membershipsAsyncResult(
        m_scope.registryId,
        [this](logos::AsyncResult<QString> r) {
            m_following = false;
            if (!r.ok() || gift().value(QStringLiteral("state")).toString() != QLatin1String("confirming"))
                return;
            const QVariantMap f = rln_gift::followRecord(r.value, m_giftHash);
            const QString s = f.value(QStringLiteral("state")).toString();
            if (s == QLatin1String("refused")) {
                setGiftOutcome(f);
            } else if (s == QLatin1String("active")) {
                // On chain for this record; the row turns Active on the next read, which says so too.
                QVariantMap g = gift();
                g.insert(QStringLiteral("state"), QStringLiteral("active"));
                g.insert(QStringLiteral("leafIndex"), f.value(QStringLiteral("leafIndex")));
                setGift(g);
                refresh();
            }
        },
        kMembershipTimeout);
}
