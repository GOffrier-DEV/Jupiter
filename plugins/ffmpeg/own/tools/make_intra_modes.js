// Usage: node make_intra_modes.js; the file appears in the current folder and belongs into gpu/shaders
// Writes intra_modes.hlsl: for Intra4x4 (N=4) and Intra8x8 (N=8) which filtered neighbour each predicted sample takes.
// Neighbour line, index i: 0..N-1 = left column from bottom to top, N = corner, N+1.. = row above, 2N samples.
//   f3(i) = (n[i-1] + 2 n[i] + n[i+1] + 2) >> 2 (ends: the outer sample counts three times), f2(i) = (n[i] + n[i+1] + 1) >> 1
const fs=require('fs');const fl=Math.floor;
function pick(N,m,x,y){const M=N;const z5=2*x-y,z6=2*y-x,z8=x+2*y;
  if(m==3)return['f3',Math.min(N+2+x+y,3*N)];if(m==4)return['f3',M+x-y];
  if(m==5)return z5>=0?(z5&1?['f3',M+x-(y>>1)]:['f2',M+x-(y>>1)]):z5==-1?['f3',M]:['f3',M+1-y+2*x];
  if(m==6)return z6>=0?(z6&1?['f3',M-(y-(x>>1))]:['f2',M-1-(y-(x>>1))]):z6==-1?['f3',M]:['f3',M-1+x-2*y];
  if(m==7)return y&1?['f3',M+2+x+(y>>1)]:['f2',M+1+x+(y>>1)];
  if(m==8){const e=2*N-3;return z8>e?['raw',0]:z8==e?['f3',0]:z8&1?['f3',N-2-(y+(x>>1))]:['f2',N-2-(y+(x>>1))]}}
module.exports={pick};
if(require.main===module){let o='// Made by test/make_intra_modes.js. g3, g2: filtered neighbour lines, four per register, ln: the last left sample (index 0).\n';
 const C='xyzw',ref=([k,i])=>k=='raw'?'ln':`${k=='f3'?'g3':'g2'}[${i>>2}].${C[i&3]}`;
 for(const N of[4,8])for(const m of[3,4,5,6,7,8]){o+=`#define DIAG${N}_${m}(P)`;for(let x=0;x<N;x++)for(let t=0;t<N/4;t++){const r=[0,1,2,3].map(k=>pick(N,m,x,t*4+k));o+=` P[${x*N/4+t}]=float4(${r.map(ref).join(',')});`}o+='\n'}
 fs.writeFileSync('intra_modes.hlsl',o)}
