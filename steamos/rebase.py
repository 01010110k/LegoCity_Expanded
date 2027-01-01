import struct,sys
d=bytearray(open(sys.argv[1],'rb').read()); new=int(sys.argv[3],16)
pe=struct.unpack_from('<I',d,60)[0]; n=struct.unpack_from('<H',d,pe+6)[0]; os_=struct.unpack_from('<H',d,pe+20)[0]; o=pe+24
base=struct.unpack_from('<Q',d,o+24)[0]; delta=new-base
secs=[struct.unpack_from('<IIII',d,o+os_+40*i+8) for i in range(n)]
off=lambda r: next(r-va+ro for vs,va,rs,ro in secs if va<=r<va+rs)
rva,size=struct.unpack_from('<II',d,o+112+5*8); a=off(rva); end=a+size; k=0
while a<end:
    page,bs=struct.unpack_from('<II',d,a)
    for i in range((bs-8)//2):
        v=struct.unpack_from('<H',d,a+8+2*i)[0]
        if v>>12==10:
            q=off(page+(v&0xfff)); struct.pack_into('<Q',d,q,struct.unpack_from('<Q',d,q)[0]+delta); k+=1
        else: assert v>>12==0
    a+=bs
struct.pack_into('<Q',d,o+24,new); open(sys.argv[2],'wb').write(d); print(hex(base),'->',hex(new),k,'relocs')
