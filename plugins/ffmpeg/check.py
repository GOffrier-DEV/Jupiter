# After linking: code the compiler is known to get wrong, and parts of RXDK's runtime that must not be in here
import re, struct, sys
d = open(sys.argv[1], 'rb').read(); u = struct.unpack_from; sh = u('>Q', d, 40)[0]; es, n, si = u('>HHH', d, 58); H = [u('>IIQQQQIIQQ', d, sh + i * es) for i in range(n)]; text = lambda o: d[o:d.index(b'\0', o)].decode(); bad = []
# after a block with an array of variable size the stack is restored wrongly: lwz rX,0(rY) / mr r1,rZ / stw rX,0(rY); the function then returns with data as its stack pointer
for h in H:
    if h[1] != 1 or not h[2] & 4: continue
    w = u('>%dI' % (h[5] // 4), d, h[4])
    for i, x in enumerate(w):
        if x >> 26 == 32 and not x & 0xFFFF and x >> 16 & 31 > 1:
            a = w[i + 1:i + 13]
            if 36 << 26 | x & 0x3FF0000 in a and any(y >> 26 == 31 and y >> 1 & 0x3FF == 444 and y >> 16 & 31 == 1 and y >> 21 & 31 == y >> 11 & 31 for y in a): bad.append(text(H[si][4] + h[0])); break
# 64 bit results used as a comparison: the console looks at the lower half only. By instruction, and where
rec = {}
for h in H:
    if h[1] != 1 or not h[2] & 4: continue
    for x in u('>%dI' % (h[5] // 4), d, h[4]):
        o = x >> 26; k = x >> 1 & 0x3FF
        if x & 1 and (o == 30 or o == 31 and k in (27, 58, 413, 539, 794, 826, 827, 986, 233, 73, 9)): rec.setdefault(text(H[si][4] + h[0]), []).append(x)
if rec: print('%d places compare 64 bits: %s' % (sum(map(len, rec.values())), ' '.join(sorted(rec))[:1500]))
print('%d sections, %.1f MB of code' % (n, sum(h[5] for h in H if h[2] & 4) / 1e6))
if bad: sys.exit('arrays of variable size on the stack, the compiler breaks them: ' + ' '.join(bad))
if re.search(r'(xbox|posix)_\w+\.o', open(sys.argv[2]).read()): sys.exit('GPL 3 parts of the runtime were linked')
