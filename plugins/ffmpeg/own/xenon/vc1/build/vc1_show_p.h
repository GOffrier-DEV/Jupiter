#if 0


xps_3_0
defconst C, sampler2d, object, [1, 1], s1
defconst M[0], float, vector, [1, 4], c2
defconst M[1], float, vector, [1, 4], c3
defconst M[2], float, vector, [1, 4], c4
defconst Range, float, vector, [1, 4], c1
defconst SizeY, float, vector, [1, 4], c0
defconst Y, sampler2d, object, [1, 1], s0
config AutoSerialize=false
config AutoResource=false
config PsMaxReg=8

dcl_texcoord r0.xy

def c252, 0, 0, 0, 0
def c253, 0.25, -0.5, 0.5, 4
def c254, 0.5, 1, 4.5078125, 0.0078125
def c255, 3, 2, 1, 0


    exec
    mul r1.xyz, c1.zwy, c254.x
    add r2, c1.yxwz, c254.x
    max r0.xy, r2.yw, r0.xy
    min r8.yz, r2.xxz, r0.xxy
    mad r0.xzw, r8.zzzy, c254.yx, c253.yyyx
    max r0.y, r0.z, r1.x
  + subsc r1.w, -c254.x, -r1.y
    exec
    min r0.y, r1.w, r0.y
    floor r2.xz, r0.xy
    add r2.yw, r2.xxz, c255.z
    min r2.w, r2.w, r1.w
  + movs r3.x, r0.w
    min r2.y, r2.y, c1.w
  + movs r3.y, r1.z
    mul r1, r2.zwxy, c253.zzx
  + mins r7.y, r3.xy
    exec
    floor r7.xz, r1.xy
  + floors r8.x, r1.z
    add r1.xyz, r7.xyz, c254.zwz
  + floors r8.w, r1.w
    add r3.xyz, r8.xyw, c254.zwz
    mul r1.xyz, r1.zxy, c0.wwz
    mul r3.xyz, r3.zxy, c0.yyx
    tfetch2D r4, r3.zx, tf0, UseComputedLOD=false
    exec
    tfetch2D r6, r3.zy, tf0, UseComputedLOD=false
    tfetch2D r3, r1.zx, tf1, UseComputedLOD=false
    tfetch2D r1, r1.zy, tf1, UseComputedLOD=false
    alloc colors
    exec
    add r0.xy, r0.xy, -r2.xz
  + adds r5.x, r7.xx
    mul r5.zw, r8.xxxw, c253.w
  + adds r5.y, r7.zz
    add r2, -r5, r2.zwxy
    cndgt r1.xy, r2.x, r1.yw, r1.xz
    cndgt r2.xy, r2.y, r3.yw, r3.xz
    seq r3, c255, r2.w
    exec
    seq r5, c255.wzyx, r2.z
    dp4 r1.z, r6.wzxy, r5.wzxy
    dp4 r2.z, r4.wzxy, r3.xywz
    add r2.xyz, -r1.xyz, r2.xyz
  + movs r0.w, c255.z
    mad r0.x, r2.z, r0.x, r1.z
    mad r0.yz, r2.yyx, r0.y, r1.yyx
    exece
    dp4 oC0.x001, c2.zxyw, r0.yxzw
    dp4 oC0.y, c3.zxyw, r0.yxzw
    dp4 oC0.z, c4.zxyw, r0.yxzw


#endif


