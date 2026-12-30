#if 0


xps_3_0
defconst C, sampler2d, object, [1, 1], s1
defconst Cb, sampler2d, object, [1, 1], s3
defconst M[0], float, vector, [1, 4], c2
defconst M[1], float, vector, [1, 4], c3
defconst M[2], float, vector, [1, 4], c4
defconst Range, float, vector, [1, 4], c1
defconst SizeY, float, vector, [1, 4], c0
defconst Y, sampler2d, object, [1, 1], s0
defconst Yb, sampler2d, object, [1, 1], s2
config AutoSerialize=false
config AutoResource=false
config PsMaxReg=12

dcl_texcoord r0.xy

def c252, 0, 0, 0, 0
def c253, 4, 4.5078125, -2, 0
def c254, -0.5, 0.0078125, 0.25, 0.5
def c255, 3, 2, 1, 0


    exec
    mul r1.xyz, c1.wzy, c254.w
    add r2, c1.wzyx, c254.w
    max r0.xy, r2.yw, r0.yx
    min r0.xy, r2.xz, r0.xy
    mad r0.zw, r0.yyyx, c254.w, c254.zzzx
    min r0.z, r0.z, r1.z
    exec
    max r0.w, r0.w, r1.y
  + subsc r2.x, -c254.w, -r1.x
    min r0.w, r2.x, r0.w
    add r0.xyz, r0.zyx, c254.yyx
    floor r1.xy, r0.zw
    add r1.zw, r1.xxxy, c255.z
    min r1.w, r1.w, r2.x
    exec
    min r1.z, r1.z, c1.w
    mul r2, r1.xzyw, c254.w
    floor r9, r2
    mul r2, r9, c254.zzw
    floor r12, r2
  + mulsc r2.x, c0.x, r0.y
    add r3, r12.xwyz, c253.y
  + mulsc r2.z, c0.z, r0.x
    exec
    mul r2.yw, r3.xxw, c0.yyw
  + mulsc r3.x, c0.x, r0.y
    mul r3.yw, r3.zzy, c0.yyw
  + mulsc r3.z, c0.z, r0.x
    tfetch2D r7, r2.xy, tf0, UseComputedLOD=false
    tfetch2D r8, r2.xy, tf2, UseComputedLOD=false
    tfetch2D r10, r3.xy, tf0, UseComputedLOD=false
    tfetch2D r11, r3.xy, tf2, UseComputedLOD=false
    exec
    tfetch2D r6, r2.zw, tf1, UseComputedLOD=false
    tfetch2D r5, r2.zw, tf3, UseComputedLOD=false
    tfetch2D r2, r3.zw, tf1, UseComputedLOD=false
    tfetch2D r3, r3.zw, tf3, UseComputedLOD=false
    alloc colors
    exec
    mad r4, r9.xzyw, c253.z, r1
    add r1.xy, r0.zw, -r1.xy
  + adds r0.z, r12.zz
    mul r0.xy, r12.xy, c253.x
  + adds r0.w, r12.ww
    add r0, -r0.xwzy, r9.xwzy
    cndgt r3.yz, r0.y, r3.yyw, r3.xxz
    cndgt r2.yz, r0.y, r2.yyw, r2.xxz
    exec
    cndgt r5.yz, r0.z, r5.yyw, r5.xxz
    cndgt r0.yz, r0.z, r6.yyw, r6.xxz
    seq r6, c255, r0.x
    seq r9, c255, r0.w
    dp4 r3.x, r11.wzxy, r9.xywz
    dp4 r2.x, r10.wzxy, r9.xywz
    exec
    dp4 r5.x, r8.wzxy, r6.xywz
    dp4 r0.x, r7.wzxy, r6.xywz
    cndgt r0.xyz, r4.xy, r5.xyz, r0.xyz
    cndgt r2.xyz, r4.zw, r3.xyz, r2.xyz
    add r2.xyz, -r0.zyx, r2.zyx
  + movs r0.w, c255.z
    mad r0.xyz, r2.zxy, r1.xy, r0.xzy
    exece
    dp4 oC0.x001, c2.zxyw, r0.yxzw
    dp4 oC0.y, c3.zxyw, r0.yxzw
    dp4 oC0.z, c4.zxyw, r0.yxzw


#endif


