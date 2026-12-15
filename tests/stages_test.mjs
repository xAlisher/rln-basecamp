// Stage track derivation (src/qml/Stages.js), run with node: the file is a QML JS library, plain
// ECMAScript apart from its `.pragma library` line.
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";

const here = dirname(fileURLToPath(import.meta.url));
const src = readFileSync(join(here, "..", "src", "qml", "Stages.js"), "utf8").replace(/^\.pragma library\s*$/m, "");
const { derive } = new Function(src + "\nreturn { derive };")();

let failed = 0;
function check(name, got, want) {
    const g = JSON.stringify(got), w = JSON.stringify(want);
    if (g !== w) {
        failed++;
        console.log(`FAIL ${name}\n  got  ${g}\n  want ${w}`);
    }
}
const r = (index, busy, failed, phase) => ({ index, busy, failed, phase });

// Nothing read yet, or the module didn't answer: Checking, nothing reached.
check("first read", derive("", "", "", ""), r(0, true, false, "checking"));
check("unreachable", derive("unreachable", "", "unknown", "unknown"), r(0, true, false, "checking"));
// No node / created but not running: nothing reached, whatever RLN said before.
check("no node", derive("noNode", "Disabled", "notStarted", "notStarted"), r(-1, false, false, "notStarted"));
check("stopped", derive("stopped", "Ready", "active", "active"), r(-1, false, false, "stopped"));
// Running, RLN backend still coming up: Starting.
check("starting", derive("running", "Initializing", "notStarted", "notStarted"), r(0, true, false, "starting"));
// Running, no rlnState state, or one this app doesn't know: the RLN stage says Checking.
check("rln not given", derive("running", "", "", ""), r(1, true, false, "checking"));
check("rln unknown word", derive("running", "Warming", "", ""), r(1, true, false, "checking"));
check("rln failed", derive("running", "Failed", "refused", "refused"), r(1, false, true, "rlnFailed"));
check("rln off", derive("running", "Disabled", "notStarted", "notStarted"), r(1, true, false, "rlnOff"));
// Ready: memberships decide.
check("messaging active", derive("running", "Ready", "active", "waiting"), r(2, false, false, "active"));
check("mix active only", derive("running", "Ready", "automatic", "active"), r(2, false, false, "active"));
check("needs funds", derive("running", "Ready", "topup", "waiting"), r(1, true, false, "needsFunds"));
check("funds beat automatic", derive("running", "Ready", "automatic", "topup"), r(1, true, false, "needsFunds"));
check("registering", derive("running", "Ready", "automatic", "waiting"), r(1, true, false, "registering"));
check("registering, mix checking", derive("running", "Ready", "automatic", "checking"), r(1, true, false, "registering"));
check("refused", derive("running", "Ready", "refused", "waiting"), r(1, false, true, "noMembership"));
check("none, not getting one", derive("running", "Ready", "notStarted", "notStarted"), r(1, false, true, "noMembership"));
check("refused + unknown", derive("running", "Ready", "refused", "unknown"), r(1, true, false, "checking"));
check("both checking", derive("running", "Ready", "checking", "checking"), r(1, true, false, "checking"));
check("both waiting", derive("running", "Ready", "waiting", "waiting"), r(1, true, false, "checking"));
check("rows not given", derive("running", "Ready", "", ""), r(1, true, false, "checking"));

if (failed) {
    console.log(`stages: ${failed} failed`);
    process.exit(1);
}
console.log("stages: all passed");