const DWORD vc1_show_p[] =
{
    0x102a1100, 0x00000150, 0x0000022c, 0x00000000, 0x00000024, 0x00000104, 
    0x0000012c, 0x00000000, 0x00000000, 0x000000dc, 0x0000001c, 0x000000cf, 
    0xffff0300, 0x00000005, 0x0000001c, 0x00000000, 0x000000c8, 0x00000080, 
    0x00030001, 0x00010000, 0x00000084, 0x00000000, 0x00000094, 0x00020002, 
    0x00030000, 0x00000098, 0x00000000, 0x000000a8, 0x00020001, 0x00010000, 
    0x000000b0, 0x00000000, 0x000000c0, 0x00020000, 0x00010000, 0x000000b0, 
    0x00000000, 0x000000c6, 0x00030000, 0x00010000, 0x00000084, 0x00000000, 
    0x4300abab, 0x0004000c, 0x00010001, 0x00010000, 0x00000000, 0x4d00abab, 
    0x00010003, 0x00010004, 0x00030000, 0x00000000, 0x52616e67, 0x6500abab, 
    0x00010003, 0x00010004, 0x00010000, 0x00000000, 0x53697a65, 0x59005900, 
    0x70735f33, 0x5f300032, 0x2e302e32, 0x31323536, 0x2e3000ab, 0x00000000, 
    0x00000001, 0x00000000, 0x00000000, 0x00000014, 0x01fc0010, 0x00000000, 
    0x00000000, 0x00000000, 0x00000000, 0x00000040, 0x000001ec, 0x10000800, 
    0x00000004, 0x00000000, 0x00000821, 0x00010001, 0x00000001, 0x00003050, 
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x3e800000, 0xbf000000, 
    0x3f000000, 0x40800000, 0x3f000000, 0x3f800000, 0x40904000, 0x3c000000, 
    0x40400000, 0x40000000, 0x3f800000, 0x00000000, 0x00006004, 0x600a1200, 
    0x12000000, 0x04006010, 0x30161200, 0x12000015, 0x00000000, 0x6019c400, 
    0x12000000, 0x0000601f, 0x30251200, 0x22000000, 0xc8070001, 0x00ba6c00, 
    0x2101fe00, 0xc80f0002, 0x00dd6c00, 0x2001fe00, 0xc8030000, 0x0019b000, 
    0xe2020000, 0xc8060008, 0x00ccbc00, 0xe3020000, 0xc80d0000, 0x00866d71, 
    0x8b08fefd, 0xbc820100, 0x01c66c41, 0xc20001fe, 0xc8020000, 0x001bb100, 
    0xe3010000, 0xc8050002, 0x00b00000, 0xea000000, 0xc80a0002, 0x00ccc600, 
    0xa002ff00, 0x14180302, 0x001b1b1b, 0xe3020100, 0x14220302, 0x00b11bc6, 
    0xa3020101, 0x182f0701, 0x00aa6661, 0xa102fd03, 0x34150807, 0x00b000c6, 
    0xea010001, 0x34870801, 0x00c0ca1b, 0xa007fe01, 0xc8070003, 0x0010ca00, 
    0xa008fe00, 0xc8070001, 0x00becb00, 0xa1010000, 0xc8070003, 0x00be6100, 
    0xa1030000, 0x88084061, 0x0f1ff688, 0x00004000, 0x98086061, 0x0f1ff688, 
    0x00004000, 0x88183021, 0x0f1ff688, 0x00004000, 0x98181021, 0x0f1ff688, 
    0x00004000, 0x00130500, 0x02b0c46c, 0xe0000207, 0x002c0505, 0x002c1bc6, 
    0xa108fd07, 0xc80f0002, 0x0400aa00, 0xe0050200, 0xc8030001, 0x006c19c4, 
    0xee020101, 0xc8030002, 0x00b119c4, 0xee020303, 0xc80f0003, 0x00001b00, 
    0x64ff0200, 0xc80f0005, 0x0077c600, 0x64ff0200, 0xc8040001, 0x00a7a700, 
    0xef060500, 0xc8040002, 0x00a7d000, 0xef040300, 0x14870002, 0x04c0c0c6, 
    0xc00102ff, 0xc8010000, 0x00c66cc6, 0xeb020001, 0xc8060000, 0x0061b161, 
    0xeb020001, 0xc889c000, 0x003e0d00, 0x6f020000, 0xc8028000, 0x003e0d00, 
    0x6f030000, 0xc8048000, 0x003e0d00, 0x6f040000, 0x00000000, 0x00000000, 
    0x00000000
};
