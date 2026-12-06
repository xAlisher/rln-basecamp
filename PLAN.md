# rln_ui plan

## Goal (v0.4.0)
"A very simple UI that shows status of RLN if automatic allocation worked, and address and amount
to top up if not." One screen, two rows (Messaging, Mix), read-only.

## Done on `v04-status`
- Reworked the 0.3-era scaffold for the Testnet v0.4 stack: `delivery_module` 0.4.0,
  `rln_module` 0.20.0 (module names and contracts changed since 0.3: `liblogos_rln_module` is
  now `rln_module`; the payer is the node's own, provisioning reports its step).
- Removed the scaffold's staged setup actions, the hardcoded fund target and fleet entry nodes,
  and the separate payer/balance reads: the provisioning step carries payer, amount and balance.
- Parser for every answer shape, unit-tested (`tests/run-unit.sh`).
- Typed async calls from the backend; the view only renders.
- Strictly read-only: never calls `createNode`/`start`. The first creator of the shared delivery
  node fixes its config for every app until restart (it broke Booth once), so with no node the app
  says so and polls until another app starts one.

## Open
- The Mix row shows "No membership" on today's nodes: nothing provisions the Mix registry yet
  (reported on logos-co/logos-delivery-module#193). The app shows what the node reports.
- When both rows wait for one payer, the app shows the sum of both `required` amounts. The node
  registers one registry at a time, so this is an upper bound; check it against a node that
  provisions both.
- Not yet in the catalog: test builds only until the flow is tried on a real install.
