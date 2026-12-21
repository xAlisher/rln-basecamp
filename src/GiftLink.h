#pragma once

// Gift links, the refusals a redeem can end in, and the "you can send now" notice: plain functions over QtCore,
// so tests/run-unit.sh covers every path without a running Basecamp.
//
// A gift link is made by RLN Gifter (https://github.com/vpavlin/rln-gifter-basecamp):
//   logos-rln-gift:1?t=gift-<id>&k=<32 hex>[&rate=<n>][&r=<registry>&c=<config>][&p=<peer>&a=<multiaddr>]
// It is untrusted input (G1): it is read strictly here (G3) and nothing is sent unless every part
// is well formed and names this node's own Messaging registry. The code (k) is a bearer secret: it
// is passed to rln_module and never shown or logged.

#include <QString>
#include <QVariantMap>

namespace rln_gift {

// What RLN Gifter leaves out of a link for the registry Delivery's logos.test preset uses.
inline constexpr const char* kDefaultRegistry =
    "logos:testnet:e72240617cdefc92c4f7ec302bbc0127e74ea426ec5680fcea4ba3058071c834";
inline constexpr const char* kDefaultConfig = "GZFUHLEcsGeQFXHeKJGGGWXU1meq385vXGYqnQttW26P";
inline constexpr int kDefaultRate = 100;

struct Link {
    QString registry;   // CAIP-10 registry id
    QString config;     // the registry's config account (base58)
    QString gifter;     // auth type, "gift-<id>": who the claim is asked of
    QString peer;       // optional hint: the gifter's libp2p peer id
    QString addr;       // optional hint: its multiaddr, without /p2p/
    QString code;       // 32 hex, the bearer secret
    int rate = kDefaultRate;
};

// Refusal kinds, for the view and the tests.
inline constexpr const char* kMalformed = "malformed";      // not a gift link, or a damaged one
inline constexpr const char* kOtherNetwork = "otherNetwork"; // a gift for another registry
inline constexpr const char* kExpired = "expired";
inline constexpr const char* kUsedUp = "usedUp";
inline constexpr const char* kRevoked = "revoked";
inline constexpr const char* kUnknownCode = "unknownCode";
inline constexpr const char* kPaused = "paused";
inline constexpr const char* kOffline = "offline";           // the gifter couldn't be reached
inline constexpr const char* kNotServed = "notServed";       // the gifter doesn't serve this registry
inline constexpr const char* kNoNode = "noNode";             // the messaging node isn't running
inline constexpr const char* kAlreadyActive = "alreadyActive";
inline constexpr const char* kBusy = "busy";                 // a redeem is already running
inline constexpr const char* kNotConfirmed = "notConfirmed"; // no confirmation within the wait
inline constexpr const char* kFailed = "failed";             // anything else, with its text

// Parse `text` strictly. Only surrounding whitespace is forgiven. `nodeRegistry` is the node's
// Messaging registry (rlnState().registryId); a link for any other registry is refused.
// -> {"ok": true, "gifter", "peer"?, "addr"?, "rate"} (no code) or {"ok": false, "kind", "title", "message"}.
// `out` is filled only when ok.
QVariantMap parse(const QString& text, const QString& nodeRegistry, Link* out = nullptr);

// rln_module.register_membership's options for redeeming `link` (delegated to its gifter).
QString registerOptionsJson(const Link& link);

// What an error text from rln_module (the register reply's error, or a failed record's
// failed_reason) means: one of the kinds above, with a title and a sentence for the person.
// The gifter's own reasons come back verbatim inside the allocation client's error.
QVariantMap refusalFrom(const QString& errorText);

// The refusal for a kind this app decides itself (kNoNode, kAlreadyActive, kBusy, kNotConfirmed).
QVariantMap refusal(const char* kind);

// Where a redeemed gift stands, from rln_module.get_memberships(registry) and the membership_hash
// register_membership answered with. While the node's own funding pass runs, get_membership_state
// shows that pass and hides a failed allocation, so a redeem follows its own record.
// -> {"state": "pending"} | {"state": "active", "leafIndex"?} | {"state": "refused", kind, title, message}
//    | {"state": "missing"} (no record with that hash in the answer).
// A failure that may still land ("unconfirmed", window elapsed) stays pending.
QVariantMap followRecord(const QString& membershipsJson, const QString& membershipHash);

// Untrusted text (an allocator's reason, an intent's params) made safe to show: one line, angle
// brackets replaced (no rich text), at most `max` characters.
QString plain(const QString& untrusted, int max);

// A peer id cut to its ends, for "where it came from".
QString shortPeer(const QString& peer);

// The "you can send now" notice. Delivery 0.4.2 asks rln_module for the membership on every proof,
// so one that turns active is used at once, with no restart (seen: a Chat message sent right after a
// gift was proved and delivered). The notice is shown only when this app SAW the Messaging
// membership turn active while the same node kept running: not on a Basecamp that started with the
// membership already active, and gone once the node stopped (rlnState left Ready) and came back.
class ArrivalWatch
{
public:
    // One poll: whether the node is Ready, and the Messaging row's kind (RlnStatus.h). Only a row
    // that clearly has none (automatic, topup, refused) counts as "without": a first read that says
    // "checking" or "unknown" on a Basecamp that starts with a membership must not raise the notice.
    // Returns arrived().
    bool observe(bool nodeReady, const QString& messagingKind);
    bool arrived() const { return m_arrived; }

private:
    bool m_seenNode = false;        // a Ready node has been seen since the last stop
    bool m_seenInactive = false;    // ...and on it, Messaging not active
    bool m_arrived = false;
};

}  // namespace rln_gift
