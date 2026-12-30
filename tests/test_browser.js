#!/usr/bin/env node
"use strict";
const { spawn } = require("child_process");
const path = require("path");
const http = require("http");

const root = path.join(__dirname, "..");
const indexUrl = "file://" + path.join(root, "index.html");
const chromeBin = process.env.CHROME_BIN || "/usr/bin/google-chrome";

let checks = 0, fails = 0;
function check(ok, msg) {
  checks++;
  if (!ok) { fails++; console.error("FAIL: " + msg); }
}

function getJson(url) {
  return new Promise((resolve, reject) => {
    http.get(url, res => {
      let data = "";
      res.on("data", c => data += c);
      res.on("end", () => { try { resolve(JSON.parse(data)); } catch (e) { reject(e); } });
    }).on("error", reject);
  });
}

class CDP {
  constructor(wsUrl) {
    this.ws = new WebSocket(wsUrl);
    this.id = 0;
    this.pending = new Map();
    this.handlers = new Map();
    this.ready = new Promise((res, rej) => {
      this.ws.addEventListener("open", res);
      this.ws.addEventListener("error", rej);
    });
    this.ws.addEventListener("message", ev => {
      const m = JSON.parse(ev.data);
      if (m.id && this.pending.has(m.id)) {
        const { res, rej } = this.pending.get(m.id);
        this.pending.delete(m.id);
        if (m.error) rej(new Error(m.error.message)); else res(m.result);
      } else if (m.method && this.handlers.has(m.method)) {
        for (const fn of this.handlers.get(m.method)) fn(m.params);
      }
    });
  }
  on(method, fn) {
    if (!this.handlers.has(method)) this.handlers.set(method, []);
    this.handlers.get(method).push(fn);
  }
  send(method, params = {}) {
    const id = ++this.id;
    return new Promise((res, rej) => {
      this.pending.set(id, { res, rej });
      this.ws.send(JSON.stringify({ id, method, params }));
    });
  }
  async eval(expression) {
    const r = await this.send("Runtime.evaluate", { expression, returnByValue: true, awaitPromise: true });
    if (r.exceptionDetails) throw new Error(r.exceptionDetails.text + " " + JSON.stringify(r.exceptionDetails.exception || ""));
    return r.result ? r.result.value : undefined;
  }
  close() { this.ws.close(); }
}

