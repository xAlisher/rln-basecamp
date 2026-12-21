#include "GiftLink.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

namespace rln_gift {

namespace {

const QString kPrefix = QStringLiteral("logos-rln-gift:");

QVariantMap refused(const char* kind, const QString& title, const QString& message)
{
    return {{QStringLiteral("ok"), false},
            {QStringLiteral("kind"), QString::fromLatin1(kind)},
            {QStringLiteral("title"), title},
            {QStringLiteral("message"), message}};
}

QVariantMap malformed(const QString& why)
{
    return refused(kMalformed, QStringLiteral("This isn't a usable gift link"),
                   why + QStringLiteral(" Ask the person who sent it to copy it again. Nothing was sent."));
}

bool matches(const QString& s, const char* pattern)
{
    const QRegularExpression re(QRegularExpression::anchoredPattern(QString::fromLatin1(pattern)));
    return re.match(s).hasMatch();
}

// A libp2p peer id as text: base58btc, 12D3Koo… (Ed25519) or 16Uiu2… (secp256k1) or Qm… (RSA).
bool isPeerId(const QString& s)
{
    return matches(s, "(12D3Koo|16Uiu2|Qm)[1-9A-HJ-NP-Za-km-z]{30,60}");
}

// A multiaddr a client can dial: an IP or DNS name, then TCP or UDP/QUIC and a port. No /p2p/ part
// (the peer id travels in p).
bool isDialAddr(const QString& s)
{
    return matches(s, "/(ip4/[0-9]{1,3}(\\.[0-9]{1,3}){3}|ip6/[0-9a-fA-F:]{2,39}|dns[46]?/[A-Za-z0-9.-]{1,253})"
                      "/(tcp/[0-9]{1,5}|udp/[0-9]{1,5}/quic-v1)");
}

}  // namespace

QVariantMap parse(const QString& text, const QString& nodeRegistry, Link* out)
{
    const QString s = text.trimmed();
    if (s.isEmpty())
        return malformed(QStringLiteral("Nothing was pasted."));
    if (!s.startsWith(kPrefix))
        return malformed(QStringLiteral("A gift link starts with logos-rln-gift:"));
    if (s.size() > 1024)
        return malformed(QStringLiteral("It is far longer than a gift link."));
    if (s.contains(QRegularExpression(QStringLiteral("\\s"))))
        return malformed(QStringLiteral("It has spaces or line breaks inside."));
    const QString rest = s.mid(kPrefix.size());
    const int q = rest.indexOf(QLatin1Char('?'));
    if (q < 0)
        return malformed(QStringLiteral("Part of it is missing."));
    if (rest.left(q) != QLatin1String("1"))
        return malformed(QStringLiteral("It was made by a newer version of RLN Gifter than this app reads."));

    Link link;
    link.registry = QString::fromLatin1(kDefaultRegistry);
    link.config = QString::fromLatin1(kDefaultConfig);
    QSet<QString> seen;
    bool hasR = false, hasC = false;
    for (const QString& kv : rest.mid(q + 1).split(QLatin1Char('&'))) {
        const int eq = kv.indexOf(QLatin1Char('='));
        if (eq <= 0)
            return malformed(QStringLiteral("Part of it is damaged."));
        const QString k = kv.left(eq);
        const QString v = QUrl::fromPercentEncoding(kv.mid(eq + 1).toUtf8());
        if (seen.contains(k))
            return malformed(QStringLiteral("It names the same part twice."));
        seen.insert(k);
        if (k == QLatin1String("t"))
            link.gifter = v;
        else if (k == QLatin1String("k"))
            link.code = v;
        else if (k == QLatin1String("rate")) {
            if (!matches(v, "[0-9]{1,6}"))
                return malformed(QStringLiteral("Its rate is damaged."));
            link.rate = v.toInt();
        } else if (k == QLatin1String("r")) {
            link.registry = v;
            hasR = true;
        } else if (k == QLatin1String("c")) {
            link.config = v;
            hasC = true;
        } else if (k == QLatin1String("p"))
            link.peer = v;
        else if (k == QLatin1String("a"))
            link.addr = v;
        else
            return malformed(QStringLiteral("It has a part this app doesn't know (%1).").arg(k.left(12)));
    }
    if (!matches(link.gifter, "gift-[a-z0-9-]{1,35}"))
        return malformed(QStringLiteral("It doesn't name a gifter."));
    if (!matches(link.code, "[0-9a-f]{32}"))
        return malformed(QStringLiteral("Its code is damaged."));
    if (link.rate < 1 || link.rate > 100000)
        return malformed(QStringLiteral("Its rate is out of range."));
    if (hasR != hasC)
        return malformed(QStringLiteral("It names a registry only in part."));
    if (!matches(link.registry, "logos:[a-z0-9-]{1,32}:[0-9a-f]{64}") || !matches(link.config, "[1-9A-HJ-NP-Za-km-z]{32,44}"))
        return malformed(QStringLiteral("Its registry is damaged."));
    if (link.peer.isEmpty() != link.addr.isEmpty())
        return malformed(QStringLiteral("Its address is there only in part."));
    if (!link.peer.isEmpty() && (!isPeerId(link.peer) || !isDialAddr(link.addr)))
        return malformed(QStringLiteral("Its address is damaged."));
    if (nodeRegistry.isEmpty())
        return refusal(kNoNode);
    if (link.registry != nodeRegistry)
        return refused(kOtherNetwork, QStringLiteral("This gift is for another network"),
                       QStringLiteral("It pays for a membership on a registry this Basecamp's messaging node doesn't use. Nothing was sent."));

    if (out)
        *out = link;
    QVariantMap ok{{QStringLiteral("ok"), true},
                   {QStringLiteral("gifter"), link.gifter},
                   {QStringLiteral("rate"), link.rate}};
    if (!link.peer.isEmpty()) {
        ok.insert(QStringLiteral("peer"), link.peer);
        ok.insert(QStringLiteral("peerShort"), shortPeer(link.peer));
        ok.insert(QStringLiteral("addr"), link.addr);
    }
    return ok;
}

QString registerOptionsJson(const Link& link)
{
    auto pair = [](const QString& k, const QString& v) {
        return QJsonObject{{QStringLiteral("key"), k}, {QStringLiteral("value"), v}};
    };
    QJsonArray opts{pair(QStringLiteral("delegated"), QStringLiteral("true")),
                    pair(QStringLiteral("discover"), QStringLiteral("true")),
                    pair(QStringLiteral("auth_type"), link.gifter),
                    pair(QStringLiteral("auth_payload"), link.code),
                    pair(QStringLiteral("rate_limit"), QString::number(link.rate))};
    if (!link.peer.isEmpty()) {
        opts.append(pair(QStringLiteral("allocator_peer_id"), link.peer));
        opts.append(pair(QStringLiteral("allocator_multiaddr"), link.addr));
    }
    return QString::fromUtf8(QJsonDocument(opts).toJson(QJsonDocument::Compact));
}

QVariantMap refusalFrom(const QString& errorText)
{
    const QString e = errorText.toLower();
    // The gifter's own reasons (RLN Gifter's gift book), passed on verbatim by the allocator.
    if (e.contains(QLatin1String("this gift has expired")))
        return refused(kExpired, QStringLiteral("This gift has expired"),
                       QStringLiteral("Its giver set a time limit and it has passed. Ask them for a new link."));
    if (e.contains(QLatin1String("already been claimed")))
        return refused(kUsedUp, QStringLiteral("This gift is used up"),
                       QStringLiteral("Every use of this link has been claimed. Ask its giver for a new one."));
    if (e.contains(QLatin1String("this gift was revoked")))
        return refused(kRevoked, QStringLiteral("This gift was cancelled"),
                       QStringLiteral("Its giver cancelled the link."));
    if (e.contains(QLatin1String("unknown gift code")) || e.contains(QLatin1String("not a gift code")))
        return refused(kUnknownCode, QStringLiteral("The gifter doesn't know this code"),
                       QStringLiteral("The link may be damaged, or from another gifter. Ask its giver to send it again."));
    if (e.contains(QLatin1String("gifter is paused")))
        return refused(kPaused, QStringLiteral("The gifter is paused"),
                       QStringLiteral("Its giver isn't handing out memberships right now. Try again later."));
    if (e.contains(QLatin1String("scope_not_served")))
        return refused(kNotServed, QStringLiteral("The gifter doesn't serve this network"),
                       QStringLiteral("It hands out memberships for another registry."));
    // Reaching the gifter: discovery found none, the address didn't answer, or the wait ran out.
    static const char* offline[] = {"no allocator advertises", "none_advertising", "not_joined", "no_provider",
                                    "dial", "connection refused", "unreachable", "timed out", "timeout",
                                    "no route", "no addresses", "deadline"};
    for (const char* o : offline)
        if (e.contains(QLatin1String(o)))
            return refused(kOffline, QStringLiteral("Couldn't reach the gifter"),
                           QStringLiteral("Its giver's Basecamp has to be online and reachable. Ask them to check, then try again."));
    QString text = errorText.trimmed();
    const int before = text.indexOf(QLatin1String("; before that:"));
    if (before > 0)
        text = text.left(before);
    text = plain(text, 300);
    return refused(kFailed, QStringLiteral("The gift didn't go through"),
                   text.isEmpty() ? QStringLiteral("The RLN module gave no reason.") : text);
}

QVariantMap refusal(const char* kind)
{
    const QString k = QString::fromLatin1(kind);
    if (k == QLatin1String(kNoNode))
        return refused(kNoNode, QStringLiteral("The messaging node isn't running"),
                       QStringLiteral("Open an app that sends messages (Chat, Radio or Feedback) first, then paste the link again."));
    if (k == QLatin1String(kAlreadyActive))
        return refused(kAlreadyActive, QStringLiteral("This Basecamp already has a membership"),
                       QStringLiteral("The gift wasn't used. Pass it on to someone who needs one."));
    if (k == QLatin1String(kBusy))
        return refused(kBusy, QStringLiteral("A gift is already being redeemed"),
                       QStringLiteral("Wait for it to finish."));
    if (k == QLatin1String(kNotConfirmed))
        return refused(kNotConfirmed, QStringLiteral("Not confirmed yet"),
                       QStringLiteral("The chain hasn't shown the membership within 15 minutes. It may still land: the status above will turn Active if it does."));
    return refused(kFailed, QStringLiteral("The gift didn't go through"), QString());
}

QVariantMap followRecord(const QString& membershipsJson, const QString& membershipHash)
{
    const QJsonObject all = QJsonDocument::fromJson(membershipsJson.toUtf8()).object();
    for (const QJsonValue& v : all.value(QStringLiteral("memberships")).toArray()) {
        const QJsonObject m = v.toObject();
        if (membershipHash.isEmpty() || m.value(QStringLiteral("membership_hash")).toString() != membershipHash)
            continue;
        const QString state = m.value(QStringLiteral("state")).toString();
        if (state == QLatin1String("active") || state == QLatin1String("grace_period")) {
            QVariantMap out{{QStringLiteral("state"), QStringLiteral("active")}};
            if (m.contains(QStringLiteral("leaf_index")))
                out.insert(QStringLiteral("leafIndex"), m.value(QStringLiteral("leaf_index")).toVariant());
            return out;
        }
        if (state == QLatin1String("failed")) {
            const QString reason = m.value(QStringLiteral("failed_reason")).toString();
            if (reason.contains(QLatin1String("unconfirmed")) || reason.contains(QLatin1String("may still land")))
                return {{QStringLiteral("state"), QStringLiteral("pending")}};
            QVariantMap out = refusalFrom(reason);
            out.remove(QStringLiteral("ok"));
            out.insert(QStringLiteral("state"), QStringLiteral("refused"));
            return out;
        }
        return {{QStringLiteral("state"), QStringLiteral("pending")}};
    }
    return {{QStringLiteral("state"), QStringLiteral("missing")}};
}

QString plain(const QString& untrusted, int max)
{
    QString s = untrusted;
    s.replace(QLatin1Char('<'), QChar(0x2039)).replace(QLatin1Char('>'), QChar(0x203A));
    s = s.simplified();
    if (s.size() > max)
        s = s.left(max) + QStringLiteral("…");
    return s;
}

QString shortPeer(const QString& peer)
{
    return peer.size() > 14 ? peer.left(6) + QStringLiteral("…") + peer.right(6) : peer;
}

bool RestartWatch::observe(bool nodeReady, const QString& messagingKind)
{
    const bool messagingActive = messagingKind == QLatin1String("active");
    const bool without = messagingKind == QLatin1String("automatic") || messagingKind == QLatin1String("topup")
                         || messagingKind == QLatin1String("refused");
    if (!nodeReady) {
        // The node stopped (or there is none): a node that comes back takes up what is there.
        m_seenNode = m_seenInactive = m_needsRestart = false;
        return false;
    }
    if (!m_seenNode) {
        m_seenNode = true;
        m_seenInactive = without;
        return m_needsRestart;
    }
    if (without)
        m_seenInactive = true;
    else if (messagingActive && m_seenInactive)
        m_needsRestart = true;
    return m_needsRestart;
}

}  // namespace rln_gift
