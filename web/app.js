const SAMPLES = {
  arithmetic: `#include <stdio.h>

// Arithmetic & Three-Address Code Demo
int main() {
    int b = 4;
    int c = 5;
    int d = 6;
    int a = 0;
    a = b + c * d;
    printf("Result a = %d\\n", a);
    return 0;
}`,
  loops: `#include <stdio.h>

int main() {
    int sum = 0;
    for (int i = 1; i <= 5; i++) {
        sum += i;
    }
    if (sum > 10) {
        printf("Sum is %d (greater than 10)\\n", sum);
    } else {
        printf("Sum is %d\\n", sum);
    }
    return 0;
}`,
  functions: `#include <stdio.h>

int factorial(int n) {
    if (n <= 1) {
        return 1;
    }
    return n * factorial(n - 1);
}

int main() {
    int f = factorial(5);
    printf("5! = %d\\n", f);
    return 0;
}`,
  errors: `#include <stdio.h>

int main() {
    int x = 10
    int x = 20;
    y = x + 5;
    printf("Unfinished);
    return 0;
`
};

const KEYWORDS = new Set([
  "auto", "break", "case", "char", "const", "continue", "default", "do",
  "double", "else", "enum", "extern", "float", "for", "goto", "if",
  "inline", "int", "long", "register", "restrict", "return", "short",
  "signed", "sizeof", "static", "struct", "switch", "typedef", "union",
  "unsigned", "void", "volatile", "while", "_Bool", "_Complex", "_Imaginary"
]);

const editor = document.getElementById("code-editor");
const highlightCode = document.getElementById("highlight-code");
const highlightLayer = document.getElementById("highlight-layer");
const lineNumbersEl = document.getElementById("line-numbers");
const cursorPosEl = document.getElementById("cursor-pos");
const bracketStatusEl = document.getElementById("bracket-status");
const sampleSelect = document.getElementById("sample-select");
const backendStatus = document.getElementById("backend-status");

let lastReport = null;

function escapeHtml(s) {
  return s
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;");
}

function findMatchingBracketAt(text, pos) {
  const openToClose = { "(": ")", "{": "}", "[": "]" };
  const closeToOpen = { ")": "(", "}": "{", "]": "[" };
  const ch = text[pos];
  if (!openToClose[ch] && !closeToOpen[ch]) return null;

  if (openToClose[ch]) {
    const target = openToClose[ch];
    let depth = 0;
    for (let i = pos; i < text.length; i++) {
      if (text[i] === ch) depth++;
      else if (text[i] === target) {
        depth--;
        if (depth === 0) return { a: pos, b: i, matched: true };
      }
    }
    return { a: pos, b: -1, matched: false };
  } else {
    const target = closeToOpen[ch];
    let depth = 0;
    for (let i = pos; i >= 0; i--) {
      if (text[i] === ch) depth++;
      else if (text[i] === target) {
        depth--;
        if (depth === 0) return { a: i, b: pos, matched: true };
      }
    }
    return { a: pos, b: -1, matched: false };
  }
}