const DWORD vc1_show_f[] =
{
    0x102a1100, 0x00000180, 0x000002d4, 0x00000000, 0x00000024, 0x00000134, 
    0x0000015c, 0x00000000, 0x00000000, 0x0000010c, 0x0000001c, 0x000000fe, 
    0xffff0300, 0x00000007, 0x0000001c, 0x00000000, 0x000000f7, 0x000000a8, 
    0x00030001, 0x00010000, 0x000000ac, 0x00000000, 0x000000bc, 0x00030003, 
    0x00010000, 0x000000ac, 0x00000000, 0x000000bf, 0x00020002, 0x00030000, 
    0x000000c4, 0x00000000, 0x000000d4, 0x00020001, 0x00010000, 0x000000dc, 
    0x00000000, 0x000000ec, 0x00020000, 0x00010000, 0x000000dc, 0x00000000, 
    0x000000f2, 0x00030000, 0x00010000, 0x000000ac, 0x00000000, 0x000000f4, 
    0x00030002, 0x00010000, 0x000000ac, 0x00000000, 0x4300abab, 0x0004000c, 
    0x00010001, 0x00010000, 0x00000000, 0x4362004d, 0x00ababab, 0x00010003, 
    0x00010004, 0x00030000, 0x00000000, 0x52616e67, 0x6500abab, 0x00010003, 
    0x00010004, 0x00010000, 0x00000000, 0x53697a65, 0x59005900, 0x59620070, 
    0x735f335f, 0x3000322e, 0x302e3231, 0x3235362e, 0x3000abab, 0x00000000, 
    0x00000001, 0x00000000, 0x00000000, 0x00000014, 0x01fc0010, 0x00000000, 
    0x00000000, 0x00000000, 0x00000000, 0x00000040, 0x00000294, 0x10000c00, 
    0x00000004, 0x00000000, 0x00000821, 0x00010001, 0x00000001, 0x00003050, 
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x40800000, 0x40904000, 
    0xc0000000, 0x00000000, 0xbf000000, 0x3c000000, 0x3e800000, 0x3f000000, 
    0x40400000, 0x40000000, 0x3f800000, 0x00000000, 0x00006005, 0x600b1200, 
    0x12000000, 0x00006011, 0x60171200, 0x12000550, 0x0055401d, 0x00001200, 
    0xc4000000, 0x00006021, 0x60271200, 0x12000000, 0x0000602d, 0x30331200, 
    0x22000000, 0xc8070001, 0x00b71b00, 0x2101fe00, 0xc80f0002, 0x00771b00, 
    0x2001fe00, 0xc8030000, 0x00196d00, 0xe2020000, 0xc8030000, 0x00c4b000, 
    0xe3020000, 0xc80c0000, 0x00711b46, 0x8b00fefe, 0xc8040000, 0x00c6c600, 
    0xe3000100, 0xbc180200, 0x011bb100, 0xc20001fe, 0xc8080000, 0x006c1b00, 
    0xe3020000, 0xc8070000, 0x00626100, 0xa000fe00, 0xc8030001, 0x001a0000, 
    0xea000000, 0xc80c0001, 0x00acc600, 0xa001ff00, 0xc8080001, 0x001b6c00, 
    0xe3010200, 0xc8040001, 0x00c61b00, 0xa3010100, 0xc80f0002, 0x00341b00, 
    0xa101fe00, 0xc80f0009, 0x00000000, 0xea020000, 0xc80f0002, 0x00001600, 
    0xa109fe00, 0xa81f020c, 0x00000041, 0xca020000, 0xa84f0203, 0x00f8b1c0, 
    0x800cfd00, 0xa81a0302, 0x001c1141, 0x81030000, 0xa84a0303, 0x00b611c0, 
    0x81030000, 0x10087041, 0x0f1ff688, 0x00004000, 0x10288041, 0x0f1ff688, 
    0x00004000, 0x1008a061, 0x0f1ff688, 0x00004000, 0x1028b061, 0x0f1ff688, 
    0x00004000, 0xb8186041, 0x0f1ff688, 0x00004000, 0xb8385041, 0x0f1ff688, 
    0x00004000, 0xb8182061, 0x0f1ff688, 0x00004000, 0xb8383061, 0x0f1ff688, 
    0x00004000, 0xc80f0004, 0x0034c600, 0xab09fd01, 0x00430001, 0x021ab0c6, 
    0xe000010c, 0x00830000, 0x00b06c1b, 0xa10cfd0c, 0xc80f0000, 0x04888800, 
    0xe0000900, 0xc8060003, 0x00b111cc, 0xee000303, 0xc8060002, 0x00b111cc, 
    0xee000202, 0xc8060005, 0x00c611cc, 0xee000505, 0xc8060000, 0x00c611cc, 
    0xee000606, 0xc80f0006, 0x00006c00, 0x64ff0000, 0xc80f0009, 0x00001b00, 
    0x64ff0000, 0xc8010003, 0x00a7d000, 0xef0b0900, 0xc8010002, 0x00a7d000, 
    0xef0a0900, 0xc8010005, 0x00a7d000, 0xef080600, 0xc8010000, 0x00a7d000, 
    0xef070600, 0xc8070000, 0x00b0c0c0, 0xee040500, 0xc8070002, 0x001ac0c0, 
    0xee040302, 0x14870002, 0x046262c6, 0xc00002ff, 0xc8070000, 0x00beb0b4, 
    0xeb020100, 0xc889c000, 0x003e0d00, 0x6f020000, 0xc8028000, 0x003e0d00, 
    0x6f030000, 0xc8048000, 0x003e0d00, 0x6f040000, 0x00000000, 0x00000000, 
    0x00000000
};
