// Unit tests for src/GiftLink.*: every way a pasted gift link is refused before anything is sent,
// how rln_module's error texts map to refusals, and when the "you can send now" notice shows.
// Run: tests/run-unit.sh. The links are made in RLN Gifter's format with made-up codes and peers.
#include "GiftLink.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QVariantMap>

#include <cstdio>

using namespace rln_gift;

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)
#define CHECK_KIND(m, k)                                                                    \
    do {                                                                                    \
        const QString _got = (m).value(QStringLiteral("kind")).toString();                  \
        if (_got != QLatin1String(k)) {                                                     \
            std::fprintf(stderr, "FAIL %s:%d: kind %s, want %s (%s)\n", __FILE__, __LINE__, \
                         qPrintable(_got), k,                                               \
                         qPrintable((m).value(QStringLiteral("message")).toString()));      \
            ++failures;                                                                     \
        }                                                                                   \
    } while (0)

static const QString kNode = QString::fromLatin1(kDefaultRegistry);
static const QString kCode = QStringLiteral("0123456789abcdef0123456789abcdef");
static const QString kPeer = QStringLiteral("16Uiu2HAmPRGrrnz7MuSedbQhyPcSq3WhcEU8UoEL4i3F2P1n2zah");
static QString link(const QString& tail = QString())
{
    return QStringLiteral("logos-rln-gift:1?t=gift-ab12cd34&k=") + kCode + tail;
}

static void accepts()
{
    Link l;
    QVariantMap r = parse(link(), kNode, &l);
    CHECK(r.value("ok").toBool());
    CHECK(l.code == kCode && l.gifter == "gift-ab12cd34" && l.rate == 100 && l.registry == kNode);
    CHECK(!r.contains("peer"));
    // Never echoes the code back to the view.
    for (const QVariant& v : r)
        CHECK(!v.toString().contains(kCode));

    // Surrounding whitespace (a paste) is forgiven.
    CHECK(parse(QStringLiteral("  ") + link() + QStringLiteral("\n"), kNode).value("ok").toBool());

    // Address hint, percent-encoded the way RLN Gifter writes it.
    r = parse(link(QStringLiteral("&p=") + kPeer + QStringLiteral("&a=%2Fip4%2F100.69.116.4%2Ftcp%2F9112")), kNode, &l);
    CHECK(r.value("ok").toBool());
    CHECK(l.addr == "/ip4/100.69.116.4/tcp/9112" && l.peer == kPeer);
    CHECK(r.value("addr").toString() == "/ip4/100.69.116.4/tcp/9112");
    CHECK(r.value("peerShort").toString() == kPeer.left(6) + QStringLiteral("…") + kPeer.right(6));

    // Explicit registry equal to the node's, and a rate.
    CHECK(parse(link(QStringLiteral("&rate=50&r=") + kNode + QStringLiteral("&c=") + kDefaultConfig), kNode, &l).value("ok").toBool());
    CHECK(l.rate == 50);

    // The register options carry the delegated keys, the gifter's name, the code and the hint.
    parse(link(QStringLiteral("&p=") + kPeer + QStringLiteral("&a=/ip4/1.2.3.4/tcp/9111")), kNode, &l);
    const QJsonArray opts = QJsonDocument::fromJson(registerOptionsJson(l).toUtf8()).array();
    QVariantMap o;
    for (const auto& v : opts)
        o.insert(v.toObject().value("key").toString(), v.toObject().value("value").toString());
    CHECK(o.value("delegated") == "true" && o.value("discover") == "true");
    CHECK(o.value("auth_type") == "gift-ab12cd34" && o.value("auth_payload") == kCode);
    CHECK(o.value("rate_limit") == "100");
    CHECK(o.value("allocator_peer_id") == kPeer && o.value("allocator_multiaddr") == "/ip4/1.2.3.4/tcp/9111");
    // Values are strings, as rln_module's options array requires.
    for (const auto& v : opts)
        CHECK(v.toObject().value("value").isString());
}