function highlightC(text) {
  const errLines = new Set();
  if (lastReport && lastReport.diagnostics) {
    for (const d of lastReport.diagnostics) {
      if (d.severity === "error" && d.line > 0) errLines.add(d.line);
    }
  }

  const sel = editor.selectionStart || 0;
  let brk = findMatchingBracketAt(text, sel);
  if (!brk && sel > 0) brk = findMatchingBracketAt(text, sel - 1);

  const lines = text.split("\n");
  let charOffset = 0;
  const htmlLines = [];

  for (let ln = 0; ln < lines.length; ln++) {
    const lineText = lines[ln];
    let i = 0;
    let out = "";

    while (i < lineText.length) {
      const absIdx = charOffset + i;
      const c = lineText[i];

      if (c === "#" && i === lineText.search(/\S/)) {
        out += `<span class="tk-pre">${escapeHtml(lineText.slice(i))}</span>`;
        i = lineText.length;
        break;
      }

      if (c === "/" && lineText[i + 1] === "/") {
        out += `<span class="tk-cmt">${escapeHtml(lineText.slice(i))}</span>`;
        i = lineText.length;
        break;
      }

      if (c === "/" && lineText[i + 1] === "*") {
        const end = lineText.indexOf("*/", i + 2);
        const slice = end >= 0 ? lineText.slice(i, end + 2) : lineText.slice(i);
        out += `<span class="tk-cmt">${escapeHtml(slice)}</span>`;
        i += slice.length;
        continue;
      }

      if (c === '"') {
        let j = i + 1;
        while (j < lineText.length) {
          if (lineText[j] === "\\" && j + 1 < lineText.length) {
            j += 2;
            continue;
          }
          if (lineText[j] === '"') {
            j++;
            break;
          }
          j++;
        }
        out += `<span class="tk-str">${escapeHtml(lineText.slice(i, j))}</span>`;
        i = j;
        continue;
      }

      if (c === "'") {
        let j = i + 1;
        while (j < lineText.length) {
          if (lineText[j] === "\\" && j + 1 < lineText.length) {
            j += 2;
            continue;
          }
          if (lineText[j] === "'") {
            j++;
            break;
          }
          j++;
        }
        out += `<span class="tk-chr">${escapeHtml(lineText.slice(i, j))}</span>`;
        i = j;
        continue;
      }

      if (/[0-9]/.test(c)) {
        const m = lineText.slice(i).match(/^\d+(\.\d+)?/);
        out += `<span class="tk-num">${escapeHtml(m[0])}</span>`;
        i += m[0].length;
        continue;
      }

      if (/[A-Za-z_]/.test(c)) {
        const m = lineText.slice(i).match(/^[A-Za-z_]\w*/);
        const cls = KEYWORDS.has(m[0]) ? "tk-kw" : "tk-id";
        out += `<span class="${cls}">${escapeHtml(m[0])}</span>`;
        i += m[0].length;
        continue;
      }

      if ("+-*/%=<>!&|^~".includes(c)) {
        out += `<span class="tk-op">${escapeHtml(c)}</span>`;
        i++;
        continue;
      }

      if ("(){}[]".includes(c)) {
        let extra = "";
        if (brk && (absIdx === brk.a || absIdx === brk.b)) {
          extra = brk.matched ? " brk-match" : " brk-unmatched";
        }
        out += `<span class="tk-sym${extra}">${escapeHtml(c)}</span>`;
        i++;
        continue;
      }

      out += escapeHtml(c);
      i++;
    }

    charOffset += lineText.length + 1;
    if (errLines.has(ln + 1)) {
      htmlLines.push(`<span class="err-line-bg">${out || " "}</span>`);
    } else {
      htmlLines.push(out);
    }
  }

  return htmlLines.join("\n");
}

function renderEditorChrome() {
  const text = editor.value;
  highlightCode.innerHTML = highlightC(text) + "\n";

  const lines = text.split("\n");
  const errMap = new Map();
  if (lastReport && lastReport.diagnostics) {
    for (const d of lastReport.diagnostics) {
      if (d.severity === "error" && !errMap.has(d.line)) {
        errMap.set(d.line, d.message);
      }
    }
  }

  lineNumbersEl.innerHTML = lines
    .map((_, idx) => {
      const ln = idx + 1;
      const errMsg = errMap.get(ln);
      if (errMsg) {
        return `<div class="ln-row err-line" title="${escapeHtml(errMsg)}"><span class="err-dot"></span><span>${ln}</span></div>`;
      }
      return `<div class="ln-row"><span>${ln}</span></div>`;
    })
    .join("");

  const pos = editor.selectionStart || 0;
  const before = text.slice(0, pos).split("\n");
  cursorPosEl.textContent = `Ln ${before.length}, Col ${before[before.length - 1].length + 1}`;
}

function syncScroll() {
  highlightLayer.scrollTop = editor.scrollTop;
  highlightLayer.scrollLeft = editor.scrollLeft;
  lineNumbersEl.scrollTop = editor.scrollTop;
}

editor.addEventListener("input", renderEditorChrome);
editor.addEventListener("click", renderEditorChrome);
editor.addEventListener("keyup", renderEditorChrome);
editor.addEventListener("scroll", syncScroll);

