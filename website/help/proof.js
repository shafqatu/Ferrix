// SPDX-License-Identifier: GPL-3.0-or-later
// The proof that both sides know the code: proof.wasm is the desktop's own
// (src/friend/go/proof, made by build.sh), so nothing of it is written again here.
// wasm_exec.js is Go's (The Go Authors, BSD-3-Clause); its licence, and those of
// what proof.wasm is linked with, are in LICENSE-go.txt.
import "./wasm_exec.js";

/** Starts proof.wasm from its bytes: {prove(code), app}. */
export async function startProof(bytes) {
  const go = new globalThis.Go();
  const { instance } = await WebAssembly.instantiate(bytes, go.importObject);
  go.run(instance);   // (runs until the page goes)
  const { ferrixProof: prove, ferrixProofApp: app } = globalThis;
  if (typeof prove !== "function" || typeof app !== "string") throw new Error("the proof didn't start");
  return { prove, app };
}

/** The same, from the file beside this one; once, and again after it failed. */
let loading = null;
export function loadProof() {
  loading ??= (async () => {
    const answer = await fetch(new URL("proof.wasm", import.meta.url), { credentials: "omit" });
    if (!answer.ok) throw new Error("proof.wasm: " + answer.status);
    return startProof(await answer.arrayBuffer());
  })().catch((e) => { loading = null; throw e; });
  return loading;
}