static void malformedLinks()
{
    const char* bad[] = {
        "",                                                          // nothing
        "https://example.com/gift",                                  // not a gift link
        "logos-rln-gift:2?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef",  // newer version
        "logos-rln-gift:1",                                          // no query
        "logos-rln-gift:1?k=0123456789abcdef0123456789abcdef",       // no gifter
        "logos-rln-gift:1?t=peer-any&k=0123456789abcdef0123456789abcdef",  // not a gift vector
        "logos-rln-gift:1?t=gift-AB&k=0123456789abcdef0123456789abcdef",   // upper case gifter
        "logos-rln-gift:1?t=gift-ab12cd34",                          // no code
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef",       // short code
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdeg",  // not hex
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789ABCDEF0123456789ABCDEF",  // upper hex: not what a gifter makes
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&k=0123456789abcdef0123456789abcdef",
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&rate=0",
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&rate=-5",
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&rate=1e3",
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&x=1",   // unknown part
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&broken",
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&r=logos:testnet:e72240617cdefc92c4f7ec302bbc0127e74ea426ec5680fcea4ba3058071c834",  // r without c
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&r=nope&c=GZFUHLEcsGeQFXHeKJGGGWXU1meq385vXGYqnQttW26P",
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&p=16Uiu2HAmPRGrrnz7MuSedbQhyPcSq3WhcEU8UoEL4i3F2P1n2zah",  // p without a
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&p=notapeer&a=/ip4/1.2.3.4/tcp/9111",
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&p=16Uiu2HAmPRGrrnz7MuSedbQhyPcSq3WhcEU8UoEL4i3F2P1n2zah&a=1.2.3.4:9111",
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef&p=16Uiu2HAmPRGrrnz7MuSedbQhyPcSq3WhcEU8UoEL4i3F2P1n2zah&a=/ip4/1.2.3.4/tcp/9111/p2p/x",
        "logos-rln-gift:1?t=gift-ab12cd34&k=0123456789abcdef0123456789abcdef and more",  // text inside
    };
    for (const char* b : bad) {
        const QVariantMap r = parse(QString::fromLatin1(b), kNode);
        CHECK(!r.value("ok").toBool());
        CHECK_KIND(r, kMalformed);
        CHECK(r.value("message").toString().contains("Nothing was sent"));
    }
    // Far too long.
    CHECK_KIND(parse(link(QStringLiteral("&a=") + QString(2000, QLatin1Char('a'))), kNode), kMalformed);
}

static void otherNetworkAndNoNode()
{
    const QString other = QStringLiteral("logos:testnet:") + QString(64, QLatin1Char('1'));
    // A link for another registry than the node's.
    CHECK_KIND(parse(link(QStringLiteral("&r=") + other + QStringLiteral("&c=") + kDefaultConfig), kNode), kOtherNetwork);
    // A default-registry link on a node that uses another registry.
    CHECK_KIND(parse(link(), other), kOtherNetwork);
    // No node: the registry is unknown, so nothing can be checked against it.
    CHECK_KIND(parse(link(), QString()), kNoNode);
}

static void refusalsFromModule()
{
    // The texts RLN Gifter's gift book answers, as the allocation client passes them on.
    CHECK_KIND(refusalFrom("allocation_failed: this gift has expired; before that: discovery not joined"), kExpired);
    CHECK_KIND(refusalFrom("allocation_failed: this gift has already been claimed"), kUsedUp);
    CHECK_KIND(refusalFrom("allocation_failed: this gift was revoked"), kRevoked);
    CHECK_KIND(refusalFrom("allocation_failed: unknown gift code"), kUnknownCode);
    CHECK_KIND(refusalFrom("allocation_failed: this gifter is paused"), kPaused);
    CHECK_KIND(refusalFrom("allocation_failed: scope_not_served"), kNotServed);
    // Reaching the gifter.
    CHECK_KIND(refusalFrom("allocation_failed: no allocator advertises (registry, gift-ab12cd34)"), kOffline);
    CHECK_KIND(refusalFrom("allocation_failed: no_provider: discovery none_advertising"), kOffline);
    CHECK_KIND(refusalFrom("allocation_failed: dial failed: Connection refused"), kOffline);
    CHECK_KIND(refusalFrom("request timed out"), kOffline);
    // Anything else keeps its text, cut before the history and to 300 characters.
    const QVariantMap other = refusalFrom("invalid_argument: rate_limit out of bounds; before that: x");
    CHECK_KIND(other, kFailed);
    CHECK(other.value("message").toString() == "invalid_argument: rate_limit out of bounds");
    CHECK(refusalFrom(QString(500, QLatin1Char('z'))).value("message").toString().size() == 301);
    CHECK_KIND(refusalFrom(""), kFailed);
    // A gifter's free text can't carry markup into the view.
    const QString hostile = refusalFrom("<b>click</b> <a href='x'>here</a>").value("message").toString();
    CHECK(!hostile.contains('<') && !hostile.contains('>'));
    CHECK(plain("a\n  b", 10) == "a b");
    CHECK(plain(QString(50, QLatin1Char('x')), 10).size() == 11);
    // App-side refusals.
    CHECK_KIND(refusal(kAlreadyActive), kAlreadyActive);
    CHECK_KIND(refusal(kBusy), kBusy);
    CHECK_KIND(refusal(kNotConfirmed), kNotConfirmed);
    CHECK(refusal(kNotConfirmed).value("message").toString().contains("may still land"));
}

