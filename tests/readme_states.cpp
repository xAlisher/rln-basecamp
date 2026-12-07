// Prints, as JSON, the rows the backend publishes for each state shown in the README's screenshots
// (tests/readme-shots.sh). The rows come from src/RlnStatus.* on node answers: the real Testnet v0.4
// fixtures plus answers shaped like rln_module's (wire-binding.md), so a screenshot never shows a
// card the app can't produce. Payer and initial key are a real macOS node's (2026-12-07).
#include "RlnStatus.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

#include <cstdio>

using namespace rln_status;

namespace {

const QString kPayer = QStringLiteral("437854f722d3e1c95958fc45257de1cdd63f6e2f225ef67c90cf6bb34493c5e9");
const QString kKey = QStringLiteral("0082bc0edb808dd4f9bc744a748872926ad6aad8fb47261169a46079bb11534373");
const QString kUsed = QStringLiteral(
    "a discovered allocator for logos:testnet:e72240617cdefc92c4f7ec302bbc0127e74ea426ec5680fcea4ba3058071c834: "
    "allocation_failed: no allocator granted and none is configured: 12D3KooWCCvyGbL2PyyBpKVSjSiwpU6jrndUWusHrvSyUxSZH87N: "
    "credential already used: e72240617cdefc92c4f7ec302bbc0127e74ea426ec5680fcea4ba3058071c834:peer-any:0025080212210307");

QString fixture(const char* name)
{
    QFile f(QStringLiteral(FIXTURES "/") + QLatin1String(name));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QString funding(const QString& extra)
{
    return QStringLiteral(R"({"state":"unknown","registry_id":"logos:testnet:r","provisioning":{"step":"awaiting_funding",)"
                          R"("detail":"waiting","payer":"%1","required":"187800000","price":"6000000",)"
                          R"("fee_reserve":"181800000"%2}})")
        .arg(kPayer, extra);
}

QString step(const char* s)
{
    return QStringLiteral(R"({"state":"unknown","registry_id":"logos:testnet:r","provisioning":{"step":"%1"}})")
        .arg(QLatin1String(s));
}

const QString kNone = QStringLiteral(R"({"state":"unknown","registry_id":"logos:testnet:m"})");
const QString kWallet = QStringLiteral(R"({"state":"ready","ready":true,"payer":"%1","payer_public_key":"%2"})");

QVariantMap withKey(QVariantMap row)
{
    const QString key = initialKeyFor(row.value("payer").toString(), kWallet.arg(kPayer, kKey));
    if (!key.isEmpty())
        row.insert("initialKey", key);
    return row;
}

QJsonObject state(const QVariantMap& messaging, const QVariantMap& mixIn)
{
    const QVariantMap mix = mixWhileMessagingPending(messaging, mixIn);
    return QJsonObject{{"messaging", QJsonObject::fromVariantMap(messaging)},
                       {"mix", QJsonObject::fromVariantMap(mix)},
                       {"shared", QJsonObject::fromVariantMap(sharedTopUp(messaging, mix))}};
}

}  // namespace

int main()
{
    const QJsonObject ready = QJsonDocument::fromJson(fixture("miner-rlnState.json").toUtf8()).object();
    const QVariantMap active = rowFromMembership(fixture("miner-messaging-active.json"), 600, 0);
    const QVariantMap mixActive = rowFromMembership(fixture("miner-mix-active.json"), 10, 0);
    const QVariantMap none = rowFromMembership(kNone, 10, 0);
    const QString why = QStringLiteral(R"(,"fallback_reason":"%1")").arg(kUsed);

    QJsonObject out;
    out["01-no-node"] = state(rowBeforeQuery(ready, Registry::Messaging, false),
                              rowBeforeQuery(ready, Registry::Mix, false));
    out["02-finding-allocator"] = state(rowFromMembership(step("delegating"), 600, 125), none);
    out["03-registering"] = state(rowFromMembership(step("registering"), 600, 0), none);
    out["04-needs-funds-cli"] =
        state(withKey(rowFromMembership(funding(why + R"(,"balance":"0")"), 600, 0)), none);
    out["05-needs-funds-docs"] = state(rowFromMembership(funding(why + R"(,"balance":"0")"), 600, 0), none);
    out["06-needs-funds-lez-app"] =
        state(rowFromMembership(funding(why + R"(,"balance":"50000000")"), 600, 0), none);
    out["07-active-mix-getting"] = state(active, rowFromMembership(step("delegating"), 10, 0));
    out["08-both-active"] = state(active, mixActive);

    std::fputs(QJsonDocument(out).toJson(QJsonDocument::Indented).constData(), stdout);
    return 0;
}