async function runViewport(cdp, width, height, label) {
  const errors = [];
  const onExc = p => errors.push("exception: " + (p.exceptionDetails.exception?.description || p.exceptionDetails.text));
  const onCon = p => { if (p.type === "error") errors.push("console.error: " + p.args.map(a => a.value || a.description).join(" ")); };
  cdp.on("Runtime.exceptionThrown", onExc);
  cdp.on("Runtime.consoleAPICalled", onCon);

  await cdp.send("Emulation.setDeviceMetricsOverride", { width, height, deviceScaleFactor: 1, mobile: width < 600 });
  const loaded = new Promise(res => cdp.on("Page.loadEventFired", res));
  await cdp.send("Page.navigate", { url: indexUrl });
  await loaded;
  await new Promise(r => setTimeout(r, 150));

  await cdp.eval("localStorage.clear();");
  const loaded2 = new Promise(res => cdp.on("Page.loadEventFired", res));
  await cdp.send("Page.reload", { ignoreCache: true });
  await loaded2;
  await new Promise(r => setTimeout(r, 150));

  check(errors.length === 0, label + ": 0 uncaught/console errors on load (got " + errors.join("; ") + ")");

  const title = await cdp.eval("document.title");
  check(/UV-Beacon32/.test(title), label + ": page title loaded (" + title + ")");

  for (const t of ["overview", "flash", "setup", "data", "manual"]) {
    const active = await cdp.eval(`(() => {
      const btn = document.querySelector('.tabbtn[data-tab="${t}"]');
      if (!btn) return false;
      btn.click();
      return document.getElementById('tab-${t}').classList.contains('on');
    })()`);
    check(active === true, label + ": tab '" + t + "' switches cleanly");
  }

  const canvasOk = await cdp.eval(`(() => {
    document.querySelector('.tabbtn[data-tab="flash"]').click();
    const cv = document.getElementById('bootPreview');
    if (!cv || cv.width !== 220 || cv.height !== 300) return false;
    const d = cv.getContext('2d').getImageData(0, 0, 220, 300).data;
    let nonZero = 0;
    for (let i = 0; i < d.length; i += 16) if (d[i] || d[i+1] || d[i+2]) nonZero++;
    return nonZero > 500;
  })()`);
  check(canvasOk === true, label + ": bootPreview 220x300 safe-zone canvas rendered");

  const deState = await cdp.eval(`(() => {
    document.getElementById('uiLangDe').click();
    return {
      lang: document.documentElement.lang,
      fwLang: document.getElementById('fwLang').value,
      imginfo: document.getElementById('imginfo').textContent,
      tabFlash: document.querySelector('.tabbtn[data-tab="flash"]').textContent,
      bst: document.getElementById('bst').textContent
    };
  })()`);
  check(deState.lang === "de", label + ": DE toggle sets html[lang=de]");
  check(deState.fwLang === "de" && deState.imginfo.includes("[DE]"), label + ": DE UI defaults firmware dropdown to DE (" + deState.fwLang + ", " + deState.imginfo + ")");
  check(/Flashen/.test(deState.tabFlash), label + ": DE tab text translated (" + deState.tabFlash + ")");
  check(/nicht verbunden|Kein Web Bluetooth/.test(deState.bst), label + ": DE dynamic BLE status translated (" + deState.bst + ")");

  const enState = await cdp.eval(`(() => {
    document.getElementById('uiLangEn').click();
    return {
      lang: document.documentElement.lang,
      fwLang: document.getElementById('fwLang').value,
      tabFlash: document.querySelector('.tabbtn[data-tab="flash"]').textContent
    };
  })()`);
  check(enState.lang === "en" && enState.fwLang === "en" && /Flash/.test(enState.tabFlash), label + ": EN toggle restores EN UI & firmware");

  check(errors.length === 0, label + ": 0 errors after all interactions (got " + errors.join("; ") + ")");
}

(async () => {
  const proc = spawn(chromeBin, [
    "--headless=new", "--no-sandbox", "--disable-gpu", "--disable-dev-shm-usage",
    "--remote-debugging-port=0", "about:blank"
  ], { stdio: ["ignore", "pipe", "pipe"] });

  const port = await new Promise((resolve, reject) => {
    let errBuf = "";
    const timer = setTimeout(() => reject(new Error("Chrome startup timeout: " + errBuf)), 15000);
    proc.stderr.on("data", chunk => {
      errBuf += chunk.toString();
      const m = errBuf.match(/DevTools listening on ws:\/\/127\.0\.0\.1:(\d+)\//);
      if (m) { clearTimeout(timer); resolve(Number(m[1])); }
    });
    proc.on("exit", code => { clearTimeout(timer); reject(new Error("Chrome exited " + code + ": " + errBuf)); });
  });

  try {
    const targets = await getJson("http://127.0.0.1:" + port + "/json/list");
    const page = targets.find(t => t.type === "page");
    if (!page) throw new Error("No page target");
    const cdp = new CDP(page.webSocketDebuggerUrl);
    await cdp.ready;
    await cdp.send("Page.enable");
    await cdp.send("Runtime.enable");

    await runViewport(cdp, 1280, 800, "Desktop 1280px");
    await runViewport(cdp, 390, 844, "Mobile 390px");

    cdp.close();
  } finally {
    proc.kill("SIGKILL");
  }

  console.log(checks + " browser checks, " + fails + " failed");
  process.exit(fails ? 1 : 0);
})().catch(e => {
  console.error("BROWSER TEST ERROR:", e);
  process.exit(1);
});
