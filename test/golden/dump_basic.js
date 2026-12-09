// xpNeed・ダメージ式・店の一覧を元の JS から出す
const H = require('./harness');
const ctx = H.load({ playSeed: 1, runSeed: 1 });
const out = ['== basic'];
for (let lv = 1; lv <= 400; lv++) out.push(`xp ${lv} ${H.run(ctx, `xpNeed(${lv})`)}`);
H.run(ctx, 'startRun("hero")');
for (const maxF of [1, 5, 12, 30, 80]) {
  for (const id of ['weapon', 'armor', 'ring', 'summon', 'general']) {
    const r = H.run(ctx, `(function(){SAVE.maxFloor=${maxF};UI.openShop(${JSON.stringify(id)});var l=UI.shop.list.map(function(i){return i.id;});UI.shop=null;return l.join(",");})()`);
    out.push(`shop ${maxF} ${id} ${r}`);
  }
}
console.log(out.join('\n'));
