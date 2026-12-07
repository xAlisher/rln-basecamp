#pragma once

// What one RLN registry's row shows, worked out from the two answers the node gives:
//  - delivery_module.rlnState(): the node's RLN bring-up and the registries it uses;
//  - rln_module.get_membership_state(registry, identifier): the membership, or the provisioning
//    step while the node is still getting one (logos-rln-module docs/wire-binding.md).
//
// Plain functions over QtCore only, so tests/run-unit.sh covers every shape without a running
// Basecamp. The backend calls them and publishes the result; the view only renders it.

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QVariantMap>

namespace rln_status {

// Which registry a row is for. rlnState names both: the relay registry (registryId,
// rlnIdentifier, epochSizeSec) and the Mix one (mixRegistryId, mixRlnIdentifier, mixEpochSizeSec).
enum class Registry { Messaging, Mix };

// Row kinds the view switches on.
inline constexpr const char* kActive = "active";          // a live membership
inline constexpr const char* kAutomatic = "automatic";    // the node is getting one by itself
inline constexpr const char* kTopUp = "topup";            // waiting for the payer to be funded
inline constexpr const char* kRefused = "refused";        // the node gave up, or it failed
inline constexpr const char* kNotStarted = "notStarted";  // RLN isn't up (or no node yet)
inline constexpr const char* kUnknown = "unknown";        // an answer this app can't read
inline constexpr const char* kChecking = "checking";      // "No membership" held while the node may start
inline constexpr const char* kWaiting = "waiting";      // waits for another registry first (Mix for Messaging)

struct Scope {
    QString registryId;
    QString rlnIdentifier;
    int epochSizeSec = 0;
};

// The registry/identifier pair for `which`, read from rlnState's value. Empty registryId when the
// node names none (no node yet, a preset without RLN, or a node that doesn't run Mix).
Scope scopeFor(const QJsonObject& rlnState, Registry which);

// The row when the membership can't be asked for yet: rlnState isn't "Ready", or it names no
// registry for this row. Returns an empty map when the membership should be asked for.
// `nodeCreated` is false when there is no delivery node in this Basecamp yet. This app never
// creates one: the first app to create the shared node fixes its config for every app.
QVariantMap rowBeforeQuery(const QJsonObject& rlnState, Registry which, bool nodeCreated);

// The row for a get_membership_state answer. `epochSizeSec` (from rlnState) labels the rate.
// `tryingForSec` is how long this app has seen the node looking for an allocator for this
// registry (0 when unknown); from a minute on it is said in the automatic row.
QVariantMap rowFromMembership(const QString& answer, int epochSizeSec, qint64 tryingForSec);

// Right after Relay turns active, Mix reads "unknown" with no provisioning ("No membership") for a
// poll or two before its own allocator search starts. So a row that reads "No membership" while
// the node is Ready shows "Checking" until it has held for kNoMembershipGraceMs since this app
// first saw it (`sinceMs`); after that it shows as "No membership". Any other row passes through.
inline constexpr qint64 kNoMembershipGraceMs = 60 * 1000;
bool isNoMembership(const QVariantMap& row);
QVariantMap holdNoMembership(const QVariantMap& row, qint64 sinceMs, qint64 nowMs);

// The per-registry clock for holdNoMembership: starts when a registry first reads "No membership",
// resets as soon as it reads anything else (or the node stops being Ready: clear()).
class NoMembershipHold
{
public:
    QVariantMap apply(const QString& registryId, const QVariantMap& row, qint64 nowMs);
    void clear() { m_sinceMs.clear(); }

private:
    QHash<QString, qint64> m_sinceMs;
};

// What a free-text provisioning fallback_reason means, for the hint under a funded-fallback row:
// "credential_used", "timeout", "not_found" or "other". rln_module has no reason code yet
// (logos-co/logos-rln-module#7), so this matches words, case-insensitively, in that order.
QString fallbackClass(const QString& reason);
// Why there's no free membership, in plain words, for that class (no call to action: the row says what
// the node waits for).
QString fallbackHint(const QString& reason);

// When both rows wait for funds from the same payer: {payer, payerAddress, totalTokens,
// totalBaseUnits, balanceTokens?, balanceIsZero, initialKey?}. Empty otherwise.
QVariantMap sharedTopUp(const QVariantMap& messaging, const QVariantMap& mix);

// The initial key a first transfer into a never-funded payer must name (LEZ v0.4.1 `wallet
// auth-transfer send --to-initial-key`): hex66, the key type byte (00 = Schnorr) then the key
// commitment. Read from rln_lez_module.wallet_status (payer_public_key, since 6.2). Empty unless that
// status names the same payer and the account id the key gives (the chain's own derivation,
// AccountId::for_initial_key) is that payer: a key that fails either check is never shown, since
// funds sent to it would land in another account (G2, G3, G8).
QString initialKeyFor(const QString& payerHex, const QString& walletStatusJson);

// The account id (64 hex) of the public account whose first key is `initialKey` (66 hex), or empty.
QString accountIdForInitialKey(const QString& initialKey);

// Mix while Messaging isn't active: the node asks for Mix only after Messaging is active, so a Mix
// "No membership" then means waiting, not broken. Any other Mix row is returned unchanged.
QVariantMap mixWhileMessagingPending(const QVariantMap& messaging, const QVariantMap& mix);

// --- helpers, exposed for tests ---

// Base units (decimal string, any width) to TestToken: 10^9 base units per TestToken, the scale
// the LEZ wallet app uses (logos-execution-zone-wallet-ui qml/Units.js DECIMALS = 9). Exact:
// string arithmetic, trailing zeros trimmed. Empty for anything but plain digits.
QString tokensFromBaseUnits(const QString& baseUnits);

// a - b for decimal digit strings, exact at any width; "0" when b >= a. Empty when either isn't plain digits.
QString subtractDecimal(const QString& a, const QString& b);

// Sum of two decimal digit strings, exact at any width. Empty when either isn't plain digits.
QString addDecimal(const QString& a, const QString& b);

// True for exactly 64 hex digits (a 32-byte LEZ account id).
bool isHex64(const QString& s);

// Base58 (Bitcoin alphabet) of the bytes `hex` encodes: how the LEZ wallet shows and takes
// account ids. Empty unless isHex64.
QString base58FromHex64(const QString& hex);

}  // namespace rln_status
