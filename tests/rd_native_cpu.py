"""Small fail-closed 68000 integer core for the private RD instruction tests.

Only the addressing modes and opcodes used by the tested ROM blocks are
implemented; this is not a Genesis emulator. All instruction and table reads
are from the authenticated donor. Unsupported operations/memory fail loudly.
"""
def signed(v,b):
    v &= (1<<b)-1
    return v-(1<<b) if v&(1<<(b-1)) else v

def trunc(n,d):return (abs(n)//abs(d))*(-1 if (n<0)!=(d<0) else 1)

class CPU:
    def __init__(self,rom):
        self.rom=rom;self.ram=bytearray(65536);self.d=[0]*8;self.a=[0]*8
        self.a[7]=0xfff000;self.pc=0;self.n=self.z=self.v=self.c=False
        self.count=0
    def read(self,a,s):
        a &= 0xffffff
        if 0<=a<=len(self.rom)-s:return int.from_bytes(self.rom[a:a+s],'big')
        if 0xff0000<=a<=0x1000000-s:return int.from_bytes(self.ram[a-0xff0000:a-0xff0000+s],'big')
        raise ValueError(f'bad read {a:06x} size {s}')
    def write(self,a,s,v):
        a &= 0xffffff
        if not 0xff0000<=a<=0x1000000-s:raise ValueError(f'bad write {a:06x} size {s}')
        self.ram[a-0xff0000:a-0xff0000+s]=(v&((1<<(8*s))-1)).to_bytes(s,'big')
    def fetch(self,s=2):v=self.read(self.pc,s);self.pc+=s;return v
    def ea(self,m,r,s):
        if m==0:return ('d',r)
        if m==1:return ('a',r)
        if m==2:return ('mem',self.a[r])
        step=2 if r==7 and s==1 else s
        if m==3:
            a=self.a[r];self.a[r]+=step;return ('mem',a)
        if m==4:
            self.a[r]-=step;return ('mem',self.a[r])
        if m==5:return ('mem',self.a[r]+signed(self.fetch(),16))
        if m==6:
            ext=self.fetch();idx=(self.a if ext&0x8000 else self.d)[(ext>>12)&7]
            if ext&0x0700:raise ValueError('unsupported extended index')
            if not ext&0x0800:idx=signed(idx,16)
            return ('mem',self.a[r]+idx+signed(ext,8))
        if m==7:
            if r==0:return ('mem',signed(self.fetch(),16))
            if r==1:return ('mem',self.fetch(4))
            if r==4:return ('imm',self.fetch(4 if s==4 else 2))
        raise ValueError(f'unsupported EA {m}:{r}')
    def get(self,e,s):
        k,v=e;mask=(1<<(s*8))-1
        if k=='mem':return self.read(v,s)
        if k=='imm':return v&mask
        return (self.d if k=='d' else self.a)[v]&mask
    def put(self,e,s,x):
        k,v=e;mask=(1<<(s*8))-1
        if k=='mem':self.write(v,s,x);return
        if k=='a':self.a[v]=signed(x,s*8)&0xffffffff;return
        if k!='d':raise ValueError('write immediate')
        self.d[v]=(self.d[v]&~mask)|(x&mask)
    def nz(self,x,s):
        x=signed(x,s*8);self.n=x<0;self.z=x==0;self.c=self.v=False
    def alu(self,x,y,s,sub):
        mask=(1<<(s*8))-1;x &= mask;y &= mask
        r=(x-y if sub else x+y)&mask
        self.n=bool(r>>(s*8-1));self.z=r==0
        self.c=x<y if sub else x+y>mask
        sx,sy,sr=map(lambda a:signed(a,s*8),(x,y,r))
        self.v=((sx<0)!=(sy<0) if sub else (sx<0)==(sy<0)) and ((sr<0)!=(sx<0))
        return r
    def push(self,v):self.a[7]-=4;self.write(self.a[7],4,v)
    def cond(self,k):
        n,z,v,c=self.n,self.z,self.v,self.c
        return [True,False,not(c or z),c or z,not c,c,not z,z,not v,v,not n,n,n==v,n!=v,not z and n==v,z or n!=v][k]
    def step(self):
        at=self.pc;op=self.fetch();self.count+=1
        top=op>>12;m=(op>>3)&7;r=op&7;dr=(op>>9)&7
        if top in (1,2,3): # MOVE / MOVEA
            s={1:1,2:4,3:2}[top];x=self.get(self.ea(m,r,s),s);dm=(op>>6)&7
            e=self.ea(dm,dr,s);self.put(e,s,x)
            if dm!=1:self.nz(x,s)
        elif top==6:
            off=signed(op,8);base=self.pc
            if not off:off=signed(self.fetch(),16)
            k=(op>>8)&15
            if k==1:self.push(self.pc);self.pc=base+off
            elif self.cond(k):self.pc=base+off
        elif op&0xf100==0x7000:
            self.d[dr]=signed(op,8)&0xffffffff;self.nz(self.d[dr],4)
        elif op==0x4e75:
            self.pc=self.read(self.a[7],4);self.a[7]+=4
        elif op&0xffc0==0x4e80:
            e=self.ea(m,r,4);assert e[0]=='mem';self.push(self.pc);self.pc=e[1]&0xffffff
        elif op&0xf1c0==0x41c0:
            e=self.ea(m,r,4);assert e[0]=='mem';self.a[dr]=e[1]&0xffffffff
        elif op&0xffc0==0x4840 and m!=0: # PEA
            e=self.ea(m,r,4);assert e[0]=='mem';self.push(e[1])
        elif op&0xfff8==0x4840:
            x=self.d[r];self.d[r]=((x<<16)|(x>>16))&0xffffffff;self.nz(self.d[r],4)
        elif op&0xfff8 in (0x4880,0x48c0):
            s=2 if op&0xfff8==0x4880 else 4;x=signed(self.d[r],8 if s==2 else 16);self.put(('d',r),s,x);self.nz(x,s)
        elif op&0xff00 in (0x4200,0x4400,0x4a00):
            s=1<<((op>>6)&3);e=self.ea(m,r,s);x=self.get(e,s)
            if op&0xff00==0x4200:self.put(e,s,0);self.nz(0,s)
            elif op&0xff00==0x4400:self.put(e,s,self.alu(0,x,s,True))
            else:self.nz(x,s)
        elif op&0xff00 in (0x0000,0x0200,0x0400,0x0600,0x0c00):
            s=1<<((op>>6)&3);x=self.fetch(4 if s==4 else 2);e=self.ea(m,r,s);y=self.get(e,s);k=op&0xff00
            if k==0x0000:v=x|y;self.nz(v,s)
            elif k==0x0200:v=x&y;self.nz(v,s)
            else:v=self.alu(y,x,s,k!=0x0600)
            if k!=0x0c00:self.put(e,s,v)
        elif op&0xffc0==0x0800:
            bit=self.fetch();e=self.ea(m,r,4 if m==0 else 1);self.z=not(self.get(e,4 if m==0 else 1)&(1<<(bit%(32 if m==0 else 8))))
        elif top==5 and ((op>>6)&3)!=3:
            s=1<<((op>>6)&3);x=dr or 8;e=self.ea(m,r,s);sub=bool(op&0x100)
            if m==1:self.a[r]=(self.a[r]+(-x if sub else x))&0xffffffff
            else:self.put(e,s,self.alu(self.get(e,s),x,s,sub))
        elif op&0xf1c0==0xc0c0: # MULU.W
            x=self.get(self.ea(m,r,2),2);val=x*(self.d[dr]&65535)
            self.d[dr]=val&0xffffffff;self.nz(val,4)
        elif op&0xf1c0 in (0xc1c0,0x81c0):
            x=signed(self.get(self.ea(m,r,2),2),16)
            if op&0xf1c0==0xc1c0:
                val=x*signed(self.d[dr],16);self.d[dr]=val&0xffffffff;self.nz(val,4)
            else:
                dividend=signed(self.d[dr],32);q=trunc(dividend,x)
                if not -32768<=q<=32767:raise ValueError('division overflow')
                self.d[dr]=(((dividend-q*x)&65535)<<16)|(q&65535);self.nz(q,2)
        elif top in (9,11,13):
            k=(op>>6)&7
            if k in (3,7):
                s=2 if k==3 else 4;x=signed(self.get(self.ea(m,r,s),s),8*s);old=self.a[dr]
                if top==11:self.alu(old,x,4,True)
                else:self.a[dr]=(old+(-x if top==9 else x))&0xffffffff
            else:
                s=1<<(k&3);e=self.ea(m,r,s);d=('d',dr)
                if k>=4:
                    if top==11:
                        val=self.get(e,s)^self.get(d,s);self.put(e,s,val);self.nz(val,s)
                    else:self.put(e,s,self.alu(self.get(e,s),self.get(d,s),s,top==9))
                else:
                    val=self.alu(self.get(d,s),self.get(e,s),s,top!=13)
                    if top!=11:self.put(d,s,val)
        elif top==14 and ((op>>6)&3)!=3:
            s=1<<((op>>6)&3);num=(self.d[dr]&63) if op&32 else (dr or 8);x=self.get(('d',r),s)
            k=(op>>3)&3;left=bool(op&256)
            if k not in (0,1):raise ValueError('unsupported rotate')
            if left:y=x<<num
            else:y=(signed(x,s*8) if k==0 else x)>>num
            self.put(('d',r),s,y);self.nz(y,s)
        else:raise ValueError(f'unsupported opcode {op:04x} at {at:06x}')
    def run(self,start,stop,budget=3000):
        self.pc=start
        for _ in range(budget):
            if self.pc==stop:return
            self.step()
        raise ValueError(f'instruction budget exceeded at {self.pc:06x}')
