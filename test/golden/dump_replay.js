// 台本の対戦: 同じ種・同じ Action の列を元の JS で実行し、1 手ごとの状態を出す。
// node dump_replay.js > replay.txt
'use strict';
const H = require('./harness');

const WEAPON_IDS = ['w_sword','w_blade','w_axe','w_spear','w_bow','w_orb','w_staff','w_scythe','w_fang','w_holy','w_lancespear','w_pistol',
  'w_flash','w_grenade','w_lance','w_revolver','w_spiritbow','w_laser','w_wave','w_rocket','w_blackhole','w_thunderhammer','w_ratfang',
  'w_boneflute','w_forgehammer','w_flamefang','w_mirefang','w_frostblade','w_shadowblade','w_fallwing','w_praystaff'];
const ARMOR_IDS = ['a_leather','a_mail','a_boots','a_plate','a_wind','a_wing','a_shieldmail','a_ancient','a_pegasus','a_crown'];
const RING_IDS = ['r_atk','r_mag','r_def','r_spd'];
const JOB_IDS = ['hero','paladin','mage','summoner','unjob'];
const SUMMON_IDS = ['summon_ken','summon_ryu','summon_kame','summon_hotori','summon_kitsune'];
const FLOORS = [1, 2, 4, 7, 11, 15, 19, 24, 33, 47, 58, 72, 91, 100, 10, 20, 30, 50];

function scenario(i) {
  const r = H.mulberry(1000 + i);
  const job = i % 5;
  const floor = FLOORS[Math.floor(i / 5) % FLOORS.length];
  const lv = Math.min(60, 1 + Math.floor(floor * 0.7) + Math.floor(r() * 5));
  const wI = (i % 3 === 0) ? -1 : Math.floor(r() * WEAPON_IDS.length);
  const aI = (i % 4 === 0) ? -1 : Math.floor(r() * ARMOR_IDS.length);
  const rI = (i % 2 === 0) ? -1 : Math.floor(r() * RING_IDS.length);
  const gold = 200 + Math.floor(r() * 3000);
  const sumIdx = Math.floor(r() * 5), sumStage = 1 + Math.floor(r() * 6);
  let mbMask = 0;
  for (let f = 10; f < 100; f += 10) if (floor > f && r() < 0.6) mbMask |= 1 << (f / 10 - 1);
  const magicXp = Math.floor(r() * 50) / 10;
  const mastery = Math.floor(r() * 30) / 10;
  return { job, runSeed: 100003 * (i + 1) % 999983 + i * 7, playSeed: 7919 * (i + 3), floor, lv, wI, aI, rI, gold, sumIdx, sumStage, mbMask, magicXp, mastery, steps: 90 };
}

