// 元の JS のデータ表から core/DataTables.cpp を生成する。 node test/golden/gen_tables.js > core/DataTables.cpp
'use strict';
const H = require('./harness');
const ctx = H.load({});
const D = JSON.parse(H.run(ctx, `JSON.stringify({JOBS:JOBS,ENEMIES:ENEMIES,MBOSSES:MBOSSES,MBV_LINES:MBV_LINES,SUMMONS:SUMMONS,
  SUM_STAGE:SUM_STAGE,WEAPONS:WEAPONS,ARMORS:ARMORS,RINGS:RINGS,CONSUMABLES:CONSUMABLES,THEMES:THEMES,
  town:(function(){setupTown();return TOWN.shops.map(function(s){return {id:s.id,type:s.type,name:s.name,fx:s.fx,y:s.y,desc:s.desc};});})()})`));
const S = (s) => JSON.stringify(s === undefined ? '' : s);
const col = (c) => '0x' + parseInt(c.slice(1), 16).toString(16).toUpperCase().padStart(6, '0');
const num = (n) => (Number.isInteger(n) ? n + '.0' : String(n));
const out = [];
const P = (s) => out.push(s);
P('// 自動生成: node test/golden/gen_tables.js （元の web/index.html のデータ表から）。手で直さない。');
P('#include "Game.h"');
P('#include <cstring>');
P('namespace kd {');
P('const int DIRS[8][2] = {{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1}};');
// JOBS
const jobIds = Object.keys(D.JOBS);
const st = (o) => `{${num(o.hp)},${num(o.mp)},${num(o.atk)},${num(o.mag)},${num(o.def)},${num(o.spd)}}`;
P('const JobDef JOBS[JOB_COUNT] = {');
for (const id of jobIds) {
  const j = D.JOBS[id];
  P(` {${S(id)},${S(j.name)},${S(j.desc)},${st(j.base)},${st(j.grow)},{`);
  for (const k of j.skills) P(`   {${S(k.name)},${k.cd},${k.mp},${S(k.desc)}},`);
  P(' }},');
}
P('};');
// ENEMIES
const kindMap = { chase: 'Chase', shoot: 'Shoot', charge: 'Charge', flying: 'Flying', boss: 'Boss' };
P(`const int ENEMY_COUNT = ${D.ENEMIES.length};`);
P('const EnemyDef ENEMIES[] = {');
for (const e of D.ENEMIES) {
  P(` {${S(e.id)},${S(e.name)},${e.theme},EnemyKind::${kindMap[e.kind]},${e.hp},${e.atk},${e.def},${num(e.spd)},${e.xp},${e.gold[0]},${e.gold[1]},${e.r},${col(e.col)},${e.size},${e.mimic ? 'true' : 'false'}},`);
}
P('};');
// items
const items = [];
const wkMap = { melee: 'Melee', wide: 'Wide', pierce: 'Pierce', shot: 'Shot', multi: 'Multi', charge: 'Charge', bomb: 'Bomb', flash: 'Flash' };
function pushItem(it, cat) { items.push({ it, cat }); }
D.WEAPONS.forEach((i) => pushItem(i, 'Weapon'));
D.ARMORS.forEach((i) => pushItem(i, 'Armor'));
D.RINGS.forEach((i) => pushItem(i, 'Ring'));
D.CONSUMABLES.forEach((i) => pushItem(i, 'Consumable'));
const idxOf = {};
items.forEach((x, i) => (idxOf[x.it.id] = i));
const wEnd = D.WEAPONS.length, aEnd = wEnd + D.ARMORS.length, rEnd = aEnd + D.RINGS.length, cEnd = rEnd + D.CONSUMABLES.length;
P(`const int ITEM_COUNT = ${cEnd};`);
P(`const int WEAPON_BEGIN = 0, WEAPON_END = ${wEnd}, ARMOR_BEGIN = ${wEnd}, ARMOR_END = ${aEnd}, RING_BEGIN = ${aEnd}, RING_END = ${rEnd}, CONS_BEGIN = ${rEnd}, CONS_END = ${cEnd};`);
P('const ItemDef ITEMS[] = {');
for (const { it, cat } of items) {
  const f = [
    S(it.id), S(it.name), S(it.img), 'ItemCat::' + cat,
    it.atk || 0, it.mag || 0, it.def || 0, num(it.spd || 0), it.tier || 0, it.price || 0, it.minFloor || 0,
    it.noShop ? 'true' : 'false', it.legend ? 'true' : 'false',
    'WKind::' + (it.kind ? wkMap[it.kind] : 'None'), it.range || 0,
    num(it.stagger || 0), num(it.followup || 0), num(it.mult || 0),
    it.shots || 0, it.boom || 0, it.pull || 0, it.stun || 0, it.beam || 0, it.thunder || 0,
    num(it.pitReduction || 0), num(it.poisonReduction || 0), it.chargeMove || 0, it.flight || 0,
    it.hp || 0, it.mp || 0, it.summon || 0, S(it.desc),
  ];
  P(` {${f.join(',')}},`);
}
P('};');
// MBOSSES
P('const MiniBossDef MBOSSES[9] = {');
for (let f = 10; f <= 90; f += 10) {
  const m = D.MBOSSES[f];
  P(` {${f},${S(m.id)},${S(m.name)},'${m.gender}',${idxOf[m.weapon]},${m.hp},${m.atk},${m.def},${num(m.spd)},${m.xp},${m.gold[0]},${m.gold[1]},${m.r},${col(m.col)},${m.size},${S(m.open)},${S(m.die)}},`);
}
P('};');
P('const char* const MBV_LINES[6][3] = {');
for (const k of ['m_mid', 'f_mid', 'm_low', 'f_low', 'm_die', 'f_die']) P(` {${D.MBV_LINES[k].map(S).join(',')}},`);
P('};');
// SUMMONS
const aiMap = { melee: 'Melee', shoot: 'Shoot', wall: 'Wall', dash: 'Dash', stalk: 'Stalk' };
P('const SummonDef SUMMONS[5] = {');
for (const s of D.SUMMONS) P(` {${S(s.id)},${S(s.name)},${S(s.img)},${col(s.col)},SummonAi::${aiMap[s.ai]},${S(s.desc)}},`);
P('};');
P(`const double SUM_STAGE_HP[10] = {${D.SUM_STAGE.hp.map(num).join(',')}};`);
P(`const double SUM_STAGE_ATK[10] = {${D.SUM_STAGE.atk.map(num).join(',')}};`);
// THEMES
const eIdx = {};
D.ENEMIES.forEach((e, i) => (eIdx[e.id] = i));
P('const ThemeDef THEMES[10] = {');
for (const t of D.THEMES) {
  const ids = t.enemies.map((id) => eIdx[id]);
  while (ids.length < 6) ids.push(-1);
  P(` {${S(t.name)},${S(t.floor)},${col(t.wall)},${t.enemies.length},{${ids.join(',')}},${col(t.tint)}},`);
}
P('};');
const tt = { shop: 0, sell: 1, inn: 2, gate: 3, down: 4 };
P('const TownShopDef TOWN_SHOPS[9] = {');
for (const s of D.town) P(` {${S(s.id)},${tt[s.type]},${S(s.name)},${num(s.fx)},${s.y},${S(s.desc)}},`);
P('};');
P('int itemIndex(const char* id) { for (int i = 0; i < ITEM_COUNT; i++) if (!std::strcmp(ITEMS[i].id, id)) return i; return -1; }');
P('int enemyIndex(const char* id) { for (int i = 0; i < ENEMY_COUNT; i++) if (!std::strcmp(ENEMIES[i].id, id)) return i; return -1; }');
P('}  // namespace kd');
console.log(out.join('\n'));
