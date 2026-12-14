/* Builds the compiler the page runs. index.html loads yap_embed.js.
   main.js waits on YapWasm.ready. clang writes yap.wasm, then we
   paste those bytes into the js file so file:// still works. */
const sources = [
  /* Same C files as yap.exe, minus main.c. The page starts at
     yap_compile in compile.c. lex.yy.c comes from yap.l,
     y.tab.c comes from yap.y. The two commands below write them. */
  "util.c", "lex.yy.c", "y.tab.c", "symtab.c", "codegen.c",
  "encode.c", "machine.c", "json_out.c", "compile.c"
];
const { execFileSync } = require("child_process");
const fs = require("fs");
const path = require("path");

function flexWindowsDir() {
  const roots = [];
  if (process.env.FLEX_WINDOWS) roots.push(process.env.FLEX_WINDOWS);
  roots.push("C:\\Flex Windows");
  for (const root of roots) {
    if (fs.existsSync(path.join(root, "win_bison.exe"))) return root;
  }
  const pathDirs = (process.env.PATH || "").split(";");
  for (const dir of pathDirs) {
    if (dir && fs.existsSync(path.join(dir, "win_bison.exe"))) return dir;
  }
  return "C:\\Flex Windows";
}

const flexRoot = flexWindowsDir();
const clang = process.env.CLANG || "C:\\msys64\\ucrt64\\bin\\clang.exe";
const flex = process.env.FLEX || path.join(flexRoot, "win_flex.exe");
const bison = process.env.BISON || path.join(flexRoot, "win_bison.exe");
execFileSync(bison, ["--defines=y.tab.h", "-o", "y.tab.c", "yap.y"], { stdio: "inherit" });
execFileSync(flex, ["-o", "lex.yy.c", "yap.l"], { stdio: "inherit" });
execFileSync(clang, [
  /* A wasm module, not another yap.exe. */
  "--target=wasm32-unknown-unknown",
  "-O2",
  /* Turns on the little stand-ins and the EXPORT() macro in yap.h,
     so the three functions in compile.c are visible to the page. */
  "-DYAP_FREESTANDING",
  /* lex.yy.c asks for stdio.h and string.h. Those are the short
     headers in wasm-inc/, not the real C library. */
  "-I",
  "wasm-inc",
  "-nostdlib",
  "-ffreestanding",
  /* No main. main.js calls yap_compile itself. */
  "-Wl,--no-entry",
  /* yap_embed.js has to read and write this memory. */
  "-Wl,--export-memory",
  /* Same three names as the bottom of compile.c. */
  "-Wl,--export=yap_compile",
  "-Wl,--export=yap_input",
  "-Wl,--export=yap_input_cap",
  /* Flex needs a real stack, and the source text needs room. */
  "-Wl,-z,stack-size=1048576",
  "-Wl,--initial-memory=8388608",
  ...sources,
  "-o",
  "yap.wasm"
], { stdio: "inherit" });

/* This string is yap_embed.js. Don't edit that file by hand.
   Change the words here and run node build_wasm.js again. */
const b64 = fs.readFileSync("yap.wasm").toString("base64");
const js = `(function () {
  "use strict";
  /* The compiler, stored as text. bytes() turns it back into a wasm file. */
  const B64 = ${JSON.stringify(b64)};
  function bytes() {
    const bin = atob(B64);
    const out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i += 1) out[i] = bin.charCodeAt(i);
    return out;
  }
  /* main.js waits on this before it compiles the text box. */
  const ready = WebAssembly.instantiate(bytes()).then(function (result) {
    /* Same names as the --export lines above and the bottom of compile.c. */
    const ex = result.instance.exports;
    function compile(source) {
      /* JS string in, C string out. compile.c reads input_buf as C text. */
      const enc = new TextEncoder().encode(source);
      const cap = ex.yap_input_cap();
      if (enc.length + 1 > cap) {
        return { ok: false, error: { message: "program is too long for the compiler", line: 0, col: 0 } };
      }
      /* yap_input() in compile.c is where input_buf lives. Copy the
         text there and add the 0 that ends a C string. */
      const ip = ex.yap_input();
      let view = new Uint8Array(ex.memory.buffer);
      view.set(enc, ip);
      view[ip + enc.length] = 0;
      /* compile.c runs the whole pipeline and hands back json_buf. */
      const outPtr = ex.yap_compile();
      /* Memory can move during the compile, so grab a new view first. */
      view = new Uint8Array(ex.memory.buffer);
      let end = outPtr;
      while (view[end]) end += 1;
      /* json_out.c wrote this. main.js is what draws it. */
      return JSON.parse(new TextDecoder().decode(view.subarray(outPtr, end)));
    }
    return { compile: compile };
  });
  /* index.html loads this file, then main.js. It waits on YapWasm.ready. */
  let root;
  if (typeof globalThis !== "undefined") root = globalThis;
  else root = this;
  root.YapWasm = { ready: ready };
})();
`;
fs.writeFileSync("yap_embed.js", js);
console.log("wrote yap_embed.js (" + js.length + " bytes)");