const fmt = (x) => String(x);
function run(i) {
  const sc = scenario(i);
  const ctx = H.load({ playSeed: sc.playSeed, runSeed: sc.runSeed, fxSeed: sc.playSeed + 1 });
  const R = (code) => H.run(ctx, code);
  R(`startRun(${JSON.stringify(JOB_IDS[sc.job])})`);
  // 装備と育成（C++ 側も同じ手順で作る）
  R(`(function(){
    var j=JOBS[SAVE.job], lv=${sc.lv};
    SAVE.lv=lv; SAVE.stats=Object.assign({},j.base);
    for(var k=1;k<lv;k++){var g=j.grow;SAVE.stats.hp+=g.hp;SAVE.stats.mp+=g.mp;SAVE.stats.atk+=g.atk;SAVE.stats.mag+=g.mag;SAVE.stats.def+=g.def;SAVE.stats.spd+=g.spd;}
    SAVE.equip.weapon=${sc.wI >= 0 ? JSON.stringify(WEAPON_IDS[sc.wI]) : 'null'};
    SAVE.equip.armor=${sc.aI >= 0 ? JSON.stringify(ARMOR_IDS[sc.aI]) : 'null'};
    SAVE.equip.ring=${sc.rI >= 0 ? JSON.stringify(RING_IDS[sc.rI]) : 'null'};
    SAVE.gold=${sc.gold};
    SAVE.inv=[{id:"p_hp_s",n:3},{id:"p_mp",n:2},{id:"p_hp_l",n:2}];
    SAVE.summons={}; SAVE.summons[${JSON.stringify(SUMMON_IDS[sc.sumIdx])}]=${sc.sumStage};
    SAVE.magicXp=${sc.magicXp};
    if(SAVE.equip.weapon)SAVE.mastery[SAVE.equip.weapon]=${sc.mastery};
    for(var f=10;f<100;f+=10)if((${sc.mbMask}>>(f/10-1))&1)SAVE.miniBossDefeated[f]=true;
    var d=dStats();SAVE.hp=d.hpMax;SAVE.mp=d.mpMax;
  })()`);
  H.reseed(ctx, sc.playSeed);
  R(`startDungeon(${sc.floor})`);
  const snap = () => R(`(function(){
    var t=[G.screen];
    var S=SAVE;
    t.push(S.hp,S.mp,S.gold,S.xp,S.lv,S.maxFloor);
    t.push(S.equip.weapon||"-",S.equip.armor||"-",S.equip.ring||"-");
    t.push(S.inv.map(function(i){return i.id+":"+i.n;}).join(",")||"-");
    if(G.screen==="dungeon"){
      var D=DUNGEON,p=D.player;
      t.push(D.floor,D.turn,p.tx,p.ty,p.dirIdx,p.hp,p.mp,p.skillCd.join(","),p.guardT,p.dashBonusT,p.flyT,p.flySkillCd,p.charging?1:0);
      t.push(p.summon?[p.summon.id,p.summon.stage,p.summon.tx,p.summon.ty,p.summon.hp,p.summon.hpMax,p.summon.atkBuffT,p.summon.actT].join(","):"-");
      t.push("E"+D.enemies.filter(function(e){return !e.dead;}).map(function(e){
        return [e.id,e.tx,e.ty,e.hp,e.freezeT,e.fireCd,e.dirIdx,e.mini?e.mbState:"-",(e.atkCd==null?"n":e.atkCd),e.chargeWarn?1:0].join(",");}).join(";"));
      t.push("D"+D.drops.filter(function(d){return !d.got;}).map(function(d){return [d.tx,d.ty,d.id,d.amount,d.n].join(",");}).join(";"));
      t.push("C"+D.chests.map(function(c){return [c.tx,c.ty,c.open?1:0,c.type].join(",");}).join(";"));
      t.push("B"+D.ebullets.map(function(b){return [b.tx,b.ty,b.dx,b.dy,b.dmg].join(",");}).join(";"));
      t.push("P"+D.pbullets.map(function(b){return [b.tx,b.ty,b.dx,b.dy,b.w.id,b.dist||0,b.boom||0].join(",");}).join(";"));
      t.push("T"+D.traps.map(function(b){return [b.tx,b.ty,b.kind,b.armed?1:0].join(",");}).join(";"));
      t.push(D.bossDead?1:0,D.secretOpen?1:0,D.trapDoorLocked?1:0,UI.stairs?1:0,UI.gate?1:0,D.bgm.replace(".ogg",""));
      var h=0;for(var y=0;y<MH;y++)for(var x=0;x<MW;x++)h=(h*31+MAP.grid[y][x]+7)%1000003;
      t.push("M"+h);
    }
    return t.join(" ");
  })()`);
  const advance = () => {
    for (let k = 0; k < 300; k++) {
      if (R('G.screen') !== 'dungeon') break;
      R('updateDungeon(0.05)');
      if (R('UI.gate?1:0') === 1) break;
      if (R('TURN.phase==="player"&&!DUNGEON._summonPending')) break;
    }
  };
  const out = [];
  out.push(`== replay ${i}`);
  out.push(`scn ${[sc.job, sc.runSeed, sc.playSeed, sc.floor, sc.lv, sc.wI, sc.aI, sc.rI, sc.gold, sc.sumIdx, sc.sumStage, sc.mbMask, sc.magicXp, sc.mastery].join(' ')}`);
  out.push('snap0 ' + snap());
  const sr = H.mulberry(5000 + i * 31);
  for (let step = 0; step < sc.steps; step++) {
    if (R('G.screen') !== 'dungeon') break;
    let act;
    const pr = sr();
    if (R('UI.stairs?1:0') === 1) {
      act = pr < 0.7 ? ['stairs', 0] : ['stairs', 1];
    } else if (R('UI.gate?1:0') === 1) {
      act = pr < 0.7 ? ['gatecancel', 0] : ['gate', Number(R('UI.gate.list[0]||-9'))];
      if (act[0] === 'gate' && act[1] === -9) act = ['gatecancel', 0];
    } else {
      const px = R('DUNGEON.player.tx'), py = R('DUNGEON.player.ty');
      let near = null, bd = 1e9;
      R('DUNGEON.enemies.filter(function(e){return !e.dead;}).map(function(e){return [e.tx,e.ty];})').forEach((e) => {
        const d = Math.max(Math.abs(e[0] - px), Math.abs(e[1] - py));
        if (d < bd) { bd = d; near = e; }
      });
      if (pr < 0.50) {
        let di;
        if (near && sr() < 0.7) di = Number(R(`dirTo(${px},${py},${near[0]},${near[1]})`));
        else di = Math.floor(sr() * 8);
        act = ['move', di];
      } else if (pr < 0.68) {
        if (near && bd <= 2 && sr() < 0.8) R(`DUNGEON.player.dirIdx=dirTo(${px},${py},${near[0]},${near[1]})`);
        act = ['attack', 0];
      } else if (pr < 0.84) act = ['skill', Math.floor(sr() * 3)];
      else if (pr < 0.89) act = ['wait', 0];
      else if (pr < 0.93) act = ['quick', Math.floor(sr() * 3)];
      else if (pr < 0.95) act = ['flight', 0];
      else if (pr < 0.97) act = ['face', Math.floor(sr() * 8)];
      else act = ['bag', Math.floor(sr() * 5)];
    }
    // dirIdx を直接書き換えた場合は face として記録（C++ 側で再現する）
    out.push(`act ${act[0]} ${act[1]} ${R('DUNGEON.player.dirIdx')}`);
    R(`(function(){
      var a=${JSON.stringify(act)},p=DUNGEON.player;
      var cancel=function(){if(p.charging&&!dStats().chargeMove){p.charging=false;UI.toast("x");}};
      var cancelAll=function(){if(p.charging){p.charging=false;UI.toast("x");}};
      if(a[0]==="stairs"){UI.stairs.sel=a[1];stairsChoose();}
      else if(a[0]==="gatecancel"){closeOverlay();}
      else if(a[0]==="gate"){UI.gate.sel=UI.gate.list.indexOf(a[1]);gateSelect();}
      else if(a[0]==="move"){cancel();p.dirIdx=a[1];tryMovePlayer(a[1]);}
      else if(a[0]==="attack"){attackAction();}
      else if(a[0]==="skill"){cancelAll();useSkill(a[1]);}
      else if(a[0]==="wait"){cancelAll();endPlayerTurn(true,true);}
      else if(a[0]==="quick"){cancelAll();var ids=["p_hp_s","p_hp_l","p_mp"];if(quickUse(ids[a[1]]))endPlayerTurn();}
      else if(a[0]==="flight"){useFlightSkill();}
      else if(a[0]==="face"){p.dirIdx=a[1];}
      else if(a[0]==="bag"){UI.bag={open:true,sel:a[1]};if(SAVE.inv[a[1]])bagConfirm();UI.bag=null;}
    })()`);
    advance();
    out.push('snap ' + snap());
  }
  return out;
}

const N = Number(process.argv[2] || 90);
const all = [];
for (let i = 0; i < N; i++) all.push(...run(i));
console.log(all.join('\n'));