function typeBadgeColor(type) {
  if (type.includes("Keyword")) return "var(--hl-keyword)";
  if (type.includes("String")) return "var(--hl-string)";
  if (type.includes("Char")) return "var(--hl-char)";
  if (type.includes("Constant")) return "var(--hl-number)";
  if (type.includes("Comment")) return "var(--hl-comment)";
  if (type.includes("Operator")) return "var(--hl-operator)";
  if (type.includes("Identifier")) return "var(--hl-ident)";
  if (type.includes("Preprocessor")) return "var(--hl-preproc)";
  return "#cbd5e1";
}

function renderSummary(s) {
  const cards = [
    ["Total Tokens", s.totalTokens, "#38bdf8"],
    ["Keywords", s.keywords, "#c084fc"],
    ["Identifiers", s.identifiers, "#22d3ee"],
    ["Operators", s.operators, "#f472b6"],
    ["Constants", s.constants, "#facc15"],
    ["String Literals", s.stringLiterals, "#4ade80"],
    ["Char Literals", s.charLiterals, "#fb923c"],
    ["Special Symbols", s.specialSymbols, "#cbd5e1"],
    ["Preprocessor", s.preprocessorDirectives, "#60a5fa"],
  ];
  document.getElementById("token-summary").innerHTML = cards
    .map(
      ([lbl, val, col]) =>
        `<div class="sum-card" style="--card-c:${col}"><div class="sum-val">${val}</div><div class="sum-lbl">${lbl}</div></div>`
    )
    .join("");
}

function renderReport(report, phase) {
  lastReport = report;
  renderEditorChrome();

  // Diagnostics
  document.getElementById("err-count").textContent = `${report.errorCount} Errors`;
  document.getElementById("warn-count").textContent = `${report.warningCount} Warnings`;
  const errPanel = document.getElementById("error-panel");
  if (report.diagnostics.length === 0) {
    errPanel.innerHTML = `<div class="empty-state" style="color:var(--ok)">No errors or warnings detected.</div>`;
  } else {
    errPanel.innerHTML = report.diagnostics
      .map(
        (d) => `
      <div class="diag-item ${d.severity}" onclick="jumpToLine(${d.line})">
        <strong>[${d.severity.toUpperCase()} - ${escapeHtml(d.phase)}] Ln ${d.line}, Col ${d.col}:</strong>
        ${escapeHtml(d.message)}
        <div class="diag-hint">Fix: ${escapeHtml(d.hint)}</div>
      </div>`
      )
      .join("");
  }

  // Phase badges
  const synBadge = document.getElementById("badge-syntax");
  synBadge.textContent = `Syntax: ${report.syntaxOk ? "PASSED" : "FAILED"}`;
  synBadge.className = `phase-badge ${report.syntaxOk ? "pass" : "fail"}`;

  const semBadge = document.getElementById("badge-semantic");
  semBadge.textContent = `Semantic: ${report.semanticOk ? "PASSED" : "FAILED"}`;
  semBadge.className = `phase-badge ${report.semanticOk ? "pass" : "fail"}`;

  const unmatched = report.brackets.filter((b) => !b.matched);
  bracketStatusEl.textContent =
    unmatched.length === 0 ? "Brackets: OK" : `Brackets: ${unmatched.length} Unmatched`;
  bracketStatusEl.className = `bracket-pill ${unmatched.length === 0 ? "" : "bad"}`;

  // Token Summary & Table (always update so dashboard stays in sync)
  if (true) {
    renderSummary(report.summary);
    document.getElementById("token-total-badge").textContent = `${report.tokens.length} tokens`;
    document.getElementById("token-tbody").innerHTML = report.tokens
      .map(
        (t) => `
      <tr>
        <td style="color:${typeBadgeColor(t.type)}">${escapeHtml(t.lexeme)}</td>
        <td style="color:${typeBadgeColor(t.type)}">${escapeHtml(t.type)}</td>
        <td>${t.line}</td>
        <td>${t.col}</td>
      </tr>`
      )
      .join("");
  }

  // Symbol Table (always update)
  if (true) {
    document.getElementById("sym-total-badge").textContent = `${report.symbols.length} symbols`;
    document.getElementById("symtab-tbody").innerHTML = report.symbols
      .map(
        (s) => `
      <tr>
        <td style="color:#38bdf8">${escapeHtml(s.name)}</td>
        <td style="color:#c084fc">${escapeHtml(s.type)}</td>
        <td>${escapeHtml(s.scope)}</td>
        <td>${s.line}</td>
        <td>${s.size} B</td>
        <td style="color:#4ade80">${escapeHtml(s.initialValue)}</td>
      </tr>`
      )
      .join("");
  }

  // Syntax & Semantic Details (always update)
  if (true) {
    const brkHtml = report.brackets
      .map((b) =>
        b.matched
          ? `<div>[OK] '${b.open}' (L${b.openLine}:C${b.openCol}) ↔ '${b.close}' (L${b.closeLine}:C${b.closeCol})</div>`
          : `<div style="color:#f87171">[UNMATCHED] '${b.open || b.close}' at L${b.openLine || b.closeLine}:C${b.openCol || b.closeCol}</div>`
      )
      .join("");
    document.getElementById("analysis-details").innerHTML = `
      <div><strong>Syntax Analysis:</strong> ${report.syntaxOk ? "Passed (valid grammar)" : "Failed (see diagnostics)"}</div>
      <div><strong>Semantic Analysis:</strong> ${report.semanticOk ? "Passed (types & declarations valid)" : "Failed (see diagnostics)"}</div>
      <div><strong>Bracket Matching (${report.brackets.length} pairs/items):</strong></div>
      <div class="mono">${brkHtml || "No brackets in program."}</div>
    `;
  }

  // Intermediate Code (always update)
  if (true) {
    document.getElementById("tac-total-badge").textContent = `${report.tac.length} instructions`;
    document.getElementById("tac-output").textContent =
      report.tac.length > 0 ? report.tac.join("\n") : "// No TAC generated (fix syntax errors first).";
  }

  // Program Output
  if (phase === "run") {
    const outEl = document.getElementById("program-output");
    if (report.errorCount > 0 || !report.syntaxOk) {
      outEl.style.color = "#f87171";
      outEl.textContent = `Compilation aborted (${report.errorCount} error(s)). Check the Error Detection Panel.`;
    } else if (report.execution.runtimeError) {
      outEl.style.color = "#f87171";
      outEl.textContent = report.execution.errorMessage;
    } else {
      outEl.style.color = "#a7f3d0";
      outEl.textContent =
        (report.execution.output || "(no output)") +
        `\n\n[Process exited with code ${report.execution.exitCode}]`;
    }
  }
}

