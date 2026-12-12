(function () {
  "use strict";

  const source = document.getElementById("source");
  const backdrop = document.getElementById("backdrop");
  const gutter = document.getElementById("gutter");
  const example = document.getElementById("example");
  const runBox = document.getElementById("run");
  const status = document.getElementById("status");
  const flowView = document.getElementById("flow-view");
  const asm = document.getElementById("asm");
  const hexBody = document.getElementById("hex-body");
  const inspect = document.getElementById("inspect");
  const tokenTape = document.getElementById("token-tape");
  const tokenLine = document.getElementById("token-line");
  const symBody = document.getElementById("sym-body");
  const match = document.getElementById("match");
  const memWrap = document.getElementById("mem-wrap");
  const memBody = document.getElementById("mem-body");
  const story = document.getElementById("story");

  const BOOK = ["6401000F", "64020003", "64030004", "64040002", "0022282D", "00A3309C", "00C4382F", "00E2409E", "0024509C", "010A482D"];

  const EXAMPLES = [
    {
      id: "bussin",
      name: "Bussin",
      source:
        "lockin\n" +
        "// a = 15, b = 3, c = 4, d = 2\n" +
        "aura a fr 15 periodt\n" +
        "aura b fr 3 periodt\n" +
        "aura c fr 4 periodt\n" +
        "aura d fr 2 periodt\n" +
        "\n" +
        "aura sum fr a + b periodt\n" +
        "aura product fr sum * c periodt\n" +
        "aura difference fr product - d periodt\n" +
        "aura quotient fr difference / b periodt\n" +
        "aura result fr quotient + a * d periodt\n" +
        "yap result periodt\n" +
        "yap \"bussin\" periodt\n" +
        "peacout\n"
    },
    {
      id: "npc",
      name: "NPC",
      source:
        "lockin\n" +
        "npc initial fr 'A' periodt\n" +
        "npc next fr 'A' + 1 periodt\n" +
        "aura code fr initial periodt\n" +
        "yap initial periodt\n" +
        "yap next periodt\n" +
        "yap code periodt\n" +
        "peacout\n"
    }
  ];

  let result = null;
  let hotLine = 0;
  let selected = -1;
  let timer = 0;
  let compileSource = null;

  EXAMPLES.forEach((ex) => {
    const opt = document.createElement("option");
    opt.value = ex.id;
    opt.textContent = ex.name;
    example.appendChild(opt);
  });

  example.value = EXAMPLES[0].id;
  source.value = EXAMPLES[0].source;
  paintEditor();

  function esc(text) {
    return text
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;");
  }

  function highlightLine(line) {
    const re = /\/\/.*$|"(?:[^"]*)"|'(?:\\.|[^'\n])+'|[A-Za-z_][A-Za-z0-9_]*|\d+|==|!=|<=|>=|./g;
    let html = "";
    let m;
    while ((m = re.exec(line))) {
      const lex = m[0];
      const safe = esc(lex);
      if (lex.startsWith("//")) html += '<span class="cmt">' + safe + "</span>";
      else if (lex.startsWith('"')) html += '<span class="str">' + safe + "</span>";
      else if (lex.startsWith("'")) html += '<span class="str">' + safe + "</span>";
      else if (/^[A-Za-z_]/.test(lex)) {
        if (/^(aura|npc|fr|yap|periodt|lockin|peacout)$/.test(lex)) html += '<span class="kw">' + safe + "</span>";
        else html += safe;
      } else if (/^\d/.test(lex)) html += '<span class="num">' + safe + "</span>";
      else if ("+-*/=<>!".includes(lex) || lex.length === 2) html += '<span class="op">' + safe + "</span>";
      else html += safe;
    }
    return html || " ";
  }

  function paintEditor() {
    const lines = source.value.split("\n");
    gutter.innerHTML = lines.map((_, i) => {
      const n = i + 1;
      const bad = result && !result.ok && result.error.line === n;
      let badClass = "";
      if (bad) badClass = "is-bad";
      return '<span class="' + badClass + '" data-line="' + n + '">' + n + "</span>";
    }).join("");
    backdrop.innerHTML = lines.map((line, i) => {
      const n = i + 1;
      let hotClass = "";
      let badClass = "";
      if (hotLine === n) hotClass = "is-hot";
      if (result && !result.ok && result.error.line === n) badClass = "is-bad";
      const cls = [
        "ln",
        hotClass,
        badClass
      ].filter(Boolean).join(" ");
      return '<span class="' + cls + '" data-line="' + n + '">' + highlightLine(line) + "</span>";
    }).join("");
  }

  function syncScroll() {
    backdrop.scrollTop = source.scrollTop;
    backdrop.scrollLeft = source.scrollLeft;
    gutter.scrollTop = source.scrollTop;
  }

  function node(tag, className, text) {
    const el = document.createElement(tag);
    if (className) el.className = className;
    if (text != null) el.textContent = text;
    return el;
  }

  function arrow() {
    return node("div", "varr");
  }

  function stmtBox(stmt, title, sub, kind) {
    const box = node("div", "node " + kind);
    box.dataset.line = String(stmt.line);
    box.append(node("div", "node-title", title), node("div", "node-sub", sub));
    return box;
  }

  function renderStmt(stmt) {
    let kindClass = "is-aura";
    if (stmt.kind === "yap") kindClass = "is-yap";
    else if (stmt.kind === "npc") kindClass = "is-npc";
    return stmtBox(stmt, stmt.title, stmt.plain, kindClass);
  }

  function appendStmts(parent, stmts) {
    if (!stmts) return;
    stmts.forEach((stmt, i) => {
      if (i || parent.childNodes.length) parent.append(arrow());
      const drawn = renderStmt(stmt);
      drawn.style.setProperty("--d", Math.min(i, 12) * 42 + "ms");
      parent.append(drawn);
    });
  }

  function renderFlow(ast) {
    flowView.replaceChildren();
    const col = node("div", "flow");
    col.append(node("div", "term", "start"));
    col.append(arrow());
    if (ast.length) {
      const seq = node("div", "flow");
      appendStmts(seq, ast);
      col.append(seq);
      col.append(arrow());
    }
    col.append(node("div", "term", "exit"));
    flowView.append(col);
  }

  function tokenLabel(tok) {
    if (tok.kind === "string") return '"' + tok.value + '"';
    if (tok.kind === "eof") return "eof";
    return tok.lexeme;
  }

  function tokenCourse(tok) {
    if (tok.kind === "keyword") return "[kw," + tok.lexeme + "]";
    if (tok.kind === "id") return "[id," + tok.lexeme + "]";
    if (tok.kind === "int") return "[int," + tok.value + "]";
    if (tok.kind === "npc") return "[npc," + tok.lexeme + "]";
    if (tok.kind === "string") return "[str,\"" + tok.value + "\"]";
    if (tok.kind === "eof") return "[eof]";
    return "[" + tok.lexeme + "]";
  }

  function renderTokens(tokens, symbols) {
    tokenTape.replaceChildren();
    tokens.forEach((tok, index) => {
      const chip = node("button", "tok tok-" + tok.kind, tokenLabel(tok));
      chip.style.setProperty("--d", Math.min(index, 10) * 18 + "ms");
      chip.type = "button";
      chip.dataset.line = String(tok.line);
      tokenTape.append(chip);
    });
    tokenLine.textContent = tokens.map(tokenCourse).join(" ");
    symBody.replaceChildren();
    if (!symbols.length) {
      const tr = document.createElement("tr");
      const td = document.createElement("td");
      td.colSpan = 4;
      td.textContent = "No names yet.";
      tr.append(td);
      symBody.append(tr);
      return;
    }
    symbols.forEach((sym) => {
      const tr = document.createElement("tr");
      [String(sym.index), sym.name, sym.type || "aura", "R" + sym.reg].forEach((text) => {
        tr.append(node("td", null, text));
      });
      symBody.append(tr);
    });
  }

  function renderHex(rows) {
    hexBody.replaceChildren();
    let lastLine = null;
    rows.forEach((row, index) => {
      const tr = document.createElement("tr");
      if (row.line) tr.dataset.line = String(row.line);
      else tr.dataset.line = "";
      tr.dataset.index = String(index);
      if (row.sysop) tr.classList.add("is-sys");
      if (row.delay) tr.classList.add("is-delay");
      if (index === selected) tr.classList.add("is-on");
      if (row.line && row.line === hotLine) tr.classList.add("is-hot");

      const pc = node("td", "pc", "0x" + (row.pc).toString(16).toUpperCase().padStart(4, "0"));
      const yap = node("td", "yap");
      if (row.line !== lastLine) {
        if (row.source) yap.textContent = row.source;
        else if (row.sysop) yap.textContent = "exit";
        else yap.textContent = "";
        lastLine = row.line;
      }
      const mips = node("td", null, row.asm);
      if (row.comment) mips.append(node("span", "cmt", row.comment));
      const bits = node("td", "bits", row.binary);
      const word = node("td", "word", "0x" + row.hex);
      tr.style.setProperty("--d", Math.min(index, 14) * 28 + "ms");
      tr.append(pc, yap, mips, bits, word);
      hexBody.append(tr);
    });

    const same = BOOK.every((hex, i) => rows[i] && rows[i].hex === hex);
    match.hidden = !same;
  }

  function renderInspect(row) {
    if (!row) {
      inspect.hidden = true;
      inspect.replaceChildren();
      return;
    }
    inspect.hidden = false;
    inspect.replaceChildren();
    const title = node("p", null, row.asm + "  ·  " + row.form + "  ·  0x" + row.hex);
    const fields = node("div", "fields");
    row.fields.forEach((field) => {
      const card = node("div");
      const name = node("b", null, field.name);
      const bits = node("code", null, field.bits);
      const hint = node("span", null, field.hint);
      card.append(name, bits, hint);
      fields.append(card);
    });
    const note = node("p", "fine");
    if (row.form === "sysop") note.textContent = "SYSCALL puts the operation number in shamt and funct 001100. 5 prints. This word is 0x0000014C.";
    else note.textContent = "Spaces split the fields. The CPU sees the 32 bits in a row. Hex is those bits, four at a time.";
    inspect.append(title, fields, note);
  }

  function renderMemory(memory) {
    memBody.replaceChildren();
    if (!memory || !memory.length) {
      memWrap.hidden = true;
      return;
    }
    memWrap.hidden = false;
    memory.forEach((row) => {
      const tr = document.createElement("tr");
      const addr = "0x" + row.addr.toString(16).toUpperCase().padStart(4, "0");
      tr.append(node("td", null, addr), node("td", "bits", row.hex), node("td", null, row.label));
      memBody.append(tr);
    });
  }

  function renderRun() {
    runBox.replaceChildren();
    runBox.append(node("h3", null, "Ran the hex locally"));
    if (!result) return;
    if (result.ok) {
      runBox.append(node("p", "empty", result.rows.length + " instructions compiled and executed in this browser."));
      if (result.run.output.length) {
        runBox.append(node("pre", "out", result.run.output.join("\n")));
      }
    }
    if (!result.ok) {
      let where = "";
      if (result.error.line) where = "line " + result.error.line + ": ";
      runBox.append(node("p", "err", where + result.error.message));
      return;
    }
    if (result.runError) {
      let where = "";
      if (result.runError.line) where = "line " + result.runError.line + ": ";
      runBox.append(node("p", "err", where + result.runError.message));
    }
    if (result.run.env.length) {
      const row = node("div", "auras");
      result.run.env.forEach((item, index) => {
        const chip = node("span", null, item.name + " = " + item.value);
        chip.style.setProperty("--d", index * 40 + "ms");
        row.append(chip);
      });
      runBox.append(row);
    }
  }

  function show(next) {
    const storyTop = story.scrollTop;
    const sourceTop = source.scrollTop;
    result = next;
    paintEditor();
    renderRun();
    if (next.ok && selected >= next.rows.length) selected = -1;
    if (!next.ok) {
      status.textContent = "line " + next.error.line + ", column " + next.error.col + " — " + next.error.message;
      flowView.replaceChildren(node("p", "fine", "Fix the source and the flow chart comes back."));
      asm.textContent = "";
      hexBody.replaceChildren();
      tokenTape.replaceChildren();
      tokenLine.textContent = "";
      symBody.replaceChildren();
      match.hidden = true;
      memWrap.hidden = true;
      memBody.replaceChildren();
      renderInspect(null);
      source.scrollTop = sourceTop;
      syncScroll();
      story.scrollTop = storyTop;
      return;
    }
    status.textContent = "";
    renderFlow(next.ast);
    asm.textContent = next.assembly;
    renderHex(next.rows);
    renderMemory(next.memory);
    renderTokens(next.tokens, next.symbols);
    if (selected >= 0) renderInspect(next.rows[selected]);
    else renderInspect(null);
    source.scrollTop = sourceTop;
    syncScroll();
    story.scrollTop = storyTop;
    applyHot();
  }

  function applyHot() {
    document.querySelectorAll(".is-hot").forEach((el) => el.classList.remove("is-hot"));
    if (!hotLine) return;
    document.querySelectorAll('[data-line="' + hotLine + '"]').forEach((el) => el.classList.add("is-hot"));
  }

  function compileNow() {
    if (!compileSource) return;
    try {
      show(compileSource(source.value));
    } catch (err) {
      show({ ok: false, error: { message: err.message, line: 0, col: 0 } });
    }
  }

  function schedule() {
    paintEditor();
    clearTimeout(timer);
    timer = setTimeout(compileNow, 140);
  }

  source.addEventListener("input", schedule);
  source.addEventListener("scroll", syncScroll);
  source.addEventListener("keydown", (event) => {
    if (event.key === "Tab") {
      event.preventDefault();
      const start = source.selectionStart;
      const end = source.selectionEnd;
      source.value = source.value.slice(0, start) + "  " + source.value.slice(end);
      source.selectionStart = source.selectionEnd = start + 2;
      schedule();
    }
    if (event.key === "Enter" && (event.ctrlKey || event.metaKey)) {
      event.preventDefault();
      compileNow();
      document.getElementById("hex").scrollIntoView({ behavior: "smooth", block: "start" });
    }
  });

  example.addEventListener("change", () => {
    const found = EXAMPLES.find((ex) => ex.id === example.value);
    if (!found) return;
    source.value = found.source;
    selected = -1;
    hotLine = 0;
    compileNow();
  });

  document.getElementById("translate").addEventListener("click", () => {
    compileNow();
    document.getElementById("hex").scrollIntoView({ behavior: "smooth", block: "start" });
  });

  const jumpNames = ["flow", "mips", "hex", "tokens"];
  let jumping = false;

  function markJump(force) {
    const overflow = story.scrollHeight - story.clientHeight > 4;
    const atBottom = overflow && story.scrollTop + story.clientHeight >= story.scrollHeight - 8;
    const navBottom = document.getElementById("jumps").getBoundingClientRect().bottom;
    let navLine = 120;
    if (navBottom > 0 && navBottom < 220) navLine = Math.max(120, navBottom + 48);
    let current = force || jumpNames[0];
    if (!force) {
      if (atBottom) current = jumpNames[jumpNames.length - 1];
      else {
        jumpNames.forEach((name) => {
          const el = document.getElementById(name);
          if (el && el.getBoundingClientRect().top < navLine) current = name;
        });
      }
    }
    document.querySelectorAll("#jumps button").forEach((button) => {
      button.classList.toggle("is-on", button.dataset.target === current);
    });
  }

  document.getElementById("jumps").addEventListener("click", (event) => {
    const button = event.target.closest("button");
    if (!button) return;
    jumping = true;
    markJump(button.dataset.target);
    document.getElementById(button.dataset.target).scrollIntoView({ behavior: "smooth", block: "start" });
    const finish = () => {
      if (!jumping) return;
      jumping = false;
      markJump();
    };
    story.addEventListener("scrollend", finish, { once: true });
    setTimeout(finish, 800);
  });

  story.addEventListener("scroll", () => {
    if (!jumping) markJump();
  });
  window.addEventListener("scroll", () => {
    if (!jumping) markJump();
  }, { passive: true });
  markJump();

  document.body.addEventListener("click", (event) => {
    const row = event.target.closest("#hex-body tr");
    if (row) {
      selected = Number(row.dataset.index);
      document.querySelectorAll("#hex-body tr").forEach((tr) => tr.classList.remove("is-on"));
      row.classList.add("is-on");
      if (result && result.ok) renderInspect(result.rows[selected]);
      else renderInspect(null);
      return;
    }
    const lineEl = event.target.closest("[data-line]");
    if (!lineEl || !lineEl.dataset.line) return;
    const line = Number(lineEl.dataset.line);
    if (!line) return;
    hotLine = line;
    applyHot();
    const lines = source.value.split("\n");
    let start = 0;
    for (let i = 0; i < line - 1 && i < lines.length; i += 1) start += lines[i].length + 1;
    source.focus();
    let lineLen = 0;
    if (lines[line - 1]) lineLen = lines[line - 1].length;
    source.setSelectionRange(start, start + lineLen);
  });

  document.body.addEventListener("mouseover", (event) => {
    const lineEl = event.target.closest("[data-line]");
    if (lineEl && lineEl.dataset.line) hotLine = Number(lineEl.dataset.line);
    else hotLine = 0;
    applyHot();
  });

  function copyText(text) {
    function fallback() {
      const area = document.createElement("textarea");
      area.value = text;
      document.body.appendChild(area);
      area.select();
      document.execCommand("copy");
      area.remove();
    }
    if (navigator.clipboard && navigator.clipboard.writeText) {
      navigator.clipboard.writeText(text).catch(fallback);
    } else fallback();
  }

  document.getElementById("copy-asm").addEventListener("click", () => {
    if (result && result.ok) copyText(result.assembly);
  });
  document.getElementById("copy-hex").addEventListener("click", () => {
    if (result && result.ok) copyText(result.rows.map((row) => row.hex).join("\n"));
  });
  document.getElementById("copy-writeup").addEventListener("click", () => {
    if (result && result.ok) copyText(result.writeup);
  });

  status.textContent = "Starting the C compiler…";
  YapWasm.ready.then(function (api) {
    compileSource = api.compile;
    status.textContent = "";
    compileNow();
  }).catch(function (err) {
    status.textContent = "The C compiler did not start: " + err.message;
  });
})();
