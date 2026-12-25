// Run with node stm32/test_keyboard.js. No device access.
const fs = require("node:fs");
const vm = require("node:vm");
const assert = require("node:assert/strict");
const path = require("node:path");
const html = fs.readFileSync(path.join(__dirname, "../tools/webconfig/index.html"), "utf8");
const source = html.split("/* KEYBOARD_CONTROLLER_BEGIN */")[1].split("/* KEYBOARD_CONTROLLER_END */")[0];
const K = vm.runInNewContext(source + "; KeyboardController");
const flush = () => new Promise(resolve => setImmediate(resolve));
const mask = line => Number(line.split(" ")[3]);
(async () => {
  const sent = [], states = [];
  let resolveSend = null, block = false;
  const k = new K(line => {
    sent.push(line);
    if (block) return new Promise(resolve => { resolveSend = resolve; });
    return Promise.resolve(true);
  }, enabled => states.push(enabled));
  await k.enable(123);
  assert.equal(sent[0], "!KEY 123 1 0");
  assert(k.enabled);
  k.key("KeyW", true); await flush();
  k.key("KeyA", true); await flush();
  assert.equal(mask(sent.at(-1)), 5);
  k.key("KeyS", true); await flush();
  assert.equal(mask(sent.at(-1)), 7); // Firmware cancels opposing axes.
  k.key("KeyW", false); k.key("KeyA", false); k.key("KeyS", false); await flush();
  assert.equal(mask(sent.at(-1)), 0);
  k.key("Enter", true); await flush();
  const arms = () => sent.filter(line => mask(line) & 256).length;
  assert.equal(arms(), 1);
  k.key("Enter", true, true); await flush();
  assert.equal(arms(), 1);
  k.key("Enter", false); k.key("Enter", true); await flush();
  assert.equal(arms(), 2);
  block = true;
  k.key("KeyW", true);
  const before = sent.length;
  for (let i = 0; i < 20; ++i) k.pump();
  k.key("KeyW", false);
  assert.equal(sent.length, before); // One outstanding write, latest key state wins.
  block = false; resolveSend(true); await flush();
  assert.equal(mask(sent.at(-1)), 0);
  block = true; k.key("KeyW", true);
  k.disable();
  assert(!k.enabled);
  block = false; resolveSend(true); await flush();
  assert.equal(mask(sent.at(-1)), 1 << 21);
  assert(!k.stopping);
  const stoppedCount = sent.length;
  k.pump(); k.key("KeyW", true); await flush();
  assert.equal(sent.length, stoppedCount);
  await k.enable(124);
  k.key("KeyW", true); await flush();
  k.key("Space", true); await flush();
  k.key("Space", false); await flush();
  assert.equal(mask(sent.at(-1)), 0); // Space clears held motion.
  assert.equal(k.key("KeyP", true), false);
  k.disable(); await flush();
  block = true;
  const enabling = k.enable(125);
  k.disable();
  block = false; resolveSend(true); await enabling; await flush();
  assert(!k.enabled && !k.stopping);
  assert.equal(mask(sent.at(-1)), 1 << 21);
  const failed = new K(async () => false, () => {});
  await failed.enable(1); assert(!failed.enabled);
  let writes = 0;
  const failure = new K(async () => ++writes === 1, () => {});
  await failure.enable(1); failure.key("KeyW", true); await flush();
  assert(!failure.enabled);
  let now = 0;
  const lateSent = [];
  const late = new K(async line => { lateSent.push(line); return true; }, () => {}, () => now);
  await late.enable(1);
  late.key("KeyW", true); await flush();
  now = 350;
  late.pump(); await flush();
  assert(!late.enabled);
  assert.equal(mask(lateSent.at(-1)), 1 << 21);
  for (const hook of ['window.addEventListener("blur"', 'window.addEventListener("pagehide"',
       'document.addEventListener("visibilitychange"', 'document.addEventListener("focusin"',
       'if (name !== "ctrl") keyboard.disable()', 'if (!up) keyboard.disable()'])
    assert(html.includes(hook), hook);
  // Parse the entire inline application, including its browser event wiring.
  new vm.Script(html.match(/<script>([\s\S]*?)<\/script>/)[1]);
  console.log("keyboard browser tests passed");
})().catch(error => { console.error(error); process.exitCode = 1; });
