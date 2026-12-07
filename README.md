# rln_ui: RLN Membership

> **📦 Install:** the signed [v0.4.5 release](https://github.com/xAlisher/rln-basecamp/releases/tag/v0.4.5)
> (`rln_ui-0.4.5-linux-amd64.lgx`, `rln_ui-0.4.5-darwin-arm64.lgx`, ✓ Signed by xAlisher), or from the
> Basecamp apps catalog at https://apps.alisher.xyz. Needs Basecamp 0.4.x.
> **v0.4.5:** when the free membership fails, the app says why in one sentence and lists the steps to
> fund the node yourself, including the payer's initial key and the wallet CLI command a new LEZ account
> needs (the LEZ app can't send to one yet).

A very simple Basecamp app that answers one question: can this Basecamp send on Logos Messaging?
Sending needs an RLN membership, and the messaging node gets one for each registry by itself. The
app shows, for **Messaging** (the relay registry) and **Mix**, one of:

| Badge | Means |
|---|---|
| Active | The node has a membership: its leaf and how many messages it may send per epoch. |
| In progress | The node is getting one by itself: looking for an allocator that grants one for free, registering, or waiting for the chain to confirm. |
| Needs funds | No free membership reached the node, so it pays for one from its own LEZ account and waits for funds. The app says why in one sentence, then lists the steps (below). The node registers by itself once the funds arrive. |
| Refused | The node gave up, or a registration failed: the reason it reported. |
| Waiting | Mix only: the node asks for Mix once its Messaging membership is active. |
| Not started | No messaging node yet, RLN isn't up yet, the network has no RLN, or the node isn't getting one for this registry. |

It refreshes every 10 seconds and has a Refresh button. It is strictly read-only: it sends
nothing, signs nothing, moves no value, and never starts the messaging node. The first app to
create the shared delivery node fixes its config for every app until Basecamp restarts, so that
choice belongs to the apps that use messaging (Feedback, Booth, Chat), not to a status page. With
no node yet, both rows say "The messaging node isn't running yet" and the app keeps checking; once
another app starts the node, the rows fill in on the next check.

When the node had to fall back to a paid registration, the row says why in plain words (the free
membership didn't reach this node, the allocator timed out, no allocator yet, or none granted one)
and what it waits for. The account, hex, initial key, cost and the allocator's raw answer are folded
under "Details".

## Funding the node yourself

The node's payer is a LEZ account that has usually never received anything. A first transfer into
such an account must name its **initial key**, not its address, and the LEZ wallet app can't send
to an initial key yet (logos-blockchain/logos-execution-zone#1197). So for a never-funded payer the
app shows:

1. the command to copy: `wallet auth-transfer send --from Public/<your account> --to-initial-key <key> --amount <base units>`
2. run it with the LEZ wallet CLI from an account that holds TestToken
3. Basecamp registers by itself once the funds arrive

The initial key comes from `rln_lez_module.wallet_status` (`payer_public_key`, the key type byte and
the key commitment). The app shows it only if the account id it gives (LEZ's
`AccountId::for_initial_key`) is exactly the payer the node asked to fund; otherwise it points to
the docs instead (https://docs.logos.co/lez/rln/register-rln-membership-from-basecamp). Once the
account holds anything, the address works from any wallet, and the steps say to send from the LEZ
app. Verified 2026-12-07: a macOS node funded this way registered by itself within minutes.
Right after one registry turns active, the next one reads "No membership" for a few seconds before
its own search starts; the row shows "Checking" for up to 60 s instead.

Built for Testnet v0.4 / Basecamp 0.4.x: `delivery_module` 0.4.0, `rln_module` 0.20.0 and
`rln_lez_module` 6.3.0 (with `membership_allocation_client_module` 0.3.3).

## Where the numbers come from

- `delivery_module.rlnState()`: the node's RLN state and the registries it uses
  (`registryId`/`rlnIdentifier`, `mixRegistryId`/`mixRlnIdentifier`, epoch sizes). Nothing is
  hardcoded.
- `rln_module.get_membership_state(registry, identifier)`: the membership, or while there is none,
  the provisioning step (logos-rln-module `docs/wire-binding.md`). A top-up is rendered only from
  the step's own fields (`payer`, `required`, `price`, `fee_reserve`, `balance`), never by reading
  the `detail` sentence. An answer with a missing or malformed account or amount shows no address.
- Amounts are base units on the wire; the app shows TestToken at 10^9 base units each, the scale
  the LEZ wallet app uses, with exact string arithmetic (no floating point).

## How it's built

One `ui_qml` module with `"backend": "module"`:

- `src/RlnUiBackend.*`: the backend, run by Basecamp as the core module `rln_ui_backend`. All
  module calls live here, through the generated typed clients (`modules().delivery_module`,
  `modules().rln_module`, `modules().rln_lez_module`), asynchronously.
- `src/RlnStatus.*`: plain functions that turn the two answers into a row. QtCore only.
- `src/rln_ui.rep`: the interface to the view: a row per registry, the shared top-up, the last
  check time, and `refresh()`.
- `src/qml/Main.qml`: the view. It renders rows and calls `refresh()`; it has no RLN logic.

## Build and test

```
tests/run-unit.sh                 # parser tests (every answer shape), against QtCore
nix build .#lgx-portable          # -> result/*.lgx (unsigned; sign with `lgx sign`)
```

The tests' fixtures are real answers read from a Testnet v0.4 node on 2026-12-06.

To see the top-up path on purpose, start Basecamp with allocator discovery turned off for the
network (an `rln_module` setting, see wire-binding.md):

```
RLN_ALLOCATOR_NETWORKS='{"format":"rln-allocator-networks","version":1,"networks":[{"reference":"testnet","bootstrap_peers":[]}]}'
```
