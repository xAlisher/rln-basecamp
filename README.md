# rln_ui: RLN Membership

A very simple Basecamp app that answers one question: can this Basecamp send on Logos Messaging?
Sending needs an RLN membership, and the messaging node gets one for each registry by itself. The
app shows, for **Messaging** (the relay registry) and **Mix**, one of:

| Badge | Means |
|---|---|
| Active | The node has a membership: its leaf and how many messages it may send per epoch. |
| In progress | The node is getting one by itself: looking for an allocator that grants one for free, registering, or waiting for the chain to confirm. |
| Top-up needed | No allocator granted one, so the node pays for it from its own LEZ account and waits for funds. The app shows that account (as the LEZ wallet takes it, plus hex), the amount in TestToken, the balance once read, and copy buttons. The node registers by itself once the funds arrive. |
| Refused | The node gave up, or a registration failed: the reason it reported. |
| Not started | No messaging node yet, RLN isn't up yet, the network has no RLN, or the node isn't getting one for this registry. |

It refreshes every 10 seconds and has a Refresh button. It is strictly read-only: it sends
nothing, signs nothing, moves no value, and never starts the messaging node. The first app to
create the shared delivery node fixes its config for every app until Basecamp restarts, so that
choice belongs to the apps that use messaging (Feedback, Booth, Chat), not to a status page. With
no node yet, both rows say "The messaging node isn't running yet" and the app keeps checking; once
another app starts the node, the rows fill in on the next check.

When the node had to fall back to a paid registration, a row shows the reason it gave and a hint
on what that means (free membership already used, allocator timed out, still looking, or other).
Right after one registry turns active, the next one reads "No membership" for a few seconds before
its own search starts; the row shows "Checking" for up to 60 s instead.

Built for Testnet v0.4 / Basecamp 0.4.0: `delivery_module` 0.4.0, `rln_module` 0.20.0 (which
pulls `rln_lez_module` 6.3.0 and `membership_allocation_client_module` 0.3.3).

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
  `modules().rln_module`), asynchronously.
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
