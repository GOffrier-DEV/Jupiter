// Writes jupiter_d3d.cpp from the list in jupiter_d3d.h: node jupiter_d3d.mjs, after a name was added at the end
import fs from 'node:fs'; const at = f => new URL(f, import.meta.url), names = [...fs.readFileSync(at('jupiter_d3d.h'), 'utf8').matchAll(/F\((\w+)\)/g)].map(m => m[1]).filter(n => n != 'F');
let t = `// Written by jupiter_d3d.mjs. Compiled into a plugin that draws: every function jumps to Jupiter's own, see jupiter_d3d.h. The registers with the parameters are not touched, so no parameter is named here (d3d9.h must not be included)
#include "jupiter_d3d.h"
extern "C" const void* jupiterD3d[JUPITER_D3D_COUNT] = { 0 };
#define PLACE(n) AT_##n,
enum Place { JUPITER_D3D(PLACE) JUPITER_D3D_END };
`;
names.forEach((n, i) => t += `typedef char at_${n}[AT_${n} == ${i} ? 1 : -1]; extern "C" __declspec(naked) void ${n}()\n{\n    __asm {\n        lau r11, jupiterD3d\n        lal r11, r11, jupiterD3d\n        lwz r11, ${i * 4}(r11)\n        mtctr r11\n        bctr\n    }\n}\n`);
fs.writeFileSync(at('jupiter_d3d.cpp'), t); console.log(names.length, 'functions');
