// Unit tests for src/RlnStatus.*: every answer shape the two rows can get. Run: tests/run-unit.sh
// Fixtures under tests/fixtures are real answers read from a logosctl node on Testnet v0.4
// (delivery_module 0.4.0, rln_module 0.20.0) on 2026-12-06.
#include "RlnStatus.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QVariantMap>

#include <cstdio>

using namespace rln_status;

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
    return QString::fromUtf8(f.readAll()).trimmed();
}

static QString kind(const QVariantMap& r) { return r.value(QStringLiteral("kind")).toString(); }
static QString field(const QVariantMap& r, const char* k) { return r.value(QLatin1String(k)).toString(); }

static const QString kPayer = QStringLiteral("5742382a0a0c4e64078f84541e9562110a46fc9ae575daf7fdef9c900d759b0e");

static const QString kNoNode = QStringLiteral(
    "The messaging node isn't running yet. It starts when you open an app that sends messages, such as Chat, "
    "Radio or Feedback. This page updates by itself.");

static QString funding(const QString& extra)
{
    return QStringLiteral(R"({"state":"unknown","registry_id":"logos:testnet:r","provisioning":{"step":"awaiting_funding",)"
                          R"("detail":"waiting for %1 to hold 187800000 native","payer":"%1","required":"187800000",)"
                          R"("price":"6000000","fee_reserve":"181800000"%2}})")
        .arg(kPayer, extra);
}