static void followRecords()
{
    // Shapes as rln_module 0.20.3 get_memberships answers them (views.rs MembershipView).
    const QString list = QStringLiteral(R"({"memberships":[
        {"membership_hash":"aaa","state":"active","leaf_index":176,"rate_limit":100},
        {"membership_hash":"bbb","state":"pending"},
        {"membership_hash":"ccc","state":"failed","failed_reason":"allocation_failed: this gift has already been claimed","retryable":false},
        {"membership_hash":"ddd","state":"failed","failed_reason":"allocation_failed: dial failed: Connection refused","retryable":true},
        {"membership_hash":"eee","state":"failed","failed_reason":"allocation_failed: unconfirmed: submitted, may still land"},
        {"membership_hash":"fff","state":"grace_period","leaf_index":9}
    ]})");
    QVariantMap r = followRecord(list, "aaa");
    CHECK(r.value("state") == "active" && r.value("leafIndex").toInt() == 176);
    CHECK(followRecord(list, "fff").value("state") == "active");
    CHECK(followRecord(list, "bbb").value("state") == "pending");
    r = followRecord(list, "ccc");
    CHECK(r.value("state") == "refused");
    CHECK_KIND(r, kUsedUp);
    CHECK_KIND(followRecord(list, "ddd"), kOffline);
    CHECK(followRecord(list, "eee").value("state") == "pending");
    // Another record's success never counts for this gift; an unknown hash is "missing".
    CHECK(followRecord(list, "zzz").value("state") == "missing");
    CHECK(followRecord(list, "").value("state") == "missing");
    CHECK(followRecord("not json", "aaa").value("state") == "missing");
}

static void arrivalWatch()
{
    // Basecamp starts with a membership: never a notice, even if the first read says "checking".
    {
        ArrivalWatch w;
        CHECK(!w.observe(true, "checking"));
        CHECK(!w.observe(true, "active"));
        CHECK(!w.observe(true, "active"));
    }
    // Turned active while the same node ran: notice, and it stays.
    {
        ArrivalWatch w;
        CHECK(!w.observe(true, "automatic"));
        CHECK(!w.observe(true, "automatic"));
        // A read in between that is neither (checking, unknown) raises nothing.
        CHECK(!w.observe(true, "checking"));
        CHECK(!w.observe(true, "unknown"));
        CHECK(w.observe(true, "active"));
        CHECK(w.observe(true, "active"));
        // The node went away (Basecamp or Delivery restarted) and came back with it: gone.
        CHECK(!w.observe(false, "notStarted"));
        CHECK(!w.observe(true, "active"));
        CHECK(!w.arrived());
    }
    // Needs funds, then active: also a notice.
    {
        ArrivalWatch w;
        CHECK(!w.observe(true, "topup"));
        CHECK(w.observe(true, "active"));
    }
    // No node yet, then a node that comes up with a membership: no notice.
    {
        ArrivalWatch w;
        CHECK(!w.observe(false, "notStarted"));
        CHECK(!w.observe(true, "active"));
    }
}

int main()
{
    accepts();
    malformedLinks();
    otherNetworkAndNoNode();
    refusalsFromModule();
    followRecords();
    arrivalWatch();
    if (failures) {
        std::fprintf(stderr, "%d gift link check(s) failed\n", failures);
        return 1;
    }
    std::printf("gift link tests: all passed\n");
    return 0;
}
