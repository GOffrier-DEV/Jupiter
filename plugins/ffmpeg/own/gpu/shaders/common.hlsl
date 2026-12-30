// Common definitions.
//
// Picture layout "column texels": one texel holds FOUR SAMPLES OF ONE COLUMN
// (rows 4j..4j+3 in x,y,z,w). 8 bit: 8_8_8_8. 9..14 bit: 16_16_16_16. Tiled texture, W x H/4 texels.
// Chroma 4:2:0, both planes in one texel: (Cb row 2j, Cb row 2j+1, Cr row 2j, Cr row 2j+1).
#ifndef BITS
#define BITS 8
#endif
#define MAXV ((float)((1<<BITS)-1))
#define SCL  ((float)(1<<(BITS-8)))
// The 8 bit unsigned export clamps and rounds half up (measured on the console); 16 bit clamps at 65535, so it needs an explicit clamp.
#if BITS==8
#define OUTCLIP(v) (v)
#else
#define OUTCLIP(v) clamp(v,0,MAXV)
#endif
#define TF(dst,uv,s,ox,oy) asm{ tfetch2D dst, uv, s, UnnormalizedTextureCoords=true, MagFilter=point, MinFilter=point, MipFilter=point, AnisoFilter=disabled, UseComputedLOD=false, OffsetX=ox, OffsetY=oy };
#define TA(dst,uvw,s,ox,oy) asm{ tfetch3D dst, uvw, s, UnnormalizedTextureCoords=true, MagFilter=point, MinFilter=point, MipFilter=point, VolMagFilter=point, VolMinFilter=point, UseComputedLOD=false, OffsetX=ox, OffsetY=oy };
// Distance, in elements, from one group of four columns to the next inside an 8x8 block, and from the upper to the lower four rows.
// Tiled 8_8_8_8: 8 and 4. Linear surfaces: 4 and the pitch.
#ifndef STEPX
#if BITS==8
#define STEPX 8
#else
#define STEPX 32
#endif
#endif
// 16 bit samples (more than 8 bits): 2 texels lie together, then those below them, then the next 2 columns; the next 4 columns begin 256 bytes further: 32 and 2.
#ifndef STEPY
#if BITS==8
#define STEPY 4
#else
#define STEPY 2
#endif
#endif
#if BITS==8 /* distance from one pair of columns to the next; QPs from the lowest to 51 */
#define HALFX 2
#define QN 52
#else
#define HALFX 4
#define QN (52+6*(BITS-8))
#endif
static const float4 K01={0,1,0,0};
#define EX4(adr,strm,a,b,c,d) { float4 e_a=a; float4 e_b=b; float4 e_c=c; float4 e_d=d; float e_i=adr; asm{ alloc export=2 \
 mad eA, e_i, K01, strm \
 mov eM0, e_a \
 mov eM1, e_b \
 mov eM2, e_c \
 mov eM3, e_d }; }
#if BITS==8
// 4 columns x 8 rows in one export of 32 bytes: two samples packed into each 16 bit component (8 bit samples, tiled only). The stream
// constant must describe 16_16_16_16, unsigned, no byte swap; the values must be whole numbers in 0..255.
#define PK(a,b) float4(a.xz+256*a.yw, b.xz+256*b.yw)
#define EX8(adr,strm,a,b,c,d,e,f,g,h) { float i8=(adr)*.5; EX4(i8,strm,PK(a,b),PK(c,d),PK(e,f),PK(g,h)) }
// one row of texels (4 columns x 4 lines) into a picture
#define PIECE(adr,strm,a,b,c,d) EX4(adr,strm,a,b,c,d)
#define SFMT FMT_8_8_8_8 /* a sample element of a packed buffer read by a vertex fetch; its size and those of 2, 3, 4 in dwords */
#define SD1 1
#define SD2 2
#define SD3 3
#define SD4 4
#else
#define EX8(adr,strm,a,b,c,d,e,f,g,h) { float i8a=(adr), i8b=(adr)+4; EX4(i8a,strm,a,b,e,f) EX4(i8b,strm,c,d,g,h) }
#define PIECE(adr,strm,a,b,c,d) { float i4a=(adr), i4b=(adr)+4; { float4 e_a=a; float4 e_b=b; asm{ alloc export=2 \
 mad eA, i4a, K01, strm \
 mov eM0, e_a \
 mov eM1, e_b }; } { float4 e_a=c; float4 e_b=d; asm{ alloc export=2 \
 mad eA, i4b, K01, strm \
 mov eM0, e_a \
 mov eM1, e_b }; } }
#define SFMT FMT_16_16_16_16
#define SD1 2
#define SD2 4
#define SD3 6
#define SD4 8
#endif
