# assembly filter: microcoded instructions -> pairs of simple ones with the same result (32 bit mode: a record form compares the lower 32 bits)
import re,sys
def mask(v):                                   # contiguous run of ones -> (mb, me)
    if v and ((v|(v-1))+1)&v==0:return 32-v.bit_length(),31-((v&-v).bit_length()-1)
n={};out=[]
for l in open(sys.argv[1],encoding='utf8'):
    m=re.match(r'^(\s+)(\S+)\s+(.*?)(\s*#.*)?$',l.rstrip('\n'));k=None
    if m:
        t,op,a=m[1],m[2],[x.strip() for x in m[3].split(',')]
        if op=='andi.' and mask(int(a[2],0)):k=['rlwinm %s, %s, 0, %d, %d'%((a[0],a[1])+mask(int(a[2],0))),'cmpwi 0, %s, 0'%a[0]]
        elif op=='lha':k=['lhz %s, %s'%(a[0],a[1]),'extsh %s, %s'%(a[0],a[0])]
        elif op=='lhax':k=['lhzx %s, %s, %s'%tuple(a),'extsh %s, %s'%(a[0],a[0])]
        elif op=='lwa':k=['lwz %s, %s'%(a[0],a[1]),'extsw %s, %s'%(a[0],a[0])]
        elif op=='lwax':k=['lwzx %s, %s, %s'%tuple(a),'extsw %s, %s'%(a[0],a[0])]
        elif op in('clrlwi.','rlwinm.','and.','or.','slwi.','srwi.','andc.','xor.','extsw.','extsh.','extsb.','srawi.'):k=[op[:-1]+' '+', '.join(a),'cmpwi 0, %s, 0'%a[0]]
    if k:n[op]=n.get(op,0)+1;out+=[t+x+'\n' for x in k]
    else:out.append(l)
open(sys.argv[2],'w',encoding='utf8',newline='\n').writelines(out)
if len(sys.argv)>3:print(sys.argv[1].split('/')[-1],n)