int main()
{
    // --- units, sums, addresses ---
    CHECK_EQ(tokensFromBaseUnits("187800000"), "0.1878");
    CHECK_EQ(tokensFromBaseUnits("1000000000"), "1");
    CHECK_EQ(tokensFromBaseUnits("1500000000"), "1.5");
    CHECK_EQ(tokensFromBaseUnits("0"), "0");
    CHECK_EQ(tokensFromBaseUnits("1"), "0.000000001");
    CHECK_EQ(tokensFromBaseUnits("000187800000"), "0.1878");
    // u128 max: past 2^53, still exact
    CHECK_EQ(tokensFromBaseUnits("340282366920938463463374607431768211455"), "340282366920938463463374607431.768211455");
    CHECK_EQ(tokensFromBaseUnits(""), "");
    CHECK_EQ(tokensFromBaseUnits("-5"), "");
    CHECK_EQ(tokensFromBaseUnits("1.5"), "");
    CHECK_EQ(addDecimal("187800000", "187800000"), "375600000");
    CHECK_EQ(addDecimal("999", "1"), "1000");
    CHECK_EQ(addDecimal("340282366920938463463374607431768211455", "1"), "340282366920938463463374607431768211456");
    CHECK_EQ(addDecimal("12", "x"), "");
    CHECK(isHex64(kPayer));
    CHECK(!isHex64(kPayer.left(63)));
    CHECK(!isHex64(kPayer + "0"));
    CHECK(!isHex64(QStringLiteral("zz") + kPayer.mid(2)));
    // vectors cross-checked with an independent Python base58
    CHECK_EQ(base58FromHex64(kPayer), "6sd2zxevgjWxdFzsqBQQAcFp9ikktmCQUzCjEcJwcknR");
    CHECK_EQ(base58FromHex64(QStringLiteral("0000") + QString("ab").repeated(30)), "11bQ6PnPGdxf4fnoorSn1WM221zEU4AnUHpS8At39vi");
    CHECK_EQ(base58FromHex64("abcd"), "");

    // --- rlnState: scopes come from the node, never from this app ---
    const QJsonObject ready = QJsonDocument::fromJson(fixture("miner-rlnState.json").toUtf8()).object();
    {
        const Scope m = scopeFor(ready, Registry::Messaging);
        CHECK_EQ(m.registryId, "logos:testnet:e72240617cdefc92c4f7ec302bbc0127e74ea426ec5680fcea4ba3058071c834");
        CHECK_EQ(m.rlnIdentifier, "5e269b6a19fce081f5808b13442dcbc3522197638dd38df5a28bc4e55236b977");
        CHECK(m.epochSizeSec == 600);
        const Scope x = scopeFor(ready, Registry::Mix);
        CHECK_EQ(x.registryId, "logos:testnet:2756ac22cb2497e09aed09b7a9ff73d433b70218c9d0226291a1650ac23ea185");
        CHECK(x.epochSizeSec == 10);
        CHECK(rowBeforeQuery(ready, Registry::Messaging, true).isEmpty());
        CHECK(rowBeforeQuery(ready, Registry::Mix, true).isEmpty());
    }
    // not Ready: say why, don't query
    {
        CHECK_EQ(kind(rowBeforeQuery({}, Registry::Messaging, false)), kNotStarted);
        // no node yet: both rows say so and name the apps that start one; never "starting it"
        CHECK_EQ(field(rowBeforeQuery({}, Registry::Messaging, false), "detail"),
                 kNoNode);
        CHECK_EQ(field(rowBeforeQuery({}, Registry::Mix, false), "detail"),
                 kNoNode);
        // a stale rlnState from before (or a Disabled one) doesn't override "no node"
        CHECK_EQ(kind(rowBeforeQuery(ready, Registry::Messaging, false)), kNotStarted);
        // once a node exists the same state reads normally
        CHECK(rowBeforeQuery(ready, Registry::Messaging, true).isEmpty());
        const QJsonObject init{{"state", "Initializing"}, {"message", ""}};
        CHECK_EQ(kind(rowBeforeQuery(init, Registry::Messaging, true)), kNotStarted);
        CHECK_EQ(field(rowBeforeQuery(init, Registry::Messaging, true), "detail"), "RLN is starting up.");
        const QJsonObject failed{{"state", "Failed"}, {"message", "no lez sequencer"}};
        CHECK(field(rowBeforeQuery(failed, Registry::Mix, true), "detail").contains("no lez sequencer"));
        const QJsonObject disabled{{"state", "Disabled"}, {"message", ""}};
        CHECK_EQ(field(rowBeforeQuery(disabled, Registry::Messaging, true), "detail"),
                 "The messaging node runs without RLN on this network, so there is no membership to get.");
        CHECK(field(rowBeforeQuery(init, Registry::Messaging, true), "detail") != kNoNode);
        CHECK(field(rowBeforeQuery(failed, Registry::Messaging, true), "detail") != kNoNode);
        CHECK_EQ(kind(rowBeforeQuery(QJsonObject{{"state", "Sideways"}}, Registry::Messaging, true)), kUnknown);
        // Ready but no Mix registry named: this node doesn't run Mix
        QJsonObject noMix = ready;
        noMix.remove("mixRegistryId");
        noMix.remove("mixRlnIdentifier");
        CHECK(rowBeforeQuery(noMix, Registry::Messaging, true).isEmpty());
        CHECK_EQ(field(rowBeforeQuery(noMix, Registry::Mix, true), "detail"), "This node doesn't use Mix.");
    }

    // --- active (real answers) ---
    {
        const QVariantMap r = rowFromMembership(fixture("miner-messaging-active.json"), 600, 0);
        CHECK_EQ(kind(r), kActive);
        CHECK(r.value("leafIndex").toInt() == 41);
        CHECK(r.value("rateLimit").toInt() == 600);
        CHECK_EQ(field(r, "detail"), "Leaf 41, up to 600 messages per epoch (10 min).");
        const QVariantMap x = rowFromMembership(fixture("miner-mix-active.json"), 10, 0);
        CHECK_EQ(kind(x), kActive);
        CHECK_EQ(field(x, "detail"), "Leaf 17, up to 100 messages per epoch (10 s).");
        // leaf 0 is a real leaf
        CHECK_EQ(field(rowFromMembership(R"({"state":"active","leaf_index":0,"rate_limit":5})", 0, 0), "detail"),
                 "Leaf 0, up to 5 messages per epoch.");
    }

    // --- delegating: looking for an allocator ---
    {
        const QString a = R"({"state":"unknown","provisioning":{"step":"delegating","detail":"asking allocator p at /m"}})";
        const QVariantMap r = rowFromMembership(a, 600, 0);
        CHECK_EQ(kind(r), kAutomatic);
        CHECK_EQ(field(r, "title"), "Getting one automatically");
        CHECK_EQ(field(r, "detail"), "Looking for an allocator that grants one for free.");
        CHECK_EQ(field(rowFromMembership(a, 600, 200), "detail"),
                 "Looking for an allocator that grants one for free. Trying for at least 3 min.");
        CHECK_EQ(field(rowFromMembership(a, 600, 59), "detail"), "Looking for an allocator that grants one for free.");
        CHECK_EQ(field(rowFromMembership(a, 600, 3 * 3600 + 120), "detail"),
                 "Looking for an allocator that grants one for free. Trying for at least 3 h 2 min.");
        CHECK(!rowFromMembership(a, 600, 200).contains("note"));
        const QString withWhy = R"J({"state":"unknown","provisioning":{"step":"delegating","fallback_reason":"discovery: no allocator yet (50 peers)"}})J";
        CHECK_EQ(field(rowFromMembership(withWhy, 600, 0), "note"), "Last try: discovery: no allocator yet (50 peers)");
    }
    // the other automatic steps
    for (const char* step : {"waiting_for_wallet", "registering", "done"}) {
        const QVariantMap r = rowFromMembership(QStringLiteral(R"({"state":"unknown","provisioning":{"step":"%1"}})").arg(step), 600, 0);
        CHECK_EQ(kind(r), kAutomatic);
        CHECK_EQ(field(r, "step"), QString::fromLatin1(step));
    }
    CHECK_EQ(kind(rowFromMembership(R"({"state":"pending","leaf_index":3})", 600, 0)), kAutomatic);

    // --- awaiting_funding: the top-up, from the fields only ---
    {
        const QVariantMap r = rowFromMembership(funding(""), 600, 0);
        CHECK_EQ(kind(r), kTopUp);
        CHECK_EQ(field(r, "payer"), kPayer);
        CHECK_EQ(field(r, "payerAddress"), "6sd2zxevgjWxdFzsqBQQAcFp9ikktmCQUzCjEcJwcknR");
        CHECK_EQ(field(r, "required"), "187800000");
        CHECK_EQ(field(r, "requiredTokens"), "0.1878");
        CHECK_EQ(field(r, "detail"), "No allocator granted a free membership. So this node pays for its own and is "
                                     "waiting for 0.1878 TestToken.");
        CHECK_EQ(field(r, "breakdown"), "0.006 TestToken for the membership plus 0.1818 TestToken kept for fees.");
        CHECK(!r.contains("balanceTokens"));  // no balance read yet: say nothing, don't say 0
        const QVariantMap b = rowFromMembership(funding(R"(,"balance":"0","fallback_reason":"allocation_failed: timeout")"), 600, 0);
        CHECK_EQ(kind(b), kTopUp);
        CHECK(b.contains("balanceTokens"));
        CHECK_EQ(field(b, "balanceTokens"), "0");
        CHECK_EQ(field(b, "note"), "Allocator's answer: allocation_failed: timeout");
        const QVariantMap part = rowFromMembership(funding(R"(,"balance":"50000000")"), 600, 0);
        CHECK_EQ(field(part, "balanceTokens"), "0.05");
        // uppercase hex from the node is the same account
        const QString upper = funding("").replace(kPayer, kPayer.toUpper());
        CHECK_EQ(field(rowFromMembership(upper, 600, 0), "payer"), kPayer);
    }
    // a top-up we can't read shows no address and no amount
    {
        const QString badPayer = funding("").replace(kPayer, QStringLiteral("not-an-account"));
        const QVariantMap r = rowFromMembership(badPayer, 600, 0);
        CHECK_EQ(kind(r), kUnknown);
        CHECK(!r.contains("payer"));
        CHECK(!r.contains("payerAddress"));
        const QString noRequired = R"({"state":"unknown","provisioning":{"step":"awaiting_funding","payer":")" + kPayer + R"("}})";
        CHECK_EQ(kind(rowFromMembership(noRequired, 600, 0)), kUnknown);
        const QString numberRequired = R"({"state":"unknown","provisioning":{"step":"awaiting_funding","payer":")" + kPayer + R"(","required":187800000}})";
        CHECK_EQ(kind(rowFromMembership(numberRequired, 600, 0)), kUnknown);
        CHECK_EQ(kind(rowFromMembership(funding(R"(,"balance":"-1")"), 600, 0)), kUnknown);
        // detail alone is never parsed for numbers
        const QString detailOnly = R"({"state":"unknown","provisioning":{"step":"awaiting_funding","detail":"waiting for )" + kPayer + R"( to hold 187800000 native"}})";
        CHECK_EQ(kind(rowFromMembership(detailOnly, 600, 0)), kUnknown);
    }

    // --- both rows wait on one payer: the total once ---
    {
        const QVariantMap m = rowFromMembership(funding(R"(,"balance":"0")"), 600, 0);
        const QVariantMap x = rowFromMembership(funding(R"(,"balance":"0")"), 10, 0);
        const QVariantMap s = sharedTopUp(m, x);
        CHECK_EQ(field(s, "totalTokens"), "0.3756");
        CHECK_EQ(field(s, "payerAddress"), "6sd2zxevgjWxdFzsqBQQAcFp9ikktmCQUzCjEcJwcknR");
        CHECK_EQ(field(s, "balanceTokens"), "0");
        const QString other = QString("ab").repeated(32);
        const QVariantMap y = rowFromMembership(funding("").replace(kPayer, other), 10, 0);
        CHECK(sharedTopUp(m, y).isEmpty());  // different payers: each row on its own
        CHECK(sharedTopUp(m, rowFromMembership(fixture("miner-mix-active.json"), 10, 0)).isEmpty());
    }

    // --- refused and failed: the reason from the fields ---
    {
        const QVariantMap r = rowFromMembership(R"({"state":"unknown","provisioning":{"step":"refused","detail":"registry full"}})", 600, 0);
        CHECK_EQ(kind(r), kRefused);
        CHECK_EQ(field(r, "detail"), "registry full");
        const QVariantMap w = rowFromMembership(R"({"state":"unknown","provisioning":{"step":"refused","fallback_reason":"allocation_failed: denied"}})", 600, 0);
        CHECK_EQ(field(w, "detail"), "allocation_failed: denied");
        CHECK_EQ(field(rowFromMembership(R"({"state":"unknown","provisioning":{"step":"refused"}})", 600, 0), "detail"),
                 "The node stopped trying and gave no reason.");
        const QVariantMap f = rowFromMembership(R"({"state":"failed","failed_reason":"nonce too low","retryable":true})", 600, 0);
        CHECK_EQ(kind(f), kRefused);
        CHECK_EQ(field(f, "title"), "Registration failed");
        CHECK_EQ(field(f, "detail"), "nonce too low");
        CHECK_EQ(kind(rowFromMembership(R"({"state":"expired"})", 600, 0)), kRefused);
        CHECK_EQ(kind(rowFromMembership(R"({"state":"erased"})", 600, 0)), kRefused);
        CHECK_EQ(field(rowFromMembership(R"({"state":"erased","leaf_index":22,"failed_reason":"removed_from_registry"})", 10, 0), "detail"),
                 "This membership was removed. Reason: removed_from_registry");
    }

    // --- fallback hint: one class per reason, real strings from rln_module 0.20.0 ---
    {
        const QString timeout = QStringLiteral(
            "allocation_failed: 12D3KooWQ9: protocolRequest: protocolRequest: read failed: Failed to read LP from stream: timeout");
        const QString used = QStringLiteral(
            "allocation_failed: no allocator granted and none is configured: 12D3KooWQ9: credential already used: "
            "e7224061:peer-any:0025");
        CHECK_EQ(fallbackClass(timeout), "timeout");
        CHECK_EQ(fallbackClass(used), "credential_used");
        // a reason with both: credential first
        CHECK_EQ(fallbackClass(used + " (timeout)"), "credential_used");
        CHECK_EQ(fallbackClass("discovery: no allocator yet (50 peers)"), "not_found");
        CHECK_EQ(fallbackClass("discovery not joined (0 peers)"), "not_found");
        CHECK_EQ(fallbackClass("dial failed: no route"), "not_found");
        CHECK_EQ(fallbackClass("Failed to lookup peer"), "not_found");
        CHECK_EQ(fallbackClass("no allocator found"), "not_found");
        CHECK_EQ(fallbackClass("request TIMED OUT"), "timeout");
        CHECK_EQ(fallbackClass("no answer within 30 s"), "timeout");
        CHECK_EQ(fallbackClass(""), "other");
        CHECK_EQ(fallbackClass("allocation_failed: denied"), "other");
        CHECK(fallbackHint(used).startsWith("The free membership didn't reach this node."));
        CHECK(fallbackHint(timeout).startsWith("The allocator didn't answer in time."));
        CHECK_EQ(fallbackHint("discovery not joined (0 peers)"), "No allocator has answered yet. It keeps trying every minute.");
        CHECK_EQ(fallbackHint(""), "No allocator granted a free membership.");
        // no hint promises that a restart helps, and none tells you to act: the row says what it waits for
        for (const QString& r : {used, timeout, QStringLiteral("discovery not joined"), QString()})
            CHECK(!fallbackHint(r).contains("estart") && !fallbackHint(r).contains("Top up"));

        // funded fallback: why + what it waits for, in one detail; the raw answer as the note
        const QVariantMap t = rowFromMembership(funding(QStringLiteral(R"(,"fallback_reason":"%1")").arg(timeout)), 600, 0);
        CHECK_EQ(kind(t), kTopUp);
        CHECK_EQ(field(t, "title"), "Needs funds");
        CHECK_EQ(field(t, "note"), "Allocator's answer: " + timeout);
        CHECK(field(t, "detail").startsWith(fallbackHint(timeout) + " So this node pays for its own and is waiting for "));
        CHECK(!t.contains("hint"));
        const QVariantMap nf = rowFromMembership(funding(R"(,"fallback_reason":"discovery: no allocator yet")"), 600, 0);
        CHECK(field(nf, "detail").contains("Meanwhile this node can pay for its own"));
        // delegating with a fallback reason: Last try + hint
        const QString d = QStringLiteral(R"({"state":"unknown","provisioning":{"step":"delegating","fallback_reason":"%1"}})").arg(used);
        const QVariantMap dr = rowFromMembership(d, 600, 0);
        CHECK_EQ(field(dr, "note"), "Last try: " + used);
        CHECK_EQ(field(dr, "hint"), fallbackHint(used));
        // delegating with no fallback yet: no hint
        CHECK(!rowFromMembership(R"({"state":"unknown","provisioning":{"step":"delegating"}})", 600, 0).contains("hint"));
        // other automatic steps carry no hint
        CHECK(!rowFromMembership(R"({"state":"unknown","provisioning":{"step":"registering","fallback_reason":"x timeout"}})", 600, 0)
                   .contains("hint"));
    }

    // --- "No membership" held as "Checking" for 60 s ---
    {
        const QVariantMap none = rowFromMembership(R"({"state":"unknown","registry_id":"logos:testnet:m"})", 10, 0);
        CHECK(isNoMembership(none));
        const QVariantMap held = holdNoMembership(none, 1000, 1000 + 20000);
        CHECK_EQ(kind(held), kChecking);
        CHECK_EQ(field(held, "title"), "Checking");
        CHECK_EQ(field(held, "detail"), "Checking RLN…");
        CHECK_EQ(kind(holdNoMembership(none, 1000, 1000 + 59999)), kChecking);
        CHECK(kNoMembershipGraceMs == 60000);
        // after 60 s: No membership as before
        CHECK_EQ(field(holdNoMembership(none, 1000, 1000 + 60000), "title"), "No membership");
        // every other row passes through untouched
        const QVariantMap active = rowFromMembership(fixture("miner-mix-active.json"), 10, 0);
        CHECK(!isNoMembership(active));
        CHECK(holdNoMembership(active, 1000, 1001) == active);
        // the clock per registry: starts at the first read, a state change resets it
        NoMembershipHold hold;
        CHECK_EQ(kind(hold.apply("m", none, 0)), kChecking);
        CHECK_EQ(kind(hold.apply("m", none, 30000)), kChecking);
        CHECK_EQ(kind(hold.apply("x", none, 59000)), kChecking);  // another registry has its own clock
        CHECK_EQ(field(hold.apply("m", none, 60000), "title"), "No membership");
        CHECK_EQ(kind(hold.apply("x", none, 60000)), kChecking);
        CHECK_EQ(kind(hold.apply("m", active, 70000)), kActive);   // state changed: reset
        CHECK_EQ(kind(hold.apply("m", none, 80000)), kChecking);  // a fresh 60 s
        CHECK_EQ(kind(hold.apply("m", none, 139999)), kChecking);
        CHECK_EQ(field(hold.apply("m", none, 140000), "title"), "No membership");
        hold.clear();                                              // node no longer Ready
        CHECK_EQ(kind(hold.apply("m", none, 150000)), kChecking);
    }

    // --- unknown shapes ---
    {
        CHECK_EQ(kind(rowFromMembership("", 600, 0)), kUnknown);
        CHECK_EQ(kind(rowFromMembership("not json", 600, 0)), kUnknown);
        CHECK_EQ(kind(rowFromMembership("[1,2]", 600, 0)), kUnknown);
        CHECK_EQ(kind(rowFromMembership(R"({"state":"sideways"})", 600, 0)), kUnknown);
        CHECK_EQ(kind(rowFromMembership(R"({"state":"unknown","provisioning":{"step":"teleporting"}})", 600, 0)), kUnknown);
        // no provisioning: no membership and none coming (what the Mix row showed on 2026-12-06)
        const QVariantMap n = rowFromMembership(R"({"state":"unknown","registry_id":"logos:testnet:m"})", 10, 0);
        CHECK_EQ(kind(n), kNotStarted);
        CHECK_EQ(field(n, "title"), "No membership");
        // in-band errors: not_ready is "starting", the rest unknown with the kind
        CHECK_EQ(kind(rowFromMembership(R"({"error":{"class":"not_ready","kind":"locked"}})", 600, 0)), kNotStarted);
        const QVariantMap e = rowFromMembership(R"({"error":{"class":"permanent","kind":"ambiguous_selection"}})", 600, 0);
        CHECK_EQ(kind(e), kUnknown);
        CHECK(field(e, "detail").contains("ambiguous_selection"));
    }

    // --- the payer's initial key (LEZ v0.4.1) ---
    {
        // The chain's own vector (lee/state_machine/core/src/account.rs an_initial_key_gives_its_account_id):
        // commitment [7; 32] -> N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE.
        const QString seven = QStringLiteral("00") + QStringLiteral("07").repeated(32);
        CHECK_EQ(accountIdForInitialKey(seven), "05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809");
        CHECK_EQ(base58FromHex64(accountIdForInitialKey(seven)), "N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE");
        CHECK_EQ(accountIdForInitialKey("01" + seven.mid(2)), "");   // not Schnorr
        CHECK_EQ(accountIdForInitialKey(seven.left(64)), "");        // 32 bytes, no type
        // a real-shaped key: commitment = Sha256(DS || 01..20), its account id computed in Python
        const QString payer = "9bea94db9f9a459964c6a4cdec814a0cb50ffcbe04fe4903245b53442d57c5d0";
        const QString key = "00f1370d28f9ccb062715c26427f54c9bffc1db209d8ef5e382fe2ae4382675e6d";
        const auto status = [](const QString& p, const QString& k) {
            return QStringLiteral(R"({"state":"ready","ready":true,"payer":"%1","payer_public_key":"%2"})").arg(p, k);
        };
        CHECK_EQ(initialKeyFor(payer, status(payer, key)), key);
        CHECK_EQ(initialKeyFor(payer.toUpper(), status(payer, key.toUpper())), key);
        // refusals: never a key that would fund another account
        const QString other = QString(64, QLatin1Char('a'));
        CHECK_EQ(initialKeyFor(other, status(other, key)), "");               // key doesn't give this payer
        CHECK_EQ(initialKeyFor(payer, status(other, key)), "");               // status names another payer
        CHECK_EQ(initialKeyFor(payer, status(payer, "")), "");                // wallet holds no key for it
        CHECK_EQ(initialKeyFor(payer, status(payer, key.mid(2))), "");        // 32 bytes, no key type
        CHECK_EQ(initialKeyFor(payer, status(payer, "01" + key.mid(2))), ""); // not Schnorr
        CHECK_EQ(initialKeyFor(payer, status(payer, key.left(64) + "zz")), "");
        CHECK_EQ(initialKeyFor(payer, ""), "");
        CHECK_EQ(initialKeyFor(payer, "not json"), "");
        // the shared top-up carries the key and the exact total for --amount
        QVariantMap row{{"kind", QString::fromLatin1(kTopUp)}, {"payer", payer}, {"payerAddress", base58FromHex64(payer)},
                        {"required", "187800000"}, {"balanceIsZero", true}, {"initialKey", key}};
        const QVariantMap sh = sharedTopUp(row, row);
        CHECK_EQ(sh.value("initialKey").toString(), key);
        CHECK_EQ(sh.value("totalBaseUnits").toString(), "375600000");
        CHECK(sh.value("balanceIsZero").toBool());
    }

    // --- what to send: what's missing, not the whole amount ---
    {
        CHECK_EQ(subtractDecimal("187800000", "50000000"), "137800000");
        CHECK_EQ(subtractDecimal("187800000", "187800000"), "0");
        CHECK_EQ(subtractDecimal("187800000", "300000000"), "0");
        CHECK_EQ(subtractDecimal("1000", "1"), "999");
        CHECK_EQ(subtractDecimal("100000000000000000000000000", "1"), "99999999999999999999999999");
        CHECK_EQ(subtractDecimal("12a", "1"), "");
        const QVariantMap none = rowFromMembership(funding(""), 600, 0);
        CHECK_EQ(field(none, "send"), "187800000");  // no balance read: the whole amount
        const QVariantMap part = rowFromMembership(funding(R"(,"balance":"50000000")"), 600, 0);
        CHECK_EQ(field(part, "send"), "137800000");
        CHECK_EQ(field(part, "sendTokens"), "0.1378");
        CHECK(field(part, "detail").endsWith("It holds 0.05, so 0.1378 more."));
        const QVariantMap full = rowFromMembership(funding(R"(,"balance":"200000000")"), 600, 0);
        CHECK_EQ(field(full, "send"), "0");
        const QVariantMap zero = rowFromMembership(funding(R"(,"balance":"0")"), 600, 0);
        CHECK_EQ(field(zero, "send"), "187800000");
        CHECK(!field(zero, "detail").contains("It holds"));
        // both rows from one payer: what's missing from the total
        const QVariantMap sh = sharedTopUp(part, part);
        CHECK_EQ(sh.value("totalBaseUnits").toString(), "375600000");
        CHECK_EQ(sh.value("send").toString(), "325600000");
    }

    // --- Mix waits for Messaging ---
    {
        const QVariantMap none = rowFromMembership(R"({"state":"unknown","registry_id":"logos:testnet:m"})", 10, 0);
        const QVariantMap topup{{"kind", QString::fromLatin1(kTopUp)}};
        const QVariantMap active{{"kind", QString::fromLatin1(kActive)}};
        CHECK_EQ(field(mixWhileMessagingPending(topup, none), "title"), "Waits for Messaging");
        CHECK_EQ(kind(mixWhileMessagingPending(topup, none)), kWaiting);
        CHECK_EQ(field(mixWhileMessagingPending(active, none), "title"), "No membership");
        const QVariantMap mixTopup{{"kind", QString::fromLatin1(kTopUp)}, {"title", "Needs funds"}};
        CHECK_EQ(field(mixWhileMessagingPending(topup, mixTopup), "title"), "Needs funds");
    }

    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("rln_status: all checks passed\n");
    return 0;
}
