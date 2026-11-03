const src=require('fs').readFileSync(process.argv[2],'utf8');
const scripts=[...src.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m=>m[1]);
const m={exports:{}};
new Function('module',scripts[0]+scripts[1])(m);
const r=m.exports.runSelfTests();r.forEach(([n,o])=>console.log(o?'PASS':'FAIL',n));
new Function(scripts[2]); console.log('ui script parses');
process.exit(r.every(x=>x[1])?0:1);
