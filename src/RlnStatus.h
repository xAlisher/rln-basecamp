#pragma once

// What one RLN registry's row shows, worked out from the two answers the node gives:
//  - delivery_module.rlnState(): the node's RLN bring-up and the registries it uses;
//  - rln_module.get_membership_state(registry, identifier): the membership, or the provisioning
//    step while the node is still getting one (logos-rln-module docs/wire-binding.md).
//
// Plain functions over QtCore only, so tests/run-unit.sh covers every shape without a running
// Basecamp. The backend calls them and publishes the result; the view only renders it.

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
// `nodeCreated` is false when there is no delivery node in this Basecamp at all; `startError` is
// why this app's attempt to start one failed (empty while it hasn't, or is still trying).
QVariantMap rowBeforeQuery(const QJsonObject& rlnState, Registry which, bool nodeCreated,
                           const QString& startError = {});

// The row for a get_membership_state answer. `epochSizeSec` (from rlnState) labels the rate.
// `tryingForSec` is how long this app has seen the node looking for an allocator for this
// registry (0 when unknown); from a minute on it is said in the automatic row.
QVariantMap rowFromMembership(const QString& answer, int epochSizeSec, qint64 tryingForSec);

// When both rows wait for funds from the same payer: {payer, payerAddress, totalTokens,
// balanceTokens?}. Empty otherwise.
QVariantMap sharedTopUp(const QVariantMap& messaging, const QVariantMap& mix);

// --- helpers, exposed for tests ---

// Base units (decimal string, any width) to TestToken: 10^9 base units per TestToken, the scale
// the LEZ wallet app uses (logos-execution-zone-wallet-ui qml/Units.js DECIMALS = 9). Exact:
// string arithmetic, trailing zeros trimmed. Empty for anything but plain digits.
QString tokensFromBaseUnits(const QString& baseUnits);

// Sum of two decimal digit strings, exact at any width. Empty when either isn't plain digits.
QString addDecimal(const QString& a, const QString& b);

// True for exactly 64 hex digits (a 32-byte LEZ account id).
bool isHex64(const QString& s);

// Base58 (Bitcoin alphabet) of the bytes `hex` encodes: how the LEZ wallet shows and takes
// account ids. Empty unless isHex64.
QString base58FromHex64(const QString& hex);

}  // namespace rln_status
