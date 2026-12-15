.pragma library

// Where the node stands on its way to an RLN membership, for the stage track at the top of the page.
// A pure function over what the backend already publishes, so tests/stages_test.mjs runs it without
// Basecamp. Nothing here guesses (G8): a stage is reached only on the node's own answer, and anything
// this app can't read leaves the next stage on "Checking".
//
// The track (LogosStageLane, position = one index: stages before it are done, the one at it is busy,
// failed or, for the last one, reached):
//   0  Started            busy "Starting": the node answers and its RLN backend is still coming up
//                         (delivery_module rlnState "Initializing": "plugin installed, backend still
//                         coming up").
//   1  RLN membership     busy while the node gets one (allocator, registering, waiting for funds).
//   2  Membership active  at least one membership (Messaging or Mix) is active.
//
// In:  nodeState  backend node.state: noNode | running | stopped | unreachable ("" before the first read)
//      rlnState   backend node.rln.state: Ready | Initializing | Disabled | Failed ("" when not given)
//      messaging, mix   the rows' kind (RlnStatus.h): active | automatic | topup | refused | notStarted |
//                       checking | waiting | unknown ("" when not given)
// Out: {index, busy, failed, phase}. phase names the headline the view shows:
//      checking | notStarted | stopped | starting | rlnOff | rlnFailed | needsFunds | registering |
//      noMembership | active

function result(index, busy, failed, phase) {
    return { index: index, busy: busy, failed: failed, phase: phase };
}

function derive(nodeState, rlnState, messaging, mix) {
    const node = nodeState || "";
    const rln = rlnState || "";
    const m = messaging || "";
    const x = mix || "";

    // No node in this Basecamp, or one that was created and isn't running: nothing is reached.
    if (node === "noNode")
        return result(-1, false, false, "notStarted");
    if (node === "stopped")
        return result(-1, false, false, "stopped");
    // The module didn't answer, or nothing was read yet: not a verdict on the node.
    if (node !== "running")
        return result(0, true, false, "checking");

    if (rln === "Initializing")
        return result(0, true, false, "starting");
    if (rln === "Failed")
        return result(1, false, true, "rlnFailed");
    // The node runs, but its preset carries no RLN: it never gets a membership.
    if (rln === "Disabled")
        return result(1, true, false, "rlnOff");
    if (rln !== "Ready")
        return result(1, true, false, "checking");

    if (m === "active" || x === "active")
        return result(2, false, false, "active");
    if (m === "topup" || x === "topup")
        return result(1, true, false, "needsFunds");
    if (m === "automatic" || x === "automatic")
        return result(1, true, false, "registering");
    // Both rows settled without a membership: refused, none and not getting one, or Mix waiting on a
    // Messaging row that is one of those.
    const settled = ["refused", "notStarted", "waiting"];
    if (settled.indexOf(m) >= 0 && settled.indexOf(x) >= 0 && (m !== "waiting" || x !== "waiting"))
        return result(1, false, true, "noMembership");
    return result(1, true, false, "checking");
}
