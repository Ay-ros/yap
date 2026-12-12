/* Rebuild yap.wasm from the C sources and embed it in yap_embed.js so
   index.html works from a double-click (file://) without fetching a file. */
const sources = [
  "util.c", "lex.yy.c", "y.tab.c", "symtab.c", "codegen.c",
  "encode.c", "machine.c", "json_out.c", "compile.c"
];
const { execFileSync } = require("child_process");
const fs = require("fs");

const clang = process.env.CLANG || "C:\\msys64\\ucrt64\\bin\\clang.exe";
const flex = process.env.FLEX || "C:\\msys64\\usr\\bin\\flex.exe";
const bison = process.env.BISON || "C:\\msys64\\usr\\bin\\bison.exe";
execFileSync(bison, ["--defines=y.tab.h", "-o", "y.tab.c", "yap.y"], { stdio: "inherit" });
execFileSync(flex, ["-o", "lex.yy.c", "yap.l"], { stdio: "inherit" });
execFileSync(clang, [
  "--target=wasm32-unknown-unknown",
  "-O2",
  "-DYAP_FREESTANDING",
  "-I",
  "wasm-inc",
  "-nostdlib",
  "-ffreestanding",
  "-Wl,--no-entry",
  "-Wl,--export-memory",
  "-Wl,--export=yap_compile",
  "-Wl,--export=yap_input",
  "-Wl,--export=yap_input_cap",
  "-Wl,-z,stack-size=1048576",
  "-Wl,--initial-memory=8388608",
  ...sources,
  "-o",
  "yap.wasm"
], { stdio: "inherit" });

const b64 = fs.readFileSync("yap.wasm").toString("base64");
const js = `(function () {
  "use strict";
  const B64 = ${JSON.stringify(b64)};
  function bytes() {
    const bin = atob(B64);
    const out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i += 1) out[i] = bin.charCodeAt(i);
    return out;
  }
  const ready = WebAssembly.instantiate(bytes()).then(function (result) {
    const ex = result.instance.exports;
    function compile(source) {
      const enc = new TextEncoder().encode(source);
      const cap = ex.yap_input_cap();
      if (enc.length + 1 > cap) {
        return { ok: false, error: { message: "program is too long for the compiler", line: 0, col: 0 } };
      }
      const ip = ex.yap_input();
      let view = new Uint8Array(ex.memory.buffer);
      view.set(enc, ip);
      view[ip + enc.length] = 0;
      const outPtr = ex.yap_compile();
      view = new Uint8Array(ex.memory.buffer);
      let end = outPtr;
      while (view[end]) end += 1;
      return JSON.parse(new TextDecoder().decode(view.subarray(outPtr, end)));
    }
    return { compile: compile };
  });
  let root;
  if (typeof globalThis !== "undefined") root = globalThis;
  else root = this;
  root.YapWasm = { ready: ready };
})();
`;
fs.writeFileSync("yap_embed.js", js);
console.log("wrote yap_embed.js (" + js.length + " bytes)");
