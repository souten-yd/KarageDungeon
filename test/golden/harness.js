// 元の web/index.html の <script> を DOM の stub の上で読み込み、ロジックを直接呼べるようにする。
// node の標準だけを使う。使い方: const H = require('./harness'); const ctx = H.load({playSeed:1, runSeed:123});
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');

// 何を呼んでも自分自身を返す stub
function makeStub() {
  const f = function () { return stub; };
  const stub = new Proxy(f, {
    get(t, k) {
      if (k === Symbol.toPrimitive) return () => 0;
      if (k === 'length') return 0;
      if (k === 'width' || k === 'height' || k === 'innerWidth' || k === 'innerHeight') return 960;
      if (k === 'then') return undefined;
      if (k === 'getBoundingClientRect') return () => ({ left: 0, top: 0, width: 960, height: 540 });
      if (k === 'getContext') return () => stub;
      return stub;
    },
    set() { return true; },
    apply() { return stub; },
    construct() { return stub; },
  });
  return stub;
}

// mulberry32（元と同じ）。戦闘の乱数と見た目の乱数を分ける。
function mulberry(seed) {
  let a = seed | 0;
  return function () {
    a |= 0; a = a + 0x6D2B79F5 | 0;
    let t = Math.imul(a ^ a >>> 15, 1 | a);
    t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t;
    return ((t ^ t >>> 14) >>> 0) / 4294967296;
  };
}

// 見た目だけに使う Math.random の行（戦闘の乱数の流れを乱さないため FXR() に置き換える）
const COSMETIC_LINES = [1241, 1596, 1633, 1641, 1748, 1822, 1889, 1965, 1989, 2002, 2243, 2662, 2675,
  2837, 2838, 2842, 2843, 2847, 2849, 2851, 2853];

function load(opts) {
  opts = opts || {};
  const src = fs.readFileSync(path.join(__dirname, '../../web/index.html'), 'utf8');
  const m = src.match(/<script>([\s\S]*)<\/script>/);
  const lines = src.slice(0, m.index + '<script>'.length).split('\n').length - 1; // script 開始行オフセット
  let code = m[1].split('\n');
  // code[0] は <script> と同じ行の続き（空）。ファイル行番号 = lines + idx + 1 - 0 ... 補正
  const first = src.slice(0, m.index + '<script>'.length).split('\n').length; // <script> の行番号(1 始まり)
  for (const ln of COSMETIC_LINES) {
    const idx = ln - first;
    if (code[idx].indexOf('Math.random') < 0) throw new Error('cosmetic line mismatch ' + ln);
    code[idx] = code[idx].replace(/Math\.random\b/g, 'FXR');
  }
  const stub = makeStub();
  const sandbox = {
    document: stub, window: null, Image: function () { return stub; }, Audio: function () { return stub; },
    localStorage: { getItem() { return null; }, setItem() {}, removeItem() {} },
    addEventListener() {}, requestAnimationFrame() { return 0; }, setTimeout() { return 0; },
    innerWidth: 1280, innerHeight: 720, navigator: { userAgent: '' },
    console: console, AudioContext: function () { return stub; }, webkitAudioContext: function () { return stub; },
    Date: Date, Math: Object.create(Math), JSON: JSON, Object: Object, Array: Array, Set: Set, Map: Map,
    fetch: function () { return Promise.reject(new Error('no fetch')); },
    FXR: mulberry((opts.fxSeed || 777) >>> 0),
  };
  sandbox.window = sandbox;
  sandbox.Math.random = mulberry((opts.playSeed || 1) >>> 0);
  const ctx = vm.createContext(sandbox);
  vm.runInContext(code.join('\n'), ctx, { filename: 'index.html.js' });
  // RUN_SEED を指定の値にする
  if (opts.runSeed !== undefined) vm.runInContext('RUN_SEED=' + (opts.runSeed | 0), ctx);
  // 見た目の関数を何もしないものに（SFX・BGM・FX）
  vm.runInContext(`
    playSFX=function(){}; playBGM=function(){}; stopBGM=function(){}; playVoice=function(){}; playBumpSFX=function(){};
    P=function(){}; invalidateFloor=function(){};
  `, ctx);
  return ctx;
}
function reseed(ctx, seed) { ctx.Math.random = mulberry(seed >>> 0); }
function run(ctx, code) { return vm.runInContext(code, ctx); }
module.exports = { load, run, mulberry, reseed };
