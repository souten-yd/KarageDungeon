// 元の JS で genMap + placeHazards を実行して行形式で出す（階×種）。 node dump_maps.js > maps.txt
const H = require('./harness');
const seeds = [1, 42, 12345, 987654321, 31337];
const ctx = H.load({ playSeed: 1 });
H.run(ctx, `startRun("hero")`);
const out = [];
const opt = (p) => (p ? '1 ' + p.x + ' ' + p.y : '0');
for (const seed of seeds) {
  for (let f = 1; f <= 100; f++) {
    const r = JSON.parse(H.run(ctx, `JSON.stringify((function(){
      var floor=${f}, seed=${seed};
      RUN_SEED=seed;
      genMap(floor,seed);
      var g0=MAP.grid.map(function(r){return r.join("");}).join("/");
      var rng=mulberry32((RUN_SEED^floor*2654435761|0)>>>0);
      placeHazards(floor,rng);
      return {g0:g0,g:MAP.grid.map(function(r){return r.join("");}).join("/"),rooms:MAP.rooms,entry:MAP.entry,exit:MAP.exit,
        gate:MAP.gate,savept:MAP.savept,upstairs:MAP.upstairs,trapRoom:MAP.trapRoom,trapDoor:MAP.trapDoor,
        trapSwitch:MAP.trapSwitch,secretWall:MAP.secretWall};
    })())`));
    out.push(`== map ${f} ${seed}`);
    out.push('grid0 ' + r.g0);
    out.push('grid ' + r.g);
    out.push('rooms ' + r.rooms.length + ' ' + r.rooms.map((q) => [q.x, q.y, q.w, q.h, q.cx, q.cy].join(' ')).join(' '));
    out.push('entry ' + r.entry.x + ' ' + r.entry.y);
    out.push('exit ' + r.exit.x + ' ' + r.exit.y);
    out.push('gate ' + opt(r.gate));
    out.push('savept ' + opt(r.savept));
    out.push('upstairs ' + opt(r.upstairs));
    out.push('traproom ' + (r.trapRoom ? '1 ' + [r.trapRoom.x, r.trapRoom.y, r.trapRoom.w, r.trapRoom.h, r.trapRoom.cx, r.trapRoom.cy].join(' ') : '0'));
    out.push('trapdoor ' + opt(r.trapDoor));
    out.push('trapswitch ' + opt(r.trapSwitch));
    out.push('secret ' + (r.secretWall ? '1 ' + [r.secretWall.x, r.secretWall.y, r.secretWall.ox, r.secretWall.oy].join(' ') : '0'));
  }
}
console.log(out.join('\n'));
