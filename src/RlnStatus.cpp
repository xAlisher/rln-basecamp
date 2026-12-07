#include "RlnStatus.h"

#include <QCryptographicHash>
#include <QJsonDocument>

#include <QJsonDocument>
#include <QJsonValue>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <vector>

namespace rln_status {
namespace {

constexpr int kTokenDecimals = 9;  // 1 TestToken = 10^9 base units (see tokensFromBaseUnits)

bool isDigits(const QString& s)
{
    static const QRegularExpression re(QStringLiteral("^[0-9]+$"));
    return re.match(s).hasMatch();
}

QString stripLeadingZeros(const QString& s)
{
    int i = 0;
    while (i < s.size() - 1 && s.at(i) == QLatin1Char('0'))
        ++i;
    return s.mid(i);
}

QString epochLabel(int sec)
{
    if (sec <= 0)
        return {};
    if (sec % 60 == 0)
        return QStringLiteral("%1 min").arg(sec / 60);
    return QStringLiteral("%1 s").arg(sec);
}

// Whole minutes and hours; callers only ask for a minute or more.
QString durationLabel(qint64 sec)
{
    if (sec < 3600)
        return QStringLiteral("%1 min").arg(sec / 60);
    return QStringLiteral("%1 h %2 min").arg(sec / 3600).arg((sec % 3600) / 60);
}

QVariantMap row(const char* kind, const QString& title, const QString& detail)
{
    return {{QStringLiteral("kind"), QString::fromLatin1(kind)},
            {QStringLiteral("title"), title},
            {QStringLiteral("detail"), detail}};
}

QString str(const QJsonObject& o, const char* key)
{
    return o.value(QLatin1String(key)).toString();
}

QVariantMap topUpRow(const QJsonObject& p)
{
    const QString payer = str(p, "payer").toLower();
    const QString required = str(p, "required");
    const QString price = str(p, "price");
    const QString feeReserve = str(p, "fee_reserve");
    const bool hasBalance = p.contains(QStringLiteral("balance"));
    const QString balance = str(p, "balance");

    // Show an address and an amount only when both are exactly what the step promises: a 32-byte
    // account and a whole number of base units. Anything else would put a guess where someone
    // sends money (G3, G8).
    if (!isHex64(payer) || !isDigits(required) || (hasBalance && !isDigits(balance)))
        return row(kUnknown, QStringLiteral("Can't read the top-up request"),
                   QStringLiteral("The node asked for funds, but its answer is missing the account or "
                                  "the amount. Nothing to send yet."));

    const QString requiredTokens = tokensFromBaseUnits(required);
    const QString why = str(p, "fallback_reason");
    const QString waiting = fallbackClass(why) == QLatin1String("not_found")
                                ? QStringLiteral("Meanwhile this node can pay for its own: it's waiting for %1 TestToken.")
                                : QStringLiteral("So this node pays for its own and is waiting for %1 TestToken.");
    // What to send: what's missing, not the whole amount, when the payer already holds some.
    const QString send = hasBalance ? subtractDecimal(required, balance) : required;
    QString detail = fallbackHint(why) + QLatin1Char(' ') + waiting.arg(requiredTokens);
    if (hasBalance && send != required)
        detail += QStringLiteral(" It holds %1, so %2 more.")
                      .arg(tokensFromBaseUnits(balance), tokensFromBaseUnits(send));
    QVariantMap r = row(kTopUp, QStringLiteral("Needs funds"), detail);
    r.insert(QStringLiteral("send"), send);
    r.insert(QStringLiteral("sendTokens"), tokensFromBaseUnits(send));
    r.insert(QStringLiteral("payer"), payer);
    r.insert(QStringLiteral("payerAddress"), base58FromHex64(payer));
    r.insert(QStringLiteral("required"), required);
    r.insert(QStringLiteral("requiredTokens"), requiredTokens);
    if (isDigits(price) && isDigits(feeReserve))
        r.insert(QStringLiteral("breakdown"),
                 QStringLiteral("%1 TestToken for the membership plus %2 TestToken kept for fees.")
                     .arg(tokensFromBaseUnits(price), tokensFromBaseUnits(feeReserve)));
    if (hasBalance) {
        r.insert(QStringLiteral("balance"), balance);
        r.insert(QStringLiteral("balanceTokens"), tokensFromBaseUnits(balance));
    }
    // A payer that holds nothing may never have received anything: then only its initial key can
    // fund it. Unknown counts as nothing.
    r.insert(QStringLiteral("balanceIsZero"), !hasBalance || stripLeadingZeros(balance).isEmpty() ||
                                                  stripLeadingZeros(balance) == QLatin1String("0"));
    if (!why.isEmpty())
        r.insert(QStringLiteral("note"), QStringLiteral("Allocator's answer: %1").arg(why));
    return r;
}

QVariantMap provisioningRow(const QJsonObject& p, qint64 tryingForSec)
{
    const QString step = str(p, "step");
    const QString detail = str(p, "detail");
    const QString why = str(p, "fallback_reason");
    const QString title = QStringLiteral("Getting one automatically");

    if (step == QLatin1String("awaiting_funding"))
        return topUpRow(p);

    QVariantMap r;
    if (step == QLatin1String("delegating")) {
        QString d = QStringLiteral("Looking for an allocator that grants one for free.");
        if (tryingForSec >= 60)
            d += QStringLiteral(" Trying for at least %1.").arg(durationLabel(tryingForSec));
        r = row(kAutomatic, title, d);
    } else if (step == QLatin1String("waiting_for_wallet")) {
        r = row(kAutomatic, title, QStringLiteral("Setting up the account that pays for it."));
    } else if (step == QLatin1String("registering")) {
        r = row(kAutomatic, title, QStringLiteral("Registering it on the chain."));
    } else if (step == QLatin1String("done")) {
        r = row(kAutomatic, title, QStringLiteral("Registered. Waiting for the chain to confirm it."));
    } else if (step == QLatin1String("refused")) {
        const QString reason = !detail.isEmpty() ? detail : why;
        return row(kRefused, QStringLiteral("Refused"),
                   reason.isEmpty() ? QStringLiteral("The node stopped trying and gave no reason.") : reason);
    } else {
        return row(kUnknown, QStringLiteral("Unknown step"),
                   QStringLiteral("The node reports a step this app doesn't know: \"%1\".").arg(step));
    }
    r.insert(QStringLiteral("step"), step);
    if (!why.isEmpty()) {
        r.insert(QStringLiteral("note"), QStringLiteral("Last try: %1").arg(why));
        // Still looking, but a try already fell back: say what that means. No fallback yet: the
        // "Looking for an allocator" detail is enough.
        if (step == QLatin1String("delegating"))
            r.insert(QStringLiteral("hint"), fallbackHint(why));
    }
    return r;
}

}  // namespace

Scope scopeFor(const QJsonObject& rlnState, Registry which)
{
    const bool mix = which == Registry::Mix;
    Scope s;
    s.registryId = str(rlnState, mix ? "mixRegistryId" : "registryId");
    s.rlnIdentifier = str(rlnState, mix ? "mixRlnIdentifier" : "rlnIdentifier");
    s.epochSizeSec = rlnState.value(QLatin1String(mix ? "mixEpochSizeSec" : "epochSizeSec")).toInt();
    return s;
}

QVariantMap rowBeforeQuery(const QJsonObject& rlnState, Registry which, bool nodeCreated)
{
    const QString notStarted = QStringLiteral("Not started");
    if (!nodeCreated)
        return row(kNotStarted, notStarted,
                   QStringLiteral("The messaging node isn't running yet. It starts when you open an app that "
                                  "sends messages, such as Chat, Radio or Feedback. This page updates by itself."));

    const QString state = str(rlnState, "state");
    const QString message = str(rlnState, "message");
    if (state == QLatin1String("Disabled"))
        return row(kNotStarted, notStarted,
                   QStringLiteral("The messaging node runs without RLN on this network, so there is no "
                                  "membership to get."));
    if (state == QLatin1String("Initializing"))
        return row(kNotStarted, notStarted, QStringLiteral("RLN is starting up."));
    if (state == QLatin1String("Failed"))
        return row(kNotStarted, notStarted,
                   message.isEmpty() ? QStringLiteral("RLN failed to start.")
                                     : QStringLiteral("RLN failed to start: %1").arg(message));
    if (state != QLatin1String("Ready"))
        return row(kUnknown, QStringLiteral("Unknown"),
                   QStringLiteral("The node reports an RLN state this app doesn't know: \"%1\".").arg(state));

    const Scope s = scopeFor(rlnState, which);
    if (s.registryId.isEmpty() || s.rlnIdentifier.isEmpty())
        return row(kNotStarted, notStarted,
                   which == Registry::Mix ? QStringLiteral("This node doesn't use Mix.")
                                          : QStringLiteral("The node names no registry to join."));
    return {};
}

QVariantMap rowFromMembership(const QString& answer, int epochSizeSec, qint64 tryingForSec)
{
    const QJsonDocument doc = QJsonDocument::fromJson(answer.toUtf8());
    if (!doc.isObject())
        return row(kUnknown, QStringLiteral("Unknown"), QStringLiteral("Couldn't read the node's answer."));
    const QJsonObject o = doc.object();

    // tstr methods carry errors in-band: {"error":{"class","kind",…}}; switch on class.
    if (o.value(QStringLiteral("error")).isObject()) {
        const QJsonObject e = o.value(QStringLiteral("error")).toObject();
        if (str(e, "class") == QLatin1String("not_ready"))
            return row(kNotStarted, QStringLiteral("Not started"), QStringLiteral("RLN is starting up."));
        const QString kind = str(e, "kind");
        return row(kUnknown, QStringLiteral("Unknown"),
                   QStringLiteral("Couldn't read the membership (%1).").arg(kind.isEmpty() ? str(e, "class") : kind));
    }

    const QString state = str(o, "state");
    if (state == QLatin1String("active")) {
        const int leaf = o.value(QStringLiteral("leaf_index")).toInt(-1);
        const int rate = o.value(QStringLiteral("rate_limit")).toInt(0);
        QStringList parts;
        if (leaf >= 0)
            parts << QStringLiteral("Leaf %1").arg(leaf);
        if (rate > 0) {
            const QString epoch = epochLabel(epochSizeSec);
            parts << (epoch.isEmpty() ? QStringLiteral("up to %1 messages per epoch").arg(rate)
                                      : QStringLiteral("up to %1 messages per epoch (%2)").arg(rate).arg(epoch));
        }
        QVariantMap r = row(kActive, QStringLiteral("Active"),
                            parts.isEmpty() ? QStringLiteral("This node can send.") : parts.join(QStringLiteral(", ")) + QLatin1Char('.'));
        if (leaf >= 0)
            r.insert(QStringLiteral("leafIndex"), leaf);
        if (rate > 0)
            r.insert(QStringLiteral("rateLimit"), rate);
        return r;
    }
    if (state == QLatin1String("pending")) {
        QVariantMap r = row(kAutomatic, QStringLiteral("Getting one automatically"),
                            QStringLiteral("Registration sent. Waiting for the chain to confirm it."));
        r.insert(QStringLiteral("step"), QStringLiteral("pending"));
        return r;
    }
    if (state == QLatin1String("failed")) {
        const QString reason = str(o, "failed_reason");
        return row(kRefused, QStringLiteral("Registration failed"),
                   reason.isEmpty() ? QStringLiteral("The node gave no reason.") : reason);
    }
    if (state == QLatin1String("expired") || state == QLatin1String("erased")) {
        const bool expired = state == QLatin1String("expired");
        const QString reason = str(o, "failed_reason");
        QString d = expired ? QStringLiteral("This membership has expired.") : QStringLiteral("This membership was removed.");
        if (!reason.isEmpty())
            d += QStringLiteral(" Reason: %1").arg(reason);
        return row(kRefused, expired ? QStringLiteral("Expired") : QStringLiteral("Removed"), d);
    }
    if (state == QLatin1String("unknown")) {
        if (o.value(QStringLiteral("provisioning")).isObject())
            return provisioningRow(o.value(QStringLiteral("provisioning")).toObject(), tryingForSec);
        QVariantMap r = row(kNotStarted, QStringLiteral("No membership"),
                            QStringLiteral("The node has none for this registry and isn't getting one."));
        r.insert(QStringLiteral("noMembership"), true);
        return r;
    }
    return row(kUnknown, QStringLiteral("Unknown"),
               QStringLiteral("The node reports a membership state this app doesn't know: \"%1\".").arg(state));
}

bool isNoMembership(const QVariantMap& row)
{
    return row.value(QStringLiteral("noMembership")).toBool();
}

QVariantMap holdNoMembership(const QVariantMap& r, qint64 sinceMs, qint64 nowMs)
{
    if (!isNoMembership(r) || nowMs - sinceMs >= kNoMembershipGraceMs)
        return r;
    return row(kChecking, QStringLiteral("Checking"), QStringLiteral("Checking RLN…"));
}

QVariantMap NoMembershipHold::apply(const QString& registryId, const QVariantMap& r, qint64 nowMs)
{
    if (!isNoMembership(r)) {
        m_sinceMs.remove(registryId);
        return r;
    }
    const qint64 since = m_sinceMs.value(registryId, nowMs);
    m_sinceMs.insert(registryId, since);
    return holdNoMembership(r, since, nowMs);
}

QString fallbackClass(const QString& reason)
{
    const auto has = [&reason](const char* s) { return reason.contains(QLatin1String(s), Qt::CaseInsensitive); };
    if (has("credential already used"))
        return QStringLiteral("credential_used");
    if (has("timeout") || has("timed out") || has("no answer within"))
        return QStringLiteral("timeout");
    if (has("no allocator yet") || has("not joined") || has("no allocator found") || has("Failed to lookup")
        || has("dial failed"))
        return QStringLiteral("not_found");
    return QStringLiteral("other");
}

QString fallbackHint(const QString& reason)
{
    const QString c = fallbackClass(reason);
    if (c == QLatin1String("credential_used"))
        return QStringLiteral("The free membership didn't reach this node. The allocator gives each node only one "
                              "and says it's already used, usually because an earlier answer came too late.");
    if (c == QLatin1String("timeout"))
        return QStringLiteral("The allocator didn't answer in time. It gives each node only one free membership, "
                              "and the late answer may have used it.");
    if (c == QLatin1String("not_found"))
        return QStringLiteral("No allocator has answered yet. It keeps trying every minute.");
    return QStringLiteral("No allocator granted a free membership.");
}

QVariantMap sharedTopUp(const QVariantMap& messaging, const QVariantMap& mix)
{
    const QString topUp = QString::fromLatin1(kTopUp);
    const QString kindKey = QStringLiteral("kind");
    const QString payerKey = QStringLiteral("payer");
    if (messaging.value(kindKey).toString() != topUp || mix.value(kindKey).toString() != topUp)
        return {};
    if (messaging.value(payerKey).toString() != mix.value(payerKey).toString())
        return {};
    const QString total = addDecimal(messaging.value(QStringLiteral("required")).toString(),
                                     mix.value(QStringLiteral("required")).toString());
    if (total.isEmpty())
        return {};
    QVariantMap s{{payerKey, messaging.value(payerKey)},
                  {QStringLiteral("payerAddress"), messaging.value(QStringLiteral("payerAddress"))},
                  {QStringLiteral("totalTokens"), tokensFromBaseUnits(total)},
                  {QStringLiteral("totalBaseUnits"), total},
                  {QStringLiteral("send"), total},
                  {QStringLiteral("sendTokens"), tokensFromBaseUnits(total)},
                  {QStringLiteral("balanceIsZero"), messaging.value(QStringLiteral("balanceIsZero"))}};
    if (messaging.contains(QStringLiteral("initialKey")))
        s.insert(QStringLiteral("initialKey"), messaging.value(QStringLiteral("initialKey")));
    if (messaging.contains(QStringLiteral("balanceTokens")))
        s.insert(QStringLiteral("balanceTokens"), messaging.value(QStringLiteral("balanceTokens")));
    // One payer, one balance: what's missing from the total.
    const QString held = messaging.value(QStringLiteral("balance")).toString();
    if (isDigits(held)) {
        const QString send = subtractDecimal(total, held);
        s.insert(QStringLiteral("send"), send);
        s.insert(QStringLiteral("sendTokens"), tokensFromBaseUnits(send));
    }
    return s;
}

QString tokensFromBaseUnits(const QString& baseUnits)
{
    if (!isDigits(baseUnits))
        return {};
    QString digits = stripLeadingZeros(baseUnits);
    if (digits.size() <= kTokenDecimals)
        digits = QString(kTokenDecimals + 1 - digits.size(), QLatin1Char('0')) + digits;
    const QString whole = digits.left(digits.size() - kTokenDecimals);
    QString frac = digits.right(kTokenDecimals);
    while (frac.endsWith(QLatin1Char('0')))
        frac.chop(1);
    return frac.isEmpty() ? whole : whole + QLatin1Char('.') + frac;
}

QString subtractDecimal(const QString& a, const QString& b)
{
    if (!isDigits(a) || !isDigits(b))
        return {};
    const QString x = stripLeadingZeros(a), y = stripLeadingZeros(b);
    if (x.size() < y.size() || (x.size() == y.size() && x < y))
        return QStringLiteral("0");
    QString out;
    int borrow = 0;
    for (int i = x.size() - 1, j = y.size() - 1; i >= 0; --i, --j) {
        int d = x.at(i).digitValue() - borrow - (j >= 0 ? y.at(j).digitValue() : 0);
        borrow = d < 0 ? 1 : 0;
        out.prepend(QChar(QLatin1Char('0' + (d + 10) % 10)));
    }
    return stripLeadingZeros(out);
}

QString addDecimal(const QString& a, const QString& b)
{
    if (!isDigits(a) || !isDigits(b))
        return {};
    QString out;
    int carry = 0;
    for (int i = a.size() - 1, j = b.size() - 1; i >= 0 || j >= 0 || carry; --i, --j) {
        const int sum = (i >= 0 ? a.at(i).digitValue() : 0) + (j >= 0 ? b.at(j).digitValue() : 0) + carry;
        out.prepend(QChar(QLatin1Char('0' + sum % 10)));
        carry = sum / 10;
    }
    return stripLeadingZeros(out);
}

bool isHex64(const QString& s)
{
    static const QRegularExpression re(QStringLiteral("^[0-9a-fA-F]{64}$"));
    return re.match(s).hasMatch();
}

QString base58FromHex64(const QString& hex)
{
    if (!isHex64(hex))
        return {};
    static const char* kAlphabet = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
    const QByteArray bytes = QByteArray::fromHex(hex.toLatin1());
    int zeros = 0;
    while (zeros < bytes.size() && static_cast<unsigned char>(bytes.at(zeros)) == 0)
        ++zeros;
    std::vector<unsigned char> b58(static_cast<size_t>(bytes.size()) * 138 / 100 + 1, 0);
    int length = 0;
    for (int i = zeros; i < bytes.size(); ++i) {
        int carry = static_cast<unsigned char>(bytes.at(i));
        int j = 0;
        for (auto it = b58.rbegin(); (carry != 0 || j < length) && it != b58.rend(); ++it, ++j) {
            carry += 256 * (*it);
            *it = static_cast<unsigned char>(carry % 58);
            carry /= 58;
        }
        length = j;
    }
    QString out(zeros, QLatin1Char('1'));
    for (size_t i = b58.size() - static_cast<size_t>(length); i < b58.size(); ++i)
        out.append(QLatin1Char(kAlphabet[b58[i]]));
    return out;
}

namespace {

QByteArray bytesFromHex(const QString& hex)
{
    for (const QChar c : hex)
        if (!c.isDigit() && !(c.toLower() >= QLatin1Char('a') && c.toLower() <= QLatin1Char('f')))
            return {};
    return hex.size() % 2 ? QByteArray() : QByteArray::fromHex(hex.toLatin1());
}

QByteArray sha256(const QByteArray& a, const QByteArray& b)
{
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(a);
    h.addData(b);
    return h.result();
}

}  // namespace

QString accountIdForInitialKey(const QString& initialKey)
{
    const QByteArray key = bytesFromHex(initialKey);
    if (key.size() != 33 || key.at(0) != 0)  // type 0 = Schnorr, the only initial-key type
        return {};
    // LEZ v0.4.1 lee/state_machine/core/src/account.rs AccountId::for_initial_key.
    static const QByteArray kPublicPrefix("/LEE/v0.3/AccountId/Public/\0\0\0\0\0", 32);
    static const QByteArray kSchnorrPrefix("/LEE/v0.3/AccountId/Public/Schn/", 32);
    const QByteArray keyHash = sha256(kSchnorrPrefix, key.mid(1));
    return QString::fromLatin1(sha256(kPublicPrefix, keyHash).toHex());
}

QString initialKeyFor(const QString& payerHex, const QString& walletStatusJson)
{
    // rln_lez_module >= 6.2: wallet_status's payer_public_key is already the payer's initial key,
    // hex66 (key type byte, then the key commitment). Shown only if it gives this payer.
    const QJsonObject st = QJsonDocument::fromJson(walletStatusJson.toUtf8()).object();
    const QString payer = payerHex.toLower();
    if (!isHex64(payer) || st.value(QStringLiteral("payer")).toString().toLower() != payer)
        return {};
    const QString key = st.value(QStringLiteral("payer_public_key")).toString().toLower();
    return accountIdForInitialKey(key) == payer ? key : QString();
}

QVariantMap mixWhileMessagingPending(const QVariantMap& messaging, const QVariantMap& mix)
{
    if (!isNoMembership(mix) || messaging.value(QStringLiteral("kind")).toString() == QLatin1String(kActive))
        return mix;
    return row(kWaiting, QStringLiteral("Waits for Messaging"),
               QStringLiteral("The node asks for Mix once its Messaging membership is active."));
}

}  // namespace rln_status
