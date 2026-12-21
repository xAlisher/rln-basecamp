# rln_ui: RLN Membership

> **📦 Install:** the signed [v0.4.8 release](https://github.com/xAlisher/rln-basecamp/releases/tag/v0.4.8)
> (`rln_ui-0.4.8-linux-amd64.lgx`, `rln_ui-0.4.8-darwin-arm64.lgx`, ✓ Signed by xAlisher), or from the
> Basecamp apps catalog at https://apps.alisher.xyz. Needs Basecamp 0.4.x.
> **v0.4.8:** with part of the amount already in the account, the steps ask only for what's missing. **v0.4.7:** the command is shown in full, and step 2 says to put in the account you pay from. **v0.4.6:** Refresh keeps one width while checking. **v0.4.5:** when the free membership fails, the app says why in one sentence and lists the steps to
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

It refreshes every 10 seconds and has a Refresh button. It signs nothing, moves none of your
value, and never starts the messaging node. Its one write is redeeming a gift link you paste
(below), which asks `rln_module` to register a membership that the gifter pays for. The first app to
create the shared delivery node fixes its config for every app until Basecamp restarts, so that
choice belongs to the apps that use messaging (Feedback, Booth, Chat), not to a status page. With
no node yet, both rows say "The messaging node isn't running yet" and the app keeps checking; once
another app starts the node, the rows fill in on the next check.

When the node had to fall back to a paid registration, the row says why in plain words (the free
membership didn't reach this node, the allocator timed out, no allocator yet, or none granted one)
and what it waits for. The account, hex, initial key, cost and the allocator's raw answer are folded
under "Details".

## Get a membership (0.5.0)

While Messaging isn't Active, the page shows three ways under the status rows. Whichever lands
first turns the row Active.

- **Use a gift link.** Paste a link from someone running
  [RLN Gifter](https://github.com/vpavlin/rln-gifter-basecamp) (`logos-rln-gift:1?...`). The field
  hides it: the code in a link works for whoever holds it. The app checks the link strictly before
  anything goes out: version, each field's shape, no unknown or repeated fields, and that it is for
  the network this node is on. Then it shows who it is from (gifter, peer, address). **Redeem**
  calls `rln_module.register_membership` with the gifter as allocator, then follows that one
  record on chain. It says Active only when the chain confirms. Refusals are said plainly:
  damaged link, other network, expired, already claimed, revoked, unknown code, gifter paused,
  gifter offline, no messaging node yet, not confirmed in 15 minutes.
- **Pay from your own account.** The existing steps, unchanged (below).
- **Ask someone.** A request to share as text or QR, pointing at RLN Gifter. Under it, a labelled
  design of what comes with RLN 0.5: Basecamp prepares a membership ID first, and anyone can pay
  for it, so no secret travels.

When the Messaging membership turns active while the app watches, it says **apps can send now**.
Delivery asks `rln_module` for the membership on every proof, so no restart is needed. On testnet
with Delivery 0.4.2 and rln_module 0.20.3, a Chat message sent right after a gift was proved and
delivered, while a node without a membership failed to send.

With a membership, **Give a membership** hands off to RLN Gifter (`basecamp.apps.launch` with
`{ "app": "rln_gifter" }`). This app doesn't give memberships itself. Basecamp answers that request
as done even when RLN Gifter isn't installed (it shows its own "couldn't load" dialog), so the
section always shows the gifter's page too. RLN Gifter also needs `membership_allocation_module`
installed; without it Basecamp shows "Missing Dependencies".

### Intents

The app provides `rln.membership.get` as a hand-off: params `network` and `reason`, both
optional, shown as plain text and never used as a registry or an address. The answer brings this
page forward with the Get section open. rln_module's own intent plan
([docs/intents.md](https://github.com/logos-co/logos-rln-module/blob/main/docs/intents.md)) names
`rln.membership.ensure` and `rln.membership.manage` for a provider still to be written.
`rln.membership.get` is close to `manage`, and it should take that name once the names are
settled.

## How it flows

The app only reads. Each row follows the node through these branches, and every screenshot below
is the real view showing exactly the rows the app builds from those answers (`tests/readme_states.cpp`).

```mermaid
flowchart TD
    A([Open RLN Membership]) --> B{Messaging node running?}
    B -- No --> S1[Not started<br/>opens with Chat, Booth or Feedback]
    S1 -. another app starts the node .-> B
    B -- Yes --> C{Free membership from an allocator?}
    C -- Looking --> S2[In progress<br/>finding an allocator, retries every minute]
    S2 --> C
    C -- Granted --> S3[In progress<br/>registering, then confirming] --> S7
    C -- No --> D{Payer account ever funded?}
    D -- "No, key checked" --> S4[Needs funds<br/>copy the CLI command with the initial key]
    D -- "No, key not confirmed" --> S5[Needs funds<br/>docs: read the key, send with the CLI]
    D -- Yes --> S6[Needs funds<br/>send from the LEZ app to the address]
    S4 & S5 & S6 -- funds arrive --> S3
    S7[Messaging Active] --> E{Mix}
    E -- before Messaging is active --> W[Mix Waiting]
    E -- after --> M[Mix: same branches as Messaging] --> F[Both Active]
```

| State | What the person sees | What to do |
|---|---|---|
| **Not started** | No messaging node yet. | Nothing here: open an app that sends messages (Chat, Booth, Feedback). The page fills in by itself. |
| **In progress: finding an allocator** | The node asks an allocator for a free membership; after a minute it says how long it has been trying. | Wait. Usually a few minutes, sometimes much longer. |
| **In progress: registering** | Granted (or funded): the registration is on its way to the chain. | Wait for Active. |
| **Needs funds, new account** | Why the free one didn't come, then steps: copy the whole command, put your paying account in it, run it with the LEZ wallet CLI, wait. | Run the command from any account that holds TestToken, in any wallet. The LEZ app can't send to a new account yet (logos-execution-zone#1197). |
| **Needs funds, key not confirmed** | Same why, then the docs link instead of a command. | Follow the docs to read the initial key and send with the CLI. |
| **Needs funds, already funded** | Same why, what it holds and how much more, then "send from the LEZ app to this account". | Send what's missing from the LEZ app. |
| **Waiting** (Mix) | Mix is requested only after Messaging is active. | Nothing. |
| **Active** | The leaf and how many messages it may send per epoch. | Nothing: this Basecamp can send. |

### Screens

| | |
|---|---|
| ![Not started](docs/screens/01-no-node.png) **Not started**: no messaging node yet | ![Finding an allocator](docs/screens/02-finding-allocator.png) **In progress**: looking for an allocator |
| ![Registering](docs/screens/03-registering.png) **In progress**: registering on the chain | ![Needs funds, CLI](docs/screens/04-needs-funds-cli.png) **Needs funds**: new account, CLI command with its initial key |
| ![Needs funds, details](docs/screens/04b-needs-funds-cli-details.png) **Details** folded out: amount, cost, account, initial key, the allocator's answer | ![Needs funds, docs](docs/screens/05-needs-funds-docs.png) **Needs funds**: initial key not confirmed, so the docs |
| ![Needs funds, LEZ app](docs/screens/06-needs-funds-lez-app.png) **Needs funds**: account already funded, so the LEZ app | ![Messaging active, Mix getting one](docs/screens/07-active-mix-getting.png) **Active**, Mix now getting its own |
| ![Both active](docs/screens/08-both-active.png) **Both active**: this Basecamp can send | ![What is RLN](docs/screens/09-what-is-rln.png) **(i)**: what RLN is, with the docs link |

Other apps don't repeat any of this. Booth and Feedback check only whether the Messaging membership is
active, and if it isn't, offer **Open RLN Membership** (`basecamp.apps.launch` with `{ "app": "rln_ui" }`):
Basecamp opens this app, or offers to install it from the catalog.

## Funding the node yourself

The node's payer is a LEZ account that has usually never received anything. A first transfer into
such an account must name its **initial key**, not its address, and the LEZ wallet app can't send
to an initial key yet (logos-blockchain/logos-execution-zone#1197). So for a never-funded payer the
app shows:

1. the command to copy: `wallet auth-transfer send --from Public/<your account> --to-initial-key <key> --amount <base units>`
2. replace `<your account>` with the account you pay from (the app can't know it: any LEZ account
   that holds TestToken works, in any wallet) and run it with the LEZ wallet CLI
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
- `src/GiftLink.*`: the gift-link parser, refusal mapping, record follower and the "send now"
  watch. QtCore only.
- `src/rln_ui.rep`: the interface to the view: a row per registry, the shared top-up, the last
  check time, and `refresh()`.
- `src/qml/Main.qml`: the view. It renders rows and calls `refresh()`; it has no RLN logic.

## Build and test

```
tests/run-unit.sh                 # parser tests (every answer shape) and gift-link tests (every refusal), against QtCore
nix build .#lgx-portable          # -> result/*.lgx (unsigned; sign with `lgx sign`)
```

The tests' fixtures are real answers read from a Testnet v0.4 node on 2026-12-06.

To see the top-up path on purpose, start Basecamp with allocator discovery turned off for the
network (an `rln_module` setting, see wire-binding.md):

```
RLN_ALLOCATOR_NETWORKS='{"format":"rln-allocator-networks","version":1,"networks":[{"reference":"testnet","bootstrap_peers":[]}]}'
```