window.jumpToLine = function (line) {
  const lines = editor.value.split("\n");
  let offset = 0;
  for (let i = 0; i < Math.min(line - 1, lines.length); i++) {
    offset += lines[i].length + 1;
  }
  editor.focus();
  editor.setSelectionRange(offset, offset);
  renderEditorChrome();
};

async function invokeCompiler(phase, runCode = false) {
  backendStatus.textContent = "Compiling in C...";
  try {
    const stdinVal = document.getElementById("stdin-input")?.value || "";
    const res = await fetch("/api/compile", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ code: editor.value, run: runCode, input: stdinVal }),
    });
    const data = await res.json();
    if (data.error) {
      backendStatus.textContent = "Compiler Error";
      document.getElementById("program-output").textContent = data.error;
      return;
    }
    backendStatus.textContent = "C Backend Ready";
    renderReport(data, phase);
  } catch (err) {
    backendStatus.textContent = "Server Offline";
    document.getElementById("program-output").textContent =
      "Could not reach C compiler backend. Start server.ps1 first.";
  }
}

document.getElementById("btn-run").addEventListener("click", () => invokeCompiler("run", true));
document.getElementById("btn-lex").addEventListener("click", () => invokeCompiler("lex"));
document.getElementById("btn-syntax").addEventListener("click", () => invokeCompiler("syntax"));
document.getElementById("btn-semantic").addEventListener("click", () => invokeCompiler("semantic"));
document.getElementById("btn-symtab").addEventListener("click", () => invokeCompiler("symtab"));
document.getElementById("btn-ir").addEventListener("click", () => invokeCompiler("ir"));
document.getElementById("btn-clear").addEventListener("click", () => {
  editor.value = "";
  lastReport = null;
  renderEditorChrome();
  document.getElementById("program-output").textContent = "Editor cleared.";
});

sampleSelect.addEventListener("change", () => {
  editor.value = SAMPLES[sampleSelect.value] || "";
  renderEditorChrome();
  invokeCompiler("all", false);
});

// Init
editor.value = SAMPLES.arithmetic;
renderEditorChrome();
invokeCompiler("all", false);
